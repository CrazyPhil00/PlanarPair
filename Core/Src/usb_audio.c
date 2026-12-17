/**
 * @file    usb_audio.c
 * @brief   Self-contained USB Audio Class 1.0 (UAC1) 48 kHz / 24-bit Lossless Stereo DAC
 *          on STM32L476 HAL PCD (USB_OTG_FS) with Explicit Async Feedback.
 */

#include "usb_audio.h"
#include "audio_out.h"
#include "main.h"
#include <string.h>

extern PCD_HandleTypeDef hpcd_USB_OTG_FS;

volatile USBAudio_Status_t g_usb_audio;

/* USB Endpoint addresses & sizes */
#define UAC_EP_AUDIO_OUT        0x01U
#define UAC_EP_FEEDBACK_IN      0x81U
#define UAC_EP0_MPS             64U
#define UAC_ISO_OUT_MPS         294U    /* 49 frames * 2 ch * 3 bytes/sample */
#define UAC_FEEDBACK_MPS        3U      /* 10.14 fixed-point feedback */

/* Standard USB request codes */
#define USB_REQ_GET_STATUS      0x00U
#define USB_REQ_SET_ADDRESS     0x05U
#define USB_REQ_GET_DESCRIPTOR  0x06U
#define USB_REQ_GET_CONFIG      0x08U
#define USB_REQ_SET_CONFIG      0x09U
#define USB_REQ_GET_INTERFACE   0x0AU
#define USB_REQ_SET_INTERFACE   0x0BU

/* Descriptor types */
#define USB_DESC_DEVICE         0x01U
#define USB_DESC_CONFIG         0x02U
#define USB_DESC_STRING         0x03U

/* UAC 1.0 class-specific request codes */
#define UAC_REQ_SET_CUR         0x01U
#define UAC_REQ_GET_CUR         0x81U
#define UAC_REQ_GET_MIN         0x82U
#define UAC_REQ_GET_MAX         0x83U
#define UAC_REQ_GET_RES         0x84U

/* Feature Unit selectors */
#define UAC_FU_MUTE_CONTROL     0x01U
#define UAC_FU_VOLUME_CONTROL   0x02U

/* Volume range in UAC 1.0 (1/256 dB): -60 dB to 0 dB, 1 dB step */
#define UAC_VOL_MIN             ((int16_t)(-60 * 256))
#define UAC_VOL_MAX             ((int16_t)(0))
#define UAC_VOL_RES             ((int16_t)(256))

/* Nominal 48.000 samples/ms in 10.14 fixed-point */
#define UAC_FEEDBACK_NOMINAL    (48UL << 14)

/* ============================================================================
 * USB Descriptors (UAC 1.0, 48 kHz, 24-bit Stereo, Async OUT + Feedback IN)
 * ========================================================================= */

static const uint8_t s_dev_desc[18] = {
    18,         /* bLength */
    0x01,       /* bDescriptorType: Device */
    0x00, 0x02, /* bcdUSB: 2.00 */
    0x00,       /* bDeviceClass: per-interface */
    0x00,       /* bDeviceSubClass */
    0x00,       /* bDeviceProtocol */
    UAC_EP0_MPS,/* bMaxPacketSize0: 64 */
    0x09, 0x12, /* idVendor: 0x1209 (pid.codes) */
    0x31, 0x55, /* idProduct: 0x5531 */
    0x00, 0x01, /* bcdDevice: 1.00 */
    1,          /* iManufacturer */
    2,          /* iProduct */
    3,          /* iSerialNumber */
    1           /* bNumConfigurations */
};

/* Total Configuration Descriptor length:
 * 9 (Cfg) + 9 (IF0) + 40 (CS AC: 9+12+10+9) + 9 (IF1 Alt0) + 9 (IF1 Alt1)
 * + 7 (AS Gen) + 11 (AS Format) + 9 (EP OUT) + 7 (CS EP OUT) + 9 (EP FB IN) = 119 bytes
 */
#define UAC_CFG_TOTAL_LEN       119U

static const uint8_t s_cfg_desc[UAC_CFG_TOTAL_LEN] = {
    /* Configuration Descriptor (9) */
    9, 0x02,
    (uint8_t)(UAC_CFG_TOTAL_LEN & 0xFFU), (uint8_t)(UAC_CFG_TOTAL_LEN >> 8),
    2,          /* bNumInterfaces: 0=AC, 1=AS */
    1,          /* bConfigurationValue */
    0,          /* iConfiguration */
    0x80,       /* bmAttributes: Bus-powered */
    150,        /* bMaxPower: 300 mA */

    /* Interface 0: Audio Control (9) */
    9, 0x04,
    0,          /* bInterfaceNumber: 0 */
    0,          /* bAlternateSetting: 0 */
    0,          /* bNumEndpoints: 0 */
    0x01,       /* bInterfaceClass: Audio */
    0x01,       /* bInterfaceSubClass: Audio Control */
    0x00,       /* bInterfaceProtocol */
    0,          /* iInterface */

    /* Class-Specific AC Interface Header (9) */
    9, 0x24, 0x01,
    0x00, 0x01, /* bcdADC: 1.00 */
    40, 0x00,   /* wTotalLength: 9 + 12 + 10 + 9 = 40 */
    1,          /* bInCollection: 1 streaming interface */
    1,          /* baInterfaceNr(1): Interface 1 */

    /* Input Terminal Descriptor: USB Streaming (12) */
    12, 0x24, 0x02,
    1,          /* bTerminalID: 1 */
    0x01, 0x01, /* wTerminalType: USB Streaming (0x0101) */
    0,          /* bAssocTerminal */
    2,          /* bNrChannels: 2 (Stereo) */
    0x03, 0x00, /* wChannelConfig: Left Front + Right Front */
    0,          /* iChannelNames */
    0,          /* iTerminal */

    /* Feature Unit Descriptor: Master Mute + Volume (10) */
    10, 0x24, 0x06,
    2,          /* bUnitID: 2 */
    1,          /* bSourceID: 1 */
    1,          /* bControlSize: 1 byte per channel */
    0x03,       /* bmaControls(0) Master: Mute (bit 0) + Volume (bit 1) */
    0x00,       /* bmaControls(1) Left */
    0x00,       /* bmaControls(2) Right */
    0,          /* iFeature */

    /* Output Terminal Descriptor: Headphones (9) */
    9, 0x24, 0x03,
    3,          /* bTerminalID: 3 */
    0x02, 0x03, /* wTerminalType: Headphones (0x0302) */
    0,          /* bAssocTerminal */
    2,          /* bSourceID: 2 (Feature Unit) */
    0,          /* iTerminal */

    /* Interface 1, Alt 0: Audio Streaming Idle (9) */
    9, 0x04,
    1,          /* bInterfaceNumber: 1 */
    0,          /* bAlternateSetting: 0 */
    0,          /* bNumEndpoints: 0 */
    0x01,       /* bInterfaceClass: Audio */
    0x02,       /* bInterfaceSubClass: Audio Streaming */
    0x00,       /* bInterfaceProtocol */
    0,          /* iInterface */

    /* Interface 1, Alt 1: Audio Streaming Active, 24-bit / 48 kHz (9) */
    9, 0x04,
    1,          /* bInterfaceNumber: 1 */
    1,          /* bAlternateSetting: 1 */
    2,          /* bNumEndpoints: 2 (Audio OUT + Feedback IN) */
    0x01,       /* bInterfaceClass: Audio */
    0x02,       /* bInterfaceSubClass: Audio Streaming */
    0x00,       /* bInterfaceProtocol */
    0,          /* iInterface */

    /* Class-Specific AS Interface General (7) */
    7, 0x24, 0x01,
    1,          /* bTerminalLink: Input Terminal 1 */
    1,          /* bDelay: 1 frame */
    0x01, 0x00, /* wFormatTag: PCM (0x0001) */

    /* Class-Specific AS Format Type I: 48 kHz, 24-bit Stereo (11) */
    11, 0x24, 0x02,
    0x01,       /* bFormatType: FORMAT_TYPE_I */
    2,          /* bNrChannels: 2 */
    3,          /* bSubFrameSize: 3 bytes (24-bit) */
    24,         /* bBitResolution: 24 bits */
    1,          /* bSamFreqType: 1 discrete frequency */
    0x80, 0xBB, 0x00, /* tSamFreq[1]: 48000 Hz */

    /* Standard Audio Data Endpoint: EP 0x01 OUT, Isochronous Async (9) */
    9, 0x05,
    UAC_EP_AUDIO_OUT, /* bEndpointAddress: 0x01 OUT */
    0x05,             /* bmAttributes: Isochronous | Asynchronous */
    (uint8_t)(UAC_ISO_OUT_MPS & 0xFFU), (uint8_t)(UAC_ISO_OUT_MPS >> 8),
    1,                /* bInterval: 1 ms */
    0,                /* bRefresh */
    UAC_EP_FEEDBACK_IN, /* bSynchAddress: 0x81 */

    /* Class-Specific Audio Data Endpoint General (7) */
    7, 0x25, 0x01,
    0x00,       /* bmAttributes */
    0,          /* bLockDelayUnits */
    0x00, 0x00, /* wLockDelay */

    /* Standard Explicit Feedback Endpoint: EP 0x81 IN (9) */
    9, 0x05,
    UAC_EP_FEEDBACK_IN, /* bEndpointAddress: 0x81 IN */
    0x11,               /* bmAttributes: Isochronous | Feedback */
    UAC_FEEDBACK_MPS, 0x00,
    1,                  /* bInterval: 1 ms */
    4,                  /* bRefresh: 2^4 = 16 ms */
    0                   /* bSynchAddress */
};

static const uint8_t s_str_lang[4] = { 4, 0x03, 0x09, 0x04 }; /* en-US */

/* ============================================================================
 * Internal State & Buffers
 * ========================================================================= */

static uint8_t  s_ep0_buf[128];
static const uint8_t *s_ep0_tx_ptr = NULL;
static uint16_t s_ep0_tx_rem       = 0U;
static uint8_t  s_ep0_expect_status_out = 0U;
static uint8_t  s_ep0_rx_pending   = 0U;
static uint8_t  s_ep0_rx_cs        = 0U;
static uint8_t  s_ep0_rx_buf[8];

static uint8_t  s_config_val       = 0U;
static uint8_t  s_alt_as           = 0U;

static uint8_t  s_iso_out_buf[UAC_ISO_OUT_MPS];
static uint8_t  s_fb_buf[4];

/* Lookup table for 0 dB .. -60 dB (1 dB steps) in Q15 linear gain (32768 = 0 dB) */
static const uint16_t s_db_to_q15[61] = {
    32768, 29205, 26029, 23198, 20675, 18427, 16423, 14637, 13045, 11627,
    10362,  9235,  8231,  7336,  6538,  5827,  5193,  4629,  4125,  3677,
     3277,  2920,  2603,  2320,  2068,  1843,  1642,  1464,  1305,  1163,
     1036,   924,   823,   734,   654,   583,   519,   463,   413,   368,
      328,   292,   260,   232,   207,   184,   164,   146,   130,   116,
      104,    92,    82,    73,    65,    58,    52,    46,    41,    37,
       33
};

static void apply_uac_volume(int16_t vol_db_x256)
{
    g_usb_audio.volume_db_x256 = vol_db_x256;
    if (vol_db_x256 >= 0) {
        AudioOut_SetUsbVolumeQ15(32768U);
        return;
    }
    int32_t atten_db = (-vol_db_x256 + 128) / 256;
    if (atten_db <= 0) {
        AudioOut_SetUsbVolumeQ15(32768U);
    } else if (atten_db >= 60) {
        AudioOut_SetUsbVolumeQ15(0U);
    } else {
        AudioOut_SetUsbVolumeQ15(s_db_to_q15[atten_db]);
    }
}

static uint16_t build_string_desc(const char *str, uint8_t *dst)
{
    uint16_t len = (uint16_t)strlen(str);
    if (len > 50U) {
        len = 50U;
    }
    dst[0] = (uint8_t)(2U + len * 2U);
    dst[1] = USB_DESC_STRING;
    for (uint16_t i = 0U; i < len; i++) {
        dst[2U + i * 2U]      = (uint8_t)str[i];
        dst[2U + i * 2U + 1U] = 0U;
    }
    return dst[0];
}

static void ep0_send(PCD_HandleTypeDef *hpcd, const uint8_t *data, uint16_t len, uint16_t req_len)
{
    if (len > req_len) {
        len = req_len;
    }
    uint16_t chunk = (len > UAC_EP0_MPS) ? UAC_EP0_MPS : len;
    s_ep0_tx_ptr = data + chunk;
    s_ep0_tx_rem = (uint16_t)(len - chunk);
    s_ep0_expect_status_out = 1U;
    HAL_PCD_EP_Transmit(hpcd, 0x00U, (uint8_t *)data, chunk);
}

static void ep0_send_zlp(PCD_HandleTypeDef *hpcd)
{
    s_ep0_tx_ptr = NULL;
    s_ep0_tx_rem = 0U;
    s_ep0_expect_status_out = 0U;
    HAL_PCD_EP_Transmit(hpcd, 0x00U, NULL, 0U);
}

static void ep0_stall(PCD_HandleTypeDef *hpcd)
{
    HAL_PCD_EP_SetStall(hpcd, 0x00U);
    HAL_PCD_EP_SetStall(hpcd, 0x80U);
}

static void update_and_send_feedback(PCD_HandleTypeDef *hpcd)
{
    /* Proportional feedback around AUDIO_USB_TARGET_FRAMES (768):
     * If ring < target, ask host for slightly more samples (>48.000/ms).
     * If ring > target, ask host for slightly fewer samples (<48.000/ms). */
    int32_t err = (int32_t)AUDIO_USB_TARGET_FRAMES - (int32_t)AudioOut_GetUsbRingLevel();
    int32_t adj = err * 2; /* +/- 1024 frames -> +/- 2048 in 10.14 (+/- 0.125 samples/ms) */
    if (adj > 819)  { adj = 819; }   /* clamp to +/- 0.05 samples/ms (+/- 50 Hz) */
    if (adj < -819) { adj = -819; }

    uint32_t fb = (uint32_t)((int32_t)UAC_FEEDBACK_NOMINAL + adj);
    g_usb_audio.last_feedback_q14 = fb;
    s_fb_buf[0] = (uint8_t)(fb & 0xFFU);
    s_fb_buf[1] = (uint8_t)((fb >> 8) & 0xFFU);
    s_fb_buf[2] = (uint8_t)((fb >> 16) & 0xFFU);

    HAL_PCD_EP_Transmit(hpcd, UAC_EP_FEEDBACK_IN, s_fb_buf, UAC_FEEDBACK_MPS);
}

/* ============================================================================
 * STM32 HAL PCD Callbacks
 * ========================================================================= */

void HAL_PCD_ResetCallback(PCD_HandleTypeDef *hpcd)
{
    uint8_t was_configured  = g_usb_audio.configured;
    s_config_val            = 0U;
    s_alt_as                = 0U;
    s_ep0_tx_rem            = 0U;
    s_ep0_expect_status_out = 0U;
    s_ep0_rx_pending        = 0U;

    g_usb_audio.reset_cnt++;
    g_usb_audio.configured = 0U;
    g_usb_audio.streaming  = 0U;

    AudioOut_SetUsbActive(0U);
    AudioOut_ClearUsb();
    if (was_configured) {
        AudioOut_PlayTone(AUDIO_TONE_USB_DISCONNECT);
    }

    HAL_PCD_EP_Open(hpcd, 0x00U, UAC_EP0_MPS, EP_TYPE_CTRL);
    HAL_PCD_EP_Open(hpcd, 0x80U, UAC_EP0_MPS, EP_TYPE_CTRL);
}

void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *hpcd)
{
    /* USB host suspended or cable unplugged (3 ms idle) */
    uint8_t was_configured = g_usb_audio.configured;
    if (g_usb_audio.streaming) {
        HAL_PCD_EP_Close(hpcd, UAC_EP_AUDIO_OUT);
        HAL_PCD_EP_Close(hpcd, UAC_EP_FEEDBACK_IN);
    }
    s_config_val           = 0U;
    s_alt_as               = 0U;
    g_usb_audio.configured = 0U;
    g_usb_audio.streaming  = 0U;

    AudioOut_SetUsbActive(0U);
    AudioOut_ClearUsb();
    if (was_configured) {
        AudioOut_PlayTone(AUDIO_TONE_USB_DISCONNECT);
    }
}

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *hpcd)
{
    const uint8_t *setup = (const uint8_t *)hpcd->Setup;
    uint8_t  bmRequestType = setup[0];
    uint8_t  bRequest      = setup[1];
    uint16_t wValue        = (uint16_t)setup[2] | ((uint16_t)setup[3] << 8);
    uint16_t wIndex        = (uint16_t)setup[4] | ((uint16_t)setup[5] << 8);
    uint16_t wLength       = (uint16_t)setup[6] | ((uint16_t)setup[7] << 8);

    uint8_t req_type = (bmRequestType >> 5) & 0x03U;

    g_usb_audio.setup_cnt++;
    g_usb_audio.last_bRequest = bRequest;
    g_usb_audio.last_wValue   = wValue;

    /* --- Standard USB Requests --- */
    if (req_type == 0U) {
        switch (bRequest) {
            case USB_REQ_SET_ADDRESS:
                HAL_PCD_SetAddress(hpcd, (uint8_t)(wValue & 0x7FU));
                ep0_send_zlp(hpcd);
                return;

            case USB_REQ_GET_DESCRIPTOR: {
                uint8_t desc_type = (uint8_t)(wValue >> 8);
                uint8_t desc_idx  = (uint8_t)(wValue & 0xFFU);
                if (desc_type == USB_DESC_DEVICE) {
                    ep0_send(hpcd, s_dev_desc, sizeof(s_dev_desc), wLength);
                    return;
                } else if (desc_type == USB_DESC_CONFIG) {
                    ep0_send(hpcd, s_cfg_desc, sizeof(s_cfg_desc), wLength);
                    return;
                } else if (desc_type == USB_DESC_STRING) {
                    if (desc_idx == 0U) {
                        ep0_send(hpcd, s_str_lang, sizeof(s_str_lang), wLength);
                        return;
                    } else if (desc_idx == 1U) {
                        uint16_t n = build_string_desc("PlanarPair", s_ep0_buf);
                        ep0_send(hpcd, s_ep0_buf, n, wLength);
                        return;
                    } else if (desc_idx == 2U) {
                        uint16_t n = build_string_desc("PlanarPair USB DAC 24bit", s_ep0_buf);
                        ep0_send(hpcd, s_ep0_buf, n, wLength);
                        return;
                    } else if (desc_idx == 3U) {
                        uint16_t n = build_string_desc("PP-IF310-001", s_ep0_buf);
                        ep0_send(hpcd, s_ep0_buf, n, wLength);
                        return;
                    }
                }
                ep0_stall(hpcd);
                return;
            }

            case USB_REQ_SET_CONFIG: {
                uint8_t was_configured = g_usb_audio.configured;
                s_config_val = (uint8_t)(wValue & 0xFFU);
                g_usb_audio.configured = (s_config_val != 0U) ? 1U : 0U;
                if (g_usb_audio.configured) {
                    apply_uac_volume(g_usb_audio.volume_db_x256);
                    AudioOut_SetUsbMute(g_usb_audio.muted);
                    if (!was_configured) {
                        AudioOut_PlayTone(AUDIO_TONE_USB_CONNECT);
                    }
                } else {
                    AudioOut_SetUsbActive(0U);
                    AudioOut_ClearUsb();
                    if (was_configured) {
                        AudioOut_PlayTone(AUDIO_TONE_USB_DISCONNECT);
                    }
                }
                ep0_send_zlp(hpcd);
                return;
            }

            case USB_REQ_GET_CONFIG:
                s_ep0_buf[0] = s_config_val;
                ep0_send(hpcd, s_ep0_buf, 1U, wLength);
                return;

            case USB_REQ_SET_INTERFACE:
                if ((wIndex & 0xFFU) == 1U) {
                    s_alt_as = (uint8_t)(wValue & 0xFFU);
                    if (s_alt_as == 1U) {
                        AudioOut_ClearUsb();
                        HAL_PCD_EP_Open(hpcd, UAC_EP_AUDIO_OUT, UAC_ISO_OUT_MPS, EP_TYPE_ISOC);
                        HAL_PCD_EP_Open(hpcd, UAC_EP_FEEDBACK_IN, UAC_FEEDBACK_MPS, EP_TYPE_ISOC);
                        HAL_PCD_EP_Receive(hpcd, UAC_EP_AUDIO_OUT, s_iso_out_buf, UAC_ISO_OUT_MPS);
                        update_and_send_feedback(hpcd);
                        g_usb_audio.streaming = 1U;
                        AudioOut_SetUsbActive(1U);
                    } else {
                        g_usb_audio.streaming = 0U;
                        AudioOut_SetUsbActive(0U);
                        AudioOut_ClearUsb();
                        HAL_PCD_EP_Close(hpcd, UAC_EP_AUDIO_OUT);
                        HAL_PCD_EP_Close(hpcd, UAC_EP_FEEDBACK_IN);
                    }
                }
                ep0_send_zlp(hpcd);
                return;

            case USB_REQ_GET_INTERFACE:
                s_ep0_buf[0] = ((wIndex & 0xFFU) == 1U) ? s_alt_as : 0U;
                ep0_send(hpcd, s_ep0_buf, 1U, wLength);
                return;

            case USB_REQ_GET_STATUS:
                s_ep0_buf[0] = 0U;
                s_ep0_buf[1] = 0U;
                ep0_send(hpcd, s_ep0_buf, 2U, wLength);
                return;

            default:
                ep0_stall(hpcd);
                return;
        }
    }

    /* --- UAC 1.0 Class-Specific Requests (Feature Unit ID=2: Mute & Volume) --- */
    if (req_type == 1U) {
        uint8_t entity_id = (uint8_t)(wIndex >> 8);
        uint8_t cs        = (uint8_t)(wValue >> 8);

        if (entity_id == 2U) {
            if (bRequest == UAC_REQ_SET_CUR) {
                s_ep0_rx_pending = 1U;
                s_ep0_rx_cs      = cs;
                uint16_t rx_len  = (wLength <= sizeof(s_ep0_rx_buf)) ? wLength : sizeof(s_ep0_rx_buf);
                HAL_PCD_EP_Receive(hpcd, 0x00U, s_ep0_rx_buf, rx_len);
                return;
            }
            if (cs == UAC_FU_MUTE_CONTROL) {
                s_ep0_buf[0] = g_usb_audio.muted;
                ep0_send(hpcd, s_ep0_buf, 1U, wLength);
                return;
            }
            if (cs == UAC_FU_VOLUME_CONTROL) {
                int16_t val = g_usb_audio.volume_db_x256;
                if (bRequest == UAC_REQ_GET_MIN)      { val = UAC_VOL_MIN; }
                else if (bRequest == UAC_REQ_GET_MAX) { val = UAC_VOL_MAX; }
                else if (bRequest == UAC_REQ_GET_RES) { val = UAC_VOL_RES; }
                s_ep0_buf[0] = (uint8_t)(val & 0xFF);
                s_ep0_buf[1] = (uint8_t)((val >> 8) & 0xFF);
                ep0_send(hpcd, s_ep0_buf, 2U, wLength);
                return;
            }
        }
    }

    ep0_stall(hpcd);
}

void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    if (epnum == 0U) {
        if (s_ep0_tx_rem > 0U) {
            uint16_t chunk = (s_ep0_tx_rem > UAC_EP0_MPS) ? UAC_EP0_MPS : s_ep0_tx_rem;
            const uint8_t *ptr = s_ep0_tx_ptr;
            s_ep0_tx_ptr += chunk;
            s_ep0_tx_rem = (uint16_t)(s_ep0_tx_rem - chunk);
            HAL_PCD_EP_Transmit(hpcd, 0x00U, (uint8_t *)ptr, chunk);
        } else if (s_ep0_expect_status_out) {
            s_ep0_expect_status_out = 0U;
            HAL_PCD_EP_Receive(hpcd, 0x00U, NULL, 0U);
        }
    } else if (epnum == (UAC_EP_FEEDBACK_IN & 0x7FU)) {
        g_usb_audio.feedback_sent++;
        if (g_usb_audio.streaming) {
            update_and_send_feedback(hpcd);
        }
    }
}

void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    if (epnum == 0U) {
        if (s_ep0_rx_pending) {
            s_ep0_rx_pending = 0U;
            if (s_ep0_rx_cs == UAC_FU_MUTE_CONTROL) {
                g_usb_audio.muted = s_ep0_rx_buf[0] ? 1U : 0U;
                AudioOut_SetUsbMute(g_usb_audio.muted);
            } else if (s_ep0_rx_cs == UAC_FU_VOLUME_CONTROL) {
                int16_t vol = (int16_t)((uint16_t)s_ep0_rx_buf[0] | ((uint16_t)s_ep0_rx_buf[1] << 8));
                apply_uac_volume(vol);
            }
            ep0_send_zlp(hpcd);
        }
    } else if (epnum == UAC_EP_AUDIO_OUT) {
        uint32_t rx_bytes = HAL_PCD_EP_GetRxCount(hpcd, UAC_EP_AUDIO_OUT);
        g_usb_audio.iso_packets_rx++;
        g_usb_audio.iso_bytes_rx += rx_bytes;

        uint32_t frames = rx_bytes / 6U; /* 2 channels * 3 bytes/sample (24-bit) */
        if (frames > 0U) {
            AudioOut_WriteUsbFrames24(s_iso_out_buf, frames);
        }

        if (g_usb_audio.streaming) {
            HAL_PCD_EP_Receive(hpcd, UAC_EP_AUDIO_OUT, s_iso_out_buf, UAC_ISO_OUT_MPS);
        }
    }
}

void HAL_PCD_ISOOUTIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    if ((epnum == UAC_EP_AUDIO_OUT) && g_usb_audio.streaming) {
        HAL_PCD_EP_Receive(hpcd, UAC_EP_AUDIO_OUT, s_iso_out_buf, UAC_ISO_OUT_MPS);
    }
}

void HAL_PCD_ISOINIncompleteCallback(PCD_HandleTypeDef *hpcd, uint8_t epnum)
{
    if ((epnum == (UAC_EP_FEEDBACK_IN & 0x7FU)) && g_usb_audio.streaming) {
        HAL_PCD_EP_Flush(hpcd, UAC_EP_FEEDBACK_IN);
        update_and_send_feedback(hpcd);
    }
}

void USBAudio_Init(void)
{
    memset((void *)&g_usb_audio, 0, sizeof(g_usb_audio));
    g_usb_audio.volume_db_x256 = (int16_t)(-6 * 256); /* Start at -6 dB */

    /* Ensure 24-bit / 48 kHz SAI2_A DMA audio output is initialized */
    (void)AudioOut_Init();

    /* Configure USB_OTG_FS packet FIFOs (320 words total on STM32L476) */
    HAL_PCDEx_SetRxFiFo(&hpcd_USB_OTG_FS, 0xA0U);      /* 160 words = 640 B */
    HAL_PCDEx_SetTxFiFo(&hpcd_USB_OTG_FS, 0U, 0x40U);  /* 64 words  = 256 B (EP0) */
    HAL_PCDEx_SetTxFiFo(&hpcd_USB_OTG_FS, 1U, 0x20U);  /* 32 words  = 128 B (EP1 feedback) */

    /* Enable OTG_FS IRQ and attach USB device pull-up */
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    HAL_PCD_Start(&hpcd_USB_OTG_FS);
}

void USBAudio_Run(void)
{
    USBAudio_Init();
    apply_uac_volume(g_usb_audio.volume_db_x256);

    while (1) {
        g_usb_audio.heartbeat++;
        HAL_Delay(500U);
    }
}
