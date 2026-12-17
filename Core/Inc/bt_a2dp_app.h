/**
 * @file    bt_a2dp_app.h
 * @brief   Minimal BlueKitchen BTstack A2DP Sink bring-up for STM32L476 + Vela IF310.
 */

#ifndef BT_A2DP_APP_H
#define BT_A2DP_APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32l4xx_hal.h"

extern DMA_HandleTypeDef hdma_usart3_tx;
extern DMA_HandleTypeDef hdma_usart3_rx;

typedef struct {
    /* BTstack / IF310 bring-up state */
    uint8_t  hci_state;          /* 0=OFF, 1=INIT, 2=WORKING, 3=HALTING, 4=SLEEPING, ... */
    uint8_t  patchram_done;      /* 1 once PatchRAM booted and HCI_STATE_WORKING reached */
    uint8_t  local_bd_addr[6];   /* Local Bluetooth MAC address */
    uint32_t current_baudrate;   /* Active USART3 baudrate */
    uint8_t  uart_dma_enabled;   /* 1 when USART3 TX/RX uses DMA1 Ch2/Ch3 */

    /* RF TX power & link quality (live in SWD Watch) */
    uint8_t  pkt_type_status;    /* 0x00 = switched ACL link off fragile 3-DHx onto 2-DHx/1M BR */
    uint8_t  tx_pwr_fc26_status; /* Status of Cypress VSC 0xFC26 Set_Transmit_Power */
    uint8_t  tx_pwr_fda5_status; /* Status of BCM VSC 0xFDA5 Set_Tx_Pwr */
    int8_t   tx_power_cur_dbm;   /* Current ACL TX power level (dBm) */
    int8_t   tx_power_max_dbm;   /* Max ACL TX power level reported by IF310 (dBm) */
    int8_t   rssi_dbm;           /* Live Classic BT RSSI relative to golden range (dB) */
    uint16_t acl_handle;         /* Active ACL connection handle */

    /* A2DP connection & stream state */
    uint8_t  connected;          /* 1 when A2DP signaling channel is open */
    uint8_t  streaming;          /* 1 when phone is actively streaming A2DP audio */
    uint8_t  peer_bd_addr[6];    /* Connected phone MAC address */
    uint16_t a2dp_cid;
    uint8_t  local_seid;

    /* Negotiated stream parameters */
    uint8_t  active_codec;       /* 0=none, 1=SBC, 2=AAC-LC */
    uint32_t sample_rate_hz;     /* 44100 or 48000 */
    uint8_t  num_channels;       /* 1 or 2 */
    uint8_t  sbc_bitpool_min;
    uint8_t  sbc_bitpool_max;
    uint32_t aac_bitrate;        /* Negotiated AAC bitrate (bps) */

    /* Live streaming & decoder counters */
    uint32_t media_packets_rx;   /* Increments on every A2DP media packet from phone */
    uint32_t media_bytes_rx;     /* Total media payload bytes received */
    uint32_t pcm_frames_decoded; /* Total decoded PCM frames sent to SAI2 */
    uint32_t aac_frames_ok;      /* Decoded AAC-LC frames (1024 samples each) */
    uint32_t aac_errors;         /* LATM/Helix AAC decode errors */
    int16_t  last_aac_err;       /* Last Helix AACDecode error code */
    uint16_t sbc_buf_bytes;      /* Current bytes buffered in SBC ring */
    uint32_t sbc_buf_overruns;
    uint32_t sbc_buf_underruns;

    /* UART & run-loop diagnostics */
    uint32_t uart_tx_count;
    uint32_t uart_rx_count;
    uint32_t uart_err_count;
    uint32_t last_uart_error;
    uint32_t heartbeat;          /* Increments every 500 ms inside BTstack run loop */
} BT_A2DP_Status_t;

extern volatile BT_A2DP_Status_t g_bt_status;

/**
 * @brief Initialize BTstack + IF310 PatchRAM + A2DP Sink and enter run loop (does not return).
 */
void BT_A2DP_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* BT_A2DP_APP_H */
