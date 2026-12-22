/*
 * sim_main.c - CP2102 驱动 + 异步桥的模拟验证场景
 *
 * 编译对象是工程里的真实 cdc_bridge.c 与 uart.c（后者仅替换 7 处 SFR
 * 访问点），虚拟设备/硬件桩见 virtual_cp2102.c。
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "sim_platform.h"
#include "CH559.h"        /* 定义 __xdata 等 SDCC 修饰为空 */
#include "USBHost.h"
#include "uart.h"
#include "cdc_bridge.h"

extern unsigned char cdcChip;

/* 完整枚举 + 配置：模拟 CH559 检测到 CP2102 后走的固件路径 */
static void configure_cp2102(void)
{
    cdcDeviceReset(0);
    cdcIdentifyChip(0x10C4, 0xEA60);       /* CP2102 出厂默认 VID/PID */
    cdcCollectEndpoint(0, 0xFF, 0x81, 0x02, 64);  /* bulk IN  0x81, 64B */
    cdcCollectEndpoint(0, 0xFF, 0x01, 0x02, 64);  /* bulk OUT 0x01, 64B */
    cdcDeviceConfig(0, 1);
}

static void banner(const char *s)
{
    printf("\n=== %s ===\n", s);
}

static int eq(const unsigned char *a, int an, const unsigned char *b, int bn)
{
    return an == bn && memcmp(a, b, (size_t)an) == 0;
}

/* ---------------------------------------------------------------- T1 ---- */
static void t1_config_sequence(void)
{
    banner("T1 枚举 / line coding 控制请求序列 (AN571 + Linux cp210x.c)");
    sim_reset();
    configure_cp2102();

    printf("  实际请求数 %d，设备状态: enabled=%d baud=%lu lineCtl=0x%04X mhs=0x%04X\n",
           g_ctrlLogN, g_dev.enabled, g_dev.baud, g_dev.lineCtl, g_dev.mhs);
    CHECK(cdcChip == CDC_CHIP_CP210X, "EA60 识别为 CP2102 家族");
    CHECK(cdcIsReady() == 1, "cdcDeviceConfig 后置 cdcReady");
    CHECK(g_ctrlLogN == 5, "恰好 5 条配置请求");
    if (g_ctrlLogN >= 5)
    {
        CHECK(g_ctrlLog[0].reqType == 0x41 && g_ctrlLog[0].req == 0x00 &&
              g_ctrlLog[0].wValue == 0x0001 && g_ctrlLog[0].wIndex == 0 &&
              g_ctrlLog[0].len == 0, "[0] IFC_ENABLE wValue=UART_ENABLE(1)");
        CHECK(g_ctrlLog[1].reqType == 0x41 && g_ctrlLog[1].req == 0x12 &&
              g_ctrlLog[1].wValue == 0x000F, "[1] PURGE_ALL wValue=0x000F");
        CHECK(g_ctrlLog[2].req == 0x1E && g_ctrlLog[2].len == 4 &&
              g_ctrlLog[2].data[0] == 0x00 && g_ctrlLog[2].data[1] == 0xC2 &&
              g_ctrlLog[2].data[2] == 0x01 && g_ctrlLog[2].data[3] == 0x00,
              "[2] SET_BAUDRATE LE32 = 115200");
        CHECK(g_ctrlLog[3].req == 0x03 && g_ctrlLog[3].wValue == 0x0800,
              "[3] SET_LINE_CTL = BITS_DATA_8|NONE|STOP_1 = 0x0800");
        CHECK(g_ctrlLog[4].req == 0x07 && g_ctrlLog[4].wValue == 0x0303,
              "[4] SET_MHS = DTR+RTS on = 0x0303");
    }
    CHECK(g_dev.enabled == 1, "虚拟设备接口已启用");
    CHECK(g_dev.baud == 115200UL, "虚拟设备波特率 = 115200");
    CHECK(g_dev.lineCtl == 0x0800, "虚拟设备 8N1");
    CHECK(g_dev.mhs == 0x0303, "虚拟设备 DTR+RTS");
    printf("  请求序列: IFC_ENABLE -> PURGE_ALL -> SET_BAUDRATE -> SET_LINE_CTL -> SET_MHS\n");
    printf("  SET_BAUDRATE 数据: 00 C2 01 00 | SET_LINE_CTL: 0x0800 | SET_MHS: 0x0303\n");
}

/* ---------------------------------------------------------------- T2 ---- */
static void t2_ifc_enable_required(void)
{
    unsigned char buf[64];
    unsigned char s;
    banner("T2 未发 IFC_ENABLE 时 bulk 端点 NAK（CP2102 不工作的根因）");
    sim_reset();
    cdcDeviceReset(0);
    cdcIdentifyChip(0x10C4, 0xEA60);
    cdcCollectEndpoint(0, 0xFF, 0x81, 0x02, 64);
    cdcCollectEndpoint(0, 0xFF, 0x01, 0x02, 64);

    s = usbHostBulkTransfer(0x81, 1, 0, buf, 64);
    CHECK(s == 0xFF, "IFC 未启用 -> bulk IN NAK");
    s = usbHostBulkTransfer(0x01, 0, 0, (unsigned char *)"ok\r\n", 4);
    CHECK(s == 0xFF, "IFC 未启用 -> bulk OUT NAK");

    CHECK(cdcDeviceConfig(0, 1) == 1, "补发配置成功");
    CHECK(g_dev.enabled == 1, "IFC_ENABLE 生效");
    sim_dev_feed((const unsigned char *)"G1 X1\n", 6);  /* 配置/PURGE 之后再喂 */
    s = usbHostBulkTransfer(0x81, 1, 0, buf, 64);
    CHECK(s == 6 && memcmp(buf, "G1 X1\n", 6) == 0, "启用后 bulk IN 收到 6 字节");
    printf("  结论: 缺少 IFC_ENABLE 时一个字节都不流，是旧 CP210x 分支的致命缺口\n");
}

/* ---------------------------------------------------------------- T3 ---- */
static void t3_bidirectional_loopback(void)
{
    unsigned char gcode[2048], oks[2048];
    int gn = 0, on = 0, i, t, a = 0, b = 0;
    const unsigned char *pa, *pb;
    banner("T3 Grbl 双向环回：G-code 下行 + ok/状态报告上行（超 ring 容量）");

    for (i = 0; i < 24; i++)
    {
        gn += snprintf((char *)gcode + gn, sizeof(gcode) - (size_t)gn,
                       "G1 X%d.%03d Y%d.%03d F300\n", i, (i * 7) % 1000,
                       i, (i * 13) % 1000);
        on += snprintf((char *)oks + on, sizeof(oks) - (size_t)on, "ok\r\n");
    }
    for (i = 0; i < 10; i++)
        on += snprintf((char *)oks + on, sizeof(oks) - (size_t)on,
                       "<Run|MPos:%d.000,0.000,0.000|FS:0,0>\r\n", i);

    sim_reset();
    configure_cp2102();
    sim_dev_feed(gcode, gn);       /* ESP32 -> CP2102 -> CH559 bulk IN */
    sim_grbl_feed(oks, on);        /* Grbl  -> UART1 RX -> bulk OUT     */

    for (t = 0; t < 20000; t++)
    {
        sim_tick();
        pa = sim_grbl_rx(&a); pb = sim_esp_rx(&b);
        pa; pb;
        if (a >= gn && b >= on) break;
    }

    CHECK(a == gn, "Grbl 收到的下行字节数正确");
    CHECK(b == on, "ESP32 收到的上行字节数正确");
    CHECK(eq(sim_grbl_rx(&a), a, gcode, gn), "下行逐字节一致、顺序无误、无重复");
    CHECK(eq(sim_esp_rx(&b), b, oks, on), "上行逐字节一致、顺序无误、无重复");
    CHECK(uart1GetOverflow() == 0, "upRing 无溢出丢字节");
    CHECK(uart1GetLineErr() == 0, "UART1 无帧/奇偶/溢出错误");
    CHECK(sim_toggle_errors() == 0, "DATA0/DATA1 toggle 全程一致");
    CHECK(sim_bulk_in_calls() > 0 && sim_bulk_out_calls() > 0, "两个方向都发起了 bulk 事务");
    printf("  下行 %d B / 上行 %d B，收敛于 %d 个时间步；IN %d 次 / OUT %d 次\n",
           gn, on, t + 1, sim_bulk_in_calls(), sim_bulk_out_calls());
}

/* ---------------------------------------------------------------- T4 ---- */
static void t4_nak_retry_lossless(void)
{
    const char *up = "ok\r\nok\r\n<Idle|MPos:0.000,0.000,0.000|FS:0,0>\r\nerror:20\r\n";
    int n = (int)strlen(up), t, b = 0;
    banner("T4 注入 6 次 bulk OUT NAK：Peek/Consume 无损重试");

    sim_reset();
    configure_cp2102();
    sim_grbl_feed((const unsigned char *)up, n);
    sim_force_out_nak(6);

    for (t = 0; t < 2000; t++)
    {
        sim_tick();
        sim_esp_rx(&b);
        if (b >= n) break;
    }
    CHECK(b == n, "NAK 后上行字节数仍正确");
    CHECK(eq(sim_esp_rx(&b), b, (const unsigned char *)up, n), "NAK 重试无丢字节、无重复");
    CHECK(sim_toggle_errors() == 0, "NAK 不误翻 cdcOutTog");
    CHECK(uart1GetOverflow() == 0, "NAK 期间 upRing 未溢出");
    printf("  注入 6 次 NAK，%d 个时间步内收敛，toggle 错误 %d\n", t + 1, sim_toggle_errors());
}

/* ---------------------------------------------------------------- T5 ---- */
static void t5_priority_and_antistarvation(void)
{
    unsigned char up[512], down[1024];
    int i, t, n = 0, a = 0, b = 0, hasI = 0;
    const char *tr;
    banner("T5 调度：上行优先 + 16 轮防饥饿 + 背压");

    for (i = 0; i < 512; i++) up[i] = (unsigned char)('a' + (i % 26));
    for (i = 0; i < 1024; i++) down[i] = (unsigned char)('0' + (i % 10));

    sim_reset();
    configure_cp2102();
    sim_grbl_feed(up, 512);
    sim_dev_feed(down, 1024);

    for (t = 0; t < 160; t++) sim_tick();

    tr = sim_txn_trace(&n);
    CHECK(n >= 10, "产生了足够多的 USB 事务");
    CHECK(n > 0 && tr[0] == 'O', "首个事务是上行 bulk OUT（ok 优先）");
    for (i = 0; i < n && i < 40; i++) if (tr[i] == 'I') hasI = 1;
    CHECK(hasI, "高上行负载下下行仍在 16 轮内被放行");
    sim_grbl_rx(&a); sim_esp_rx(&b);
    CHECK(a > 0 && b > 0, "两个方向都有数据送达");
    CHECK(uart1GetOverflow() == 0, "背压生效，upRing 无溢出");
    CHECK(sim_toggle_errors() == 0, "toggle 无误");
    printf("  事务序列前 24: %.*s\n", n < 24 ? n : 24, tr);
    printf("  160 步后 Grbl 收到 %d B / ESP32 收到 %d B，事务 %d 次\n", a, b, n);
}

/* ---------------------------------------------------------------- T6 ---- */
static void t6_pid_whitelist(void)
{
    banner("T6 VID/PID 白名单：CP2102 家族与干扰项");
    sim_reset();

    cdcIdentifyChip(0x10C4, 0xEA60); CHECK(cdcChip == CDC_CHIP_CP210X, "10C4:EA60 CP2102");
    cdcIdentifyChip(0x10C4, 0xEA63); CHECK(cdcChip == CDC_CHIP_CP210X, "10C4:EA63 CP2102N");
    cdcIdentifyChip(0x11CA, 0x0212); CHECK(cdcChip == CDC_CHIP_CP210X, "11CA:0212 Verifone CP2102");
    cdcIdentifyChip(0x1901, 0x0193); CHECK(cdcChip == CDC_CHIP_CP210X, "1901:0193 GE CP2104");
    cdcIdentifyChip(0x2626, 0xEA60); CHECK(cdcChip == CDC_CHIP_CP210X, "2626:EA60 Aruba 控制台");
    cdcIdentifyChip(0x10C4, 0x8044); CHECK(cdcChip != CDC_CHIP_CP210X, "10C4:8044 调试器不误判");
    cdcIdentifyChip(0x1A86, 0x7523); CHECK(cdcChip == CDC_CHIP_CH34X, "1A86:7523 仍为 CH340");
    cdcIdentifyChip(0x0403, 0x6001); CHECK(cdcChip == CDC_CHIP_FT232, "0403:6001 仍为 FT232");
    cdcIdentifyChip(0x1A86, 0x55D3); CHECK(cdcChip == CDC_CHIP_ACM, "1A86:55D3 CH343 仍为 ACM");
}

int main(void)
{
    t1_config_sequence();
    t2_ifc_enable_required();
    t3_bidirectional_loopback();
    t4_nak_retry_lossless();
    t5_priority_and_antistarvation();
    t6_pid_whitelist();

    printf("\n================ 汇总 ================\n");
    printf("断言 %d 项，失败 %d 项 -> %s\n", g_checks, g_fail,
           g_fail ? "FAILED" : "ALL PASS");
    return g_fail ? 1 : 0;
}
