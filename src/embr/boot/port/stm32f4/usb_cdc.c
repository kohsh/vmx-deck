/**
 * @file usb_cdc.c
 * @ingroup embr_boot_port_stm32f4
 * @brief A CDC-ACM device on the OTG_FS registers (RM0383 §22.17), in the
 *        interrupt: no DMA, every packet at most 64 bytes, and FIFO data
 *        written as soon as an IN endpoint is enabled.
 */

/* ==== Application Includes ================================================ */
#include "pin.h"
#include <embr/boot/port/stm32f4/clock.h>
#include <embr/boot/port/stm32f4/usb_cdc.h>

/* ==== System Includes ===================================================== */
#include <stm32f4xx.h>

/* ==== Standard Library Includes =========================================== */
#include <string.h>

/* ==== Private Macros ====================================================== */

#define USB_BASE USB_OTG_FS_PERIPH_BASE
#define USB_CORE ((USB_OTG_GlobalTypeDef *)USB_BASE)
#define USB_DEV  ((USB_OTG_DeviceTypeDef *)(USB_BASE + USB_OTG_DEVICE_BASE))
#define USB_IN(n)                                                              \
    ((USB_OTG_INEndpointTypeDef *)(USB_BASE + USB_OTG_IN_ENDPOINT_BASE +       \
                                   ((n) * USB_OTG_EP_REG_SIZE)))
#define USB_OUT(n)                                                             \
    ((USB_OTG_OUTEndpointTypeDef *)(USB_BASE + USB_OTG_OUT_ENDPOINT_BASE +     \
                                    ((n) * USB_OTG_EP_REG_SIZE)))
#define USB_FIFO(n)                                                            \
    (*(volatile uint32_t *)(USB_BASE + USB_OTG_FIFO_BASE +                     \
                            ((n) * USB_OTG_FIFO_SIZE)))
#define USB_PCGCCTL (*(volatile uint32_t *)(USB_BASE + USB_OTG_PCGCCTL_BASE))

/** @brief Packet sizes. */
#define USB_EP0_SIZE    64U
#define USB_BULK_SIZE   64U
#define USB_NOTIFY_SIZE 8U

/** @brief Endpoint numbers: the bulk pair and the notification IN. */
#define USB_EP_DATA   1U
#define USB_EP_NOTIFY 2U

/** @brief FIFO RAM in words (320 on OTG_FS): RX, then each IN endpoint's. */
#define USB_RX_WORDS     128U
#define USB_TX0_WORDS    16U
#define USB_TX1_WORDS    64U
#define USB_TX2_WORDS    16U
#define USB_ALL_TX_FIFOS 0x10U

/** @brief DOEPTSIZ: STUPCNT 3, PKTCNT 1, room for three SETUP packets. */
#define USB_EP0_SETUP_TSIZ ((3UL << 29U) | (1UL << 19U) | 24U)
/** @brief DOEPTSIZ for endpoint 0's data or status stage: one packet. */
#define USB_EP0_OUT_TSIZ ((3UL << 29U) | (1UL << 19U) | USB_EP0_SIZE)
/** @brief DxEPTSIZ: one packet of @p n bytes. */
#define USB_TSIZ_ONE(n) ((1UL << 19U) | (uint32_t)(n))

/** @brief DxEPCTL endpoint types. */
#define USB_EPTYPE_BULK      2UL
#define USB_EPTYPE_INTERRUPT 3UL

/** @brief GRXSTSP packet statuses. */
#define USB_PKT_OUT_DATA   2U
#define USB_PKT_SETUP_DATA 6U

/** @brief Clears every endpoint interrupt flag. */
#define USB_EPINT_ALL 0xFB7FU

/** @brief Polls of a core flag before giving up on it. */
#define USB_POLLS 200000UL
/** @brief How long a write waits for the host to take a packet. */
#define USB_WRITE_TIMEOUT_MS 50U

/** @brief The receive ring (a power of two). */
#define USB_RX_RING 512U

/* Standard and CDC requests (USB 2.0 §9.4, CDC PSTN §6.3). */
#define USB_REQ_GET_STATUS             0x00U
#define USB_REQ_SET_ADDRESS            0x05U
#define USB_REQ_GET_DESCRIPTOR         0x06U
#define USB_REQ_GET_CONFIGURATION      0x08U
#define USB_REQ_SET_CONFIGURATION      0x09U
#define USB_REQ_GET_INTERFACE          0x0AU
#define CDC_REQ_SET_LINE_CODING        0x20U
#define CDC_REQ_GET_LINE_CODING        0x21U
#define CDC_REQ_SET_CONTROL_LINE_STATE 0x22U
#define USB_REQ_TYPE_MASK              0x60U
#define USB_REQ_TYPE_CLASS             0x20U
#define USB_DESC_DEVICE                1U
#define USB_DESC_CONFIG                2U
#define USB_DESC_STRING                3U

/** @brief The touch's baud rate. */
#define USB_TOUCH_BAUD 1200U

/* ==== Private Types ======================================================= */

/** @brief Where endpoint 0 is in a control transfer. */
typedef enum usbEp0State
{
    USB_EP0_IDLE,       /**< waiting for SETUP */
    USB_EP0_DATA_IN,    /**< sending the data stage */
    USB_EP0_DATA_OUT,   /**< receiving the data stage */
    USB_EP0_STATUS_IN,  /**< sending the zero-length status */
    USB_EP0_STATUS_OUT, /**< receiving the zero-length status */
} usbEp0State_t;

/** @brief Everything the port keeps. */
typedef struct usbState
{
    const embrBootUsbIdentity_t *pId;
    uint8_t                      deviceDesc[18];
    uint8_t                      setup[8];
    uint8_t                      ep0Buf[USB_EP0_SIZE];
    const uint8_t               *pEp0Tx;
    uint16_t                     ep0TxLeft;
    bool                         bEp0Zlp;
    usbEp0State_t                ep0State;
    uint8_t                      lineCoding[7];
    uint8_t                      rx[USB_RX_RING];
    volatile uint16_t            rxHead;
    volatile uint16_t            rxTail;
    volatile bool                bStarted;
    volatile bool                bConfigured;
    volatile bool                bSuspended;
    volatile bool                bDtr;
    volatile bool                bTouch;
    volatile bool                bTxBusy;
    volatile bool                bOutPaused;
} usbState_t;

/* ==== Private Variables =================================================== */

static usbState_t s_usb;

/** @brief The configuration: a CDC-ACM control interface with its
 *         notification endpoint, and a data interface with the bulk pair. */
static const uint8_t kConfigDesc[67] = {
    9U,
    2U,
    67U,
    0U,
    2U,
    1U,
    0U,
    0x80U,
    250U, /* config: 2 interfaces */
    9U,
    4U,
    0U,
    0U,
    1U,
    2U,
    2U,
    1U,
    0U, /* interface 0: CDC ACM */
    5U,
    0x24U,
    0x00U,
    0x10U,
    0x01U, /* header 1.10 */
    5U,
    0x24U,
    0x01U,
    0x00U,
    1U, /* call management */
    4U,
    0x24U,
    0x02U,
    0x02U, /* ACM: line coding, state */
    5U,
    0x24U,
    0x06U,
    0U,
    1U, /* union: 0 controls 1 */
    7U,
    5U,
    0x80U | USB_EP_NOTIFY,
    3U,
    USB_NOTIFY_SIZE,
    0U,
    16U,
    9U,
    4U,
    1U,
    0U,
    2U,
    0x0AU,
    0U,
    0U,
    0U, /* interface 1: CDC data */
    7U,
    5U,
    USB_EP_DATA,
    2U,
    USB_BULK_SIZE,
    0U,
    0U,
    7U,
    5U,
    0x80U | USB_EP_DATA,
    2U,
    USB_BULK_SIZE,
    0U,
    0U,
};

/** @brief String 0: US English. */
static const uint8_t kLangIdDesc[4] = {4U, USB_DESC_STRING, 0x09U, 0x04U};

/** @brief 115200 8N1 until the host says otherwise. */
static const uint8_t kDefaultLineCoding[7] = {0x00U, 0xC2U, 0x01U, 0x00U,
                                              0x00U, 0x00U, 0x08U};

/* ==== Private Function Implementations ==================================== */

/** @brief Waits for (@p *pReg & @p mask) == @p want; false on time-out. */
static bool
usbWait
(
    const volatile uint32_t *pReg,
    uint32_t                 mask,
    uint32_t                 want
)
{
    for (uint32_t i = 0U; i < USB_POLLS; ++i)
    {
        if ((*pReg & mask) == want)
        {
            return true;
        }
    }
    return false;
}

/** @brief Flushes TX FIFO @p num (#USB_ALL_TX_FIFOS for all). */
static void
usbFlushTx
(
    uint32_t num
)
{
    USB_CORE->GRSTCTL =
        USB_OTG_GRSTCTL_TXFFLSH | (num << USB_OTG_GRSTCTL_TXFNUM_Pos);
    (void)usbWait(&USB_CORE->GRSTCTL, USB_OTG_GRSTCTL_TXFFLSH, 0U);
}

/** @brief Starts one IN packet of @p len bytes on endpoint @p ep. */
static void
usbSendPacket
(
    uint32_t       ep,
    const uint8_t *pData,
    uint32_t       len
)
{
    USB_IN(ep)->DIEPTSIZ  = USB_TSIZ_ONE(len);
    USB_IN(ep)->DIEPCTL  |= USB_OTG_DIEPCTL_CNAK | USB_OTG_DIEPCTL_EPENA;
    for (uint32_t i = 0U; i < len; i += 4U)
    {
        uint32_t word = 0U;
        for (uint32_t b = 0U; (b < 4U) && ((i + b) < len); ++b)
        {
            word |= (uint32_t)pData[i + b] << (8U * b);
        }
        USB_FIFO(ep) = word;
    }
}

/** @brief Arms endpoint 0 OUT for one packet (a data or status stage). */
static void
usbEp0Receive
(
    void
)
{
    USB_OUT(0U)->DOEPTSIZ  = USB_EP0_OUT_TSIZ;
    USB_OUT(0U)->DOEPCTL  |= USB_OTG_DOEPCTL_CNAK | USB_OTG_DOEPCTL_EPENA;
}

/** @brief Sends the next packet of the control data stage. */
static void
usbEp0SendNext
(
    void
)
{
    const uint16_t n =
        (s_usb.ep0TxLeft > USB_EP0_SIZE) ? USB_EP0_SIZE : s_usb.ep0TxLeft;
    if (n < USB_EP0_SIZE)
    {
        s_usb.bEp0Zlp = false; /* a short packet ends it */
    }
    usbSendPacket(0U, s_usb.pEp0Tx, n);
    s_usb.pEp0Tx    += n;
    s_usb.ep0TxLeft  = (uint16_t)(s_usb.ep0TxLeft - n);
}

/** @brief Answers the SETUP with @p len bytes (cut to its wLength). */
static void
usbEp0Send
(
    const uint8_t *pData,
    uint16_t       len
)
{
    const uint16_t wLength =
        (uint16_t)(s_usb.setup[6] | ((uint16_t)s_usb.setup[7] << 8U));
    if (len > wLength)
    {
        len = wLength;
    }
    s_usb.pEp0Tx    = pData;
    s_usb.ep0TxLeft = len;
    /* Shorter than asked and a whole number of packets: end with a ZLP. */
    s_usb.bEp0Zlp  = (len < wLength) && ((len % USB_EP0_SIZE) == 0U);
    s_usb.ep0State = USB_EP0_DATA_IN;
    usbEp0SendNext();
}

/** @brief Ends a request with the zero-length status stage. */
static void
usbEp0Status
(
    void
)
{
    s_usb.ep0State = USB_EP0_STATUS_IN;
    usbSendPacket(0U, NULL, 0U);
}

/** @brief Refuses a request: endpoint 0 stalls until the next SETUP. */
static void
usbEp0Stall
(
    void
)
{
    USB_IN(0U)->DIEPCTL  |= USB_OTG_DIEPCTL_STALL;
    USB_OUT(0U)->DOEPCTL |= USB_OTG_DOEPCTL_STALL;
    s_usb.ep0State        = USB_EP0_IDLE;
}

/** @brief Builds string descriptor @p pText in the endpoint 0 buffer. */
static uint16_t
usbStringDesc
(
    const char *pText
)
{
    uint16_t n = 0U;
    while ((pText[n] != '\0') && (n < ((USB_EP0_SIZE / 2U) - 1U)))
    {
        s_usb.ep0Buf[2U + (2U * n)]  = (uint8_t)pText[n];
        s_usb.ep0Buf[3U + (2U * n)]  = 0U;
        n                           += 1U;
    }
    s_usb.ep0Buf[0] = (uint8_t)(2U + (2U * n));
    s_usb.ep0Buf[1] = USB_DESC_STRING;
    return s_usb.ep0Buf[0];
}

/** @brief The serial number: the prefix, then 12 hex digits of the UID
 *         folded as the deck's apps fold it, so both share one serial. */
static uint16_t
usbSerialDesc
(
    void
)
{
    static const char kHex[] = "0123456789ABCDEF";
    const uint32_t   *pUid   = (const uint32_t *)UID_BASE;
    const uint32_t    hi     = pUid[0] ^ (pUid[2] << 16U) ^ (pUid[2] >> 16U);
    const uint32_t    lo     = pUid[1] ^ pUid[2];
    char              text[32];
    size_t            n = strlen(s_usb.pId->pSerialPrefix);
    if (n > 19U)
    {
        n = 19U;
    }
    (void)memcpy(text, s_usb.pId->pSerialPrefix, n);
    for (uint32_t i = 0U; i < 12U; ++i)
    {
        const uint32_t word  = (i < 6U) ? hi : lo;
        const uint32_t shift = (5U - (i % 6U)) * 4U;
        text[n++]            = kHex[(word >> shift) & 0xFU];
    }
    text[n] = '\0';
    return usbStringDesc(text);
}

static void
usbGetDescriptor
(
    void
)
{
    const uint8_t type  = s_usb.setup[3];
    const uint8_t index = s_usb.setup[2];
    if (type == USB_DESC_DEVICE)
    {
        usbEp0Send(s_usb.deviceDesc, sizeof(s_usb.deviceDesc));
    }
    else if (type == USB_DESC_CONFIG)
    {
        usbEp0Send(kConfigDesc, sizeof(kConfigDesc));
    }
    else if ((type == USB_DESC_STRING) && (index == 0U))
    {
        usbEp0Send(kLangIdDesc, sizeof(kLangIdDesc));
    }
    else if ((type == USB_DESC_STRING) && (index == 1U))
    {
        usbEp0Send(s_usb.ep0Buf, usbStringDesc(s_usb.pId->pManufacturer));
    }
    else if ((type == USB_DESC_STRING) && (index == 2U))
    {
        usbEp0Send(s_usb.ep0Buf, usbStringDesc(s_usb.pId->pProduct));
    }
    else if ((type == USB_DESC_STRING) && (index == 3U))
    {
        usbEp0Send(s_usb.ep0Buf, usbSerialDesc());
    }
    else
    {
        usbEp0Stall();
    }
}

/** @brief Arms the bulk OUT endpoint for a packet, if the ring has room. */
static void
usbDataReceive
(
    void
)
{
    const uint16_t used =
        (uint16_t)((s_usb.rxHead - s_usb.rxTail) & (USB_RX_RING - 1U));
    if ((USB_RX_RING - 1U - used) < USB_BULK_SIZE)
    {
        s_usb.bOutPaused = true;
        return;
    }
    s_usb.bOutPaused               = false;
    USB_OUT(USB_EP_DATA)->DOEPTSIZ = USB_TSIZ_ONE(USB_BULK_SIZE);
    USB_OUT(USB_EP_DATA)->DOEPCTL |=
        USB_OTG_DOEPCTL_CNAK | USB_OTG_DOEPCTL_EPENA;
}

/** @brief SET_CONFIGURATION 1: the notification and bulk endpoints. */
static void
usbConfigure
(
    void
)
{
    USB_IN(USB_EP_DATA)->DIEPCTL =
        USB_OTG_DIEPCTL_USBAEP | USB_OTG_DIEPCTL_SD0PID_SEVNFRM |
        (USB_EPTYPE_BULK << USB_OTG_DIEPCTL_EPTYP_Pos) |
        ((uint32_t)USB_EP_DATA << USB_OTG_DIEPCTL_TXFNUM_Pos) | USB_BULK_SIZE;
    USB_IN(USB_EP_NOTIFY)->DIEPCTL =
        USB_OTG_DIEPCTL_USBAEP | USB_OTG_DIEPCTL_SD0PID_SEVNFRM |
        (USB_EPTYPE_INTERRUPT << USB_OTG_DIEPCTL_EPTYP_Pos) |
        ((uint32_t)USB_EP_NOTIFY << USB_OTG_DIEPCTL_TXFNUM_Pos) |
        USB_NOTIFY_SIZE;
    USB_OUT(USB_EP_DATA)->DOEPCTL =
        USB_OTG_DOEPCTL_USBAEP | USB_OTG_DOEPCTL_SD0PID_SEVNFRM |
        (USB_EPTYPE_BULK << USB_OTG_DOEPCTL_EPTYP_Pos) | USB_BULK_SIZE;
    USB_DEV->DAINTMSK |= (1UL << USB_EP_DATA) | (1UL << (16U + USB_EP_DATA));
    s_usb.bTxBusy      = false;
    s_usb.bConfigured  = true;
    usbDataReceive();
}

static void
usbStandardRequest
(
    void
)
{
    static const uint8_t kZeros[2] = {0U, 0U};
    static const uint8_t kOne      = 1U;
    switch (s_usb.setup[1])
    {
        case USB_REQ_GET_DESCRIPTOR: usbGetDescriptor(); break;
        case USB_REQ_SET_ADDRESS:
            USB_DEV->DCFG =
                (USB_DEV->DCFG & ~USB_OTG_DCFG_DAD) |
                (((uint32_t)s_usb.setup[2] & 0x7FU) << USB_OTG_DCFG_DAD_Pos);
            usbEp0Status();
            break;
        case USB_REQ_SET_CONFIGURATION:
            if (s_usb.setup[2] == 1U)
            {
                usbConfigure();
            }
            else
            {
                s_usb.bConfigured = false;
            }
            usbEp0Status();
            break;
        case USB_REQ_GET_CONFIGURATION:
            usbEp0Send(s_usb.bConfigured ? &kOne : kZeros, 1U);
            break;
        case USB_REQ_GET_STATUS: usbEp0Send(kZeros, 2U); break;
        case USB_REQ_GET_INTERFACE: usbEp0Send(kZeros, 1U); break;
        default: /* CLEAR_FEATURE, SET_FEATURE, SET_INTERFACE: accept */
            usbEp0Status();
            break;
    }
}

static void
usbClassRequest
(
    void
)
{
    switch (s_usb.setup[1])
    {
        case CDC_REQ_SET_LINE_CODING:
            s_usb.ep0State = USB_EP0_DATA_OUT;
            usbEp0Receive();
            break;
        case CDC_REQ_GET_LINE_CODING:
            usbEp0Send(s_usb.lineCoding, sizeof(s_usb.lineCoding));
            break;
        case CDC_REQ_SET_CONTROL_LINE_STATE:
        {
            const bool bDtr = (s_usb.setup[2] & 1U) != 0U;
            if (s_usb.bDtr && !bDtr &&
                (embrBootPortUsbBaud() == USB_TOUCH_BAUD))
            {
                s_usb.bTouch = true;
            }
            s_usb.bDtr = bDtr;
            usbEp0Status();
            break;
        }
        default: /* SEND_BREAK and the rest: accept */ usbEp0Status(); break;
    }
}

static void
usbOnSetup
(
    void
)
{
    if ((s_usb.setup[0] & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_CLASS)
    {
        usbClassRequest();
    }
    else if ((s_usb.setup[0] & USB_REQ_TYPE_MASK) == 0U)
    {
        usbStandardRequest();
    }
    else
    {
        usbEp0Stall();
    }
    if (s_usb.ep0State == USB_EP0_IDLE)
    {
        USB_OUT(0U)->DOEPTSIZ = USB_EP0_SETUP_TSIZ;
    }
}

/** @brief Reads @p len bytes of a received packet into @p pDst (or drops
 *         them for a NULL @p pDst). */
static void
usbReadFifo
(
    uint8_t *pDst,
    uint32_t len
)
{
    for (uint32_t i = 0U; i < len; i += 4U)
    {
        const uint32_t word = USB_FIFO(0U);
        for (uint32_t b = 0U; (b < 4U) && ((i + b) < len) && (pDst != NULL);
             ++b)
        {
            pDst[i + b] = (uint8_t)(word >> (8U * b));
        }
    }
}

/** @brief One entry of the receive FIFO. */
static void
usbOnRxLevel
(
    void
)
{
    const uint32_t status = USB_CORE->GRXSTSP;
    const uint32_t ep     = status & 0xFU;
    const uint32_t count  = (status >> 4U) & 0x7FFU;
    const uint32_t pkt    = (status >> 17U) & 0xFU;
    if (pkt == USB_PKT_SETUP_DATA)
    {
        usbReadFifo(s_usb.setup, 8U);
    }
    else if ((pkt == USB_PKT_OUT_DATA) && (ep == 0U))
    {
        usbReadFifo(
            s_usb.ep0Buf, (count < USB_EP0_SIZE) ? count : USB_EP0_SIZE
        );
    }
    else if ((pkt == USB_PKT_OUT_DATA) && (ep == USB_EP_DATA))
    {
        uint8_t packet[USB_BULK_SIZE];
        usbReadFifo(packet, count);
        for (uint32_t i = 0U; i < count; ++i)
        {
            s_usb.rx[s_usb.rxHead] = packet[i];
            s_usb.rxHead = (uint16_t)((s_usb.rxHead + 1U) & (USB_RX_RING - 1U));
        }
    }
    else
    {
        usbReadFifo(NULL, count);
    }
}

static void
usbOnOutEndpoints
(
    void
)
{
    const uint32_t daint = USB_DEV->DAINT & USB_DEV->DAINTMSK;
    if ((daint & (1UL << 16U)) != 0U)
    {
        const uint32_t flags = USB_OUT(0U)->DOEPINT;
        USB_OUT(0U)->DOEPINT = flags;
        if ((flags & USB_OTG_DOEPINT_XFRC) != 0U)
        {
            if (s_usb.ep0State == USB_EP0_DATA_OUT)
            {
                (void)memcpy(
                    s_usb.lineCoding, s_usb.ep0Buf, sizeof(s_usb.lineCoding)
                );
                usbEp0Status();
            }
            else if (s_usb.ep0State == USB_EP0_STATUS_OUT)
            {
                s_usb.ep0State        = USB_EP0_IDLE;
                USB_OUT(0U)->DOEPTSIZ = USB_EP0_SETUP_TSIZ;
            }
        }
        if ((flags & USB_OTG_DOEPINT_STUP) != 0U)
        {
            s_usb.ep0State = USB_EP0_IDLE;
            usbOnSetup();
        }
    }
    if ((daint & (1UL << (16U + USB_EP_DATA))) != 0U)
    {
        const uint32_t flags          = USB_OUT(USB_EP_DATA)->DOEPINT;
        USB_OUT(USB_EP_DATA)->DOEPINT = flags;
        if ((flags & USB_OTG_DOEPINT_XFRC) != 0U)
        {
            usbDataReceive();
        }
    }
}

static void
usbOnInEndpoints
(
    void
)
{
    const uint32_t daint = USB_DEV->DAINT & USB_DEV->DAINTMSK;
    if (((daint & 1U) != 0U) &&
        ((USB_IN(0U)->DIEPINT & USB_OTG_DIEPINT_XFRC) != 0U))
    {
        USB_IN(0U)->DIEPINT = USB_OTG_DIEPINT_XFRC;
        if (s_usb.ep0State == USB_EP0_DATA_IN)
        {
            if ((s_usb.ep0TxLeft > 0U) || s_usb.bEp0Zlp)
            {
                usbEp0SendNext();
            }
            else
            {
                s_usb.ep0State = USB_EP0_STATUS_OUT;
                usbEp0Receive();
            }
        }
        else if (s_usb.ep0State == USB_EP0_STATUS_IN)
        {
            s_usb.ep0State        = USB_EP0_IDLE;
            USB_OUT(0U)->DOEPTSIZ = USB_EP0_SETUP_TSIZ;
        }
    }
    if (((daint & (1UL << USB_EP_DATA)) != 0U) &&
        ((USB_IN(USB_EP_DATA)->DIEPINT & USB_OTG_DIEPINT_XFRC) != 0U))
    {
        USB_IN(USB_EP_DATA)->DIEPINT = USB_OTG_DIEPINT_XFRC;
        s_usb.bTxBusy                = false;
    }
}

/** @brief A bus reset: back to the default address, endpoint 0 only. */
static void
usbOnReset
(
    void
)
{
    USB_DEV->DCTL &= ~USB_OTG_DCTL_RWUSIG;
    usbFlushTx(USB_ALL_TX_FIFOS);
    for (uint32_t ep = 0U; ep < 4U; ++ep)
    {
        USB_IN(ep)->DIEPINT   = USB_EPINT_ALL;
        USB_IN(ep)->DIEPCTL  &= ~USB_OTG_DIEPCTL_STALL;
        USB_OUT(ep)->DOEPINT  = USB_EPINT_ALL;
        USB_OUT(ep)->DOEPCTL &= ~USB_OTG_DOEPCTL_STALL;
    }
    USB_DEV->DAINTMSK      = (1UL << 0U) | (1UL << 16U);
    USB_DEV->DOEPMSK       = USB_OTG_DOEPMSK_STUPM | USB_OTG_DOEPMSK_XFRCM;
    USB_DEV->DIEPMSK       = USB_OTG_DIEPMSK_XFRCM;
    USB_DEV->DCFG         &= ~USB_OTG_DCFG_DAD;
    USB_OUT(0U)->DOEPTSIZ  = USB_EP0_SETUP_TSIZ;
    s_usb.ep0State         = USB_EP0_IDLE;
    s_usb.bConfigured      = false;
    s_usb.bDtr             = false;
    s_usb.bSuspended       = false;
    s_usb.bTxBusy          = false;
}

/* ==== Interrupt Handlers ================================================== */

void OTG_FS_IRQHandler(void);

void
OTG_FS_IRQHandler
(
    void
)
{
    if (!s_usb.bStarted)
    {
        return;
    }
    const uint32_t pending = USB_CORE->GINTSTS & USB_CORE->GINTMSK;
    if ((pending & USB_OTG_GINTSTS_USBRST) != 0U)
    {
        usbOnReset();
        USB_CORE->GINTSTS = USB_OTG_GINTSTS_USBRST;
    }
    if ((pending & USB_OTG_GINTSTS_ENUMDNE) != 0U)
    {
        USB_IN(0U)->DIEPCTL &= ~USB_OTG_DIEPCTL_MPSIZ; /* 64 bytes */
        USB_DEV->DCTL       |= USB_OTG_DCTL_CGINAK;
        USB_CORE->GINTSTS    = USB_OTG_GINTSTS_ENUMDNE;
    }
    if ((pending & USB_OTG_GINTSTS_RXFLVL) != 0U)
    {
        USB_CORE->GINTMSK &= ~USB_OTG_GINTMSK_RXFLVLM;
        usbOnRxLevel();
        USB_CORE->GINTMSK |= USB_OTG_GINTMSK_RXFLVLM;
    }
    if ((pending & USB_OTG_GINTSTS_OEPINT) != 0U)
    {
        usbOnOutEndpoints();
    }
    if ((pending & USB_OTG_GINTSTS_IEPINT) != 0U)
    {
        usbOnInEndpoints();
    }
    if ((pending & USB_OTG_GINTSTS_USBSUSP) != 0U)
    {
        /* A suspended device keeps its configuration and the host's DTR
         * (USB 2.0 §9.1.1.6): only stop sending until it resumes. */
        s_usb.bSuspended = true;
        usbFlushTx(USB_EP_DATA);
        s_usb.bTxBusy     = false;
        USB_CORE->GINTSTS = USB_OTG_GINTSTS_USBSUSP;
    }
    if ((pending & USB_OTG_GINTSTS_WKUINT) != 0U)
    {
        s_usb.bSuspended  = false;
        USB_CORE->GINTSTS = USB_OTG_GINTSTS_WKUINT;
    }
}

/* ==== Public Function Implementations ===================================== */

bool
embrBootPortUsbStart
(
    const embrBootUsb_t         *pUsb,
    const embrBootUsbIdentity_t *pIdentity
)
{
    static const uint8_t kDeviceDesc[18] = {
        18U,   USB_DESC_DEVICE,
        0x00U, 0x02U,
        0x02U, 0x02U,
        0x00U, USB_EP0_SIZE,
        0U,    0U,
        0U,    0U,
        0U,    0U,
        1U,    2U,
        3U,    1U,
    };
    (void)memset(&s_usb, 0, sizeof(s_usb));
    s_usb.pId = pIdentity;
    (void)memcpy(s_usb.deviceDesc, kDeviceDesc, sizeof(kDeviceDesc));
    s_usb.deviceDesc[8]  = (uint8_t)pIdentity->vid;
    s_usb.deviceDesc[9]  = (uint8_t)(pIdentity->vid >> 8U);
    s_usb.deviceDesc[10] = (uint8_t)pIdentity->pid;
    s_usb.deviceDesc[11] = (uint8_t)(pIdentity->pid >> 8U);
    s_usb.deviceDesc[12] = (uint8_t)pIdentity->bcdDevice;
    s_usb.deviceDesc[13] = (uint8_t)(pIdentity->bcdDevice >> 8U);
    (void)memcpy(
        s_usb.lineCoding, kDefaultLineCoding, sizeof(kDefaultLineCoding)
    );

    embrBootPinAlternate(pUsb->dm, pUsb->af);
    embrBootPinAlternate(pUsb->dp, pUsb->af);
    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;
    (void)RCC->AHB2ENR;

    /* Core reset on the embedded PHY, then device mode (RM0383 §22.17.1). */
    USB_CORE->GAHBCFG &= ~USB_OTG_GAHBCFG_GINT;
    USB_CORE->GUSBCFG |= USB_OTG_GUSBCFG_PHYSEL;
    if (!usbWait(
            &USB_CORE->GRSTCTL, USB_OTG_GRSTCTL_AHBIDL, USB_OTG_GRSTCTL_AHBIDL
        ))
    {
        return false;
    }
    USB_CORE->GRSTCTL |= USB_OTG_GRSTCTL_CSRST;
    if (!usbWait(&USB_CORE->GRSTCTL, USB_OTG_GRSTCTL_CSRST, 0U))
    {
        return false;
    }
    USB_CORE->GCCFG = USB_OTG_GCCFG_PWRDWN | USB_OTG_GCCFG_NOVBUSSENS;
    USB_CORE->GUSBCFG =
        (USB_CORE->GUSBCFG & ~(USB_OTG_GUSBCFG_FHMOD | USB_OTG_GUSBCFG_TRDT)) |
        USB_OTG_GUSBCFG_FDMOD | (6UL << USB_OTG_GUSBCFG_TRDT_Pos);
    embrBootPortClockDelayMs(25U); /* the mode change takes up to 25 ms */
    USB_PCGCCTL    = 0U;
    USB_DEV->DCFG |= USB_OTG_DCFG_DSPD; /* full speed, embedded PHY */
    USB_DEV->DCTL |= USB_OTG_DCTL_SDIS;

    USB_CORE->GRXFSIZ            = USB_RX_WORDS;
    USB_CORE->DIEPTXF0_HNPTXFSIZ = (USB_TX0_WORDS << 16U) | USB_RX_WORDS;
    USB_CORE->DIEPTXF[0] =
        (USB_TX1_WORDS << 16U) | (USB_RX_WORDS + USB_TX0_WORDS);
    USB_CORE->DIEPTXF[1] =
        (USB_TX2_WORDS << 16U) | (USB_RX_WORDS + USB_TX0_WORDS + USB_TX1_WORDS);
    usbFlushTx(USB_ALL_TX_FIFOS);
    USB_CORE->GRSTCTL = USB_OTG_GRSTCTL_RXFFLSH;
    (void)usbWait(&USB_CORE->GRSTCTL, USB_OTG_GRSTCTL_RXFFLSH, 0U);

    USB_CORE->GINTMSK = 0U;
    USB_CORE->GINTSTS = 0xBFFFFFFFU;
    USB_CORE->GINTMSK = USB_OTG_GINTMSK_USBRST | USB_OTG_GINTMSK_ENUMDNEM |
                        USB_OTG_GINTMSK_USBSUSPM | USB_OTG_GINTMSK_WUIM |
                        USB_OTG_GINTMSK_RXFLVLM | USB_OTG_GINTMSK_IEPINT |
                        USB_OTG_GINTMSK_OEPINT;
    s_usb.bStarted    = true;
    NVIC_SetPriority(OTG_FS_IRQn, pUsb->irqPriority);
    NVIC_EnableIRQ(OTG_FS_IRQn);
    USB_CORE->GAHBCFG |= USB_OTG_GAHBCFG_GINT;
    USB_DEV->DCTL     &= ~USB_OTG_DCTL_SDIS; /* connect */
    return true;
}

size_t
embrBootPortUsbRead
(
    uint8_t *pDst,
    size_t   maxLen
)
{
    size_t n = 0U;
    while ((n < maxLen) && (s_usb.rxTail != s_usb.rxHead))
    {
        pDst[n++]    = s_usb.rx[s_usb.rxTail];
        s_usb.rxTail = (uint16_t)((s_usb.rxTail + 1U) & (USB_RX_RING - 1U));
    }
    if (s_usb.bOutPaused)
    {
        NVIC_DisableIRQ(OTG_FS_IRQn);
        if (s_usb.bOutPaused && s_usb.bConfigured)
        {
            usbDataReceive();
        }
        NVIC_EnableIRQ(OTG_FS_IRQn);
    }
    return n;
}

bool
embrBootPortUsbWrite
(
    const uint8_t *pData,
    size_t         len
)
{
    bool bLastFull = false;
    while ((len > 0U) || bLastFull)
    {
        const uint32_t start = embrBootPortClockNowMs();
        while (s_usb.bTxBusy)
        {
            if ((uint32_t)(embrBootPortClockNowMs() - start) >=
                USB_WRITE_TIMEOUT_MS)
            {
                return false;
            }
        }
        if (!s_usb.bConfigured || s_usb.bSuspended)
        {
            return false;
        }
        const uint32_t n =
            (len > USB_BULK_SIZE) ? USB_BULK_SIZE : (uint32_t)len;
        NVIC_DisableIRQ(OTG_FS_IRQn);
        s_usb.bTxBusy = true;
        usbSendPacket(USB_EP_DATA, pData, n);
        NVIC_EnableIRQ(OTG_FS_IRQn);
        /* A transfer that ends on a full packet ends with a ZLP. */
        bLastFull  = (n == USB_BULK_SIZE) && (len == n);
        pData     += n;
        len       -= n;
    }
    return true;
}

uint32_t
embrBootPortUsbBaud
(
    void
)
{
    const uint8_t *pCoding = s_usb.lineCoding;
    return (uint32_t)pCoding[0] | ((uint32_t)pCoding[1] << 8U) |
           ((uint32_t)pCoding[2] << 16U) | ((uint32_t)pCoding[3] << 24U);
}

bool
embrBootPortUsbDtr
(
    void
)
{
    return s_usb.bStarted && s_usb.bDtr;
}

bool
embrBootPortUsbTakeTouch
(
    void
)
{
    const bool bTouch = s_usb.bTouch;
    s_usb.bTouch      = false;
    return bTouch;
}

void
embrBootPortUsbStop
(
    void
)
{
    if (!s_usb.bStarted)
    {
        return;
    }
    /* Soft-disconnect so the host sees the device leave at once. */
    USB_DEV->DCTL |= USB_OTG_DCTL_SDIS;
    embrBootPortClockDelayMs(5U);
    NVIC_DisableIRQ(OTG_FS_IRQn);
    s_usb.bStarted  = false;
    RCC->AHB2RSTR  |= RCC_AHB2RSTR_OTGFSRST;
    RCC->AHB2RSTR  &= ~RCC_AHB2RSTR_OTGFSRST;
}
