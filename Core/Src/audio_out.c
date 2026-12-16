/**
 * @file    audio_out.c
 * @brief   MAX98357A I2S audio output via STM32L476 SAI2_Block_A + DMA2_Channel3.
 *          48.000 kHz exact (from PLLSAI1P = 24.576 MHz), 24-bit PCM in 32-bit
 *          Philips I2S stereo slots (BCLK = 64 * 48 kHz = 3.072 MHz).
 */

#include "audio_out.h"
#include "main.h"
#include <string.h>

extern SAI_HandleTypeDef hsai_BlockA2;

DMA_HandleTypeDef hdma_sai2_a;
volatile AudioOut_Status_t g_audio_out;

#define AUDIO_RING_MASK           (AUDIO_RING_FRAMES - 1U)
#define AUDIO_USB_PREBUF_FRAMES   768U    /* 16 ms pre-buffer for low-latency USB-C */
#define AUDIO_BT_PREBUF_FRAMES    1024U   /* 21 ms PCM pre-buffer (300 ms SBC buffer lives in SRAM2) */

/* Circular DMA buffer: 256 stereo frames total (128 frames = 2.67 ms per half-buffer IRQ) */
#define AUDIO_DMA_HALF_FRAMES   128U
#define AUDIO_DMA_TOTAL_FRAMES  (AUDIO_DMA_HALF_FRAMES * 2U)

/* Stereo int32_t ring buffer storing signed 24-bit samples (sign-extended in int32_t) */
static int32_t  s_ring_buf[AUDIO_RING_FRAMES * 2U];
static volatile uint32_t s_ring_wr = 0U;
static volatile uint32_t s_ring_rd = 0U;

static int32_t  s_dma_buf[AUDIO_DMA_TOTAL_FRAMES * 2U];

static inline uint32_t ring_available(void)
{
    return (s_ring_wr - s_ring_rd);
}

static inline int32_t apply_volume_24(int32_t sample24, uint16_t vol_q15, uint8_t muted)
{
    if (muted || (vol_q15 == 0U)) {
        return 0;
    }
    if (vol_q15 >= 32768U) {
        return sample24;
    }
    int64_t scaled = ((int64_t)sample24 * (int64_t)vol_q15) >> 15;
    return (int32_t)scaled;
}

static void fill_dma_half(int32_t *dst, uint32_t frames)
{
    uint32_t avail = ring_available();
    g_audio_out.ring_level_frames = (uint16_t)((avail > 0xFFFFU) ? 0xFFFFU : avail);

    if (!g_audio_out.playing) {
        uint32_t prebuf = (g_audio_out.active_source == (uint8_t)AUDIO_SRC_BT)
                              ? AUDIO_BT_PREBUF_FRAMES
                              : AUDIO_USB_PREBUF_FRAMES;
        if (avail >= prebuf) {
            g_audio_out.playing = 1U;
        } else {
            memset(dst, 0, frames * 2U * sizeof(int32_t));
            return;
        }
    }

    uint16_t vol   = g_audio_out.volume_q15;
    uint8_t  muted = g_audio_out.muted;

    if (avail < frames) {
        uint32_t rd = s_ring_rd;
        for (uint32_t i = 0U; i < avail; i++) {
            uint32_t idx = (rd & AUDIO_RING_MASK) * 2U;
            dst[i * 2U]      = apply_volume_24(s_ring_buf[idx],      vol, muted);
            dst[i * 2U + 1U] = apply_volume_24(s_ring_buf[idx + 1U], vol, muted);
            rd++;
        }
        s_ring_rd = rd;
        memset(&dst[avail * 2U], 0, (frames - avail) * 2U * sizeof(int32_t));
        g_audio_out.underruns++;
        g_audio_out.playing = 0U;
        return;
    }

    uint32_t rd = s_ring_rd;
    for (uint32_t i = 0U; i < frames; i++) {
        uint32_t idx = (rd & AUDIO_RING_MASK) * 2U;
        dst[i * 2U]      = apply_volume_24(s_ring_buf[idx],      vol, muted);
        dst[i * 2U + 1U] = apply_volume_24(s_ring_buf[idx + 1U], vol, muted);
        rd++;
    }
    s_ring_rd = rd;
}

void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *hsai)
{
    if (hsai == &hsai_BlockA2) {
        g_audio_out.dma_half_irqs++;
        fill_dma_half(&s_dma_buf[0], AUDIO_DMA_HALF_FRAMES);
    }
}

void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef *hsai)
{
    if (hsai == &hsai_BlockA2) {
        g_audio_out.dma_full_irqs++;
        fill_dma_half(&s_dma_buf[AUDIO_DMA_HALF_FRAMES * 2U], AUDIO_DMA_HALF_FRAMES);
    }
}

HAL_StatusTypeDef AudioOut_Init(void)
{
    if (g_audio_out.initialized) {
        return HAL_OK;
    }

    memset((void *)&g_audio_out, 0, sizeof(g_audio_out));
    memset(s_ring_buf, 0, sizeof(s_ring_buf));
    memset(s_dma_buf, 0, sizeof(s_dma_buf));
    s_ring_wr = 0U;
    s_ring_rd = 0U;

    /* Default safe volume: -6 dB (16384 / 32768) */
    g_audio_out.volume_q15 = 16384U;
    g_audio_out.muted      = 0U;

    /* Keep MAX98357A in shutdown while configuring SAI2 */
    HAL_GPIO_WritePin(SD_MODE_GPIO_Port, SD_MODE_Pin, GPIO_PIN_RESET);

    /* Configure DMA2_Channel3 (Request 1 = SAI2_A on STM32L476), 32-bit word transfers */
    __HAL_RCC_DMA2_CLK_ENABLE();
    hdma_sai2_a.Instance                 = DMA2_Channel3;
    hdma_sai2_a.Init.Request             = DMA_REQUEST_1;
    hdma_sai2_a.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_sai2_a.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_sai2_a.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_sai2_a.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hdma_sai2_a.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma_sai2_a.Init.Mode                = DMA_CIRCULAR;
    hdma_sai2_a.Init.Priority            = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&hdma_sai2_a) != HAL_OK) {
        return HAL_ERROR;
    }

    __HAL_LINKDMA(&hsai_BlockA2, hdmatx, hdma_sai2_a);

    HAL_NVIC_SetPriority(DMA2_Channel3_IRQn, 2U, 0U);
    HAL_NVIC_EnableIRQ(DMA2_Channel3_IRQn);

    /* Reconfigure SAI2_Block_A: 48 kHz, 24-bit PCM in 32-bit Philips I2S slots (BCLK = 3.072 MHz) */
    (void)HAL_SAI_DeInit(&hsai_BlockA2);
    hsai_BlockA2.Instance            = SAI2_Block_A;
    hsai_BlockA2.Init.AudioMode      = SAI_MODEMASTER_TX;
    hsai_BlockA2.Init.Synchro        = SAI_ASYNCHRONOUS;
    hsai_BlockA2.Init.OutputDrive    = SAI_OUTPUTDRIVE_ENABLE;
    hsai_BlockA2.Init.NoDivider      = SAI_MASTERDIVIDER_ENABLE;
    hsai_BlockA2.Init.FIFOThreshold  = SAI_FIFOTHRESHOLD_1QF;
    hsai_BlockA2.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_48K;
    hsai_BlockA2.Init.SynchroExt     = SAI_SYNCEXT_DISABLE;
    hsai_BlockA2.Init.MonoStereoMode = SAI_STEREOMODE;
    hsai_BlockA2.Init.CompandingMode = SAI_NOCOMPANDING;
    hsai_BlockA2.Init.TriState       = SAI_OUTPUT_NOTRELEASED;

    if (HAL_SAI_InitProtocol(&hsai_BlockA2, SAI_I2S_STANDARD, SAI_PROTOCOL_DATASIZE_24BIT, 2U) != HAL_OK) {
        return HAL_ERROR;
    }

    /* Start continuous circular DMA transmitting silence (BCLK + LRCLK stable before SD_MODE HIGH) */
    if (HAL_SAI_Transmit_DMA(&hsai_BlockA2, (uint8_t *)s_dma_buf, AUDIO_DMA_TOTAL_FRAMES * 2U) != HAL_OK) {
        return HAL_ERROR;
    }

    g_audio_out.initialized = 1U;
    return HAL_OK;
}

void AudioOut_SetAmpEnable(uint8_t enable)
{
    HAL_GPIO_WritePin(SD_MODE_GPIO_Port, SD_MODE_Pin, enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
    g_audio_out.amp_enabled = enable ? 1U : 0U;
}

void AudioOut_SetMute(uint8_t muted)
{
    g_audio_out.muted = muted ? 1U : 0U;
}

void AudioOut_SetVolumeQ15(uint16_t vol_q15)
{
    g_audio_out.volume_q15 = vol_q15;
}

uint32_t AudioOut_GetRingLevel(void)
{
    return ring_available();
}

void AudioOut_SetSource(AudioSource_t src)
{
    if (g_audio_out.active_source == (uint8_t)src) {
        return;
    }
    AudioOut_Clear();
    g_audio_out.active_source = (uint8_t)src;
    if (src == AUDIO_SRC_BT) {
        /* Restore default BT volume (-6 dB) and unmute when returning from USB */
        g_audio_out.muted      = 0U;
        g_audio_out.volume_q15 = 16384U;
    }
}

AudioSource_t AudioOut_GetSource(void)
{
    return (AudioSource_t)g_audio_out.active_source;
}

void AudioOut_Clear(void)
{
    __disable_irq();
    s_ring_rd = s_ring_wr;
    g_audio_out.playing = 0U;
    g_audio_out.ring_level_frames = 0U;
    __enable_irq();
}

void AudioOut_WriteFrames(const int16_t *stereo_pcm, uint32_t num_frames)
{
    uint32_t wr = s_ring_wr;
    uint32_t rd = s_ring_rd;
    uint32_t free_frames = AUDIO_RING_FRAMES - (wr - rd);

    if (num_frames > free_frames) {
        g_audio_out.overruns++;
        num_frames = free_frames;
    }

    for (uint32_t i = 0U; i < num_frames; i++) {
        uint32_t idx = (wr & AUDIO_RING_MASK) * 2U;
        s_ring_buf[idx]      = ((int32_t)stereo_pcm[i * 2U])      << 8;
        s_ring_buf[idx + 1U] = ((int32_t)stereo_pcm[i * 2U + 1U]) << 8;
        wr++;
    }

    s_ring_wr = wr;
    g_audio_out.frames_written += num_frames;
}

void AudioOut_WriteFrames24(const uint8_t *pcm24_packed, uint32_t num_frames)
{
    uint32_t wr = s_ring_wr;
    uint32_t rd = s_ring_rd;
    uint32_t free_frames = AUDIO_RING_FRAMES - (wr - rd);

    if (num_frames > free_frames) {
        g_audio_out.overruns++;
        num_frames = free_frames;
    }

    const uint8_t *p = pcm24_packed;
    for (uint32_t i = 0U; i < num_frames; i++) {
        /* Unpack 24-bit signed little-endian -> sign-extended 24-bit int32_t */
        int32_t left  = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
        if (left & 0x00800000L) {
            left |= (int32_t)0xFF000000UL;
        }
        int32_t right = (int32_t)((uint32_t)p[3] | ((uint32_t)p[4] << 8) | ((uint32_t)p[5] << 16));
        if (right & 0x00800000L) {
            right |= (int32_t)0xFF000000UL;
        }
        p += 6U;

        uint32_t idx = (wr & AUDIO_RING_MASK) * 2U;
        s_ring_buf[idx]      = left;
        s_ring_buf[idx + 1U] = right;
        wr++;
    }

    s_ring_wr = wr;
    g_audio_out.frames_written += num_frames;
}
