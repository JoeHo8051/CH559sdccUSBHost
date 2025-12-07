
/********************************** (C) COPYRIGHT *******************************
* File Name          : USBHOST_KM.C
* Author             : WCH
* Version            : V1.2
* Date               : 2015/12/28
* Description        : 
 USB host example for CH559, start USB device under DP/DM port 
USBÖ÷»ú,ÓÐ¹ØUSB-HostµÄÓ¦ÓÃÀý×Ó,³õÊ¼»¯ºÍÃ¶¾Ùµ±Ç°Host¶Ë¿ÚÁ¬½ÓµÄUSBÉè±¸,ÓÐ¹ØRoot-HUB/Íâ²¿HUBµÄÓ¦ÓÃÀý×ÓÇë²Î¿¼USBH_HUB.C 

²»Ö§³ÖUÅÌ
C51   TEST.C 
LX51  TEST.OBJ 
OHX51 TEST 
*******************************************************************************/

//----------------------------------------------------------------------------
// ¹¦ÄÜËµÃ÷£ºCH559×öÖ÷»ú£¬Ê¶±ðCH340Éè±¸½øÐÐÊý¾Ý´«Êä
// ²Ù×÷¼ò½é£º1¡¢¹¤³Ì±àÒëÍ¨¹ýºóÏÂÔØÖÁCH559µ¥Æ¬»ú£»
//           2¡¢½«CH340½ÓÈë CH559 USB¿Ú£»
//           3¡¢CH340·¢ËÍÊý¾ÝÖÁCH559£¬CH559½«Êý¾ÝÔ­Ñù»Ø´«¡£  
//           NOTE£º¿ÉÍ¨¹ý´òÓ¡µ÷ÊÔ¿ÚUART0¼à¿Ø´«ÊäµÄÊý¾Ý
//----------------------------------------------------------------------------

#include <CH559.H>
//#include "USB_HOST.h"
//#include <stdio.h>
//#include <string.h>


// ¸÷×Ó³ÌÐò·µ»Ø×´Ì¬Âë
#define	ERR_SUCCESS			0x00	// ²Ù×÷³É¹¦
#define	ERR_USB_CONNECT		0x15	/* ¼ì²âµ½USBÉè±¸Á¬½ÓÊÂ¼þ,ÒÑ¾­Á¬½Ó */
#define	ERR_USB_DISCON		0x16	/* ¼ì²âµ½USBÉè±¸¶Ï¿ªÊÂ¼þ,ÒÑ¾­¶Ï¿ª */
#define	ERR_USB_BUF_OVER	0x17	/* USB´«ÊäµÄÊý¾ÝÓÐÎó»òÕßÊý¾ÝÌ«¶à»º³åÇøÒç³ö */
#define	ERR_USB_DISK_ERR	0x1F	/* USB´æ´¢Æ÷²Ù×÷Ê§°Ü,ÔÚ³õÊ¼»¯Ê±¿ÉÄÜÊÇUSB´æ´¢Æ÷²»Ö§³Ö,ÔÚ¶ÁÐ´²Ù×÷ÖÐ¿ÉÄÜÊÇ´ÅÅÌËð»µ»òÕßÒÑ¾­¶Ï¿ª */
#define	ERR_USB_TRANSFER	0x20	/* NAK/STALLµÈ¸ü¶à´íÎóÂëÔÚ0x20~0x2F */
#define	ERR_USB_UNSUPPORT	0xFB
#define	ERR_USB_UNKNOWN		0xFE


#define CH559UART1_BPS    115200                                               /*??CH559??1?????*/

// »ñÈ¡Éè±¸ÃèÊö·û
UINT8C	SetupGetDevDescr[] = { USB_REQ_TYP_IN, USB_GET_DESCRIPTOR, 0x00, USB_DESCR_TYP_DEVICE, 0x00, 0x00, sizeof( USB_DEV_DESCR ), 0x00 };
// »ñÈ¡ÅäÖÃÃèÊö·û
UINT8C	SetupGetCfgDescr[] = { USB_REQ_TYP_IN, USB_GET_DESCRIPTOR, 0x00, USB_DESCR_TYP_CONFIG, 0x00, 0x00, 0x04, 0x00 };
// ÉèÖÃUSBµØÖ·
UINT8C	SetupSetUsbAddr[] = { USB_REQ_TYP_OUT, USB_SET_ADDRESS, USB_DEVICE_ADDR, 0x00, 0x00, 0x00, 0x00, 0x00 };
// ÉèÖÃUSBÅäÖÃ
UINT8C	SetupSetUsbConfig[] = { USB_REQ_TYP_OUT, USB_SET_CONFIGURATION, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
// Çå³ý¶ËµãSTALL
UINT8C	SetupClrEndpStall[] = { USB_REQ_TYP_OUT | USB_REQ_RECIP_ENDP, USB_CLEAR_FEATURE, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

UINT8C	SetupSetBaud1152[] = { 0x40, 0xA1, 0x0c, 0x00, 0x03, 0xCC, 0x00, 0x00 };//115200bps
UINT8C	SetupSetBaud9600[] = { 0x40, 0xA1, 0x0c, 0x00, 0x02, 0xb2, 0x00, 0x00 };//9600bps
UINT8C	SetupSetBaud600[] = { 0x40, 0xA1, 0x0c, 0x00, 0x01, 0x64, 0x00, 0x00 };//600bps

UINT8X	UsbDevEndp0Size;	/* USBÉè±¸µÄ¶Ëµã0µÄ×î´ó°ü³ß´ç */

//USBÉè±¸Ïà¹ØÐÅÏ¢±í,CH559×î¶àÖ§³Ö2¸öÉè±¸
#define	ROOT_DEV_DISCONNECT		0
#define	ROOT_DEV_CONNECTED		1
#define	ROOT_DEV_FAILED			2
#define	ROOT_DEV_SUCCESS		3

#ifndef	FOR_ROOT_UDISK_ONLY
#define	DEV_TYPE_KEYBOARD	( USB_DEV_CLASS_HID | 0x20 )
#define	DEV_TYPE_MOUSE		( USB_DEV_CLASS_HID | 0x30 )
#endif


#define DEV_TYPE_CH34X       0xF0
#define DEV_TYPE_PL2303      0xF1
#define DEV_TYPE_CP210x      0xF2
#define DEV_TYPE_FT232       0xF3
#define DEV_TYPE_CDC         0xF4

#define CH34x_VENDOR_ID_O		0x4348
#define CH34x_VENDOR_ID_N		0x1A86
#define CH340_PRODUCT_ID	    0x7523
#define CH341_PRODUCT_ID	    0x5523

#define PL2303_VENDOR_ID		0x067B
#define PL2303_PRODUCT_ID	    0x2303

const UINT16 CH34X_ID_Table[]={CH34x_VENDOR_ID_O,CH340_PRODUCT_ID,
								CH34x_VENDOR_ID_O,CH341_PRODUCT_ID,
								CH34x_VENDOR_ID_N,CH340_PRODUCT_ID,
								CH34x_VENDOR_ID_N,CH341_PRODUCT_ID,};

const UINT16 PL2303_ID_Table[]={PL2303_VENDOR_ID,PL2303_PRODUCT_ID,};								

const UINT16 FT232_ID_Table[] = {
    0x0403, 0x6001  // FT232R VID and PID
};

const UINT16 CP210x_ID_Table[]={
	 0x045B, 0x0053,   /* Renesas RX610 RX-Stick */
	 0x0471, 0x066A , /* AKTAKOM ACE-1001 cable */
	 0x0489, 0xE000 , /* Pirelli Broadband S.p.A, DP-L10 SIP/GSM Mobile */
	 0x0489, 0xE003 , /* Pirelli Broadband S.p.A, DP-L10 SIP/GSM Mobile */
	 0x0745, 0x1000 , /* CipherLab USB CCD Barcode Scanner 1000 */
	 0x0846, 0x1100 , /* NetGear Managed Switch M4100 series, M5300 series, M7100 series */
	 0x08e6, 0x5501 , /* Gemalto Prox-PU/CU contactless smartcard reader */
	 0x08FD, 0x000A , /* Digianswer A/S , ZigBee/802.15.4 MAC Device */
	 0x0BED, 0x1100 , /* MEI (TM) Cashflow-SC Bill/Voucher Acceptor */
	 0x0BED, 0x1101 , /* MEI series 2000 Combo Acceptor */
	 0x0FCF, 0x1003 , /* Dynastream ANT development board */
	 0x0FCF, 0x1004 , /* Dynastream ANT2USB */
	 0x0FCF, 0x1006 , /* Dynastream ANT development board */
	 0x0FDE, 0xCA05 , /* OWL Wireless Electricity Monitor CM-160 */
	 0x10A6, 0xAA26 , /* Knock-off DCU-11 cable */
	 0x10AB, 0x10C5 , /* Siemens MC60 Cable */
	 0x10B5, 0xAC70 , /* Nokia CA-42 USB */
	 0x10C4, 0x0F91 , /* Vstabi */
	 0x10C4, 0x1101 , /* Arkham Technology DS101 Bus Monitor */
	 0x10C4, 0x1601 , /* Arkham Technology DS101 Adapter */
	 0x10C4, 0x800A , /* SPORTident BSM7-D-USB main station */
	 0x10C4, 0x803B , /* Pololu USB-serial converter */
	 0x10C4, 0x8044 , /* Cygnal Debug Adapter */
	 0x10C4, 0x804E , /* Software Bisque Paramount ME build-in converter */
	 0x10C4, 0x8053 , /* Enfora EDG1228 */
	 0x10C4, 0x8054 , /* Enfora GSM2228 */
	 0x10C4, 0x8066 , /* Argussoft In-System Programmer */
	 0x10C4, 0x806F , /* IMS USB to RS422 Converter Cable */
	 0x10C4, 0x807A , /* Crumb128 board */
	 0x10C4, 0x80C4 , /* Cygnal Integrated Products, Inc., Optris infrared thermometer */
	 0x10C4, 0x80CA , /* Degree Controls Inc */
	 0x10C4, 0x80DD , /* Tracient RFID */
	 0x10C4, 0x80F6 , /* Suunto sports instrument */
	 0x10C4, 0x8115 , /* Arygon NFC/Mifare Reader */
	 0x10C4, 0x813D , /* Burnside Telecom Deskmobile */
	 0x10C4, 0x813F , /* Tams Master Easy Control */
	 0x10C4, 0x814A , /* West Mountain Radio RIGblaster P&P */
	 0x10C4, 0x814B , /* West Mountain Radio RIGtalk */
	 0x2405, 0x0003 , /* West Mountain Radio RIGblaster Advantage */
	 0x10C4, 0x8156 , /* B&G H3000 link cable */
	 0x10C4, 0x815E , /* Helicomm IP-Link 1220-DVM */
	 0x10C4, 0x815F , /* Timewave HamLinkUSB */
	 0x10C4, 0x818B , /* AVIT Research USB to TTL */
	 0x10C4, 0x819F , /* MJS USB Toslink Switcher */
	 0x10C4, 0x81A6 , /* ThinkOptics WavIt */
	 0x10C4, 0x81A9 , /* Multiplex RC Interface */
	 0x10C4, 0x81AC , /* MSD Dash Hawk */
	 0x10C4, 0x81AD , /* INSYS USB Modem */
	 0x10C4, 0x81C8 , /* Lipowsky Industrie Elektronik GmbH, Baby-JTAG */
	 0x10C4, 0x81E2 , /* Lipowsky Industrie Elektronik GmbH, Baby-LIN */
	 0x10C4, 0x81E7 , /* Aerocomm Radio */
	 0x10C4, 0x81E8 , /* Zephyr Bioharness */
	 0x10C4, 0x81F2 , /* C1007 HF band RFID controller */
	 0x10C4, 0x8218 , /* Lipowsky Industrie Elektronik GmbH, HARP-1 */
	 0x10C4, 0x822B , /* Modem EDGE(GSM) Comander 2 */
	 0x10C4, 0x826B , /* Cygnal Integrated Products, Inc., Fasttrax GPS demonstration module */
	 0x10C4, 0x8293 , /* Telegesis ETRX2USB */
	 0x10C4, 0x82F9 , /* Procyon AVS */
	 0x10C4, 0x8341 , /* Siemens MC35PU GPRS Modem */
	 0x10C4, 0x8382 , /* Cygnal Integrated Products, Inc. */
	 0x10C4, 0x83A8 , /* Amber Wireless AMB2560 */
	 0x10C4, 0x83D8 , /* DekTec DTA Plus VHF/UHF Booster/Attenuator */
	 0x10C4, 0x8411 , /* Kyocera GPS Module */
	 0x10C4, 0x8418 , /* IRZ Automation Teleport SG-10 GSM/GPRS Modem */
	 0x10C4, 0x846E , /* BEI USB Sensor Interface (VCP) */
	 0x10C4, 0x8477 , /* Balluff RFID */
	 0x10C4, 0x85EA , /* AC-Services IBUS-IF */
	 0x10C4, 0x85EB , /* AC-Services CIS-IBUS */
	 0x10C4, 0x85F8 , /* Virtenio Preon32 */
	 0x10C4, 0x8664 , /* AC-Services CAN-IF */
	 0x10C4, 0x8665 , /* AC-Services OBD-IF */
	 0x10C4, 0x88A4 , /* MMB Networks ZigBee USB Device */
	 0x10C4, 0x88A5 , /* Planet Innovation Ingeni ZigBee USB Device */
	 0x10C4, 0xEA60 , /* Silicon Labs factory default */
	 0x10C4, 0xEA61 , /* Silicon Labs factory default */
	 0x10C4, 0xEA70 , /* Silicon Labs factory default */
	 0x10C4, 0xEA80 , /* Silicon Labs factory default */
	 0x10C4, 0xEA71 , /* Infinity GPS-MIC-1 Radio Monophone */
	 0x10C4, 0xF001 , /* Elan Digital Systems USBscope50 */
	 0x10C4, 0xF002 , /* Elan Digital Systems USBwave12 */
	 0x10C4, 0xF003 , /* Elan Digital Systems USBpulse100 */
	 0x10C4, 0xF004 , /* Elan Digital Systems USBcount50 */
	 0x10C5, 0xEA61 , /* Silicon Labs MobiData GPRS USB Modem */
	 0x10CE, 0xEA6A , /* Silicon Labs MobiData GPRS USB Modem 100EU */
	 0x13AD, 0x9999 , /* Baltech card reader */
	 0x1555, 0x0004 , /* Owen AC4 USB-RS485 Converter */
	 0x166A, 0x0201 , /* Clipsal 5500PACA C-Bus Pascal Automation Controller */
	 0x166A, 0x0301 , /* Clipsal 5800PC C-Bus Wireless PC Interface */
	 0x166A, 0x0303 , /* Clipsal 5500PCU C-Bus USB interface */
	 0x166A, 0x0304 , /* Clipsal 5000CT2 C-Bus Black and White Touchscreen */
	 0x166A, 0x0305 , /* Clipsal C-5000CT2 C-Bus Spectrum Colour Touchscreen */
	 0x166A, 0x0401 , /* Clipsal L51xx C-Bus Architectural Dimmer */
	 0x166A, 0x0101 , /* Clipsal 5560884 C-Bus Multi-room Audio Matrix Switcher */
	 0x16D6, 0x0001 , /* Jablotron serial interface */
	 0x16DC, 0x0010 , /* W-IE-NE-R Plein & Baus GmbH PL512 Power Supply */
	 0x16DC, 0x0011 , /* W-IE-NE-R Plein & Baus GmbH RCM Remote Control for MARATON Power Supply */
	 0x16DC, 0x0012 , /* W-IE-NE-R Plein & Baus GmbH MPOD Multi Channel Power Supply */
	 0x16DC, 0x0015 , /* W-IE-NE-R Plein & Baus GmbH CML Control, Monitoring and Data Logger */
	 0x17A8, 0x0001 , /* Kamstrup Optical Eye/3-wire */
	 0x17A8, 0x0005 , /* Kamstrup M-Bus Master MultiPort 250D */
	 0x17F4, 0xAAAA , /* Wavesense Jazz blood glucose meter */
	 0x1843, 0x0200 , /* Vaisala USB Instrument Cable */
	 0x18EF, 0xE00F , /* ELV USB-I2C-Interface */
	 0x1ADB, 0x0001 , /* Schweitzer Engineering C662 Cable */
	 0x1BE3, 0x07A6 , /* WAGO 750-923 USB Service Cable */
	 0x1E29, 0x0102 , /* Festo CPX-USB */
	 0x1E29, 0x0501 , /* Festo CMSP */
	 0x1FB9, 0x0100 , /* Lake Shore Model 121 Current Source */
	 0x1FB9, 0x0200 , /* Lake Shore Model 218A Temperature Monitor */
	 0x1FB9, 0x0201 , /* Lake Shore Model 219 Temperature Monitor */
	 0x1FB9, 0x0202 , /* Lake Shore Model 233 Temperature Transmitter */
	 0x1FB9, 0x0203 , /* Lake Shore Model 235 Temperature Transmitter */
	 0x1FB9, 0x0300 , /* Lake Shore Model 335 Temperature Controller */
	 0x1FB9, 0x0301 , /* Lake Shore Model 336 Temperature Controller */
	 0x1FB9, 0x0302 , /* Lake Shore Model 350 Temperature Controller */
	 0x1FB9, 0x0303 , /* Lake Shore Model 371 AC Bridge */
	 0x1FB9, 0x0400 , /* Lake Shore Model 411 Handheld Gaussmeter */
	 0x1FB9, 0x0401 , /* Lake Shore Model 425 Gaussmeter */
	 0x1FB9, 0x0402 , /* Lake Shore Model 455A Gaussmeter */
	 0x1FB9, 0x0403 , /* Lake Shore Model 475A Gaussmeter */
	 0x1FB9, 0x0404 , /* Lake Shore Model 465 Three Axis Gaussmeter */
	 0x1FB9, 0x0600 , /* Lake Shore Model 625A Superconducting MPS */
	 0x1FB9, 0x0601 , /* Lake Shore Model 642A Magnet Power Supply */
	 0x1FB9, 0x0602 , /* Lake Shore Model 648 Magnet Power Supply */
	 0x1FB9, 0x0700 , /* Lake Shore Model 737 VSM Controller */
	 0x1FB9, 0x0701 , /* Lake Shore Model 776 Hall Matrix */
	 0x3195, 0xF190 , /* Link Instruments MSO-19 */
	 0x3195, 0xF280 , /* Link Instruments MSO-28 */
	 0x3195, 0xF281 , /* Link Instruments MSO-28 */
	 0x413C, 0x9500 , /* DW700 GPS USB interface */
 };
/*
struct _RootHubDev{
	UINT8	DeviceStatus;			// Éè±¸×´Ì¬,0-ÎÞÉè±¸,1-ÓÐÉè±¸µ«ÉÐÎ´³õÊ¼»¯,2-ÓÐÉè±¸µ«³õÊ¼»¯Ã¶¾ÙÊ§°Ü,3-ÓÐÉè±¸ÇÒ³õÊ¼»¯Ã¶¾Ù³É¹¦
//	UINT8	DeviceAddress;			// Éè±¸±»·ÖÅäµÄUSBµØÖ·
	UINT8	DeviceSpeed;			// 0ÎªµÍËÙ,·Ç0ÎªÈ«ËÙ
	UINT8	DeviceType;				// Éè±¸ÀàÐÍ
	UINT8	GpVar;					// Í¨ÓÃ±äÁ¿
	UINT8	GpVarIn;					// Í¨ÓÃ±äÁ¿
  UINT8	GpVarOut;					// Í¨ÓÃ±äÁ¿
} xdata ThisUsbDev;
*/

struct _RootHubDev
{
  UINT8   DeviceStatus;              // Éè±¸×´Ì¬,0-ÎÞÉè±¸,1-ÓÐÉè±¸µ«ÉÐÎ´³õÊ¼»¯,2-ÓÐÉè±¸µ«³õÊ¼»¯Ã¶¾ÙÊ§°Ü,3-ÓÐÉè±¸ÇÒ³õÊ¼»¯Ã¶¾Ù³É¹¦
  UINT8   DeviceAddress;             // Éè±¸±»·ÖÅäµÄUSBµØÖ·
  UINT8   DeviceSpeed;               // 0ÎªµÍËÙ,·Ç0ÎªÈ«ËÙ
  UINT8   DeviceType;                // Éè±¸ÀàÐÍ
  UINT8   GpVar0;                   // Í¨ÓÃ±äÁ¿(MASS OUT),×î¸ßÎ»Îª·­×ªÎ»
  UINT8   GpVar1;                   // Í¨ÓÃ±äÁ¿1(MASS IN)£¬×î¸ßÎ»Îª·­×ªÎ»
	UINT8   GpVar2;                   // Í¨ÓÃ±äÁ¿2(INT IN)£¬×î¸ßÎ»Îª·­×ªÎ»
	UINT8   GpVar0_Lenth;              //OUT ¶Ëµã´óÐ¡
	UINT8   GpVar1_Lenth;              //IN ¶Ëµã´óÐ¡
} xdata ThisUsbDev;
/*
Ô¼¶¨: USBÉè±¸µØÖ··ÖÅä¹æÔò(²Î¿¼USB_DEVICE_ADDR)
µØÖ·Öµ  Éè±¸Î»ÖÃ
0x02    ÄÚÖÃRoot-HUB0ÏÂµÄUSBÉè±¸»òÍâ²¿HUB
0x03    ÄÚÖÃRoot-HUB1ÏÂµÄUSBÉè±¸»òÍâ²¿HUB
0x1x    ÄÚÖÃRoot-HUB0ÏÂµÄÍâ²¿HUBµÄ¶Ë¿ÚxÏÂµÄUSBÉè±¸,xÎª1~n
0x2x    ÄÚÖÃRoot-HUB1ÏÂµÄÍâ²¿HUBµÄ¶Ë¿ÚxÏÂµÄUSBÉè±¸,xÎª1~n
*/

UINT8X	RxBuffer[ MAX_PACKET_SIZE ] _at_ 0x0000 ;  // IN, must even address
UINT8X	TxBuffer[ MAX_PACKET_SIZE ] _at_ 0x0040 ;  // OUT, must even address
#define	pSetupReq	((PXUSB_SETUP_REQ)TxBuffer)
bit		FoundNewDev;
UINT8 S_TXBuffer[255];
UINT8 S_RXBuffer[255];
UINT8 idx_tx=0;
UINT8 idx_rx=0;
//UINT8 tx_len=0;
UINT8 i=0;

#pragma NOAREGS
UINT8 data1;
void	mDelayuS( UINT16 n );  // ÒÔuSÎªµ¥Î»ÑÓÊ±

void	DisableRootHubPort( void );  // ¹Ø±Õ¶Ë¿Ú,Êµ¼ÊÉÏÓ²¼þÒÑ¾­×Ô¶¯¹Ø±Õ,´Ë´¦Ö»ÊÇÇå³ýÒ»Ð©½á¹¹×´Ì¬

UINT8	AnalyzeRootHub( void );   // ·ÖÎö¶Ë¿Ú×´Ì¬,´¦ÀíROOT-HUB¶Ë¿ÚµÄÉè±¸²å°ÎÊÂ¼þ
// ·µ»ØERR_SUCCESSÎªÃ»ÓÐÇé¿ö,·µ»ØERR_USB_CONNECTÎª¼ì²âµ½ÐÂÁ¬½Ó,·µ»ØERR_USB_DISCONÎª¼ì²âµ½¶Ï¿ª

void	SetHostUsbAddr( UINT8 addr );  // ÉèÖÃUSBÖ÷»úµ±Ç°²Ù×÷µÄUSBÉè±¸µØÖ·

void	SetUsbSpeed( UINT8 FullSpeed );  // ÉèÖÃµ±Ç°USBËÙ¶È

void	ResetRootHubPort( void );  // ¼ì²âµ½Éè±¸ºó,¸´Î»×ÜÏß,ÎªÃ¶¾ÙÉè±¸×¼±¸,ÉèÖÃÎªÄ¬ÈÏÎªÈ«ËÙ

UINT8	EnableRootHubPort( void );  // Ê¹ÄÜ¶Ë¿Ú,ÏàÓ¦µÄbUH_PORT_ENÖÃ1¿ªÆô¶Ë¿Ú,Éè±¸¶Ï¿ª¿ÉÄÜµ¼ÖÂ·µ»ØÊ§°Ü

#define	WAIT_USB_TOUT_200US		200  // µÈ´ýUSBÖÐ¶Ï³¬Ê±Ê±¼ä200uS@Fsys=12MHz
//UINT8	WaitUSB_Interrupt( void );  // µÈ´ýUSBÖÐ¶Ï

// CH559´«ÊäÊÂÎñ,ÊäÈëÄ¿µÄ¶ËµãµØÖ·/PIDÁîÅÆ,Í¬²½±êÖ¾,ÒÔ20uSÎªµ¥Î»µÄNAKÖØÊÔ×ÜÊ±¼ä(0Ôò²»ÖØÊÔ,0xFFFFÎÞÏÞÖØÊÔ),·µ»Ø0³É¹¦,³¬Ê±/³ö´íÖØÊÔ
UINT8	USBHostTransact( UINT8 endp_pid, UINT8 tog, UINT16 timeout );  // endp_pid: ¸ß4Î»ÊÇtoken_pidÁîÅÆ, µÍ4Î»ÊÇ¶ËµãµØÖ·

UINT8	HostCtrlTransfer( PUINT8X DataBuf, PUINT8I RetLen );  // Ö´ÐÐ¿ØÖÆ´«Êä,8×Ö½ÚÇëÇóÂëÔÚpSetupReqÖÐ,DataBufÎª¿ÉÑ¡µÄÊÕ·¢»º³åÇø
// Èç¹ûÐèÒª½ÓÊÕºÍ·¢ËÍÊý¾Ý,ÄÇÃ´DataBufÐèÖ¸ÏòÓÐÐ§»º³åÇøÓÃÓÚ´æ·ÅºóÐøÊý¾Ý,Êµ¼Ê³É¹¦ÊÕ·¢µÄ×Ü³¤¶È·µ»Ø±£´æÔÚReqLenÖ¸ÏòµÄ×Ö½Ú±äÁ¿ÖÐ

void	CopySetupReqPkg( PUINT8C pReqPkt );  // ¸´ÖÆ¿ØÖÆ´«ÊäµÄÇëÇó°ü

UINT8	CtrlGetDeviceDescr( void );  // »ñÈ¡Éè±¸ÃèÊö·û,·µ»ØÔÚTxBufferÖÐ

UINT8	CtrlGetConfigDescr( void );  // »ñÈ¡ÅäÖÃÃèÊö·û,·µ»ØÔÚTxBufferÖÐ

UINT8	CtrlSetUsbAddress( UINT8 addr );  // ÉèÖÃUSBÉè±¸µØÖ·

UINT8	CtrlSetUsbConfig( UINT8 cfg );  // ÉèÖÃUSBÉè±¸ÅäÖÃ

UINT8	CtrlClearEndpStall( UINT8 endp );  // Çå³ý¶ËµãSTALL

UINT8	AnalyzeHidIntEndp( PUINT8X buf );  // ´ÓÃèÊö·ûÖÐ·ÖÎö³öHIDÖÐ¶Ï¶ËµãµÄµØÖ·

UINT8	InitRootDevice( void );  // ³õÊ¼»¯USBÉè±¸

/* ÎªprintfºÍgetkeyÊäÈëÊä³ö³õÊ¼»¯´®¿Ú */
void	mInitSTDIO( void );

void	InitUSB_Host( void );  // ³õÊ¼»¯USBÖ÷»ú

void receive_char(char c);

void UART1_BULKOUT();

void CH559UART1SendByte(UINT8 SendDat);

void uart0out();

UINT8	TXDUsbCH341BulkOut( PUINT8 pBuf,PUINT8 len) ;

void   AnalyzeEndp( PUINT8X buf ) ;

#define	FREQ_SYS	48000000//48000000	// ÏµÍ³Ö÷Æµ20MHz



UINT8C	Setup[8];

//ÅäÖÃ341²¨ÌØÂÊ ,³É¹¦·µ»Ø0
UINT8 CH34X_Baud_Config(UINT32 baud)
{
	UINT8 s=0;
	UINT8 divisor = 0; 
	UINT8 factor = 0;
	UINT8 reg_value=0;
	UINT32 tmp;
	
	reg_value|=0x03;           //Êý¾ÝÎ»8Î»
	tmp=(1532620800/baud);
	divisor=3; 
	while((tmp>0xfff0)&&divisor){
		tmp>>=3;
		divisor --;
	}	
	if(tmp>0xfff0)
		return ERR_USB_UNKNOWN;	
	tmp=0x10000-tmp;                    
	tmp=(tmp&0xff00)>>8;                   
	factor=tmp;
	reg_value|=0xc0; 
	
	TxBuffer[0] = 0x40;
	TxBuffer[1] = 0xa1;	
	TxBuffer[2] = 0x9c;
	TxBuffer[3] = reg_value;  
	TxBuffer[4] = 0x80|divisor; 
	TxBuffer[5] = factor;
	TxBuffer[6] = 0x00;
	TxBuffer[7] = 0x00;
	s = HostCtrlTransfer( NULL, NULL ); 
	return( s );		
}
//ÅäÖÃ2303²¨ÌØÂÊ ,³É¹¦·µ»Ø0
UINT8 PL2303_Baud_Config(UINT32 baud)
{
	UINT8 s=0;
#define VENDOR_READ_REQUEST_TYPE	0xc0
#define VENDOR_READ_REQUEST		    0x01
#define VENDOR_WRITE_REQUEST_TYPE	0x40
#define VENDOR_WRITE_REQUEST		0x01
#define GET_LINE_REQUEST_TYPE		0xa1
#define GET_LINE_REQUEST		    0x21
#define SET_LINE_REQUEST_TYPE		0x21
#define SET_LINE_REQUEST		    0x20
#define SET_CONTROL_REQUEST_TYPE	0x21
#define SET_CONTROL_REQUEST		    0x22
	
#define READ(a,b,c,d,e)  {TxBuffer[0]=a;TxBuffer[1]=b;TxBuffer[2]=(UINT8)c;TxBuffer[3]=(UINT8)(c>>8);  \
						TxBuffer[4]=(UINT8)d;TxBuffer[5]=(UINT8)(d>>8);TxBuffer[6]=e;TxBuffer[7]=0;  \
						HostCtrlTransfer( NULL, NULL );}	
					//	HostCtrlTransfer( Receive_USB_Buf, NULL );}
#define WRITE(a,b,c,d,e)  {TxBuffer[0]=a;TxBuffer[1]=b;TxBuffer[2]=(UINT8)c;TxBuffer[3]=(UINT8)(c>>8); \
						TxBuffer[4]=(UINT8)d;TxBuffer[5]=(UINT8)(d>>8);TxBuffer[6]=e;TxBuffer[7]=0; \
	          HostCtrlTransfer( NULL, NULL );}		
						//HostCtrlTransfer( Receive_USB_Buf, NULL );}				
						
	
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8484, 0,1);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 0x0404, 0,0);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8484, 0,1);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8383, 0,1);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8484, 0,1);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 0x0404, 1,0);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8484, 0,1);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x8383, 0,1);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 0, 1,0);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 1, 0,0);						
	
	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 2, 0x44,0);
	WRITE (USB_REQ_TYP_OUT, USB_CLEAR_FEATURE, 1, 0,0);
	
						
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x80, 0,2);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE, VENDOR_WRITE_REQUEST, 0, 1,0);
//	WRITE (SET_CONTROL_REQUEST_TYPE,SET_CONTROL_REQUEST, 1, 0,0);	
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x80, 0,2);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0, 1,0);
//	WRITE (SET_CONTROL_REQUEST_TYPE,SET_CONTROL_REQUEST, 3, 0,0);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x80, 0,2);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0, 1,0);
//	READ (VENDOR_READ_REQUEST_TYPE, VENDOR_READ_REQUEST, 0x80, 0,2);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0, 1,0);

//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0x0B0B, 2,0);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0x0909, 0,0);
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0x0808, 0,0);

//	WRITE (SET_CONTROL_REQUEST_TYPE,SET_CONTROL_REQUEST, 3, 0,0);
//	WRITE (SET_CONTROL_REQUEST_TYPE,SET_CONTROL_REQUEST, 3, 0,0);
	TxBuffer[0] = (UINT8)baud;
	TxBuffer[1] = (UINT8)(baud>>8);
	TxBuffer[2] = (UINT8)(baud>>16);
	TxBuffer[3] = (UINT8)(baud>>24);
	TxBuffer[4] = 0;
	TxBuffer[5] = 0;
	TxBuffer[6] = 8;             //Êý¾ÝÎ»³¤¶È	
	WRITE (SET_LINE_REQUEST_TYPE,SET_LINE_REQUEST, 0, 0,7);	
//	WRITE (VENDOR_WRITE_REQUEST_TYPE,VENDOR_WRITE_REQUEST, 0x0505, 0x1311,0);
	return( s );	
}
//ÅäÖÃ2102²¨ÌØÂÊ ,³É¹¦·µ»Ø0
UINT8 CP2102_Baud_Config(UINT32 baud)
{
	UINT8 s;
	UINT16 tmp;
	TxBuffer[0] = 0x41;
	TxBuffer[1] = 0x00;	
	TxBuffer[2] = 0x01;   //Îª1¿ªÆô£¬Îª0¹Ø±Õ
	TxBuffer[3] = 0x00;  
	TxBuffer[4] = 0x00; 
	TxBuffer[5] = 0x00;
	TxBuffer[6] = 0x00;
	TxBuffer[7] = 0x00;
	s = HostCtrlTransfer( NULL, NULL );
	
	tmp=(3686400/baud);
	TxBuffer[0] = 0x41;
	TxBuffer[1] = 0x01;	
	TxBuffer[2] = (UINT8)(tmp&0Xff);  
	TxBuffer[3] = (UINT8)((tmp>>8)&0xff);
	TxBuffer[4] = 0x00; 
	TxBuffer[5] = 0x00;
	TxBuffer[6] = 0x00;
	TxBuffer[7] = 0x00;	
	s = HostCtrlTransfer( NULL, NULL ); 
	
	TxBuffer[0] = 0x41;
	TxBuffer[1] = 0x03;	
	TxBuffer[2] = 0x00;   //Í£Ö¹Î» 1Î»
	TxBuffer[3] = 0x08;   //Êý¾ÝÎ»
	TxBuffer[4] = 0x00; 
	TxBuffer[5] = 0x00;
	TxBuffer[6] = 0x00;
	TxBuffer[7] = 0x00;	
	s = HostCtrlTransfer( NULL, NULL ); 	
	
	return s;
}


UINT8 code SetLineCode[8] = {0x21,0x20,0x00,0x00,0x00,0x00,0x07,0x00};
//ÅäÖÃCDCÀàÉè±¸²¨ÌØÂÊ

UINT8 CDC_Baud_Config(UINT32 baud)
{
	UINT8 s;
    CopySetupReqPkg( SetLineCode );
	TxBuffer[0]=(UINT8)baud;;
	TxBuffer[1] = (UINT8)(baud>>8);
	TxBuffer[2] = (UINT8)(baud>>16);
	TxBuffer[3] = (UINT8)(baud>>24);	
	TxBuffer[4] = 0;
	TxBuffer[5] = 0;
	TxBuffer[6] = 8;  
	
//s = HostCtrlTransfer( Receive_USB_Buf, NULL); 	
	s = HostCtrlTransfer( NULL, NULL); 	
	return s;
}

UINT8 FT232_Baud_Config(UINT32 baud)
{
    UINT8 s;
    UINT32 temp;
    UINT16 divisor;
    UINT8 fraction;

    /* Calculate divisor: 3000000 / baud, scaled to handle fractional part */
    temp = (3000000UL * 8) / baud;  // Multiply by 8 to account for 0.125 increments
    if (temp < 16 || temp > (16384UL * 8)) {  // Check if divisor is within 2 to 16384
        return ERR_USB_UNKNOWN;
    }

    /* Extract integer and fractional parts */
    divisor = temp >> 3;  // Integer part (divide by 8)
    fraction = temp & 0x07;  // Fractional part (0 to 7)

    /* Map fractional part to FT232R encoding */
    if (fraction == 0) {
        fraction = 0x00;  // 0
    } else if (fraction == 1) {
        fraction = 0x03;  // 0.125
    } else if (fraction <= 3) {
        fraction = 0x02;  // 0.25
    } else if (fraction <= 5) {
        fraction = 0x04;  // 0.375
    } else if (fraction <= 6) {
        fraction = 0x01;  // 0.5
    } else if (fraction == 7) {
        fraction = 0x05;  // 0.625
    } else {
        fraction = 0x06;  // 0.75 (for fraction == 8, but capped at 7)
    }

    /* Combine integer and fraction: Integer in bits 15:2, fraction in bits 2:0 */
    divisor = (divisor << 2) | (fraction & 0x03);
    if (fraction & 0x04) {  // Handle special cases for 0.375, 0.625, 0.75
        divisor |= 0x4000;  // Set bit 14 for additional fractional encoding
    }

    /* FT232 baud rate set request: Vendor-specific control transfer */
    TxBuffer[0] = 0x40;              // bmRequestType: Vendor, OUT, Device
    TxBuffer[1] = 0x03;              // bRequest: SET_BAUDRATE
    TxBuffer[2] = (UINT8)(divisor & 0xFF);  // wValue: Divisor low byte
    TxBuffer[3] = (UINT8)(divisor >> 8);    // wValue: Divisor high byte
    TxBuffer[4] = 0x00;              // wIndex: 0
    TxBuffer[5] = 0x00;              // wIndex: 0
    TxBuffer[6] = 0x00;              // wLength: 0
    TxBuffer[7] = 0x00;              // wLength: 0
    
    s = HostCtrlTransfer(NULL, NULL);
    if (s != ERR_SUCCESS) {
        return s;
    }

    /* Set line parameters: 8 data bits, 1 stop bit, no parity */
    TxBuffer[0] = 0x40;              // bmRequestType: Vendor, OUT, Device
    TxBuffer[1] = 0x04;              // bRequest: SET_DATA
    TxBuffer[2] = 0x08;              // wValue: 8 data bits
    TxBuffer[3] = 0x00;              // wValue: 1 stop bit, no parity
    TxBuffer[4] = 0x00;              // wIndex: 0
    TxBuffer[5] = 0x00;              // wIndex: 0
    TxBuffer[6] = 0x00;              // wLength: 0
    TxBuffer[7] = 0x00;              // wLength: 0
    
    s = HostCtrlTransfer(NULL, NULL);
    
    return s;
}

UINT8 MatchID(UINT16 vid,UINT16 pid,const UINT16 *id_table,UINT16 element_count)
{
	UINT16 i;
	if(element_count%2)
		element_count--;   //±ä³ÉÅ¼Êý
	for(i=0;i<element_count;i+=2)
	{
		if(vid==id_table[i] && pid==id_table[i+1])
			break;
	}
	if(i<element_count) return 1;   //³É¹¦Æ¥Åä
	else return 0;
}
////////////////////////////////////////////////////////

void   AnalyzeEndp( PUINT8X buf ) 
{
    UINT8   i, l;
    for ( i = 0; i < ( (PXUSB_CFG_DESCR)buf ) -> wTotalLengthL; i += l )       // ËÑË÷¶ËµãÃèÊö·û,Ìø¹ýÅäÖÃÃèÊö·ûºÍ½Ó¿ÚÃèÊö·û
    {
        if ( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bDescriptorType == USB_DESCR_TYP_ENDP)   // ¶ËµãÃèÊö·û 
        {
			if(( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bmAttributes & USB_ENDP_TYPE_MASK ) == USB_ENDP_TYPE_INTER )   // ÖÐ¶Ï¶ËµãÃèÊö·û 
			{
				if(( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_DIR_MASK ))                   //IN
					ThisUsbDev.GpVar2 = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_ADDR_MASK;
			}
			else if(( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bmAttributes & USB_ENDP_TYPE_MASK ) == USB_ENDP_TYPE_BULK )
			{
				if(( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_DIR_MASK ))                   //IN
				{
					ThisUsbDev.GpVar1 = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_ADDR_MASK;	
					ThisUsbDev.GpVar1_Lenth = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> wMaxPacketSizeL;
				}
				else                                                                                            //OUT
				{
					ThisUsbDev.GpVar0 = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_ADDR_MASK;	
					ThisUsbDev.GpVar0_Lenth = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> wMaxPacketSizeL;
				}
			}                                                          
        }
        l = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bLength;                          // µ±Ç°ÃèÊö·û³¤¶È,Ìø¹ý
    }
}

 void receive_char(char c) {

	
    if (idx_tx < 255) {
		
        S_TXBuffer[idx_tx] = c;
			  idx_tx++;
	
		}

    if (idx_tx >= 255||S_TXBuffer[idx_tx-1]=='\n'){ // ||S_TXBuffer[idx_tx-1]=='>'||S_TXBuffer[idx_tx-1]==']'
      
  			UART1_BULKOUT();
        idx_tx = 0; // Reset the count for the next 128 characters
    }
		
		
}


void	mDelayuS( UINT16 n )  // ÒÔuSÎªµ¥Î»ÑÓÊ±
{
	while ( n ) {  // total = 12~13 Fsys cycles, 1uS @Fsys=12MHz
		++ SAFE_MOD;  // 2 Fsys cycles, for higher Fsys, add operation here
#ifdef	FREQ_SYS
#if		FREQ_SYS >= 14000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 16000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 18000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 20000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 22000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 24000000
		++ SAFE_MOD;
#endif		
#if		FREQ_SYS >= 26000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 28000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 30000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 32000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 34000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 36000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 38000000
		++ SAFE_MOD;
#endif
#if		FREQ_SYS >= 40000000
		++ SAFE_MOD;
#endif
#endif
		-- n;
	}
}

/*
void	mDelaymS( UINT16 n )  // ÒÔmSÎªµ¥Î»ÑÓÊ±
{
	while ( n ) {
		mDelayuS( 1000 );
		-- n;
	}
}*/

/**
char getchar (void)  
{
    while (!RI);  // Wait for character to be received, RI will be set by hardware when reception is complete
    RI = 0;       // Clear reception complete flag
    return SBUF;  // Return the character from SBUF
}
**/
void putchar (char c)  
{   
	 // UINT8 ct;
	  //while(RI);
     while(!TI); 
	   SBUF = c;      // Put character into the serial buffer
	  //while (!TI);   // Wait for transmission to complete, TI will be set by hardware when transmission is complete
	  //TI = 0;        // Clear transmission complete flag
}


void uart0out(){

	UINT8 i=0;

			for ( i = 0; i < idx_tx ; i ++ ) {

			putchar(S_TXBuffer[i]);

		}


}


void UART1_BULKOUT(){

   	UINT8 i=0;

			for ( i = 0; i < idx_tx ; i ++ ) {

			CH559UART1SendByte(S_TXBuffer[i]);
		
			}

}


void	DisableRootHubPort( void )  // ¹Ø±Õ¶Ë¿Ú,Êµ¼ÊÉÏÓ²¼þÒÑ¾­×Ô¶¯¹Ø±Õ,´Ë´¦Ö»ÊÇÇå³ýÒ»Ð©½á¹¹×´Ì¬
{
	ThisUsbDev.DeviceStatus = ROOT_DEV_DISCONNECT;
	UHUB0_CTRL = 0x00;  // Çå³ýÓÐ¹ØHUB0µÄ¿ØÖÆÊý¾Ý,Êµ¼ÊÉÏ²»ÐèÒªÇå³ý
}

UINT8	AnalyzeRootHub( void )   // ·ÖÎö¶Ë¿Ú×´Ì¬,´¦Àí¶Ë¿ÚµÄÉè±¸²å°ÎÊÂ¼þ
// ·µ»ØERR_SUCCESSÎªÃ»ÓÐÇé¿ö,·µ»ØERR_USB_CONNECTÎª¼ì²âµ½ÐÂÁ¬½Ó,·µ»ØERR_USB_DISCONÎª¼ì²âµ½¶Ï¿ª
{ //´¦Àí¶Ë¿ÚµÄ²å°ÎÊÂ¼þ,Èç¹ûÉè±¸°Î³ö,º¯ÊýÖÐµ÷ÓÃDisableRootHubPort()º¯Êý,½«¶Ë¿Ú¹Ø±Õ,²åÈëÊÂ¼þ,ÖÃÏàÓ¦¶Ë¿ÚµÄ×´Ì¬Î»
	UINT8	s;
	s = ERR_SUCCESS;
	if ( USB_HUB_ST & bUHS_H0_ATTACH ) {  // Éè±¸´æÔÚ
		if ( ThisUsbDev.DeviceStatus == ROOT_DEV_DISCONNECT  // ¼ì²âµ½ÓÐÉè±¸²åÈë
			|| ( UHUB0_CTRL & bUH_PORT_EN ) == 0x00 ) {  // ¼ì²âµ½ÓÐÉè±¸²åÈë,µ«ÉÐÎ´ÔÊÐí,ËµÃ÷ÊÇ¸Õ²åÈë
			DisableRootHubPort( );  // ¹Ø±Õ¶Ë¿Ú
			ThisUsbDev.DeviceStatus = ROOT_DEV_CONNECTED;  //ÖÃÁ¬½Ó±êÖ¾
			s = ERR_USB_CONNECT;
		}
	}
	else if ( ThisUsbDev.DeviceStatus >= ROOT_DEV_CONNECTED ) {  //¼ì²âµ½Éè±¸°Î³ö
		DisableRootHubPort( );  // ¹Ø±Õ¶Ë¿Ú
		if ( s == ERR_SUCCESS ) s = ERR_USB_DISCON;
	}
//	UIF_DETECT = 0;  // ÇåÖÐ¶Ï±êÖ¾
	return( s );
}

void	SetHostUsbAddr( UINT8 addr )  // ÉèÖÃUSBÖ÷»úµ±Ç°²Ù×÷µÄUSBÉè±¸µØÖ·
{
	USB_DEV_AD = USB_DEV_AD & bUDA_GP_BIT | addr & 0x7F;
}

void	SetUsbSpeed( UINT8 FullSpeed )  // ÉèÖÃµ±Ç°USBËÙ¶È
{
	if ( FullSpeed ) {  // È«ËÙ
		USB_CTRL &= ~ bUC_LOW_SPEED;  // È«ËÙ
		UH_SETUP &= ~ bUH_PRE_PID_EN;  // ½ûÖ¹PRE PID
	}
	else {
		USB_CTRL |= bUC_LOW_SPEED;  // µÍËÙ
	}
}

void	ResetRootHubPort( void )  // ¼ì²âµ½Éè±¸ºó,¸´Î»×ÜÏß,ÎªÃ¶¾ÙÉè±¸×¼±¸,ÉèÖÃÎªÄ¬ÈÏÎªÈ«ËÙ
{
	UsbDevEndp0Size = DEFAULT_ENDP0_SIZE;  /* USBÉè±¸µÄ¶Ëµã0µÄ×î´ó°ü³ß´ç */
	SetHostUsbAddr( 0x00 );
	SetUsbSpeed( 1 );  // Ä¬ÈÏÎªÈ«ËÙ
	UHUB0_CTRL = UHUB0_CTRL & ~ bUH_LOW_SPEED | bUH_BUS_RESET;  // Ä¬ÈÏÎªÈ«ËÙ,¿ªÊ¼¸´Î»
	//mDelaymS( 15 );  // ¸´Î»Ê±¼ä10mSµ½20mS
	mDelayuS(15000);
	UHUB0_CTRL = UHUB0_CTRL & ~ bUH_BUS_RESET;  // ½áÊø¸´Î»
	//mDelayuS( 250 );
	//mDelaymS(1);
	mDelayuS(1000);
	UIF_DETECT = 0;  // ÇåÖÐ¶Ï±êÖ¾
}

UINT8	EnableRootHubPort( void )  // Ê¹ÄÜ¶Ë¿Ú,ÏàÓ¦µÄbUH_PORT_ENÖÃ1¿ªÆô¶Ë¿Ú,Éè±¸¶Ï¿ª¿ÉÄÜµ¼ÖÂ·µ»ØÊ§°Ü
{
	if ( ThisUsbDev.DeviceStatus < ROOT_DEV_CONNECTED ) ThisUsbDev.DeviceStatus = ROOT_DEV_CONNECTED;
	if ( USB_HUB_ST & bUHS_H0_ATTACH ) {  // ÓÐÉè±¸
		if ( ( UHUB0_CTRL & bUH_PORT_EN ) == 0x00 ) {  // ÉÐÎ´Ê¹ÄÜ
			ThisUsbDev.DeviceSpeed = USB_HUB_ST & bUHS_DM_LEVEL ? 0 : 1;
			if ( ThisUsbDev.DeviceSpeed == 0 ) UHUB0_CTRL |= bUH_LOW_SPEED;  // µÍËÙ SetUsbSpeed(0);
		}
		UHUB0_CTRL |= bUH_PORT_EN;  //Ê¹ÄÜHUB¶Ë¿Ú
		return( ERR_SUCCESS );
	}
	return( ERR_USB_DISCON );
}


UINT8	WaitUSB_Interrupt( void )  // µÈ´ýUSBÖÐ¶Ï
{
	UINT16	i;
	for ( i = WAIT_USB_TOUT_200US; i != 0 && UIF_TRANSFER == 0; i -- );
	return( UIF_TRANSFER ? ERR_SUCCESS : ERR_USB_UNKNOWN );
}

// CH559´«ÊäÊÂÎñ,ÊäÈëÄ¿µÄ¶ËµãµØÖ·/PIDÁîÅÆ,Í¬²½±êÖ¾,ÒÔ20uSÎªµ¥Î»µÄNAKÖØÊÔ×ÜÊ±¼ä(0Ôò²»ÖØÊÔ,0xFFFFÎÞÏÞÖØÊÔ),·µ»Ø0³É¹¦,³¬Ê±/³ö´íÖØÊÔ
UINT8	USBHostTransact( UINT8 endp_pid, UINT8 tog, UINT16 timeout )  // endp_pid: ¸ß4Î»ÊÇtoken_pidÁîÅÆ, µÍ4Î»ÊÇ¶ËµãµØÖ·
{  // ±¾×Ó³ÌÐò×ÅÖØÓÚÒ×Àí½â,¶øÔÚÊµ¼ÊÓ¦ÓÃÖÐ,ÎªÁËÌá¹©ÔËÐÐËÙ¶È,Ó¦¸Ã¶Ô±¾×Ó³ÌÐò´úÂë½øÐÐÓÅ»¯
//	UINT8	TransRetry;
#define	TransRetry	UEP0_T_LEN	// ½ÚÔ¼ÄÚ´æ
	UINT8	s, r;
	UINT16	i;
	UH_RX_CTRL = UH_TX_CTRL = tog;
	TransRetry = 0;
	do {
//		LED_TMP = 0;
		UH_EP_PID = endp_pid;  // Ö¸¶¨ÁîÅÆPIDºÍÄ¿µÄ¶ËµãºÅ
		UIF_TRANSFER = 0;  // ÔÊÐí´«Êä
		s = WaitUSB_Interrupt( );
		for ( i = WAIT_USB_TOUT_200US; i != 0 && UIF_TRANSFER == 0; i -- );
		UH_EP_PID = 0x00;  // Í£Ö¹USB´«Êä
//		LED_TMP = 1;
//		if ( s != ERR_SUCCESS ) return( s );  // ÖÐ¶Ï³¬Ê±,¿ÉÄÜÊÇÓ²¼þÒì³£
		if ( UIF_TRANSFER == 0 ) return( ERR_USB_UNKNOWN );
		if ( UIF_DETECT ) {  // USBÉè±¸²å°ÎÊÂ¼þ
			mDelayuS( 200 );  // µÈ´ý´«ÊäÍê³É
			UIF_DETECT = 0;  // ÇåÖÐ¶Ï±êÖ¾
			s = AnalyzeRootHub( );   // ·ÖÎöROOT-HUB×´Ì¬
			if ( s == ERR_USB_CONNECT ) FoundNewDev = 1;
			if ( ThisUsbDev.DeviceStatus == ROOT_DEV_DISCONNECT ) return( ERR_USB_DISCON );  // USBÉè±¸¶Ï¿ªÊÂ¼þ
			if ( ThisUsbDev.DeviceStatus == ROOT_DEV_CONNECTED ) return( ERR_USB_CONNECT );  // USBÉè±¸Á¬½ÓÊÂ¼þ
//			if ( ( USB_HUB_ST & bUHS_H0_ATTACH ) == 0x00 ) return( ERR_USB_DISCON );  // USBÉè±¸¶Ï¿ªÊÂ¼þ
			mDelayuS( 200 );  // µÈ´ý´«ÊäÍê³É
			//mDelaymS(1);
			
		}
		if ( UIF_TRANSFER ) {  // ´«ÊäÍê³É
			if ( U_TOG_OK ) return( ERR_SUCCESS );
			r = USB_INT_ST & MASK_UIS_H_RES;  // USBÉè±¸Ó¦´ð×´Ì¬
			if ( r == USB_PID_STALL ) return( r | ERR_USB_TRANSFER );
			if ( r == USB_PID_NAK ) {
				if ( timeout == 0 ) return( r | ERR_USB_TRANSFER );
				if ( timeout < 0xFFFF ) timeout --;
				-- TransRetry;
			}
			else switch ( endp_pid >> 4 ) {
				case USB_PID_SETUP:
				case USB_PID_OUT:
//					if ( U_TOG_OK ) return( ERR_SUCCESS );
//					if ( r == USB_PID_ACK ) return( ERR_SUCCESS );
//					if ( r == USB_PID_STALL || r == USB_PID_NAK ) return( r | ERR_USB_TRANSFER );
					if ( r ) return( r | ERR_USB_TRANSFER );  // ²»ÊÇ³¬Ê±/³ö´í,ÒâÍâÓ¦´ð
					break;  // ³¬Ê±ÖØÊÔ
				case USB_PID_IN:
//					if ( U_TOG_OK ) return( ERR_SUCCESS );
//					if ( tog ? r == USB_PID_DATA1 : r == USB_PID_DATA0 ) return( ERR_SUCCESS );
//					if ( r == USB_PID_STALL || r == USB_PID_NAK ) return( r | ERR_USB_TRANSFER );
					if ( r == USB_PID_DATA0 && r == USB_PID_DATA1 ) {  // ²»Í¬²½ÔòÐè¶ªÆúºóÖØÊÔ
					}  // ²»Í¬²½ÖØÊÔ
					else if ( r ) return( r | ERR_USB_TRANSFER );  // ²»ÊÇ³¬Ê±/³ö´í,ÒâÍâÓ¦´ð
					break;  // ³¬Ê±ÖØÊÔ
				default:
					return( ERR_USB_UNKNOWN );  // ²»¿ÉÄÜµÄÇé¿ö
					break;
			}
		}
		else {  // ÆäËüÖÐ¶Ï,²»Ó¦¸Ã·¢ÉúµÄÇé¿ö
			USB_INT_FG = 0xFF;  /* ÇåÖÐ¶Ï±êÖ¾ */
		}
		mDelayuS( 15 );
		//mDelaymS(1);
	} while ( ++ TransRetry < 3 );
	return( ERR_USB_TRANSFER );  // Ó¦´ð³¬Ê±
}

UINT8	HostCtrlTransfer( PUINT8X DataBuf, PUINT8I RetLen )  // Ö´ÐÐ¿ØÖÆ´«Êä,8×Ö½ÚÇëÇóÂëÔÚpSetupReqÖÐ,DataBufÎª¿ÉÑ¡µÄÊÕ·¢»º³åÇø
// Èç¹ûÐèÒª½ÓÊÕºÍ·¢ËÍÊý¾Ý,ÄÇÃ´DataBufÐèÖ¸ÏòÓÐÐ§»º³åÇøÓÃÓÚ´æ·ÅºóÐøÊý¾Ý,Êµ¼Ê³É¹¦ÊÕ·¢µÄ×Ü³¤¶È±£´æÔÚReqLenÖ¸ÏòµÄ×Ö½Ú±äÁ¿ÖÐ
{
	UINT8	s, RemLen, RxLen, RxCnt, TxCnt;
	PUINT8X	xdata	pBuf;
	PUINT8I	xdata	pLen;
	pBuf = DataBuf;
	pLen = RetLen;
	mDelayuS( 200 );
	//mDelaymS(1);
	if ( pLen ) *pLen = 0;  // Êµ¼Ê³É¹¦ÊÕ·¢µÄ×Ü³¤¶È
	UH_TX_LEN = sizeof( USB_SETUP_REQ );
	s = USBHostTransact( USB_PID_SETUP << 4 | 0x00, 0x00, 200000/20 );  // SETUP½×¶Î,200mS³¬Ê±
	if ( s != ERR_SUCCESS ) return( s );
	UH_RX_CTRL = UH_TX_CTRL = bUH_R_TOG | bUH_R_AUTO_TOG | bUH_T_TOG | bUH_T_AUTO_TOG;  // Ä¬ÈÏDATA1
	UH_TX_LEN = 0x01;  // Ä¬ÈÏÎÞÊý¾Ý¹Ê×´Ì¬½×¶ÎÎªIN
	RemLen = pSetupReq -> wLengthH ? 0xFF : pSetupReq -> wLengthL;
	if ( RemLen && pBuf ) {  // ÐèÒªÊÕ·¢Êý¾Ý
		if ( pSetupReq -> bRequestType & USB_REQ_TYP_IN ) {  // ÊÕ
			while ( RemLen ) {
				mDelayuS( 200 );
				//mDelaymS(1);
				s = USBHostTransact( USB_PID_IN << 4 | 0x00, UH_RX_CTRL, 200000/20 );  // INÊý¾Ý
				if ( s != ERR_SUCCESS ) return( s );
				RxLen = USB_RX_LEN < RemLen ? USB_RX_LEN : RemLen;
				RemLen -= RxLen;
				if ( pLen ) *pLen += RxLen;  // Êµ¼Ê³É¹¦ÊÕ·¢µÄ×Ü³¤¶È
//				memcpy( pBuf, RxBuffer, RxLen );
//				pBuf += RxLen;
				for ( RxCnt = 0; RxCnt != RxLen; RxCnt ++ ) {
					*pBuf = RxBuffer[ RxCnt ];
					pBuf ++;
				}
				if ( USB_RX_LEN == 0 || ( USB_RX_LEN & ( UsbDevEndp0Size - 1 ) ) ) break;  // ¶Ì°ü
			}
			UH_TX_LEN = 0x00;  // ×´Ì¬½×¶ÎÎªOUT
		}
		else {  // ·¢
			while ( RemLen ) {
				mDelayuS( 200 );
				//mDelaymS(1);
				UH_TX_LEN = RemLen >= UsbDevEndp0Size ? UsbDevEndp0Size : RemLen;
//				memcpy( TxBuffer, pBuf, UH_TX_LEN );
//				pBuf += UH_TX_LEN;
				for ( TxCnt = 0; TxCnt != UH_TX_LEN; TxCnt ++ ) {
					TxBuffer[ TxCnt ] = *pBuf;
					pBuf ++;
				}
				s = USBHostTransact( USB_PID_OUT << 4 | 0x00, UH_TX_CTRL, 200000/20 );  // OUTÊý¾Ý
				if ( s != ERR_SUCCESS ) return( s );
				RemLen -= UH_TX_LEN;
				if ( pLen ) *pLen += UH_TX_LEN;  // Êµ¼Ê³É¹¦ÊÕ·¢µÄ×Ü³¤¶È
			}
//			UH_TX_LEN = 0x01;  // ×´Ì¬½×¶ÎÎªIN
		}
	}
	mDelayuS( 200 );
	//mDelaymS(1);
	s = USBHostTransact( ( UH_TX_LEN ? USB_PID_IN << 4 | 0x00: USB_PID_OUT << 4 | 0x00 ), bUH_R_TOG | bUH_T_TOG, 200000/20 );  // STATUS½×¶Î
	if ( s != ERR_SUCCESS ) return( s );
	if ( UH_TX_LEN == 0 ) return( ERR_SUCCESS );  // ×´Ì¬OUT
	if ( USB_RX_LEN == 0 ) return( ERR_SUCCESS );  // ×´Ì¬IN,¼ì²éIN×´Ì¬·µ»ØÊý¾Ý³¤¶È
	return( ERR_USB_BUF_OVER );  // IN×´Ì¬½×¶Î´íÎó
}

void	CopySetupReqPkg( PUINT8C pReqPkt )  // ¸´ÖÆ¿ØÖÆ´«ÊäµÄÇëÇó°ü
{
	UINT8	i;
	for ( i = 0; i != sizeof( USB_SETUP_REQ ); i ++ ) {
		((PUINT8X)pSetupReq)[ i ] = *pReqPkt;
		pReqPkt ++;
	}
}

UINT8	CtrlGetDeviceDescr( void )  // »ñÈ¡Éè±¸ÃèÊö·û,·µ»ØÔÚTxBufferÖÐ
{
	UINT8	s;
	UINT8D	len;
	UsbDevEndp0Size = DEFAULT_ENDP0_SIZE;
	CopySetupReqPkg( SetupGetDevDescr );
	s = HostCtrlTransfer( TxBuffer, &len );  // Ö´ÐÐ¿ØÖÆ´«Êä
	if ( s != ERR_SUCCESS ) return( s );
	UsbDevEndp0Size = ( (PXUSB_DEV_DESCR)TxBuffer ) -> bMaxPacketSize0;  // ¶Ëµã0×î´ó°ü³¤¶È,ÕâÊÇ¼ò»¯´¦Àí,Õý³£Ó¦¸ÃÏÈ»ñÈ¡Ç°8×Ö½ÚºóÁ¢¼´¸üÐÂUsbDevEndp0SizeÔÙ¼ÌÐø
	if ( len < ( (PUSB_SETUP_REQ)SetupGetDevDescr ) -> wLengthL ) return( ERR_USB_BUF_OVER );  // ÃèÊö·û³¤¶È´íÎó
	return( ERR_SUCCESS );
}

UINT8	CtrlGetConfigDescr( void )  // »ñÈ¡ÅäÖÃÃèÊö·û,·µ»ØÔÚTxBufferÖÐ
{
	UINT8	s;
	UINT8D	len;
	CopySetupReqPkg( SetupGetCfgDescr );
	s = HostCtrlTransfer( TxBuffer, &len );  // Ö´ÐÐ¿ØÖÆ´«Êä
	if ( s != ERR_SUCCESS ) return( s );
	if ( len < ( (PUSB_SETUP_REQ)SetupGetCfgDescr ) -> wLengthL ) return( ERR_USB_BUF_OVER );  // ·µ»Ø³¤¶È´íÎó
	len = ( (PXUSB_CFG_DESCR)TxBuffer ) -> wTotalLengthL;
	if ( len > MAX_PACKET_SIZE ) return( ERR_USB_BUF_OVER );  // ·µ»Ø³¤¶È´íÎó
	CopySetupReqPkg( SetupGetCfgDescr );
	pSetupReq -> wLengthL = len;  // ÍêÕûÅäÖÃÃèÊö·ûµÄ×Ü³¤¶È
	s = HostCtrlTransfer( TxBuffer, &len );  // Ö´ÐÐ¿ØÖÆ´«Êä
	if ( s != ERR_SUCCESS ) return( s );
	if ( len < ( (PUSB_SETUP_REQ)SetupGetCfgDescr ) -> wLengthL || len < ( (PXUSB_CFG_DESCR)TxBuffer ) -> wTotalLengthL ) return( ERR_USB_BUF_OVER );  // ÃèÊö·û³¤¶È´íÎó
	return( ERR_SUCCESS );
}

UINT8	CtrlSetUsbAddress( UINT8 addr )  // ÉèÖÃUSBÉè±¸µØÖ·
{
	UINT8	s;
	CopySetupReqPkg( SetupSetUsbAddr );
	pSetupReq -> wValueL = addr;  // USBÉè±¸µØÖ·
	s = HostCtrlTransfer( NULL, NULL );  // Ö´ÐÐ¿ØÖÆ´«Êä
	if ( s != ERR_SUCCESS ) return( s );
	SetHostUsbAddr( addr );  // ÉèÖÃUSBÖ÷»úµ±Ç°²Ù×÷µÄUSBÉè±¸µØÖ·
	//mDelaymS( 10 );  // µÈ´ýUSBÉè±¸Íê³É²Ù×÷
	mDelayuS(10000);
	return( ERR_SUCCESS );
}

UINT8	CtrlSetUsbConfig( UINT8 cfg )  // ÉèÖÃUSBÉè±¸ÅäÖÃ
{
	CopySetupReqPkg( SetupSetUsbConfig );
	pSetupReq -> wValueL = cfg;  // USBÉè±¸ÅäÖÃ
	return( HostCtrlTransfer( NULL, NULL ) );  // Ö´ÐÐ¿ØÖÆ´«Êä
}

UINT8	CtrlClearEndpStall( UINT8 endp )  // Çå³ý¶ËµãSTALL
{
	CopySetupReqPkg( SetupClrEndpStall );  // Çå³ý¶ËµãµÄ´íÎó
	pSetupReq -> wIndexL = endp;  // ¶ËµãµØÖ·
	return( HostCtrlTransfer( NULL, NULL ) );  /* Ö´ÐÐ¿ØÖÆ´«Êä */
}

UINT8	CtrlSetUsbCH341Buad( void )  // ÉèÖÃ341²¨ÌØÂÊ
{
CopySetupReqPkg( SetupSetBaud1152 );//115200bps
 //	CopySetupReqPkg( SetupSetBaud9600 );//9600bps
// 	CopySetupReqPkg( SetupSetBaud600 );//600
	return( HostCtrlTransfer( NULL, NULL ) );  // Ö´ÐÐ¿ØÖÆ´«Êä
}

/*·µ»ØÊý¾Ý½ÓÊÕ³¤¶È£¬Êý¾Ý´æ·ÅRxBuffer*/
UINT8	RXDUsbCH341BulkIn( void )  // 341ÅúÁ¿½ÓÊÕ
{   
    //UINT8 i,s,len,endp = ThisUsbDev.GpVarIn;
	  UINT8 i,s,len,endp = ThisUsbDev.GpVar1;
		s = USBHostTransact( USB_PID_IN << 4 | endp & 0x7F, endp & 0x80 ? bUH_R_TOG | bUH_T_TOG : 0, 0 );  // CH559´«ÊäÊÂÎñ,»ñÈ¡Êý¾Ý,NAK²»ÖØÊÔ
	
  	if ( s == ERR_SUCCESS ) {
			endp ^= 0x80;  // Í¬²½±êÖ¾·­×ª
			//ThisUsbDev.GpVarIn = endp;  // ±£´æÍ¬²½±êÖ¾Î»
			ThisUsbDev.GpVar1 = endp;  // ±£´æÍ¬²½±êÖ¾Î»
			len = USB_RX_LEN;  // ½ÓÊÕµ½µÄÊý¾Ý³¤¶È
			
			if(len){
				
				for ( i = 0; i < len; i ++ ) {
          
					if(RxBuffer[i]<128){
		
						receive_char(RxBuffer[i]);
			
					} 
					
				}
		    
			}
      return len;
		}
		//else if ( s != ( USB_PID_NAK | ERR_USB_TRANSFER ) ) printf("CH341 error %02x\n",(UINT16)s);  // ¿ÉÄÜÊÇ¶Ï¿ªÁË
    return 0;
}

/*·¢ËÍÊý¾Ý³¤¶È*/

UINT8	TXDUsbCH341BulkOut( PUINT8 pBuf,PUINT8 len )  // 341ÅúÁ¿·¢ËÍ
{
  UINT8 TxCnt,s,endp;
  //endp = ThisUsbDev.GpVarOut;
	endp = ThisUsbDev.GpVar0;
	while ( len ) {
		mDelayuS( 10);
		//mDelaymS(1);
		UH_TX_LEN = len >= 32 ? 32 : len;
		for ( TxCnt = 0; TxCnt != UH_TX_LEN; TxCnt ++ ) {
			TxBuffer[ TxCnt ] = *pBuf;
			pBuf ++;
		}
		s = USBHostTransact( USB_PID_OUT << 4 | endp & 0x7F, endp & 0x80 ? bUH_R_TOG | bUH_T_TOG : 0, 0 );  // OUTÊý¾Ý
		if ( s == ERR_SUCCESS ){ 
		len -= UH_TX_LEN;
		endp ^= 0x80;  // Í¬²½±êÖ¾·­×ª
		ThisUsbDev.GpVar0 = endp;  // ±£´æÍ¬²½±êÖ¾Î		
		//ThisUsbDev.GpVarOut = endp;  // ±£´æÍ¬²½±êÖ¾Î»
		}
    else return( s );
	}
  return ERR_SUCCESS;
}


/*
UINT8 TXDUsbCH341BulkOut(UINT8 cBuf)  // 341 Bulk Send
{
    UINT8 s, endp;
    endp = ThisUsbDev.GpVarOut;

    // Set the length to 1 since we're only sending one character
    UH_TX_LEN = 1;

    // Copy the character to the buffer
    TxBuffer[0] = cBuf;

    // Transmit the character
    s = USBHostTransact(USB_PID_OUT << 4 | endp & 0x7F, endp & 0x80 ? bUH_R_TOG | bUH_T_TOG : 0, 0);  // OUT data
    if (s != ERR_SUCCESS) {
        return s;
    }

    // Toggle the sync flag
    endp ^= 0x80;
    ThisUsbDev.GpVarOut = endp;  // Save sync flag bit

    return ERR_SUCCESS;
}
*/
/* ************************************************************************************** */
/*
UINT8	AnalyzeHidIntEndp( PUINT8X buf )  // ´ÓÃèÊö·ûÖÐ·ÖÎö³öHIDÖÐ¶Ï¶ËµãµÄµØÖ·
{
	UINT8	i, s, l;
	s = 0;
	for ( i = 0; i < ( (PXUSB_CFG_DESCR)buf ) -> wTotalLengthL; i += l ) {  // ËÑË÷ÖÐ¶Ï¶ËµãÃèÊö·û,Ìø¹ýÅäÖÃÃèÊö·ûºÍ½Ó¿ÚÃèÊö·û
		if ( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bDescriptorType == USB_DESCR_TYP_ENDP  // ÊÇ¶ËµãÃèÊö·û
			&& ( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bmAttributes & USB_ENDP_TYPE_MASK ) == USB_ENDP_TYPE_INTER  // ÊÇÖÐ¶Ï¶Ëµã
			&& ( ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_DIR_MASK ) ) {  // ÊÇIN¶Ëµã
				s = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bEndpointAddress & USB_ENDP_ADDR_MASK;  // ÖÐ¶Ï¶ËµãµÄµØÖ·
				break;  // ¿ÉÒÔ¸ù¾ÝÐèÒª±£´æwMaxPacketSizeºÍbInterval
		}
		l = ( (PXUSB_ENDP_DESCR)(buf+i) ) -> bLength;  // µ±Ç°ÃèÊö·û³¤¶È,Ìø¹ý
		if ( l > 16 ) break;
	}
	return( s );
}
*/
UINT8	InitRootDevice( void )  // ³õÊ¼»¯USBÉè±¸
{
	UINT8	i, s, cfg, dv_cls, if_cls;
	UINT16 dev_vid,dev_pid;
	ResetRootHubPort( );  // ¼ì²âµ½Éè±¸ºó,¸´Î»ÏàÓ¦¶Ë¿ÚµÄUSB×ÜÏß
	for ( i = 0, s = 0; i < 100; i ++ ) {  // µÈ´ýUSBÉè±¸¸´Î»ºóÖØÐÂÁ¬½Ó,100mS³¬Ê±
		//mDelaymS( 1 );
		mDelayuS(1000);
		if ( EnableRootHubPort( ) == ERR_SUCCESS ) {  // Ê¹ÄÜ¶Ë¿Ú
			i = 0;
			s ++;  // ¼ÆÊ±µÈ´ýUSBÉè±¸Á¬½ÓºóÎÈ¶¨
			if ( s > 15 ) break;  // ÒÑ¾­ÎÈ¶¨Á¬½Ó100mS
		}
	}
	if ( i ) {  // ¸´Î»ºóÉè±¸Ã»ÓÐÁ¬½Ó
		DisableRootHubPort( );
		return( ERR_USB_DISCON );
	}
	SetUsbSpeed( ThisUsbDev.DeviceSpeed );  // ÉèÖÃµ±Ç°USBËÙ¶È
	
	s = CtrlGetDeviceDescr( );  // »ñÈ¡Éè±¸ÃèÊö·û
	if ( s == ERR_SUCCESS ) {
		
	//	for ( i = 0; i < ( (PUSB_SETUP_REQ)SetupGetDevDescr ) -> wLengthL; i ++ ) CH559UART1SendByte(TxBuffer[i]);//printf( "x%02X ", (UINT16)( TxBuffer[i] ) );
	//	CH559UART1SendByte(10); // ÏÔÊ¾³öÃèÊö·û
		
		dv_cls = ( (PXUSB_DEV_DESCR)TxBuffer ) -> bDeviceClass;  // Éè±¸Àà´úÂë
		
	  *(UINT8 *)&dev_vid = ( (PXUSB_DEV_DESCR)TxBuffer ) -> idVendorH;        // PID
		*((UINT8 *)&dev_vid+1) = ( (PXUSB_DEV_DESCR)TxBuffer ) -> idVendorL;		
		*(UINT8 *)&dev_pid = ( (PXUSB_DEV_DESCR)TxBuffer ) -> idProductH;        // PID
		*((UINT8 *)&dev_pid+1) = ( (PXUSB_DEV_DESCR)TxBuffer ) -> idProductL;

		
		s = CtrlSetUsbAddress( ( (PUSB_SETUP_REQ)SetupSetUsbAddr ) -> wValueL );  // ÉèÖÃUSBÉè±¸µØÖ·
		if( s == ERR_SUCCESS ){
			ThisUsbDev.DeviceAddress = ( (PUSB_SETUP_REQ)SetupSetUsbAddr ) -> wValueL;  // ±£´æUSBµØÖ·

			s = CtrlGetConfigDescr( );  // »ñÈ¡ÅäÖÃÃèÊö·û

			if( s == ERR_SUCCESS ){

				cfg = ((PXUSB_CFG_DESCR)TxBuffer)-> bConfigurationValue;
				AnalyzeEndp( TxBuffer );  				
				
/* ·ÖÎöÅäÖÃÃèÊö·û,»ñÈ¡¶ËµãÊý¾Ý/¸÷¶ËµãµØÖ·/¸÷¶Ëµã´óÐ¡µÈ,¸üÐÂ±äÁ¿endp_addrºÍendp_sizeµÈ */
				
				if_cls = ( (PXUSB_CFG_DESCR_LONG)TxBuffer ) -> itf_descr.bInterfaceClass;     // ½Ó¿ÚÀà´úÂë                                                                // ¿ÉÒÔ½øÒ»²½·ÖÎö
				//if_ptl = ( (PXUSB_CFG_DESCR_LONG)TxBuffer ) -> itf_descr.bInterfaceProtocol;  // ½Ó¿ÚÐ­ÒéÂë
				
				
				s = CtrlSetUsbConfig( cfg );
					
					
				if( MatchID(dev_vid,dev_pid,CH34X_ID_Table,sizeof(CH34X_ID_Table)/sizeof(UINT16)) )   //CH34X	
				{
					ThisUsbDev.DeviceType = DEV_TYPE_CH34X;
					//³õÊ¼»¯²¨ÌØÂÊ²ÎÊý(ÀàÃüÁî)

					SetUsbSpeed( 1 );  
					s = CH34X_Baud_Config(115200);
					if(s==ERR_SUCCESS)
					{
						ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;                        //Éè±¸³õÊ¼»¯³É¹¦
						return ERR_SUCCESS;
					}
                }	
				else if( MatchID(dev_vid,dev_pid,PL2303_ID_Table,sizeof(PL2303_ID_Table)/sizeof(UINT16)) )  //PL2303
				{
					ThisUsbDev.DeviceType = DEV_TYPE_PL2303; 
					SetUsbSpeed( 1 );  
					s = PL2303_Baud_Config(115200);
					if(s==ERR_SUCCESS)
					{
						ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;                        //Éè±¸³õÊ¼»¯³É¹¦
						return ERR_SUCCESS;	
					}						
				}
				else if(MatchID(dev_vid,dev_pid,CP210x_ID_Table,sizeof(CP210x_ID_Table)/sizeof(UINT16)))  //CP2102
				{
					
					ThisUsbDev.DeviceType = DEV_TYPE_CP210x;
					SetUsbSpeed( 1 );  
					s = CP2102_Baud_Config(115200);
					if(s==ERR_SUCCESS)
					{
						ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;                        //Éè±¸³õÊ¼»¯³É¹¦
						return ERR_SUCCESS;	
					}					
				}else if (MatchID(dev_vid, dev_pid, FT232_ID_Table, sizeof(FT232_ID_Table) / sizeof(UINT16))) {  // FT232
                    ThisUsbDev.DeviceType = DEV_TYPE_FT232;
                    SetUsbSpeed(1);
                    s = FT232_Baud_Config(115200);
                    if (s == ERR_SUCCESS) {
                        ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;
                        return ERR_SUCCESS;
                    }
                }
				else if(dv_cls == USB_DEV_CLASS_COMMUNIC)                                  //Í¨Ñ¶Àà Ä¬ÈÏÎªCDCÉè±¸
				{
					ThisUsbDev.DeviceType = DEV_TYPE_CDC;
					SetUsbSpeed( 1 );  
					s = CDC_Baud_Config(115200);
					if(s==ERR_SUCCESS)
					{
						ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;                        //Éè±¸³õÊ¼»¯³É¹¦
						return ERR_SUCCESS;	
					}						
				} else {    // ¿ÉÒÔ½øÒ»²½·ÖÎö
					s = CtrlSetUsbConfig( cfg );  // ÉèÖÃUSBÉè±¸ÅäÖÃ
					if ( s == ERR_SUCCESS ) {
//						Ðè±£´æ¶ËµãÐÅÏ¢ÒÔ±ãÖ÷³ÌÐò½øÐÐUSB´«Êä
						ThisUsbDev.DeviceStatus = ROOT_DEV_SUCCESS;
						ThisUsbDev.DeviceStatus = dv_cls ? dv_cls : if_cls;
						SetUsbSpeed( 1 );  // Ä¬ÈÏÎªÈ«ËÙ
						return( ERR_SUCCESS );  /* Î´ÖªÉè±¸³õÊ¼»¯³É¹¦ */
					}
				}
			}
		}
	}
	//printf( "InitRootDev Err = %02X\n", (UINT16)s );
	ThisUsbDev.DeviceStatus = ROOT_DEV_FAILED;
	SetUsbSpeed( 1 );  // Ä¬ÈÏÎªÈ«ËÙ
	return( s );
}

/* ÎªprintfºÍgetkeyÊäÈëÊä³ö³õÊ¼»¯´®¿Ú */
void	mInitSTDIO( void )
{
  UINT32 x;
  UINT8 x2; 
	
	PORT_CFG |= bP0_OC;
  P0_DIR |= bTXD_;
  P0_PU |= bTXD_ | bRXD_;
  PIN_FUNC |= bUART0_PIN_X;
	
	
	

	
	


    SM0 = 0;
    SM1 = 1;
    SM2 = 0;                                                                   //??0????1
                                                                               //??Timer1????????
    RCLK = 0;                                                                  //UART0????
    TCLK = 0;                                                                  //UART0????
    PCON |= SMOD;
    x = 10 * FREQ_SYS / 115200 / 16;                                             //??????,??x??????                            
    x2 = x % 10;
    x /= 10;
    if ( x2 >= 5 ) x ++;                                                       //????

    TMOD = TMOD & ~ bT1_GATE & ~ bT1_CT & ~ MASK_T1_MOD | bT1_M1;              //0X20,Timer1??8????????
    T2MOD = T2MOD | bTMR_CLK | bT1_CLK;                                        //Timer1????
    TH1 = 0-x;                                                                 //12MHz??,buad/12?????????
    TR1 = 1;                                                                   //?????1
    TI = 1;
    REN = 1;                                                                   //??0????
	
	
	
	
}


void	InitUSB_Host( void )  // ³õÊ¼»¯USBÖ÷»ú
{
  IE_USB = 0;
//	LED_CFG = 1;
//	LED_RUN = 0;
	USB_CTRL = bUC_HOST_MODE;  // ÏÈÉè¶¨Ä£Ê½
	USB_DEV_AD = 0x00;
	UH_EP_MOD = bUH_EP_TX_EN | bUH_EP_RX_EN ;
	UH_RX_DMA = RxBuffer;
	UH_TX_DMA = TxBuffer;
	UH_RX_CTRL = 0x00;
	UH_TX_CTRL = 0x00;
	USB_CTRL = bUC_HOST_MODE | bUC_INT_BUSY | bUC_DMA_EN;  // Æô¶¯USBÖ÷»ú¼°DMA,ÔÚÖÐ¶Ï±êÖ¾Î´Çå³ýÇ°×Ô¶¯ÔÝÍ£
//	UHUB0_CTRL = 0x00;
//	UHUB1_CTRL = 0x00;
	UH_SETUP = bUH_SOF_EN;
	USB_INT_FG = 0xFF;  // ÇåÖÐ¶Ï±êÖ¾
	DisableRootHubPort( );  // Çå¿Õ
	USB_INT_EN = bUIE_TRANSFER | bUIE_DETECT; //|UIE_DEV_TRANS_DONE;
	//IE_USB = 1;  // ²éÑ¯·½Ê½
	   // USB_INT_EN = UIE_DEV_TRANS_DONE; // Enable USB data IN interrupt
   //IE_USB = 1; // Enable USB interrupt
}


/*
void UART0_ISR() interrupt INT_NO_UART0 using 1
{
	
if(RI){
			S_RXBuffer[i]=SBUF;
			RI=0;
			i++;
	    if(i==255){i=0;}

}
    if(TI)
    {
        TI = 0;                                                                //??????                        
    }	
	
}
*/


/*******************************************************************************
* Function Name  : CH559UART1Init(UINT8 DIV,UINT8 mode,UINT8 pin)
* Description    : CH559 UART1?????
* Input          : 
                   UINT8 DIV??????,????=Fsys/DIV,DIV???0
                   UINT8 mode,????,1:??????;0:485??
                   UINT8 pin,??????;
                   ?mode=1?
                   0:RXD1=P4.0,TXD1??;
                   1:RXD1&TXD1=P4.0&P4.4;
                   2:RXD1&TXD1=P2.6&P2.7;
                   3:RXD1&TXD1&TNOW=P2.6&P2.7&P2.5;
                   ?mode=0?
                   0:???
                   1:P5.4&P5.5??485,TNOW=P4.4;
                   2:P5.4&P5.5??485;
                   3:P5.4&P5.5??485,TNOW=P2.5;
* Output         : None
* Return         : None
*******************************************************************************/
void CH559UART1Init(UINT8 DIV,UINT8 mode,UINT8 pin)
{
    UINT32 x;
    UINT8 x2; 

    SER1_LCR |= bLCR_DLAB;                                                    // DLAB??1,?DLL?DLM?DIV???
    SER1_DIV = DIV;                                                           // ???
    x = 10 * FREQ_SYS *2 / DIV / 16 / CH559UART1_BPS;                             
    x2 = x % 10;
    x /= 10;
    if ( x2 >= 5 ) x ++;                                                      //????
    SER1_DLM = x>>8;
    SER1_DLL = x&0xff;
    SER1_LCR &= ~bLCR_DLAB;                                                   //DLAB??0,????UART1??????
    if(mode == 1)                                                             //??RS485?? RS485_EN = 0,????
    {
	      XBUS_AUX |=  bALE_CLK_EN;                                     
    }
    else if(mode == 0)                                                        //??RS485?? RS485_EN = 1;
    {
        UHUB1_CTRL |= bUH1_DISABLE;                                   
        PIN_FUNC &= ~bXBUS_CS_OE;
        PIN_FUNC |= bXBUS_AL_OE;
        XBUS_AUX &= ~bALE_CLK_EN;	
        SER1_MCR |= bMCR_HALF;                                                //485???????????	    
    }
    SER1_LCR |= MASK_U1_WORD_SZ;                                              //????
    SER1_LCR &= ~(bLCR_PAR_EN | bLCR_STOP_BIT);                               //?????,???,1????,8????

    SER1_IER |= ((pin << 4) & MASK_U1_PIN_MOD);                               //??????
    SER1_IER |= bIER_MODEM_CHG | bIER_LINE_STAT | bIER_THR_EMPTY | bIER_RECV_RDY;//??????
 
    SER1_FCR |= MASK_U1_FIFO_TRIG | bFCR_T_FIFO_CLR | bFCR_R_FIFO_CLR | bFCR_FIFO_EN;//FIFO???
                                                                               //???????FIFO,7??????,FIFO??
    SER1_MCR |= bMCR_OUT2;                                                     //MODEM?????
                                                                               //??????,???????
    SER1_ADDR |= 0xff;                                                         //??????
		IE_UART1 = 1;                                                              //UART1????
    EA = 1;                                                                    //?????
}


/*******************************************************************************
* Function Name  : CH559UART1RcvByte()
* Description    : CH559UART1??????
* Input          : None
* Output         : None
* Return         : ??:UINT8 Rcvdat;????
*******************************************************************************/
UINT8  CH559UART1RcvByte( )
{
    while((SER1_LSR & bLSR_DATA_RDY) == 0);                                   //???????
    return SER1_RBR;
}


/*******************************************************************************
* Function Name  : CH559UART1Rcv(PUINT8 buf)
* Description    : CH559UART1?????
* Input          : PUINT8 buf
* Output         : UINT8 RcvNum//????????
* Return         : ??:
                   ??:None
*******************************************************************************/
//UINT8 CH559UART1Rcv(PUINT8 buf)
void CH559UART1Rcv()
{

    while((SER1_LSR & bLSR_DATA_RDY) == 0);                                  
    
	  while(SER1_LSR & bLSR_DATA_RDY)
    {
      //  S_RXBuffer[RcvNum] = SER1_RBR; 
       // RcvNum++;
    S_RXBuffer[idx_rx] = SER1_RBR; 
		idx_rx++;
		if(idx_rx==255){
		idx_rx=0;
		}
			
		}
  //  return RcvNum;                                                        
}

/*******************************************************************************
* Function Name  : CH559UART1SendByte(UINT8 SendDat)
* Description    : CH559UART1??????
* Input          : UINT8 SendDat;??????
* Output         : None
* Return         : None
*******************************************************************************/
void CH559UART1SendByte(UINT8 SendDat)
{
    SER1_THR = SendDat;
    while((SER1_LSR & bLSR_T_FIFO_EMP) == 0);                                 //????????
}


/*******************************************************************************
* Function Name  : UART1Interrupt(void)
* Description    : UART1?????? 
*******************************************************************************/
void	UART1Interrupt( void ) interrupt INT_NO_UART1 using 1                 //UART1??????,??????1
{
    UINT8 InterruptStatus,i;//,tmp; 
    InterruptStatus = SER1_IIR & 0x0f;                                        //?????? 
    switch(InterruptStatus)
    {
        case U1_INT_RECV_RDY:                                                 //
           CH559UART1Rcv();

			   break;				
        case U1_INT_RECV_TOUT:                                                //
           CH559UART1Rcv();

			    break;		
        case U1_INT_LINE_STAT:                                                //??????
			   break;		
        case U1_INT_SLV_ADDR:                                                 //????match??
			   break;			
        case U1_INT_NO_INTER:                                                 //???
          break;		
        case U1_INT_MODEM_CHG:                                                //MODEM??
		         i = SER1_MSR;
         break;	
        case U1_INT_THR_EMPTY:                                                //?????,??????????????
			   break;
        default:
         break;
	}                                                                    
}



main( ) 
{
	UINT8 s;

  UINT8 i_usb_tx=0;
	UINT8 j=0;
	SAFE_MOD = 0x55;
  SAFE_MOD = 0xAA; // Enable writing to CLOCK_CFG

  CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_DIV| 0x06; //| 0x06; // Set system clock to 48 MHz
	//CLOCK_CFG|=12;

	
	SAFE_MOD = 0xFF; // Disable writing to CLOCK_CFG
	
	CH559UART1Init(1,1,2);
	//mInitSTDIO( );  /* ÎªÁËÈÃ¼ÆËã»úÍ¨¹ý´®¿Ú¼à¿ØÑÝÊ¾¹ý³Ì */
	InitUSB_Host( );
	FoundNewDev = 0;

	while ( 1 ) 
	{
		s = ERR_SUCCESS;
		if ( UIF_DETECT ) // Èç¹ûÓÐUSBÖ÷»ú¼ì²âÖÐ¶ÏÔò´¦Àí
		{  
			UIF_DETECT = 0;  // ÇåÖÐ¶Ï±êÖ¾
			s = AnalyzeRootHub( );   // ·ÖÎöROOT-HUB×´Ì¬
			if ( s == ERR_USB_CONNECT ) FoundNewDev = 1;
			
			
		if ( FoundNewDev || s == ERR_USB_CONNECT )  // ÓÐÐÂµÄUSBÉè±¸²åÈë
		{ 
			FoundNewDev = 0;
		  // ÓÉÓÚUSBÉè±¸¸Õ²åÈëÉÐÎ´ÎÈ¶¨,¹ÊµÈ´ýUSBÉè±¸Êý°ÙºÁÃë,Ïû³ý²å°Î¶¶¶¯
			mDelayuS(200000);
			s = InitRootDevice( );  // ³õÊ¼»¯USBÉè±¸
			//if ( s != ERR_SUCCESS ) return( s );
		}
			
			
		}


		
		if(ThisUsbDev.DeviceStatus == ROOT_DEV_SUCCESS)
		{
			
			if(idx_rx>0){ 
    
			TXDUsbCH341BulkOut( S_RXBuffer,(PUINT8)idx_rx);
      idx_rx=0;
  		
			}	
			
		 while(RXDUsbCH341BulkIn()!=0){};			
		


						
		}
	}
}

