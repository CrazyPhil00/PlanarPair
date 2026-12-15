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
#include "bt_a2dp_app.h"

#include "btstack_chipset_bcm.h"
#include "btstack_event.h"
#include "btstack_memory.h"
#include "btstack_resample.h"
#include "btstack_run_loop.h"
#include "btstack_run_loop_embedded.h"
#include "gap.h"
#include "hci.h"
#include "l2cap.h"
#include "classic/a2dp_sink.h"
#include "classic/avdtp.h"
#include "classic/avdtp_sink.h"
#include "classic/avdtp_util.h"
#include "classic/btstack_link_key_db_memory.h"
#include "classic/btstack_sbc.h"
#include "classic/sdp_server.h"
#include "classic/sdp_util.h"
#include "hal_cpu.h"
#include "hal_time_ms.h"
#include "hal_uart_dma.h"
#include "hci_transport.h"
#include "hci_transport_h4.h"

extern UART_HandleTypeDef huart3;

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

void hal_uart_dma_init(void)
{
    HAL_NVIC_SetPriority(USART3_IRQn, 1U, 0U);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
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
    (void)HAL_UART_Transmit_IT(&huart3, (uint8_t *)data, size);
}

void hal_uart_dma_receive_block(uint8_t *data, uint16_t size)
{
    (void)HAL_UART_Receive_IT(&huart3, data, size);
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

static btstack_packet_callback_registration_t hci_event_callback_registration;
static btstack_timer_source_t heartbeat_timer;

/* SBC decoder + 44.1->48 kHz resampler state */
static btstack_sbc_decoder_state_t sbc_decoder_state;
static btstack_resample_t          audio_resampler;
static uint32_t                    resampler_src_rate = 0U;
static int16_t                     stereo_tmp_buf[128U * 2U];
static int16_t                     resample_out_buf[160U * 2U];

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

    /* Resample (44.1 -> 48 kHz or 48 -> 48 kHz) with gentle ring-level drift tracking
     * around AUDIO_BT_TARGET_FRAMES (~53 ms cushion) so clock mismatch never underruns. */
    if ((uint32_t)sample_rate != resampler_src_rate) {
        resampler_src_rate = (uint32_t)sample_rate;
        btstack_resample_init(&audio_resampler, 2);
    }

    uint32_t base_factor = (uint32_t)(((uint64_t)sample_rate << 16) / 48000U);
    int32_t  level_err   = (int32_t)AudioOut_GetRingLevel() - (int32_t)AUDIO_BT_TARGET_FRAMES;
    /* If buffer > target, speed up input step slightly (fewer output samples); clamp +/-0.15% (+/-100) */
    int32_t  adj = level_err / 16;
    if (adj > 100)  { adj = 100; }
    if (adj < -100) { adj = -100; }
    btstack_resample_set_factor(&audio_resampler, (uint32_t)((int32_t)base_factor + adj));

    uint16_t out_frames = btstack_resample_block(&audio_resampler, stereo_in, (uint32_t)num_samples, resample_out_buf);
    AudioOut_WriteFrames(resample_out_buf, out_frames);
    g_bt_status.pcm_frames_decoded += out_frames;
}

static AudioSource_t s_last_seen_source = AUDIO_SRC_BT;

static void heartbeat_handler(btstack_timer_source_t *ts)
{
    g_bt_status.heartbeat++;

    /* If USB-C just disconnected and handed AudioOut back to BT, restore amp state */
    AudioSource_t cur_src = AudioOut_GetSource();
    if ((s_last_seen_source == AUDIO_SRC_USB) && (cur_src == AUDIO_SRC_BT)) {
        if (g_bt_status.streaming) {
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
            g_bt_status.sample_rate_hz  = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(packet);
            g_bt_status.num_channels    = a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(packet);
            g_bt_status.sbc_bitpool_min = a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(packet);
            g_bt_status.sbc_bitpool_max = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(packet);
            break;
        }
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            if (a2dp_subevent_stream_established_get_status(packet) == ERROR_CODE_SUCCESS) {
                g_bt_status.local_seid = a2dp_subevent_stream_established_get_local_seid(packet);
            }
            break;
        case A2DP_SUBEVENT_STREAM_STARTED:
            g_bt_status.streaming = 1U;
            resampler_src_rate = 0U;
            btstack_sbc_decoder_init(&sbc_decoder_state, SBC_MODE_STANDARD, &handle_pcm_data, NULL);
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_Clear();
                AudioOut_SetAmpEnable(1U);
            }
            break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:
            g_bt_status.streaming = 0U;
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_SetAmpEnable(0U);
                AudioOut_Clear();
            }
            break;
        case A2DP_SUBEVENT_STREAM_RELEASED:
            g_bt_status.streaming = 0U;
            if (AudioOut_GetSource() == AUDIO_SRC_BT) {
                AudioOut_SetAmpEnable(0U);
                AudioOut_Clear();
            }
            break;
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
            g_bt_status.connected = 0U;
            g_bt_status.streaming = 0U;
            g_bt_status.a2dp_cid  = 0U;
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
    pos += 1U; /* Skip 1-byte A2DP SBC media payload header */
    if (pos >= end) {
        return;
    }

    btstack_sbc_decoder_process_data(&sbc_decoder_state, 0, &packet[pos], (int)(end - pos));
}

void BT_A2DP_Run(void)
{
    memset((void *)&g_bt_status, 0, sizeof(g_bt_status));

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
    hci_set_link_key_db(btstack_link_key_db_memory_instance());

    /* 3. Register HCI event handler */
    hci_event_callback_registration.callback = &hci_packet_handler;
    hci_add_event_handler(&hci_event_callback_registration);

    /* 4. Initialize L2CAP, SDP, and A2DP Sink */
    l2cap_init();
    sdp_init();

    a2dp_sink_init();
    a2dp_sink_register_packet_handler(&a2dp_sink_packet_handler);
    a2dp_sink_register_media_handler(&a2dp_sink_media_handler);

    avdtp_stream_endpoint_t *local_seid = a2dp_sink_create_stream_endpoint(
        AVDTP_AUDIO, AVDTP_CODEC_SBC,
        media_sbc_codec_capabilities, sizeof(media_sbc_codec_capabilities),
        media_sbc_codec_configuration, sizeof(media_sbc_codec_configuration));
    if (local_seid != NULL) {
        g_bt_status.local_seid = avdtp_local_seid(local_seid);
    }

    memset(sdp_a2dp_sink_service_buffer, 0, sizeof(sdp_a2dp_sink_service_buffer));
    a2dp_sink_create_sdp_record(sdp_a2dp_sink_service_buffer, sdp_create_service_record_handle(),
                                AVDTP_SINK_FEATURE_MASK_HEADPHONE, "PlanarPair A2DP", NULL);
    sdp_register_service(sdp_a2dp_sink_service_buffer);

    /* 5. Make device discoverable & connectable as Headphones */
    gap_set_local_name("PlanarPair A2DP");
    gap_set_class_of_device(0x200418U); /* Audio / Rendering / Headphones */
    gap_discoverable_control(1U);
    gap_connectable_control(1U);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_DISPLAY_YES_NO);

    /* 6. Start 500 ms heartbeat timer so SWD Live Watch confirms run loop is alive */
    btstack_run_loop_set_timer_handler(&heartbeat_timer, &heartbeat_handler);
    btstack_run_loop_set_timer(&heartbeat_timer, 500U);
    btstack_run_loop_add_timer(&heartbeat_timer);

    /* 7. Power on Bluetooth (downloads PatchRAM and brings up A2DP Sink) */
    hci_power_control(HCI_POWER_ON);

    /* 8. Enter BTstack embedded event loop */
    btstack_run_loop_execute();
}
