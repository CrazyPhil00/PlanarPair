/**
 * @file    usb_audio.h
 * @brief   Standalone USB Audio Class 1.0 (UAC1) 48 kHz / 24-bit Lossless Stereo DAC
 *          for STM32L476 USB_OTG_FS -> MAX98357A (SAI2_A).
 */

#ifndef USB_AUDIO_H
#define USB_AUDIO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct {
    uint8_t  configured;        /* 1 once USB host sets configuration */
    uint8_t  streaming;         /* 1 when host selects Audio Streaming Alt 1 */
    uint8_t  muted;             /* Current USB Feature Unit mute state */
    int16_t  volume_db_x256;    /* Current USB Feature Unit volume (1/256 dB) */
    uint32_t iso_packets_rx;    /* Total 1 ms isochronous audio packets received */
    uint32_t iso_bytes_rx;      /* Total 24-bit PCM bytes received */
    uint32_t feedback_sent;     /* Total async feedback packets sent */
    uint32_t last_feedback_q14; /* Last 10.14 feedback value (nominal 48<<14 = 0x0C0000) */
    uint32_t reset_cnt;         /* USB bus resets received */
    uint32_t setup_cnt;         /* EP0 SETUP packets received */
    uint8_t  last_bRequest;     /* Last EP0 bRequest */
    uint16_t last_wValue;       /* Last EP0 wValue */
    uint32_t heartbeat;         /* Increments every 500 ms */
} USBAudio_Status_t;

extern volatile USBAudio_Status_t g_usb_audio;

/**
 * @brief Non-blocking init: configures USB_OTG_FS UAC1 24-bit/48 kHz DAC so it can
 *        coexist with Bluetooth and automatically take over AudioOut when connected.
 */
void USBAudio_Init(void);

/**
 * @brief Standalone loop (USB-C DAC only, without Bluetooth).
 */
void USBAudio_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_AUDIO_H */
