/**
 * @file    audio_out.h
 * @brief   MAX98357A I2S dual-source mixer (Bluetooth + USB-C) & UI chime synth
 *          via STM32L476 SAI2_Block_A + DMA2_Channel3 (48.000 kHz, 24-bit Philips I2S).
 */

#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32l4xx_hal.h"

extern DMA_HandleTypeDef hdma_sai2_a;

#define AUDIO_BT_RING_FRAMES    8192U   /* 170.7 ms at 48 kHz (32 KB as int16_t — absorbs phone A2DP bursts) */
#define AUDIO_USB_RING_FRAMES   2048U   /* 42.7 ms at 48 kHz (16 KB as int32_t 24-bit) */
#define AUDIO_BT_TARGET_FRAMES  3200U   /* 66.7 ms target fill (104 ms burst headroom above, 67 ms cushion below) */
#define AUDIO_USB_TARGET_FRAMES  768U   /* 16.0 ms target fill for USB async feedback */

typedef enum {
    AUDIO_TONE_NONE = 0,
    AUDIO_TONE_BT_CONNECT,
    AUDIO_TONE_BT_DISCONNECT,
    AUDIO_TONE_USB_CONNECT,
    AUDIO_TONE_USB_DISCONNECT
} AudioTone_t;

typedef struct {
    uint8_t  initialized;
    uint8_t  amp_enabled;
    uint8_t  bt_active;
    uint8_t  usb_active;
    uint8_t  bt_playing;
    uint8_t  usb_playing;
    uint8_t  usb_muted;
    uint8_t  tone_active;
    uint16_t bt_volume_q15;      /* Linear Q15 0..32768 (16384 = -6 dB) */
    uint16_t usb_volume_q15;     /* Linear Q15 0..32768 (controlled by USB host) */
    uint16_t bt_ring_level;
    uint16_t usb_ring_level;
    uint32_t dma_half_irqs;
    uint32_t dma_full_irqs;
    uint32_t bt_frames_written;
    uint32_t usb_frames_written;
    uint32_t bt_underruns;
    uint32_t usb_underruns;
    uint32_t bt_overruns;
    uint32_t usb_overruns;
} AudioOut_Status_t;

extern volatile AudioOut_Status_t g_audio_out;

HAL_StatusTypeDef AudioOut_Init(void);

/* Per-source stream activity (automatically manages MAX98357A SD_MODE) */
void AudioOut_SetBtActive(uint8_t active);
void AudioOut_SetUsbActive(uint8_t active);

/* Independent per-source volume/mute */
void AudioOut_SetBtVolumeQ15(uint16_t vol_q15);
void AudioOut_SetUsbVolumeQ15(uint16_t vol_q15);
void AudioOut_SetUsbMute(uint8_t muted);

/* Push audio into independent BT (16-bit) and USB (24-bit) rings */
void AudioOut_WriteBtFrames(const int16_t *stereo_pcm, uint32_t num_frames);
void AudioOut_WriteUsbFrames24(const uint8_t *pcm24_packed, uint32_t num_frames);

/* Ring fill levels (for BT PI resampler & USB explicit async feedback) */
uint32_t AudioOut_GetBtRingLevel(void);
uint32_t AudioOut_GetUsbRingLevel(void);

/* Clear individual source rings */
void AudioOut_ClearBt(void);
void AudioOut_ClearUsb(void);

/* Play a non-blocking soft sine chime (mixed over any active audio) */
void AudioOut_PlayTone(AudioTone_t tone);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_OUT_H */
