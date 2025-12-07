#ifndef __USBHOST_H__
#define __USBHOST_H__

#define ROOT_HUB_COUNT  2

#define MAX_EXHUB_PORT_COUNT    4
#define EXHUB_PORT_NONE         0xff
#define MAX_INTERFACE_COUNT     4
#define MAX_ENDPOINT_COUNT      4
#define MAX_EXHUB_LEVEL         1
#define ENDPOINT_OUT            0
#define ENDPOINT_IN             1


#define ERR_SUCCESS         0x00
#define ERR_USB_CONNECT     0x15
#define ERR_USB_DISCON      0x16
#define ERR_USB_BUF_OVER    0x17
#define ERR_USB_DISK_ERR    0x1F
#define ERR_USB_TRANSFER    0x20 
#define ERR_USB_UNSUPPORT   0xFB
#define ERR_USB_UNKNOWN     0xFE

#define USB_DEV_CLASS_HID   0x03
#define USB_DEV_CLASS_HUB   0x09
#define USB_DEV_CLASS_VIDEO 0x0E
#define USB_DEV_CLASS_AUDIO 0x01

// Hub Class Requests
#define HUB_GET_STATUS          0x00
#define HUB_CLEAR_FEATURE       0x01
#define HUB_SET_FEATURE         0x03
#define HUB_GET_DESCRIPTOR      0x06
#define HUB_SET_DESCRIPTOR      0x07

// Hub Class Feature Selectors
#define C_HUB_LOCAL_POWER       0
#define C_HUB_OVER_CURRENT      1

// Port Feature Selectors
#define PORT_CONNECTION         0
#define PORT_ENABLE             1
#define PORT_SUSPEND            2
#define PORT_OVER_CURRENT       3
#define PORT_RESET              4
#define PORT_POWER              8
#define PORT_LOW_SPEED          9
#define C_PORT_CONNECTION       16
#define C_PORT_ENABLE           17
#define C_PORT_SUSPEND          18
#define C_PORT_OVER_CURRENT     19
#define C_PORT_RESET            20

#define SC_VIDEOCONTROL     0x01
#define SC_VIDEOSTREAMING   0x02

#define SC_AUDIOCONTROL     0x01
#define SC_AUDIOSTREAMING   0x02
#define SC_MIDISTREAMING    0x03

#define PC_PROTOCOL_UNDEFINED 0x00
#define PC_PROTOCOL_IP_VERSION_02_00 0x20

#define CS_INTERFACE        0x24
#define CS_ENDPOINT         0x25

#define VC_HEADER           0x01
#define VC_INPUT_TERMINAL   0x02
#define VC_OUTPUT_TERMINAL  0x03
#define VC_SELECTOR_UNIT    0x04
#define VC_PROCESSING_UNIT  0x05
#define VC_EXTENSION_UNIT   0x06

#define VS_INPUT_HEADER     0x01
#define VS_OUTPUT_HEADER    0x02
#define VS_STILL_IMAGE_FRAME 0x03
#define VS_FORMAT_UNCOMPRESSED 0x04
#define VS_FRAME_UNCOMPRESSED 0x05
#define VS_FORMAT_MJPEG     0x06
#define VS_FRAME_MJPEG      0x07

#define AC_HEADER           0x01
#define AC_INPUT_TERMINAL   0x02
#define AC_OUTPUT_TERMINAL  0x03
#define AC_MIXER_UNIT       0x04
#define AC_SELECTOR_UNIT    0x05
#define AC_FEATURE_UNIT     0x06
#define AC_PROCESSING_UNIT  0x07
#define AC_EXTENSION_UNIT   0x08

#define AS_GENERAL          0x01
#define AS_FORMAT_TYPE      0x02
#define AS_FORMAT_SPECIFIC  0x03

#define ROOT_DEVICE_DISCONNECT  0
#define ROOT_DEVICE_CONNECTED   1
#define ROOT_DEVICE_FAILED      2
#define ROOT_DEVICE_SUCCESS     3

/*#define DEV_TYPE_KEYBOARD   ( USB_DEV_CLASS_HID | 0x20 )
#define DEV_TYPE_MOUSE      ( USB_DEV_CLASS_HID | 0x30 )
#define DEV_TYPE_JOYSTICK      ( USB_DEV_CLASS_HID | 0x40 )
#define DEV_TYPE_GAMEPAD      ( USB_DEV_CLASS_HID | 0x50 )*/

#define HID_SEG_KEYBOARD_MODIFIER_INDEX 0
#define HID_SEG_KEYBOARD_VAL_INDEX      1
#define HID_SEG_BUTTON_INDEX            2
#define HID_SEG_X_INDEX                 3
#define HID_SEG_Y_INDEX                 4
#define HID_SEG_WHEEL_INDEX             5
#define HID_SEG_COUNT                   6

typedef struct _EndPoint
{
	unsigned char EndpointAddr;
	unsigned short MaxPacketSize;
	
	unsigned char EndpointDir : 1;
	unsigned char TOG : 1;
} EndPoint, *PEndPoint;

typedef struct _HIDSegmentStructure
{
	unsigned char KeyboardReportId;
	unsigned char MouseReportId;
	
	struct
	{
		unsigned char start;
		unsigned char size;
		unsigned char count;
	} HIDSeg[HID_SEG_COUNT];
} HIDSegmentStructure;

#define HID_KEYBOARD_VAL_LEN           6
#define MAX_HID_KEYBOARD_BIT_VAL_LEN   15

typedef struct _KeyboardParseStruct
{
	unsigned char   KeyboardVal[HID_KEYBOARD_VAL_LEN];
	unsigned char   KeyboardBitVal[MAX_HID_KEYBOARD_BIT_VAL_LEN];
} KeyboardParseStruct;

typedef struct _USB_HUB_DESCR
{
    unsigned char bDescLength;
    unsigned char bDescriptorType;
    unsigned char bNbrPorts;
    unsigned short wHubCharacteristics;
    unsigned char bPwrOn2PwrGood;
    unsigned char bHubContrCurrent;
    unsigned char DeviceRemovable;
    unsigned char PortPwrCtrlMask;
} USB_HUB_DESCR, *PUSB_HUB_DESCR;

typedef struct _DescriptorParseContext
{
    PXUSB_ITF_DESCR pCurrentInterface;
    
    // UVC Context
    unsigned char   bUVCControlInterface;
    unsigned char   bUVCFormatIndex;
    unsigned char   bUVCFrameIndex;
    unsigned short  uvcVersion;

    // UAC Context
    unsigned char   bUACProtocol;
    unsigned short  uacVersion;
    unsigned char   bUACFeatureUnitID;
    unsigned char   bSpeakerSourceID;
} DescriptorParseContext;

typedef struct _Interface
{
	unsigned char       InterfaceClass;
	unsigned char       InterfaceProtocol;
	
	unsigned char       EndpointCount;
	EndPoint            endpoint[MAX_ENDPOINT_COUNT];
	
	HIDSegmentStructure HidSegStruct;	

	KeyboardParseStruct KeyboardParseStruct;
} Interface, *PInterface;

typedef struct _UsbDevice
{
	unsigned char   DeviceClass;
	unsigned char   MaxPacketSize0;
	
	unsigned short  VendorID;
	unsigned short  ProductID;
	unsigned short  bcdDevice;

	unsigned char   DeviceAddress;
	unsigned char   DeviceSpeed;
	unsigned char   InterfaceCount;
	Interface       interface[MAX_INTERFACE_COUNT];

	unsigned char   HubPortNum;
} UsbDevice, *PUsbDevice;

void fillTxBuffer(PUINT8C data, unsigned char len);
void fillTxBufferX(unsigned char *data, unsigned char len);
void resetRootHub(unsigned char i);
void initUSB_Host();
unsigned char checkRootHubConnections();

void resetHubDevices(unsigned char hubindex);
void pollHIDdevice();
unsigned char startUVCStreaming(unsigned char uvcDeviceIndex);
void setUVCParams(unsigned char uvcDeviceIndex, unsigned char formatIndex, unsigned char frameIndex, unsigned long frameInterval);
void setUVCResolution(unsigned char uvcDeviceIndex, unsigned char frameIndex);
unsigned char pollUVCDevice(unsigned char uvcDeviceIndex);
unsigned char pollUACDevice(unsigned char uacDeviceIndex);
unsigned char setUACVolume(unsigned char uacDeviceIndex, unsigned short volume);
void pollExternalHubs();

#endif