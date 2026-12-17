/**
 * @file    audio_out.c
 * @brief   MAX98357A I2S simultaneous BT + USB-C 24-bit/48 kHz mixer & UI chime synth.
 *          Total ring RAM = 32 KB (16 KB BT + 16 KB USB), zero extra RAM vs single-source.
 */

#include "audio_out.h"
#include "main.h"
#include <string.h>

extern SAI_HandleTypeDef hsai_BlockA2;

DMA_HandleTypeDef hdma_sai2_a;
volatile AudioOut_Status_t g_audio_out;

#define AUDIO_BT_RING_MASK        (AUDIO_BT_RING_FRAMES - 1U)
#define AUDIO_USB_RING_MASK       (AUDIO_USB_RING_FRAMES - 1U)
#define AUDIO_BT_PREBUF_FRAMES    1800U   /* 37.5 ms BT PCM pre-buffer (absorbs AAC jitter) */
#define AUDIO_USB_PREBUF_FRAMES   512U    /* 10.7 ms USB PCM pre-buffer */

/* Circular DMA buffer: 256 stereo frames total (128 frames = 2.67 ms per half-buffer IRQ) */
#define AUDIO_DMA_HALF_FRAMES     128U
#define AUDIO_DMA_TOTAL_FRAMES    (AUDIO_DMA_HALF_FRAMES * 2U)

/* Signed 24-bit range */
#define PCM24_MAX                 8388607L
#define PCM24_MIN                (-8388608L)

/* Dual independent stereo 24-bit rings (16 KB + 16 KB = 32 KB total) */
static int32_t  s_bt_ring[AUDIO_BT_RING_FRAMES * 2U];
static volatile uint32_t s_bt_wr = 0U;
static volatile uint32_t s_bt_rd = 0U;

static int32_t  s_usb_ring[AUDIO_USB_RING_FRAMES * 2U];
static volatile uint32_t s_usb_wr = 0U;
static volatile uint32_t s_usb_rd = 0U;

static int32_t  s_dma_buf[AUDIO_DMA_TOTAL_FRAMES * 2U];

/* Amp auto-shutdown grace timer (counts 2.67 ms DMA half-buffers after idle) */
static volatile uint16_t s_amp_tail_ticks = 0U;
#define AMP_IDLE_TAIL_TICKS 60U /* ~160 ms silence tail before SD_MODE LOW */

/* ============================================================================
 * Soft Sine Chime Synthesizer (64-entry quarter-wave LUT, 0 B RAM)
 * ========================================================================= */
static const int16_t s_sin_qtr[65] = {
        0,   804,  1608,  2410,  3212,  4011,  4808,  5602,
     6393,  7179,  7962,  8739,  9512, 10278, 11039, 11793,
    12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530,
    18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594,
    23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790,
    27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956,
    30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971,
    32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757,
    32767
};

typedef struct {
    uint16_t freq_hz;
    uint16_t dur_ms;
} tone_note_t;

static const tone_note_t s_seq_bt_conn[]    = { { 523U, 85U }, { 659U, 85U }, { 784U, 150U }, { 0U, 0U } };
static const tone_note_t s_seq_bt_disc[]    = { { 784U, 90U }, { 587U, 150U }, { 0U, 0U } };
static const tone_note_t s_seq_usb_conn[]   = { { 587U, 75U }, { 880U, 135U }, { 0U, 0U } };
static const tone_note_t s_seq_usb_disc[]   = { { 880U, 75U }, { 587U, 135U }, { 0U, 0U } };

static const tone_note_t *volatile s_tone_seq = NULL;
static volatile uint8_t  s_tone_idx           = 0U;
static volatile uint32_t s_tone_phase         = 0U;
static volatile uint32_t s_tone_phase_inc     = 0U;
static volatile uint32_t s_tone_sample_idx    = 0U;
static volatile uint32_t s_tone_sample_total  = 0U;

static inline int32_t fast_sin_q15(uint32_t phase32)
{
    uint32_t idx = (phase32 >> 24) & 0xFFU; /* 0..255 */
    if (idx < 64U)  return  (int32_t)s_sin_qtr[idx];
    if (idx < 128U) return  (int32_t)s_sin_qtr[128U - idx];
    if (idx < 192U) return -(int32_t)s_sin_qtr[idx - 128U];
    return -(int32_t)s_sin_qtr[256U - idx];
}

static void tone_load_note(void)
{
    const tone_note_t *seq = s_tone_seq;
    if ((seq == NULL) || (seq[s_tone_idx].dur_ms == 0U)) {
        s_tone_seq              = NULL;
        g_audio_out.tone_active = 0U;
        return;
    }
    uint32_t freq = seq[s_tone_idx].freq_hz;
    uint32_t dur  = seq[s_tone_idx].dur_ms;
    /* phase_inc = freq * 2^32 / 48000 = (freq * 89478.485) */
    s_tone_phase_inc    = (uint32_t)(((uint64_t)freq << 32) / 48000ULL);
    s_tone_sample_idx   = 0U;
    s_tone_sample_total = dur * 48U; /* 48 samples/ms */
}

static int32_t tone_next_sample24(void)
{
    if (!g_audio_out.tone_active) {
        return 0;
    }
    if (s_tone_sample_idx >= s_tone_sample_total) {
        s_tone_idx++;
        tone_load_note();
        if (!g_audio_out.tone_active) {
            return 0;
        }
    }

    uint32_t pos = s_tone_sample_idx++;
    uint32_t tot = s_tone_sample_total;
    s_tone_phase += s_tone_phase_inc;

    /* Smooth 10 ms (480 samples) attack & 30 ms (1440 samples) release envelope */
    int32_t env = 1024;
    if (pos < 480U) {
        env = (int32_t)((pos * 1024U) / 480U);
    } else if ((tot - pos) < 1440U) {
        env = (int32_t)(((tot - pos) * 1024U) / 1440U);
    }

    /* Chime peak ~ -14 dBFS (0.20 * full scale 24-bit = ~1,677,000) */
    int32_t s = fast_sin_q15(s_tone_phase); /* -32767 .. +32767 */
    /* s * env (max 33.5M) -> divide by 20 -> max ~1.67M in 24-bit */
    return (int32_t)(((int64_t)s * (int64_t)env) / 20LL);
}

/* ============================================================================
 * Amp Auto-Management & Dual-Source 24-bit Mixer
 * ========================================================================= */
static void update_amp_pin(uint8_t enable)
{
    if (g_audio_out.amp_enabled != enable) {
        HAL_GPIO_WritePin(SD_MODE_GPIO_Port, SD_MODE_Pin, enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
        g_audio_out.amp_enabled = enable;
    }
}

static inline int32_t apply_volume_24(int32_t sample24, uint16_t vol_q15, uint8_t muted)
{
    if (muted || (vol_q15 == 0U)) {
        return 0;
    }
    if (vol_q15 >= 32768U) {
        return sample24;
    }
    return (int32_t)(((int64_t)sample24 * (int64_t)vol_q15) >> 15);
}

static inline int32_t clamp_pcm24(int32_t v)
{
    if (v > PCM24_MAX) return PCM24_MAX;
    if (v < PCM24_MIN) return PCM24_MIN;
    return v;
}

static void fill_dma_half(int32_t *dst, uint32_t frames)
{
    uint32_t bt_avail  = s_bt_wr  - s_bt_rd;
    uint32_t usb_avail = s_usb_wr - s_usb_rd;

    g_audio_out.bt_ring_level  = (uint16_t)((bt_avail  > 0xFFFFU) ? 0xFFFFU : bt_avail);
    g_audio_out.usb_ring_level = (uint16_t)((usb_avail > 0xFFFFU) ? 0xFFFFU : usb_avail);

    /* Manage per-source pre-buffering */
    if (!g_audio_out.bt_playing && (bt_avail >= AUDIO_BT_PREBUF_FRAMES)) {
        g_audio_out.bt_playing = 1U;
    }
    if (!g_audio_out.usb_playing && (usb_avail >= AUDIO_USB_PREBUF_FRAMES)) {
        g_audio_out.usb_playing = 1U;
    }

    uint8_t bt_on   = g_audio_out.bt_playing;
    uint8_t usb_on  = g_audio_out.usb_playing;
    uint8_t tone_on = g_audio_out.tone_active;

    /* Auto-manage MAX98357A SD_MODE with clean 160 ms silence tail */
    if (g_audio_out.bt_active || g_audio_out.usb_active || tone_on || bt_on || usb_on) {
        s_amp_tail_ticks = AMP_IDLE_TAIL_TICKS;
        update_amp_pin(1U);
    } else if (s_amp_tail_ticks > 0U) {
        s_amp_tail_ticks--;
        if (s_amp_tail_ticks == 0U) {
            update_amp_pin(0U);
        }
    }

    if (!bt_on && !usb_on && !tone_on) {
        memset(dst, 0, frames * 2U * sizeof(int32_t));
        return;
    }

    uint16_t bt_vol    = g_audio_out.bt_volume_q15;
    uint16_t usb_vol   = g_audio_out.usb_volume_q15;
    uint8_t  usb_muted = g_audio_out.usb_muted;

    uint32_t bt_rd  = s_bt_rd;
    uint32_t usb_rd = s_usb_rd;

    uint32_t bt_take  = bt_on  ? ((bt_avail  >= frames) ? frames : bt_avail)  : 0U;
    uint32_t usb_take = usb_on ? ((usb_avail >= frames) ? frames : usb_avail) : 0U;

    if (bt_on && (bt_avail < frames)) {
        g_audio_out.bt_underruns++;
        g_audio_out.bt_playing = 0U;
    }
    if (usb_on && (usb_avail < frames)) {
        g_audio_out.usb_underruns++;
        g_audio_out.usb_playing = 0U;
    }

    for (uint32_t i = 0U; i < frames; i++) {
        int32_t l_sum = 0;
        int32_t r_sum = 0;

        if (i < bt_take) {
            uint32_t idx = (bt_rd & AUDIO_BT_RING_MASK) * 2U;
            l_sum += apply_volume_24(s_bt_ring[idx],      bt_vol, 0U);
            r_sum += apply_volume_24(s_bt_ring[idx + 1U], bt_vol, 0U);
            bt_rd++;
        }

        if (i < usb_take) {
            uint32_t idx = (usb_rd & AUDIO_USB_RING_MASK) * 2U;
            l_sum += apply_volume_24(s_usb_ring[idx],      usb_vol, usb_muted);
            r_sum += apply_volume_24(s_usb_ring[idx + 1U], usb_vol, usb_muted);
            usb_rd++;
        }

        if (g_audio_out.tone_active) {
            int32_t t = tone_next_sample24();
            l_sum += t;
            r_sum += t;
        }

        dst[i * 2U]      = clamp_pcm24(l_sum);
        dst[i * 2U + 1U] = clamp_pcm24(r_sum);
    }

    s_bt_rd  = bt_rd;
    s_usb_rd = usb_rd;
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
    memset(s_bt_ring,  0, sizeof(s_bt_ring));
    memset(s_usb_ring, 0, sizeof(s_usb_ring));
    memset(s_dma_buf,  0, sizeof(s_dma_buf));
    s_bt_wr          = 0U;
    s_bt_rd          = 0U;
    s_usb_wr         = 0U;
    s_usb_rd         = 0U;
    s_amp_tail_ticks = 0U;

    /* Default safe volume: -6 dB on both BT and USB */
    g_audio_out.bt_volume_q15  = 16384U;
    g_audio_out.usb_volume_q15 = 16384U;
    g_audio_out.usb_muted      = 0U;

    HAL_GPIO_WritePin(SD_MODE_GPIO_Port, SD_MODE_Pin, GPIO_PIN_RESET);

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

    if (HAL_SAI_Transmit_DMA(&hsai_BlockA2, (uint8_t *)s_dma_buf, AUDIO_DMA_TOTAL_FRAMES * 2U) != HAL_OK) {
        return HAL_ERROR;
    }

    g_audio_out.initialized = 1U;
    return HAL_OK;
}

void AudioOut_SetBtActive(uint8_t active)
{
    g_audio_out.bt_active = active ? 1U : 0U;
    if (active) {
        s_amp_tail_ticks = AMP_IDLE_TAIL_TICKS;
        update_amp_pin(1U);
    }
}

void AudioOut_SetUsbActive(uint8_t active)
{
    g_audio_out.usb_active = active ? 1U : 0U;
    if (active) {
        s_amp_tail_ticks = AMP_IDLE_TAIL_TICKS;
        update_amp_pin(1U);
    }
}

void AudioOut_SetBtVolumeQ15(uint16_t vol_q15)
{
    g_audio_out.bt_volume_q15 = vol_q15;
}

void AudioOut_SetUsbVolumeQ15(uint16_t vol_q15)
{
    g_audio_out.usb_volume_q15 = vol_q15;
}

void AudioOut_SetUsbMute(uint8_t muted)
{
    g_audio_out.usb_muted = muted ? 1U : 0U;
}

uint32_t AudioOut_GetBtRingLevel(void)
{
    return (s_bt_wr - s_bt_rd);
}

uint32_t AudioOut_GetUsbRingLevel(void)
{
    return (s_usb_wr - s_usb_rd);
}

void AudioOut_ClearBt(void)
{
    __disable_irq();
    s_bt_rd = s_bt_wr;
    g_audio_out.bt_playing    = 0U;
    g_audio_out.bt_ring_level = 0U;
    __enable_irq();
}

void AudioOut_ClearUsb(void)
{
    __disable_irq();
    s_usb_rd = s_usb_wr;
    g_audio_out.usb_playing    = 0U;
    g_audio_out.usb_ring_level = 0U;
    __enable_irq();
}

void AudioOut_PlayTone(AudioTone_t tone)
{
    const tone_note_t *seq = NULL;
    switch (tone) {
        case AUDIO_TONE_BT_CONNECT:     seq = s_seq_bt_conn;  break;
        case AUDIO_TONE_BT_DISCONNECT:  seq = s_seq_bt_disc;  break;
        case AUDIO_TONE_USB_CONNECT:    seq = s_seq_usb_conn; break;
        case AUDIO_TONE_USB_DISCONNECT: seq = s_seq_usb_disc; break;
        default: return;
    }

    __disable_irq();
    s_tone_seq              = seq;
    s_tone_idx              = 0U;
    s_tone_phase            = 0U;
    g_audio_out.tone_active = 1U;
    tone_load_note();
    s_amp_tail_ticks        = AMP_IDLE_TAIL_TICKS;
    __enable_irq();

    update_amp_pin(1U);
}

void AudioOut_WriteBtFrames(const int16_t *stereo_pcm, uint32_t num_frames)
{
    uint32_t wr = s_bt_wr;
    uint32_t rd = s_bt_rd;
    uint32_t free_frames = AUDIO_BT_RING_FRAMES - (wr - rd);

    if (num_frames > free_frames) {
        g_audio_out.bt_overruns++;
        num_frames = free_frames;
    }

    for (uint32_t i = 0U; i < num_frames; i++) {
        uint32_t idx = (wr & AUDIO_BT_RING_MASK) * 2U;
        s_bt_ring[idx]      = ((int32_t)stereo_pcm[i * 2U])      << 8;
        s_bt_ring[idx + 1U] = ((int32_t)stereo_pcm[i * 2U + 1U]) << 8;
        wr++;
    }

    s_bt_wr = wr;
    g_audio_out.bt_frames_written += num_frames;
}

void AudioOut_WriteUsbFrames24(const uint8_t *pcm24_packed, uint32_t num_frames)
{
    uint32_t wr = s_usb_wr;
    uint32_t rd = s_usb_rd;
    uint32_t free_frames = AUDIO_USB_RING_FRAMES - (wr - rd);

    if (num_frames > free_frames) {
        g_audio_out.usb_overruns++;
        num_frames = free_frames;
    }

    const uint8_t *p = pcm24_packed;
    for (uint32_t i = 0U; i < num_frames; i++) {
        int32_t left  = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
        if (left & 0x00800000L) {
            left |= (int32_t)0xFF000000UL;
        }
        int32_t right = (int32_t)((uint32_t)p[3] | ((uint32_t)p[4] << 8) | ((uint32_t)p[5] << 16));
        if (right & 0x00800000L) {
            right |= (int32_t)0xFF000000UL;
        }
        p += 6U;

        uint32_t idx = (wr & AUDIO_USB_RING_MASK) * 2U;
        s_usb_ring[idx]      = left;
        s_usb_ring[idx + 1U] = right;
        wr++;
    }

    s_usb_wr = wr;
    g_audio_out.usb_frames_written += num_frames;
}
