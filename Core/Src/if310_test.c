/**
 * @file    if310_test.c
 * @brief   Standalone hardware bring-up test for Ezurio Vela IF310 (CYW55310).
 */

#include "if310_test.h"
#include <string.h>

/* H4 packet indicators & HCI event codes */
#define H4_TYPE_CMD             0x01U
#define H4_TYPE_EVT             0x04U
#define HCI_EVT_CMD_COMPLETE    0x0EU

/* Timeouts (ms) */
#define IF310_TX_TIMEOUT_MS     250U
#define IF310_RX_TIMEOUT_MS     500U

/* Boot timing (ms) */
#define IF310_RESET_HOLD_MS     50U
#define IF310_BOOT_WAIT_MS      150U
#define IF310_CTS_POLL_MAX_MS   500U

volatile IF310_TestResult_t g_if310_test;

/**
 * @brief Drain any stray RX bytes and clear USART error flags before HCI traffic.
 */
static void if310_uart_flush(UART_HandleTypeDef *huart)
{
    uint32_t guard = 64U;

    while ((__HAL_UART_GET_FLAG(huart, UART_FLAG_RXNE) != RESET) && (guard > 0U)) {
        (void)huart->Instance->RDR;
        guard--;
    }

    __HAL_UART_CLEAR_OREFLAG(huart);
    __HAL_UART_CLEAR_FEFLAG(huart);
    __HAL_UART_CLEAR_NEFLAG(huart);
    __HAL_UART_CLEAR_PEFLAG(huart);
    __HAL_UART_FLUSH_DRREGISTER(huart);
    huart->ErrorCode = HAL_UART_ERROR_NONE;
}

/**
 * @brief Send one H4 HCI Command and read the H4 HCI Event response.
 *        Reads the 3-byte event header [0x04, evt_code, param_len], then param_len bytes.
 */
static void if310_hci_transact(UART_HandleTypeDef *huart,
                               const uint8_t *cmd, uint16_t cmd_len,
                               uint8_t *rx_buf, uint16_t rx_buf_size,
                               uint8_t *rx_len_out,
                               HAL_StatusTypeDef *tx_st_out,
                               HAL_StatusTypeDef *rx_st_out)
{
    *rx_len_out = 0U;
    *tx_st_out = HAL_ERROR;
    *rx_st_out = HAL_ERROR;

    HAL_StatusTypeDef st = HAL_UART_Transmit(huart, (uint8_t *)cmd, cmd_len, IF310_TX_TIMEOUT_MS);
    *tx_st_out = st;
    if (st != HAL_OK) {
        return;
    }

    /* Read 3-byte H4 event header: [0]=0x04, [1]=event_code, [2]=param_len */
    st = HAL_UART_Receive(huart, rx_buf, 3U, IF310_RX_TIMEOUT_MS);
    if (st != HAL_OK) {
        uint16_t got = (huart->RxXferCount <= 3U) ? (uint16_t)(3U - huart->RxXferCount) : 0U;
        *rx_len_out = (uint8_t)got;
        *rx_st_out = st;
        return;
    }
    *rx_len_out = 3U;

    if (rx_buf[0] != H4_TYPE_EVT) {
        *rx_st_out = HAL_ERROR;
        return;
    }

    uint16_t param_len = rx_buf[2];
    if (param_len == 0U) {
        *rx_st_out = HAL_OK;
        return;
    }

    uint16_t max_payload = (rx_buf_size > 3U) ? (uint16_t)(rx_buf_size - 3U) : 0U;
    uint16_t to_store = (param_len <= max_payload) ? param_len : max_payload;

    if (to_store > 0U) {
        st = HAL_UART_Receive(huart, &rx_buf[3], to_store, IF310_RX_TIMEOUT_MS);
        if (st != HAL_OK) {
            uint16_t got = (huart->RxXferCount <= to_store) ? (uint16_t)(to_store - huart->RxXferCount) : 0U;
            *rx_len_out = (uint8_t)(3U + got);
            *rx_st_out = st;
            return;
        }
        *rx_len_out = (uint8_t)(3U + to_store);
    }

    /* Drain any excess payload bytes if event exceeded buffer capacity */
    uint16_t excess = (param_len > to_store) ? (uint16_t)(param_len - to_store) : 0U;
    while (excess > 0U) {
        uint8_t dummy = 0U;
        if (HAL_UART_Receive(huart, &dummy, 1U, IF310_RX_TIMEOUT_MS) != HAL_OK) {
            *rx_st_out = HAL_TIMEOUT;
            return;
        }
        excess--;
    }

    *rx_st_out = HAL_OK;
}

/**
 * @brief Verify Command Complete header, matching opcode, minimum length, and status == 0x00.
 */
static uint8_t if310_check_cmd_complete(const uint8_t *rx, uint8_t rx_len,
                                        uint8_t opcode_lo, uint8_t opcode_hi,
                                        uint8_t min_len)
{
    if (rx_len < min_len) {
        return 0U;
    }
    if ((rx[0] != H4_TYPE_EVT) || (rx[1] != HCI_EVT_CMD_COMPLETE)) {
        return 0U;
    }
    if ((rx[4] != opcode_lo) || (rx[5] != opcode_hi)) {
        return 0U;
    }
    return (rx[6] == 0x00U) ? 1U : 0U;
}

void IF310_RunBringupTest(UART_HandleTypeDef *huart)
{
    IF310_TestResult_t res;
    memset(&res, 0, sizeof(res));

    /* Initialize HAL statuses to HAL_ERROR so unexecuted steps are distinct from HAL_OK */
    res.cts_drop_ms  = 0xFFFFU;
    res.no_fc_tx_st  = HAL_ERROR;
    res.no_fc_rx_st  = HAL_ERROR;
    res.reset_tx_st  = HAL_ERROR;
    res.reset_rx_st  = HAL_ERROR;
    res.ver_tx_st    = HAL_ERROR;
    res.ver_rx_st    = HAL_ERROR;
    res.bdaddr_tx_st = HAL_ERROR;
    res.bdaddr_rx_st = HAL_ERROR;

    /* -------------------------------------------------------------------------
     * Step 1: Clock check (HSE + LSE)
     * ---------------------------------------------------------------------- */
    res.step_reached = 1U;
    res.hse_ok = (__HAL_RCC_GET_FLAG(RCC_FLAG_HSERDY) != RESET) ? 1U : 0U;
    res.lse_ok = (__HAL_RCC_GET_FLAG(RCC_FLAG_LSERDY) != RESET) ? 1U : 0U;
    g_if310_test = res;

    /* -------------------------------------------------------------------------
     * Step 2: Clean power-up sequence & UART flush
     * ---------------------------------------------------------------------- */
    res.step_reached = 2U;

    /* Enable internal pull-up on PA6 (USART3_CTS <- IF310 BT_UART_RTSn) and weak
     * pull-down on PC5 (USART3_RX <- IF310 BT_UART_TXD) during boot sampling so we can
     * distinguish floating pins from an actively booted IF310. */
    GPIO_InitTypeDef cts_gpio = {0};
    cts_gpio.Pin       = IF310_UART_CTS_PIN;
    cts_gpio.Mode      = GPIO_MODE_AF_PP;
    cts_gpio.Pull      = GPIO_PULLUP;
    cts_gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    cts_gpio.Alternate = GPIO_AF7_USART3;
    HAL_GPIO_Init(IF310_UART_CTS_PORT, &cts_gpio);

    GPIO_InitTypeDef rx_gpio = {0};
    rx_gpio.Pin       = IF310_UART_RX_PIN;
    rx_gpio.Mode      = GPIO_MODE_AF_PP;
    rx_gpio.Pull      = GPIO_PULLDOWN;
    rx_gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    rx_gpio.Alternate = GPIO_AF7_USART3;
    HAL_GPIO_Init(IF310_UART_RX_PORT, &rx_gpio);

    HAL_GPIO_WritePin(IF310_DEV_WAKE_PORT, IF310_DEV_WAKE_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(IF310_REG_ON_PORT, IF310_REG_ON_PIN, GPIO_PIN_RESET);
    HAL_Delay(IF310_RESET_HOLD_MS);

    res.cts_pin_before_boot = (uint8_t)HAL_GPIO_ReadPin(IF310_UART_CTS_PORT, IF310_UART_CTS_PIN);
    res.rx_pin_before_boot  = (uint8_t)HAL_GPIO_ReadPin(IF310_UART_RX_PORT, IF310_UART_RX_PIN);

    HAL_GPIO_WritePin(IF310_REG_ON_PORT, IF310_REG_ON_PIN, GPIO_PIN_SET);

    /* Wait at least IF310_BOOT_WAIT_MS, polling PA6 for up to IF310_CTS_POLL_MAX_MS */
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < IF310_CTS_POLL_MAX_MS) {
        if ((res.cts_drop_ms == 0xFFFFU) &&
            (HAL_GPIO_ReadPin(IF310_UART_CTS_PORT, IF310_UART_CTS_PIN) == GPIO_PIN_RESET)) {
            res.cts_drop_ms = (uint16_t)(HAL_GetTick() - t0);
        }
        if (((HAL_GetTick() - t0) >= IF310_BOOT_WAIT_MS) && (res.cts_drop_ms != 0xFFFFU)) {
            break;
        }
        HAL_Delay(1U);
    }

    res.cts_pin_after_boot = (uint8_t)HAL_GPIO_ReadPin(IF310_UART_CTS_PORT, IF310_UART_CTS_PIN);
    res.rx_pin_after_boot  = (uint8_t)HAL_GPIO_ReadPin(IF310_UART_RX_PORT, IF310_UART_RX_PIN);
    res.host_wake_pin      = (uint8_t)HAL_GPIO_ReadPin(IF310_HOST_WAKE_PORT, IF310_HOST_WAKE_PIN);

    /* Restore PC5 to NOPULL for normal UART reception */
    rx_gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(IF310_UART_RX_PORT, &rx_gpio);

    if310_uart_flush(huart);
    g_if310_test = res;

    /* -------------------------------------------------------------------------
     * Step 3: HCI_Reset (01 03 0C 00)
     *   Expected: 04 0E 04 01 03 0C 00
     * ---------------------------------------------------------------------- */
    res.step_reached = 3U;
    static const uint8_t cmd_reset[4] = { H4_TYPE_CMD, 0x03U, 0x0CU, 0x00U };
    if310_hci_transact(huart, cmd_reset, sizeof(cmd_reset),
                       res.reset_rx, sizeof(res.reset_rx), &res.reset_rx_len,
                       &res.reset_tx_st, &res.reset_rx_st);
    res.uart_error_code = huart->ErrorCode;

    if (res.reset_tx_st == HAL_TIMEOUT) {
        res.cts_blocked = 1U;

        /* Diagnostic fallback: temporarily bypass CR3.CTSE (requires UE=0 on STM32L4)
         * to force-send HCI_Reset and see if the IF310 replies on PC5. */
        res.no_fc_fallback_used = 1U;
        __HAL_UART_DISABLE(huart);
        CLEAR_BIT(huart->Instance->CR3, USART_CR3_CTSE);
        __HAL_UART_ENABLE(huart);
        if310_uart_flush(huart);

        if310_hci_transact(huart, cmd_reset, sizeof(cmd_reset),
                           res.no_fc_rx, sizeof(res.no_fc_rx), &res.no_fc_rx_len,
                           &res.no_fc_tx_st, &res.no_fc_rx_st);
        res.uart_error_code = huart->ErrorCode;

        __HAL_UART_DISABLE(huart);
        SET_BIT(huart->Instance->CR3, USART_CR3_CTSE);
        __HAL_UART_ENABLE(huart);
    }

    uint8_t reset_ok = (res.reset_tx_st == HAL_OK) &&
                       (res.reset_rx_st == HAL_OK) &&
                       if310_check_cmd_complete(res.reset_rx, res.reset_rx_len, 0x03U, 0x0CU, 7U);
    g_if310_test = res;
    if (!reset_ok) {
        return;
    }

    /* -------------------------------------------------------------------------
     * Step 4: HCI_Read_Local_Version_Information (01 01 10 00)
     *   Expected: 04 0E 0C <num> 01 10 00 <hci_ver> <hci_rev:2> <lmp_ver> <mfr:2> <lmp_sub:2>
     * ---------------------------------------------------------------------- */
    res.step_reached = 4U;
    static const uint8_t cmd_read_ver[4] = { H4_TYPE_CMD, 0x01U, 0x10U, 0x00U };
    if310_hci_transact(huart, cmd_read_ver, sizeof(cmd_read_ver),
                       res.ver_rx, sizeof(res.ver_rx), &res.ver_rx_len,
                       &res.ver_tx_st, &res.ver_rx_st);
    res.uart_error_code = huart->ErrorCode;

    uint8_t ver_ok = (res.ver_tx_st == HAL_OK) &&
                     (res.ver_rx_st == HAL_OK) &&
                     if310_check_cmd_complete(res.ver_rx, res.ver_rx_len, 0x01U, 0x10U, 15U);
    if (ver_ok) {
        res.hci_version     = res.ver_rx[7];
        res.hci_revision    = (uint16_t)res.ver_rx[8]  | ((uint16_t)res.ver_rx[9]  << 8);
        res.lmp_version     = res.ver_rx[10];
        res.manufacturer_id = (uint16_t)res.ver_rx[11] | ((uint16_t)res.ver_rx[12] << 8);
        res.lmp_subversion  = (uint16_t)res.ver_rx[13] | ((uint16_t)res.ver_rx[14] << 8);
    }
    g_if310_test = res;
    if (!ver_ok) {
        return;
    }

    /* -------------------------------------------------------------------------
     * Step 5: HCI_Read_BD_ADDR (01 09 10 00)
     *   Expected: 04 0E 0A <num> 09 10 00 <bd_addr:6>
     * ---------------------------------------------------------------------- */
    res.step_reached = 5U;
    static const uint8_t cmd_read_bdaddr[4] = { H4_TYPE_CMD, 0x09U, 0x10U, 0x00U };
    if310_hci_transact(huart, cmd_read_bdaddr, sizeof(cmd_read_bdaddr),
                       res.bdaddr_rx, sizeof(res.bdaddr_rx), &res.bdaddr_rx_len,
                       &res.bdaddr_tx_st, &res.bdaddr_rx_st);
    res.uart_error_code = huart->ErrorCode;

    uint8_t bdaddr_ok = (res.bdaddr_tx_st == HAL_OK) &&
                        (res.bdaddr_rx_st == HAL_OK) &&
                        if310_check_cmd_complete(res.bdaddr_rx, res.bdaddr_rx_len, 0x09U, 0x10U, 13U);
    if (bdaddr_ok) {
        memcpy(res.bd_addr, &res.bdaddr_rx[7], 6U);
        res.all_passed = 1U;
    }

    g_if310_test = res;
}
