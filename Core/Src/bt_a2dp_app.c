/**
 * @file    bt_a2dp_app.c
 * @brief   STM32L476 BTstack port glue + A2DP Sink ("PlanarPair A2DP") for Vela IF310.
 */

#define BTSTACK_FILE__ "bt_a2dp_app.c"

#include <stdint.h>
#include <string.h>

/* Include STM32 HAL before BTstack to avoid UNUSED macro redefinition */
#include "stm32l4xx_hal.h"
#include "main.h"
#include "if310_test.h"
#include "audio_out.h"
#include "usb_audio.h"
#include "bt_link_key_flash.h"
#include "bt_a2dp_app.h"

#include "btstack_chipset_bcm.h"
#include "btstack_event.h"
#include "btstack_memory.h"
#include "btstack_resample.h"
#include "btstack_run_loop.h"
#include "btstack_run_loop_embedded.h"
#include "gap.h"
#include "hci.h"
#include "hci_cmd.h"
#include "l2cap.h"
#include "classic/a2dp_sink.h"
#include "classic/avdtp.h"
#include "classic/avdtp_sink.h"
#include "classic/avdtp_util.h"
#include "classic/btstack_link_key_db_memory.h"
#include "classic/btstack_sbc.h"
#include "classic/sdp_server.h"
#include "classic/sdp_util.h"
#include "aacdec.h"
#include "hal_cpu.h"
#include "hal_time_ms.h"
#include "hal_uart_dma.h"
#include "hci_transport.h"
#include "hci_transport_h4.h"

extern UART_HandleTypeDef huart3;

DMA_HandleTypeDef hdma_usart3_tx;
DMA_HandleTypeDef hdma_usart3_rx;

volatile BT_A2DP_Status_t g_bt_status;

/* ============================================================================
 * 1. BTstack Embedded HAL Glue (Time, CPU, USART3 IRQ H4 Transport)
 * ========================================================================= */

uint32_t hal_time_ms(void)
{
    return HAL_GetTick();
}

void hal_cpu_disable_irqs(void)
{
    __disable_irq();
}

void hal_cpu_enable_irqs(void)
{
    __enable_irq();
}

void hal_cpu_enable_irqs_and_sleep(void)
{
    __enable_irq();
    __WFI();
}

static void dummy_handler(void) {}

static void (*rx_done_handler)(void) = &dummy_handler;
static void (*tx_done_handler)(void) = &dummy_handler;

static void if310_configure_cts_pullup(void)
{
    GPIO_InitTypeDef cts_gpio = {0};
    cts_gpio.Pin       = IF310_UART_CTS_PIN;
    cts_gpio.Mode      = GPIO_MODE_AF_PP;
    cts_gpio.Pull      = GPIO_PULLUP;
    cts_gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    cts_gpio.Alternate = GPIO_AF7_USART3;
    HAL_GPIO_Init(IF310_UART_CTS_PORT, &cts_gpio);
}

static void if310_uart_flush_rx(void)
{
    uint32_t guard = 64U;
    while ((__HAL_UART_GET_FLAG(&huart3, UART_FLAG_RXNE) != RESET) && (guard > 0U)) {
        (void)huart3.Instance->RDR;
        guard--;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart3);
    __HAL_UART_CLEAR_FEFLAG(&huart3);
    __HAL_UART_CLEAR_NEFLAG(&huart3);
    __HAL_UART_CLEAR_PEFLAG(&huart3);
    __HAL_UART_FLUSH_DRREGISTER(&huart3);
    huart3.ErrorCode = HAL_UART_ERROR_NONE;
}

static void bluetooth_power_cycle(void)
{
    if310_configure_cts_pullup();

    /* Hold BT_DEV_WAKE LOW and cycle BT_REG_ON */
    HAL_GPIO_WritePin(IF310_DEV_WAKE_PORT, IF310_DEV_WAKE_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(IF310_REG_ON_PORT, IF310_REG_ON_PIN, GPIO_PIN_RESET);
    HAL_Delay(100U);

    HAL_GPIO_WritePin(IF310_REG_ON_PORT, IF310_REG_ON_PIN, GPIO_PIN_SET);

    /* Wait up to 1000 ms for IF310 to assert BT_UART_RTSn (PA6) LOW */
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < 1000U) {
        if (HAL_GPIO_ReadPin(IF310_UART_CTS_PORT, IF310_UART_CTS_PIN) == GPIO_PIN_RESET) {
            break;
        }
        HAL_Delay(5U);
    }
    HAL_Delay(50U);

    if310_uart_flush_rx();
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        g_bt_status.uart_tx_count++;
        (*tx_done_handler)();
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        g_bt_status.uart_rx_count++;
        (*rx_done_handler)();
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        g_bt_status.uart_err_count++;
        g_bt_status.last_uart_error = huart->ErrorCode;
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_PEFLAG(huart);
    }
}

static void if310_init_uart_dma(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* DMA1_Channel2, Request 2 = USART3_TX on STM32L476 */
    hdma_usart3_tx.Instance                 = DMA1_Channel2;
    hdma_usart3_tx.Init.Request             = DMA_REQUEST_2;
    hdma_usart3_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_usart3_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_usart3_tx.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_usart3_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart3_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart3_tx.Init.Mode                = DMA_NORMAL;
    hdma_usart3_tx.Init.Priority            = DMA_PRIORITY_MEDIUM;
    (void)HAL_DMA_Init(&hdma_usart3_tx);
    __HAL_LINKDMA(&huart3, hdmatx, hdma_usart3_tx);

    /* DMA1_Channel3, Request 2 = USART3_RX on STM32L476 */
    hdma_usart3_rx.Instance                 = DMA1_Channel3;
    hdma_usart3_rx.Init.Request             = DMA_REQUEST_2;
    hdma_usart3_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_usart3_rx.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_usart3_rx.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_usart3_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart3_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart3_rx.Init.Mode                = DMA_NORMAL;
    hdma_usart3_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    (void)HAL_DMA_Init(&hdma_usart3_rx);
    __HAL_LINKDMA(&huart3, hdmarx, hdma_usart3_rx);

    HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
    HAL_NVIC_SetPriority(DMA1_Channel3_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Channel3_IRQn);
    g_bt_status.uart_dma_enabled = 1U;
}

void hal_uart_dma_init(void)
{
    HAL_NVIC_SetPriority(USART3_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    if310_init_uart_dma();
    g_bt_status.current_baudrate = huart3.Init.BaudRate;
    bluetooth_power_cycle();
}

void hal_uart_dma_set_block_received(void (*the_block_handler)(void))
{
    rx_done_handler = (the_block_handler != NULL) ? the_block_handler : &dummy_handler;
}

void hal_uart_dma_set_block_sent(void (*the_block_handler)(void))
{
    tx_done_handler = (the_block_handler != NULL) ? the_block_handler : &dummy_handler;
}

void hal_uart_dma_set_csr_irq_handler(void (*the_irq_handler)(void))
{
    UNUSED(the_irq_handler);
}

void hal_uart_dma_set_sleep(uint8_t sleep)
{
    UNUSED(sleep);
}

int hal_uart_dma_set_baud(uint32_t baud)
{
    HAL_UART_Abort(&huart3);
    huart3.Init.BaudRate = baud;
    if (HAL_UART_Init(&huart3) != HAL_OK) {
        return -1;
    }
    if310_configure_cts_pullup();
    if310_uart_flush_rx();
    g_bt_status.current_baudrate = baud;
    return 0;
}

void hal_uart_dma_send_block(const uint8_t *data, uint16_t size)
{
    (void)HAL_UART_Transmit_DMA(&huart3, (uint8_t *)data, size);
}

void hal_uart_dma_receive_block(uint8_t *data, uint16_t size)
{
    (void)HAL_UART_Receive_DMA(&huart3, data, size);
}

/* ============================================================================
 * 2. A2DP Sink Application (SBC, 44.1 / 48 kHz Stereo, Auto-Accept SSP)
 * ========================================================================= */

/* Start at 115200 (verified ROM baud) for PatchRAM download, then 921600 for A2DP */
static const hci_transport_config_uart_t hci_uart_config = {
    HCI_TRANSPORT_CONFIG_UART,
    115200,
    921600,
    1,
    NULL,
    BTSTACK_UART_PARITY_OFF
};

static uint8_t sdp_a2dp_sink_service_buffer[150];
static uint8_t media_sbc_codec_configuration[4];
static uint8_t media_aac_codec_configuration[6];
static uint8_t s_seid_sbc = 0U;
static uint8_t s_seid_aac = 0U;

/* Mandatory A2DP MPEG-2/4 AAC-LC Sink capabilities:
 * Byte 0: MPEG-2 AAC LC (0x80) | MPEG-4 AAC LC (0x40) = 0xC0
 * Byte 1: 44.1 kHz (bit 0 = 0x01)
 * Byte 2: 48 kHz (bit 7 = 0x80) | 1 ch (0x08) | 2 ch (0x04) = 0x8C
 * Byte 3..5: VBR (0x80) | max bitrate 320000 bps (0x04E200)
 */
static const uint8_t media_aac_codec_capabilities[6] = {
    0xC0U, 0x01U, 0x8CU, 0x84U, 0xE2U, 0x00U
};

/* SBC capabilities: 44.1 & 48 kHz, Mono/Dual/Stereo/JointStereo, 4..16 blocks, 4/8 subbands, SNR/Loudness, bitpool 2..53 */
static const uint8_t media_sbc_codec_capabilities[] = {
    (AVDTP_SBC_44100 << 4) | (AVDTP_SBC_48000 << 4) |
        AVDTP_SBC_JOINT_STEREO | AVDTP_SBC_STEREO | AVDTP_SBC_DUAL_CHANNEL | AVDTP_SBC_MONO,
    (AVDTP_SBC_BLOCK_LENGTH_16 << 4) | (AVDTP_SBC_BLOCK_LENGTH_12 << 4) |
        (AVDTP_SBC_BLOCK_LENGTH_8 << 4) | (AVDTP_SBC_BLOCK_LENGTH_4 << 4) |
        (AVDTP_SBC_SUBBANDS_8 << 2) | (AVDTP_SBC_SUBBANDS_4 << 2) |
        AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS | AVDTP_SBC_ALLOCATION_METHOD_SNR,
    2,
    53
};

/* Cypress/Infineon Set_Transmit_Power VSC (0xFC26): uint16 handle, int8 power_dbm */
static const hci_cmd_t hci_ifx_set_tx_power_fc26 = {
    0xFC26U, "H1"
};

static btstack_packet_callback_registration_t hci_event_callback_registration;
static btstack_timer_source_t heartbeat_timer;
static btstack_timer_source_t sbc_decode_timer;

/* Helix AAC static memory pool (26 KB) + 1024-frame stereo PCM buffer (4 KB) in SRAM2 (30/32 KB) */
static uint32_t s_aac_pool[(26U * 1024U) / 4U] __attribute__((section(".sram2")));
static int16_t  s_aac_pcm_out[AAC_MAX_NSAMPS * 2U] __attribute__((section(".sram2")));
static uint8_t  s_aac_raw_buf[1536];
static HAACDecoder s_aac_dec = NULL;
static uint8_t  s_aac_params_set = 0U;

/* Static stubs for libhelix buffers.c (we exclusively use AACInitDecoderPre) */
void *helix_malloc(int size) { UNUSED(size); return NULL; }
void  helix_free(void *ptr)  { UNUSED(ptr); }

/* 8 KB compressed-SBC jitter buffer in SRAM1 (~200 ms max, 75 ms target) */
#define SBC_RING_SIZE           8192U
#define SBC_RING_MASK           (SBC_RING_SIZE - 1U)
#define SBC_PREBUF_BYTES        3072U   /* ~75 ms pre-buffer */
#define SBC_PCM_HIGH_WATER      2400U   /* ~50 ms in PCM ring */

static uint8_t  s_sbc_ring[SBC_RING_SIZE];
static uint32_t s_sbc_wr     = 0U;
static uint32_t s_sbc_rd     = 0U;
static uint8_t  s_sbc_primed = 0U;
static uint8_t  s_sbc_chunk[256];

/* ============================================================================
 * Minimal RFC 3016 / ISO 14496-3 LATM AudioMuxElement Parser (A2DP AAC-LC)
 * ========================================================================= */
typedef struct {
    const uint8_t *buf;
    uint32_t       total_bits;
    uint32_t       bit_pos;
} latm_bits_t;

static uint32_t latm_read_bits(latm_bits_t *b, uint8_t n)
{
    uint32_t val = 0U;
    while (n > 0U) {
        if (b->bit_pos >= b->total_bits) {
            b->bit_pos = b->total_bits + 1U;
            return 0U;
        }
        uint32_t byte_idx = b->bit_pos >> 3;
        uint8_t  bit_off  = (uint8_t)(7U - (b->bit_pos & 7U));
        val = (val << 1) | ((b->buf[byte_idx] >> bit_off) & 1U);
        b->bit_pos++;
        n--;
    }
    return val;
}

static uint32_t latm_get_value(latm_bits_t *b)
{
    uint8_t bytes_for_val = (uint8_t)latm_read_bits(b, 2U);
    uint32_t val = 0U;
    for (uint8_t i = 0U; i <= bytes_for_val; i++) {
        val = (val << 8) | latm_read_bits(b, 8U);
    }
    return val;
}

static uint8_t  s_latm_num_subframes = 1U;
static uint8_t  s_latm_frame_len_type = 0U;
static uint32_t s_latm_sample_rate = 44100U;
static uint8_t  s_latm_channels = 2U;

static const uint32_t s_aac_freq_table[16] = {
    96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
    16000, 12000, 11025, 8000, 7350, 0, 0, 0
};

static uint8_t latm_parse_asc(latm_bits_t *b)
{
    uint32_t aot = latm_read_bits(b, 5U);
    if (aot == 31U) {
        aot = 32U + latm_read_bits(b, 6U);
    }
    uint32_t sr_idx = latm_read_bits(b, 4U);
    if (sr_idx == 15U) {
        s_latm_sample_rate = latm_read_bits(b, 24U);
    } else if (s_aac_freq_table[sr_idx] != 0U) {
        s_latm_sample_rate = s_aac_freq_table[sr_idx];
    }
    uint32_t ch_cfg = latm_read_bits(b, 4U);
    if ((ch_cfg >= 1U) && (ch_cfg <= 2U)) {
        s_latm_channels = (uint8_t)ch_cfg;
    }
    /* GASpecificConfig for AAC-LC (AOT=2): frameLengthFlag(1), dependsOnCoreCoder(1), extFlag(1) */
    (void)latm_read_bits(b, 1U);
    if (latm_read_bits(b, 1U)) {
        (void)latm_read_bits(b, 14U);
    }
    (void)latm_read_bits(b, 1U);
    return (b->bit_pos <= b->total_bits) ? 1U : 0U;
}

static void aac_decoder_reset(void)
{
    s_aac_dec = AACInitDecoderPre((void *)s_aac_pool, (int)sizeof(s_aac_pool));
    s_aac_params_set     = 0U;
    s_latm_num_subframes = 1U;
    s_latm_frame_len_type = 0U;
    s_latm_sample_rate   = (g_bt_status.sample_rate_hz != 0U) ? g_bt_status.sample_rate_hz : 44100U;
    s_latm_channels      = (g_bt_status.num_channels != 0U) ? g_bt_status.num_channels : 2U;
}

static void handle_pcm_data(int16_t *data, int num_samples, int num_channels, int sample_rate, void *context);

static void aac_decode_latm_packet(const uint8_t *payload, uint16_t len)
{
    if ((s_aac_dec == NULL) || (len < 4U)) {
        return;
    }

    latm_bits_t b = { payload, (uint32_t)len * 8U, 0U };
    uint32_t use_same_mux = latm_read_bits(&b, 1U);
    if (use_same_mux == 0U) {
        uint32_t ver  = latm_read_bits(&b, 1U);
        uint32_t verA = (ver == 1U) ? latm_read_bits(&b, 1U) : 0U;
        if (verA != 0U) {
            g_bt_status.aac_errors++;
            return;
        }
        if (ver == 1U) {
            (void)latm_get_value(&b); /* taraBufferFullness */
        }
        (void)latm_read_bits(&b, 1U); /* allStreamsSameTimeFraming */
        s_latm_num_subframes = (uint8_t)(latm_read_bits(&b, 6U) + 1U);
        uint32_t num_prog  = latm_read_bits(&b, 4U);
        uint32_t num_layer = latm_read_bits(&b, 3U);
        if ((num_prog != 0U) || (num_layer != 0U)) {
            g_bt_status.aac_errors++;
            return;
        }
        if (ver == 0U) {
            if (!latm_parse_asc(&b)) {
                g_bt_status.aac_errors++;
                return;
            }
        } else {
            uint32_t asc_len = latm_get_value(&b);
            uint32_t start   = b.bit_pos;
            (void)latm_parse_asc(&b);
            uint32_t consumed = b.bit_pos - start;
            if (asc_len > consumed) {
                b.bit_pos += (asc_len - consumed);
            }
        }
        s_latm_frame_len_type = (uint8_t)latm_read_bits(&b, 3U);
        if (s_latm_frame_len_type == 0U) {
            (void)latm_read_bits(&b, 8U); /* latmBufferFullness */
        } else if (s_latm_frame_len_type == 1U) {
            (void)latm_read_bits(&b, 9U);
        } else if ((s_latm_frame_len_type >= 3U) && (s_latm_frame_len_type <= 5U)) {
            (void)latm_read_bits(&b, 6U);
        } else if ((s_latm_frame_len_type == 6U) || (s_latm_frame_len_type == 7U)) {
            (void)latm_read_bits(&b, 1U);
        }
        if (latm_read_bits(&b, 1U)) { /* otherDataPresent */
            if (ver == 1U) {
                (void)latm_get_value(&b);
            } else {
                uint32_t esc;
                do {
                    esc = latm_read_bits(&b, 1U);
                    (void)latm_read_bits(&b, 8U);
                } while (esc && (b.bit_pos < b.total_bits));
            }
        }
        if (latm_read_bits(&b, 1U)) { /* crcCheckPresent */
            (void)latm_read_bits(&b, 8U);
        }
    }

    if (!s_aac_params_set) {
        AACFrameInfo info;
        memset(&info, 0, sizeof(info));
        info.nChans       = (int)s_latm_channels;
        info.sampRateCore = (int)s_latm_sample_rate;
        info.profile      = AAC_PROFILE_LC;
        (void)AACSetRawBlockParams(s_aac_dec, 0, &info);
        s_aac_params_set = 1U;
    }

    for (uint8_t sf = 0U; sf < s_latm_num_subframes; sf++) {
        uint32_t pay_len = 0U;
        if (s_latm_frame_len_type == 0U) {
            uint32_t tmp;
            do {
                tmp = latm_read_bits(&b, 8U);
                pay_len += tmp;
            } while ((tmp == 255U) && (b.bit_pos < b.total_bits));
        }
        if ((pay_len == 0U) || (pay_len > sizeof(s_aac_raw_buf)) ||
            ((b.bit_pos + pay_len * 8U) > b.total_bits)) {
            g_bt_status.aac_errors++;
            return;
        }
        for (uint32_t i = 0U; i < pay_len; i++) {
            s_aac_raw_buf[i] = (uint8_t)latm_read_bits(&b, 8U);
        }

        unsigned char *in_ptr = s_aac_raw_buf;
        int bytes_left = (int)pay_len;
        int err = AACDecode(s_aac_dec, &in_ptr, &bytes_left, s_aac_pcm_out);
        if (err != ERR_AAC_NONE) {
            g_bt_status.aac_errors++;
            g_bt_status.last_aac_err = (int16_t)err;
            return;
        }

        AACFrameInfo fi;
        AACGetLastFrameInfo(s_aac_dec, &fi);
        g_bt_status.aac_frames_ok++;

        int total_frames = (fi.nChans > 0) ? (fi.outputSamps / fi.nChans) : 0;
        int sr = (fi.sampRateOut > 0) ? fi.sampRateOut : (int)s_latm_sample_rate;
        /* Feed decoded 1024-frame block in 128-frame chunks through the resampler */
        int off = 0;
        while (off < total_frames) {
            int chunk = total_frames - off;
            if (chunk > 128) {
                chunk = 128;
            }
            handle_pcm_data(&s_aac_pcm_out[off * fi.nChans], chunk, fi.nChans, sr, NULL);
            off += chunk;
        }
    }
}

/* SBC decoder + 44.1->48 kHz resampler state */
static btstack_sbc_decoder_state_t sbc_decoder_state;
static btstack_resample_t          audio_resampler;
static uint32_t                    resampler_src_rate = 0U;
static int16_t                     stereo_tmp_buf[128U * 2U];
static int16_t                     resample_out_buf[160U * 2U];

static inline uint32_t sbc_ring_avail(void)
{
    return (s_sbc_wr - s_sbc_rd);
}

static void sbc_ring_clear(void)
{
    s_sbc_rd     = s_sbc_wr;
    s_sbc_primed = 0U;
    g_bt_status.sbc_buf_bytes = 0U;
}

static void sbc_ring_write(const uint8_t *data, uint32_t len)
{
    uint32_t free_bytes = SBC_RING_SIZE - (s_sbc_wr - s_sbc_rd);
    if (len > free_bytes) {
        g_bt_status.sbc_buf_overruns++;
        /* Drop oldest data to make room for newest packet */
        uint32_t drop = len - free_bytes;
        s_sbc_rd += drop;
    }
    uint32_t wr = s_sbc_wr;
    for (uint32_t i = 0U; i < len; i++) {
        s_sbc_ring[wr & SBC_RING_MASK] = data[i];
        wr++;
    }
    s_sbc_wr = wr;
    g_bt_status.sbc_buf_bytes = (uint16_t)sbc_ring_avail();
}

static void handle_pcm_data(int16_t *data, int num_samples, int num_channels, int sample_rate, void *context)
{
    UNUSED(context);

    if (AudioOut_GetSource() != AUDIO_SRC_BT) {
        return;
    }

    if ((num_samples <= 0) || (num_samples > 128)) {
        return;
    }

    const int16_t *stereo_in = data;
    if (num_channels == 1) {
        for (int i = 0; i < num_samples; i++) {
            stereo_tmp_buf[i * 2]     = data[i];
            stereo_tmp_buf[i * 2 + 1] = data[i];
        }
        stereo_in = stereo_tmp_buf;
    }

    /* Resample (44.1 -> 48 kHz or 48 -> 48 kHz) with gentle drift tracking centered
     * on SBC_PREBUF_BYTES (~300 ms in SRAM2) so clock mismatch never empties/overflows. */
    if ((uint32_t)sample_rate != resampler_src_rate) {
        resampler_src_rate = (uint32_t)sample_rate;
        btstack_resample_init(&audio_resampler, 2);
    }

    uint32_t base_factor = (uint32_t)(((uint64_t)sample_rate << 16) / 48000U);
    int32_t  adj = 0;
    if (g_bt_status.active_codec == 2U) {
        /* AAC: track PCM ring level around AUDIO_BT_TARGET_FRAMES (~53 ms) */
        int32_t level_err = (int32_t)AudioOut_GetRingLevel() - (int32_t)AUDIO_BT_TARGET_FRAMES;
        adj = level_err / 16;
    } else {
        /* SBC: track SBC ring level around SBC_PREBUF_BYTES (~75 ms) */
        int32_t level_err = (int32_t)sbc_ring_avail() - (int32_t)SBC_PREBUF_BYTES;
        adj = level_err / 64;
    }
    if (adj > 100)  { adj = 100; }
    if (adj < -100) { adj = -100; }
    btstack_resample_set_factor(&audio_resampler, (uint32_t)((int32_t)base_factor + adj));

    uint16_t out_frames = btstack_resample_block(&audio_resampler, stereo_in, (uint32_t)num_samples, resample_out_buf);
    AudioOut_WriteFrames(resample_out_buf, out_frames);
    g_bt_status.pcm_frames_decoded += out_frames;
}

static void sbc_decode_pump(void)
{
    if (!g_bt_status.streaming || (AudioOut_GetSource() != AUDIO_SRC_BT)) {
        return;
    }

    uint32_t avail = sbc_ring_avail();
    g_bt_status.sbc_buf_bytes = (uint16_t)avail;

    if (!s_sbc_primed) {
        if (avail < SBC_PREBUF_BYTES) {
            return;
        }
        s_sbc_primed = 1U;
    }

    /* Keep AudioOut PCM ring topped up to ~58 ms by decoding SBC chunks from SRAM2 */
    uint32_t loops = 0U;
    while ((AudioOut_GetRingLevel() < SBC_PCM_HIGH_WATER) && (loops < 8U)) {
        avail = sbc_ring_avail();
        if (avail == 0U) {
            g_bt_status.sbc_buf_underruns++;
            s_sbc_primed = 0U;
            break;
        }
        uint32_t n = (avail > sizeof(s_sbc_chunk)) ? sizeof(s_sbc_chunk) : avail;
        uint32_t rd = s_sbc_rd;
        for (uint32_t i = 0U; i < n; i++) {
            s_sbc_chunk[i] = s_sbc_ring[rd & SBC_RING_MASK];
            rd++;
        }
        s_sbc_rd = rd;
        btstack_sbc_decoder_process_data(&sbc_decoder_state, 0, s_sbc_chunk, (int)n);
        loops++;
    }

    g_bt_status.sbc_buf_bytes = (uint16_t)sbc_ring_avail();
}

static void sbc_decode_timer_handler(btstack_timer_source_t *ts)
{
    sbc_decode_pump();
    btstack_run_loop_set_timer(ts, 5U);
    btstack_run_loop_add_timer(ts);
}

static AudioSource_t s_last_seen_source = AUDIO_SRC_BT;
static uint8_t s_tx_pwr_stage  = 0U; /* 0=pending inquiry pwr, 1=done */
static uint8_t s_acl_rf_stage  = 0U; /* 0=pkt_type, 1=fc26, 2=fda5, 3=read_cur, 4=read_max, 5=rssi */
static uint8_t s_last_pwr_type = 0U;

static void heartbeat_handler(btstack_timer_source_t *ts)
{
    g_bt_status.heartbeat++;

    /* Optimize RF link: disable fragile 3 Mbps 8-DPSK (3-DHx), try +10 dBm VSCs, poll RSSI */
    if (g_bt_status.patchram_done && hci_can_send_command_packet_now()) {
        if (s_tx_pwr_stage == 0U) {
            s_tx_pwr_stage = 1U;
            hci_send_cmd(&hci_write_inquiry_transmit_power_level, 10);
        } else if (g_bt_status.acl_handle != HCI_CON_HANDLE_INVALID) {
            if (s_acl_rf_stage == 0U) {
                /* Force robust 2 Mbps DQPSK + 1 Mbps GFSK (+6..10 dB better SNR than 3-DHx) */
                s_acl_rf_stage = 1U;
                hci_send_cmd(&hci_change_connection_packet_type,
                             g_bt_status.acl_handle, hci_usable_acl_packet_types());
            } else if (s_acl_rf_stage == 1U) {
                s_acl_rf_stage = 2U;
                hci_send_cmd(&hci_ifx_set_tx_power_fc26, g_bt_status.acl_handle, 10);
            } else if (s_acl_rf_stage == 2U) {
                s_acl_rf_stage = 3U;
                hci_send_cmd(&hci_bcm_set_tx_pwr, 0U, 10U, g_bt_status.acl_handle);
            } else if (s_acl_rf_stage == 3U) {
                s_acl_rf_stage = 4U;
                s_last_pwr_type = 0U;
                hci_send_cmd(&hci_read_transmit_power_level, g_bt_status.acl_handle, 0U);
            } else if (s_acl_rf_stage == 4U) {
                s_acl_rf_stage = 5U;
                s_last_pwr_type = 1U;
                hci_send_cmd(&hci_read_transmit_power_level, g_bt_status.acl_handle, 1U);
            } else if ((g_bt_status.heartbeat % 5U) == 0U) {
                hci_send_cmd(&hci_read_rssi, g_bt_status.acl_handle);
            }
        }
    }

    /* If USB-C just disconnected and handed AudioOut back to BT, restore amp state */
    AudioSource_t cur_src = AudioOut_GetSource();
    if ((s_last_seen_source == AUDIO_SRC_USB) && (cur_src == AUDIO_SRC_BT)) {
        if (g_bt_status.streaming) {
            sbc_ring_clear();
            AudioOut_Clear();
            resampler_src_rate = 0U;
            btstack_sbc_decoder_init(&sbc_decoder_state, SBC_MODE_STANDARD, &handle_pcm_data, NULL);
            AudioOut_SetAmpEnable(1U);
        } else {
            AudioOut_SetAmpEnable(0U);
        }
    }
    s_last_seen_source = cur_src;

    btstack_run_loop_set_timer(ts, 100U);
    btstack_run_loop_add_timer(ts);
}

static void hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    UNUSED(channel);
    UNUSED(size);

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE: {
            uint8_t st = btstack_event_state_get_state(packet);
            g_bt_status.hci_state = st;
            if (st == HCI_STATE_REQUIRE_POWER_CYCLE) {
                /* Power cycle already performed in hal_uart_dma_init() with CTS LOW */
                hci_power_control(HCI_POWER_CYCLE_COMPLETED);
            } else if (st == HCI_STATE_WORKING) {
                bd_addr_t local_addr;
                gap_local_bd_addr(local_addr);
                memcpy((void *)g_bt_status.local_bd_addr, local_addr, 6U);
                g_bt_status.patchram_done = 1U;
            }
            break;
        }
        case HCI_EVENT_CONNECTION_COMPLETE:
            if (hci_event_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
                g_bt_status.acl_handle = hci_event_connection_complete_get_connection_handle(packet);
                s_acl_rf_stage = 0U;
            }
            break;
        case HCI_EVENT_DISCONNECTION_COMPLETE:
            if (hci_event_disconnection_complete_get_connection_handle(packet) == g_bt_status.acl_handle) {
                g_bt_status.acl_handle = HCI_CON_HANDLE_INVALID;
                g_bt_status.rssi_dbm   = 0;
            }
            break;
        case HCI_EVENT_COMMAND_STATUS: {
            uint16_t opcode = hci_event_command_status_get_command_opcode(packet);
            if (opcode == HCI_OPCODE_HCI_CHANGE_CONNECTION_PACKET_TYPE) {
                g_bt_status.pkt_type_status = hci_event_command_status_get_status(packet);
            }
            break;
        }
        case HCI_EVENT_COMMAND_COMPLETE: {
            uint16_t opcode = hci_event_command_complete_get_command_opcode(packet);
            const uint8_t *ret = hci_event_command_complete_get_return_parameters(packet);
            if (opcode == 0xFC26U) {
                g_bt_status.tx_pwr_fc26_status = ret[0];
            } else if (opcode == HCI_OPCODE_HCI_BCM_SET_TX_PWR) {
                g_bt_status.tx_pwr_fda5_status = ret[0];
            } else if ((opcode == HCI_OPCODE_HCI_READ_TRANSMIT_POWER_LEVEL) && (ret[0] == 0U)) {
                int8_t pwr = (int8_t)ret[3];
                if (s_last_pwr_type == 0U) {
                    g_bt_status.tx_power_cur_dbm = pwr;
                } else {
                    g_bt_status.tx_power_max_dbm = pwr;
                }
            } else if ((opcode == HCI_OPCODE_HCI_READ_RSSI) && (ret[0] == 0U)) {
                g_bt_status.rssi_dbm = (int8_t)ret[3];
            }
            break;
        }
        case HCI_EVENT_PIN_CODE_REQUEST: {
            bd_addr_t addr;
            hci_event_pin_code_request_get_bd_addr(packet, addr);
            gap_pin_code_response(addr, "0000");
            break;
        }
        case HCI_EVENT_USER_CONFIRMATION_REQUEST: {
            bd_addr_t addr;
            hci_event_user_confirmation_request_get_bd_addr(packet, addr);
            gap_ssp_confirmation_response(addr);
            break;
        }
        default:
            break;
    }
}

static void a2dp_sink_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    UNUSED(channel);
    UNUSED(size);

    if ((packet_type != HCI_EVENT_PACKET) || (hci_event_packet_get_type(packet) != HCI_EVENT_A2DP_META)) {
        return;
    }

    switch (hci_event_a2dp_meta_get_subevent_code(packet)) {
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED: {
            uint8_t status = a2dp_subevent_signaling_connection_established_get_status(packet);
            if (status == ERROR_CODE_SUCCESS) {
                bd_addr_t peer;
                a2dp_subevent_signaling_connection_established_get_bd_addr(packet, peer);
                memcpy((void *)g_bt_status.peer_bd_addr, peer, 6U);
                g_bt_status.a2dp_cid  = a2dp_subevent_signaling_connection_established_get_a2dp_cid(packet);
                g_bt_status.connected = 1U;
            }
            break;
        }
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: {
            g_bt_status.active_codec    = 1U;
            g_bt_status.sample_rate_hz  = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(packet);
            g_bt_status.num_channels    = a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(packet);
            g_bt_status.sbc_bitpool_min = a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(packet);
            g_bt_status.sbc_bitpool_max = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(packet);
            break;
        }
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_MPEG_AAC_CONFIGURATION: {
            g_bt_status.active_codec   = 2U;
            g_bt_status.sample_rate_hz = a2dp_subevent_signaling_media_codec_mpeg_aac_configuration_get_sampling_frequency(packet);
            g_bt_status.num_channels   = a2dp_subevent_signaling_media_codec_mpeg_aac_configuration_get_num_channels(packet);
            g_bt_status.aac_bitrate    = a2dp_subevent_signaling_media_codec_mpeg_aac_configuration_get_bit_rate(packet);
            break;
        }
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            if (a2dp_subevent_stream_established_get_status(packet) == ERROR_CODE_SUCCESS) {
                g_bt_status.local_seid = a2dp_subevent_stream_established_get_local_seid(packet);
                if (g_bt_status.local_seid == s_seid_aac) {
                    g_bt_status.active_codec = 2U;
                } else if (g_bt_status.local_seid == s_seid_sbc) {
                    g_bt_status.active_codec = 1U;
                }
            }
            break;
        case A2DP_SUBEVENT_STREAM_STARTED:
            g_bt_status.streaming = 1U;
            sbc_ring_clear();
            resampler_src_rate = 0U;
            if (g_bt_status.active_codec == 2U) {
                aac_decoder_reset();
            } else {
                btstack_sbc_decoder_init(&sbc_decoder_state, SBC_MODE_STANDARD, &handle_pcm_data, NULL);
            }
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_Clear();
                AudioOut_SetAmpEnable(1U);
            }
            break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:
            g_bt_status.streaming = 0U;
            sbc_ring_clear();
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_SetAmpEnable(0U);
                AudioOut_Clear();
            }
            break;
        case A2DP_SUBEVENT_STREAM_RELEASED:
            g_bt_status.streaming = 0U;
            sbc_ring_clear();
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_SetAmpEnable(0U);
                AudioOut_Clear();
            }
            break;
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
            g_bt_status.connected = 0U;
            g_bt_status.streaming = 0U;
            g_bt_status.a2dp_cid  = 0U;
            sbc_ring_clear();
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_SetAmpEnable(0U);
                AudioOut_Clear();
            }
            break;
        default:
            break;
    }
}

static void a2dp_sink_media_handler(uint8_t local_seid, uint8_t *packet, uint16_t size)
{
    UNUSED(local_seid);

    g_bt_status.media_packets_rx++;
    g_bt_status.media_bytes_rx += size;

    /* Yield audio output cleanly while USB-C host is connected */
    if (AudioOut_GetSource() != AUDIO_SRC_BT) {
        return;
    }

    /* Parse RTP header (12 bytes + CSRC + optional extension) + 1-byte SBC payload header */
    if (size < 14U) {
        return;
    }
    uint16_t pos = 12U + (uint16_t)((packet[0] & 0x0FU) * 4U);
    if ((packet[0] & 0x10U) != 0U) { /* RTP header extension */
        if ((pos + 4U) > size) {
            return;
        }
        uint16_t ext_words = (uint16_t)(((uint16_t)packet[pos + 2U] << 8) | packet[pos + 3U]);
        pos += (uint16_t)(4U + ext_words * 4U);
    }
    uint16_t end = size;
    if ((packet[0] & 0x20U) != 0U) { /* RTP padding */
        uint8_t pad = packet[size - 1U];
        if (pad < end) {
            end -= pad;
        }
    }
    if (local_seid == s_seid_aac) {
        if (pos < end) {
            aac_decode_latm_packet(&packet[pos], (uint16_t)(end - pos));
        }
        return;
    }

    pos += 1U; /* Skip 1-byte A2DP SBC media payload header */
    if (pos >= end) {
        return;
    }

    /* Buffer raw compressed SBC frames into SBC jitter ring */
    sbc_ring_write(&packet[pos], (uint32_t)(end - pos));
    sbc_decode_pump();
}

void BT_A2DP_Run(void)
{
    /* Keep SWD debug clock active during __WFI() so live SWD/HotPlug reads always work */
    HAL_DBGMCU_EnableDBGSleepMode();

    memset((void *)&g_bt_status, 0, sizeof(g_bt_status));
    g_bt_status.acl_handle         = HCI_CON_HANDLE_INVALID;
    g_bt_status.pkt_type_status    = 0xFFU;
    g_bt_status.tx_pwr_fc26_status = 0xFFU;
    g_bt_status.tx_pwr_fda5_status = 0xFFU;
    s_tx_pwr_stage                 = 0U;
    s_acl_rf_stage                 = 0U;
    sbc_ring_clear();

    /* 0. Initialize 24-bit/48 kHz MAX98357A SAI2_A DMA + background USB-C UAC1 DAC.
     *    Default source is Bluetooth; USB-C automatically takes over on connect and
     *    hands back to Bluetooth on disconnect. */
    (void)AudioOut_Init();
    AudioOut_SetSource(AUDIO_SRC_BT);
    s_last_seen_source = AUDIO_SRC_BT;
    USBAudio_Init();

    /* 1. Initialize BTstack core & embedded run loop */
    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_embedded_get_instance());

    /* 2. Initialize HCI H4 transport + Infineon CYW55310 AIROC Download Mode */
    hci_init(hci_transport_h4_instance(btstack_uart_block_embedded_instance()), (void *)&hci_uart_config);
    hci_set_chipset(btstack_chipset_bcm_instance());
    hci_set_airoc_download_mode(true);
    hci_set_link_key_db(bt_link_key_flash_instance());
    /* Disable fragile 3 Mbps 8-DPSK (3-DHx); keep robust 2 Mbps DQPSK + 1 Mbps GFSK */
    hci_enable_acl_packet_types(ACL_PACKET_TYPES_BR | ACL_PACKET_TYPES_EDR2);

    /* 3. Register HCI event handler */
    hci_event_callback_registration.callback = &hci_packet_handler;
    hci_add_event_handler(&hci_event_callback_registration);

    /* 4. Initialize L2CAP, SDP, and A2DP Sink (AAC-LC preferred + SBC fallback) */
    l2cap_init();
    sdp_init();

    a2dp_sink_init();
    a2dp_sink_register_packet_handler(&a2dp_sink_packet_handler);
    a2dp_sink_register_media_handler(&a2dp_sink_media_handler);

    avdtp_stream_endpoint_t *aac_seid = a2dp_sink_create_stream_endpoint(
        AVDTP_AUDIO, AVDTP_CODEC_MPEG_2_4_AAC,
        media_aac_codec_capabilities, sizeof(media_aac_codec_capabilities),
        media_aac_codec_configuration, sizeof(media_aac_codec_configuration));
    if (aac_seid != NULL) {
        s_seid_aac = avdtp_local_seid(aac_seid);
    }

    avdtp_stream_endpoint_t *sbc_seid = a2dp_sink_create_stream_endpoint(
        AVDTP_AUDIO, AVDTP_CODEC_SBC,
        media_sbc_codec_capabilities, sizeof(media_sbc_codec_capabilities),
        media_sbc_codec_configuration, sizeof(media_sbc_codec_configuration));
    if (sbc_seid != NULL) {
        s_seid_sbc = avdtp_local_seid(sbc_seid);
        g_bt_status.local_seid = s_seid_sbc;
    }

    memset(sdp_a2dp_sink_service_buffer, 0, sizeof(sdp_a2dp_sink_service_buffer));
    a2dp_sink_create_sdp_record(sdp_a2dp_sink_service_buffer, sdp_create_service_record_handle(),
                                AVDTP_SINK_FEATURE_MASK_HEADPHONE, "PlanarPair", NULL);
    sdp_register_service(sdp_a2dp_sink_service_buffer);

    /* 5. Make device discoverable & connectable as Headphones */
    gap_set_local_name("PlanarPair");
    gap_set_class_of_device(0x200418U); /* Audio / Rendering / Headphones */
    gap_discoverable_control(1U);
    gap_connectable_control(1U);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_DISPLAY_YES_NO);

    /* 6. Start 100 ms RF/heartbeat timer + 5 ms SRAM2 SBC decode pump timer */
    btstack_run_loop_set_timer_handler(&heartbeat_timer, &heartbeat_handler);
    btstack_run_loop_set_timer(&heartbeat_timer, 100U);
    btstack_run_loop_add_timer(&heartbeat_timer);

    btstack_run_loop_set_timer_handler(&sbc_decode_timer, &sbc_decode_timer_handler);
    btstack_run_loop_set_timer(&sbc_decode_timer, 5U);
    btstack_run_loop_add_timer(&sbc_decode_timer);

    /* 7. Power on Bluetooth (downloads PatchRAM and brings up A2DP Sink) */
    hci_power_control(HCI_POWER_ON);

    /* 8. Enter BTstack embedded event loop */
    btstack_run_loop_execute();
}
