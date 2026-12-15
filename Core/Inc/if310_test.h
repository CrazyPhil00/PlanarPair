/**
 * @file    if310_test.h
 * @brief   Standalone hardware bring-up test for Ezurio Vela IF310 (CYW55310)
 *          over H4 HCI UART (USART3, 115200 8N1, RTS/CTS).
 */

#ifndef IF310_TEST_H
#define IF310_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "stm32l4xx_hal.h"

/* Board v5 IF310 control and status pins */
#define IF310_REG_ON_PORT       GPIOC
#define IF310_REG_ON_PIN        GPIO_PIN_8
#define IF310_DEV_WAKE_PORT     GPIOC
#define IF310_DEV_WAKE_PIN      GPIO_PIN_7
#define IF310_HOST_WAKE_PORT    GPIOC
#define IF310_HOST_WAKE_PIN     GPIO_PIN_6
#define IF310_UART_CTS_PORT     GPIOA
#define IF310_UART_CTS_PIN      GPIO_PIN_6
#define IF310_UART_RX_PORT      GPIOC
#define IF310_UART_RX_PIN       GPIO_PIN_5

typedef struct {
    /* Step 1: Clock verification */
    uint8_t hse_ok;
    uint8_t lse_ok;

    /* Step 2: Pin states around boot (PA6 = IF310 RTSn, PC5 = IF310 TXD, PC6 = BT_HOST_WAKE) */
    uint8_t  cts_pin_before_boot;
    uint8_t  cts_pin_after_boot;
    uint16_t cts_drop_ms;       /* ms until PA6 went LOW (0..500), or 0xFFFF if never */
    uint8_t  rx_pin_before_boot;
    uint8_t  rx_pin_after_boot;
    uint8_t  host_wake_pin;

    /* Progress & flow-control diagnostic */
    uint8_t step_reached;       /* 1..5 */
    uint8_t cts_blocked;        /* 1 if HCI_Reset TX timed out (PA6/CTS stuck HIGH) */

    /* Diagnostic fallback when CTS is stuck HIGH (temporarily clears CR3.CTSE) */
    uint8_t           no_fc_fallback_used;
    HAL_StatusTypeDef no_fc_tx_st;
    HAL_StatusTypeDef no_fc_rx_st;
    uint8_t           no_fc_rx[16];
    uint8_t           no_fc_rx_len;

    /* HAL status for each HCI command TX/RX */
    HAL_StatusTypeDef reset_tx_st;
    HAL_StatusTypeDef reset_rx_st;
    HAL_StatusTypeDef ver_tx_st;
    HAL_StatusTypeDef ver_rx_st;
    HAL_StatusTypeDef bdaddr_tx_st;
    HAL_StatusTypeDef bdaddr_rx_st;
    uint32_t uart_error_code;

    /* Raw H4 event RX buffers & byte counts */
    uint8_t reset_rx[16];
    uint8_t reset_rx_len;
    uint8_t ver_rx[20];
    uint8_t ver_rx_len;
    uint8_t bdaddr_rx[16];
    uint8_t bdaddr_rx_len;

    /* Decoded Local Version Information & BD_ADDR */
    uint8_t  hci_version;
    uint16_t hci_revision;
    uint8_t  lmp_version;
    uint16_t manufacturer_id;
    uint16_t lmp_subversion;
    uint8_t  bd_addr[6];

    /* Final verdict: 1 if all 3 HCI commands returned status 0x00 */
    uint8_t all_passed;
} IF310_TestResult_t;

extern volatile IF310_TestResult_t g_if310_test;

void IF310_RunBringupTest(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* IF310_TEST_H */
