/**
 * @file    audio_out.h
 * @brief   MAX98357A I2S audio output via STM32L476 SAI2_Block_A + DMA2_Channel3
 *          (48.000 kHz exact, 24-bit PCM in 32-bit Philips I2S slots, BCLK = 3.072 MHz).
 */

#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32l4xx_hal.h"

extern DMA_HandleTypeDef hdma_sai2_a;

#define AUDIO_RING_FRAMES       4096U   /* 85.33 ms at 48 kHz (32 KB RAM) */
#define AUDIO_TARGET_FRAMES     1024U   /* 21.3 ms target fill for USB async feedback */
#define AUDIO_BT_TARGET_FRAMES  2560U   /* 53.3 ms target fill for BT jitter cushion */

typedef enum {
    AUDIO_SRC_NONE = 0,
    AUDIO_SRC_BT   = 1,
    AUDIO_SRC_USB  = 2
} AudioSource_t;

typedef struct {
    uint8_t  initialized;
    uint8_t  active_source;     /* AudioSource_t: 1 = Bluetooth, 2 = USB-C */
    uint8_t  amp_enabled;
    uint8_t  playing;
    uint8_t  muted;
    uint16_t volume_q15;        /* Linear volume 0..32768 (32768 = 0 dB) */
    uint16_t ring_level_frames;
    uint32_t dma_half_irqs;
    uint32_t dma_full_irqs;
    uint32_t frames_written;
    uint32_t underruns;
    uint32_t overruns;
} AudioOut_Status_t;

extern volatile AudioOut_Status_t g_audio_out;

/**
 * @brief Reconfigure SAI2_Block_A for 48 kHz 24-bit/32-bit-slot Philips I2S Master TX with circular DMA.
 *        Keeps MAX98357A SD_MODE LOW (shutdown) until AudioOut_SetAmpEnable(1) is called.
 */
HAL_StatusTypeDef AudioOut_Init(void);

/**
 * @brief Enable (1) or shutdown (0) the MAX98357A via PB9 (SD_MODE#).
 */
void AudioOut_SetAmpEnable(uint8_t enable);

/**
 * @brief Set mute (0/1) and linear Q15 volume (0..32768, 32768 = 0 dB).
 */
void AudioOut_SetMute(uint8_t muted);
void AudioOut_SetVolumeQ15(uint16_t vol_q15);

/**
 * @brief Push interleaved 48 kHz stereo 16-bit PCM frames [L0, R0, ...] (promoted to 24-bit).
 */
void AudioOut_WriteFrames(const int16_t *stereo_pcm, uint32_t num_frames);

/**
 * @brief Push packed 24-bit little-endian stereo frames [L0,L1,L2, R0,R1,R2, ...] (6 bytes/frame).
 */
void AudioOut_WriteFrames24(const uint8_t *pcm24_packed, uint32_t num_frames);

/**
 * @brief Current ring buffer fill level in stereo frames (for USB async feedback).
 */
uint32_t AudioOut_GetRingLevel(void);

/**
 * @brief Switch active audio source (BT vs USB) and reset ring buffer cleanly.
 */
void AudioOut_SetSource(AudioSource_t src);
AudioSource_t AudioOut_GetSource(void);

/**
 * @brief Reset ring buffer (e.g. on stream stop/suspend).
 */
void AudioOut_Clear(void);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_OUT_H */
