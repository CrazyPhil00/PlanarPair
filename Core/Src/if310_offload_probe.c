/**
 * @file    if310_offload_probe.c
 * @brief   Automated live HCI / VSC / LC3 offload probe for Ezurio Vela IF310 (CYW55310).
 *          Implements Test 1 from docs/if310-dvk-test-plan.md adapted for Board v5 (TDM1 = MXTDM_0).
 */

#define BTSTACK_FILE__ "if310_offload_probe.c"

#include "if310_offload_probe.h"
#include "if310_bis_test.h"
#include "btstack_event.h"
#include "btstack_run_loop.h"
#include "hci.h"

#include <string.h>

#ifndef IF310_PATCHRAM_TAG
#define IF310_PATCHRAM_TAG 211UL
#endif

volatile IF310_ProbeResult_t g_if310_probe;

typedef struct {
    uint16_t opcode;
    uint8_t  param_len;
    uint8_t  params[24];
} ProbeCmdDef_t;

/*
 * Probe sequence (24 commands):
 *  0: 0x1001 Read_Local_Version_Information (verify PatchRAM subversion)
 *  1: 0x2003 LE_Read_Local_Supported_Features (verify ISO Broadcaster / Sync Receiver)
 *  2: 0x100D Read_Local_Supported_Codecs_v2
 *  3: 0x100E Read_Local_Supported_Codec_Capabilities (LC3, LE BIS=0x03, Input=0x00)
 *  4: 0x100E Read_Local_Supported_Codec_Capabilities (LC3, LE BIS=0x03, Output=0x01)
 *  5: 0x100E Read_Local_Supported_Codec_Capabilities (LC3, LE CIS=0x02, Output=0x01)
 *  6: 0x100F Read_Local_Supported_Controller_Delay   (LC3, LE BIS=0x03, Input=0x00, Infineon LTV 48k/10ms/100B)
 *  7: 0x100F Read_Local_Supported_Controller_Delay   (LC3, LE BIS=0x03, Output=0x01, Infineon LTV 48k/10ms/100B)
 *  8: 0x0C83 Configure_Data_Path (dir=0x00 Input,  id=0x00 HCI PCM offload)
 *  9: 0x0C83 Configure_Data_Path (dir=0x00 Input,  id=0x60 MXTDM_0 / TDM1 I2S L)
 * 10: 0x0C83 Configure_Data_Path (dir=0x01 Output, id=0x60 MXTDM_0 / TDM1 I2S L)
 * 11: 0x0C83 Configure_Data_Path (dir=0x01 Output, id=0x61 MXTDM_0 / TDM1 I2S R)
 * 12: 0x0C83 Configure_Data_Path (dir=0x01 Output, id=0xA0 MXTDM_1 / TDM2 I2S L)
 * 13: 0x0C83 Configure_Data_Path (dir=0x00 Input,  id=0xA0 MXTDM_1 / TDM2 I2S L)
 * 14: 0xFDDF LE_ISO_Meta subcode 08 01 (Host Enforced Min BIG Offset 5 ms)
 * 15: 0xFDDF LE_ISO_Meta subcode 0A 00 (disable LE audio source timestamp)
 * 16: 0xFDDF LE_ISO_Meta subcode 0B 01 00 01 00 40 04 (jitter buffer)
 * 17: 0xFC1C FB 01 00 00 00 (Resampler SBC 44.1->48 kHz ON, HFP OFF)
 * 18: 0xFC1C FC 00 00 01 01 (Transcoder ENABLE, pair 00 = MXTDM_0/TDM1, L=0, R=1)
 * 19: 0xFC1C FC 00 00 01 00 (Transcoder DISABLE, pair 00)
 * 20: 0xFC1C FC 01 00 01 01 (Transcoder ENABLE, pair 01 = MXTDM_1/TDM2, L=0, R=1)
 * 21: 0xFC1C FC 01 00 01 00 (Transcoder DISABLE, pair 01)
 * 22: 0xFC8B 08 90 00 (UIPC_OPEN_REQ)
 * 23: 0xFC8B 08 90 02 (UIPC_CLOSE_REQ)
 */
static const ProbeCmdDef_t s_probe_cmds[IF310_PROBE_MAX_CMDS] = {
    /*  0 */ { 0x1001U,  0U, { 0 } },
    /*  1 */ { 0x2003U,  0U, { 0 } },
    /*  2 */ { 0x100DU,  0U, { 0 } },
    /*  3 */ { 0x100EU,  7U, { 0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x03U, 0x00U } },
    /*  4 */ { 0x100EU,  7U, { 0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x03U, 0x01U } },
    /*  5 */ { 0x100EU,  7U, { 0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U, 0x01U } },
    /*  6 */ { 0x100FU, 19U, { 0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x03U, 0x00U,
                             0x0BU, 0x03U, 0x01U, 0x20U, 0x00U, 0x02U, 0x02U, 0x02U, 0x03U, 0x04U, 0x64U, 0x00U } },
    /*  7 */ { 0x100FU, 19U, { 0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x03U, 0x01U,
                             0x0BU, 0x03U, 0x01U, 0x20U, 0x00U, 0x02U, 0x02U, 0x02U, 0x03U, 0x04U, 0x64U, 0x00U } },
    /*  8 */ { 0x0C83U,  3U, { 0x00U, 0x00U, 0x00U } },
    /*  9 */ { 0x0C83U,  3U, { 0x00U, 0x60U, 0x00U } },
    /* 10 */ { 0x0C83U,  3U, { 0x01U, 0x60U, 0x00U } },
    /* 11 */ { 0x0C83U,  3U, { 0x01U, 0x61U, 0x00U } },
    /* 12 */ { 0x0C83U,  3U, { 0x01U, 0xA0U, 0x00U } },
    /* 13 */ { 0x0C83U,  3U, { 0x00U, 0xA0U, 0x00U } },
    /* 14 */ { 0xFDDFU,  2U, { 0x08U, 0x01U } },
    /* 15 */ { 0xFDDFU,  2U, { 0x0AU, 0x00U } },
    /* 16 */ { 0xFDDFU,  7U, { 0x0BU, 0x01U, 0x00U, 0x01U, 0x00U, 0x40U, 0x04U } },
    /* 17 */ { 0xFC1CU,  5U, { 0xFBU, 0x01U, 0x00U, 0x00U, 0x00U } },
    /* 18 */ { 0xFC1CU,  5U, { 0xFCU, 0x00U, 0x00U, 0x01U, 0x01U } },
    /* 19 */ { 0xFC1CU,  5U, { 0xFCU, 0x00U, 0x00U, 0x01U, 0x00U } },
    /* 20 */ { 0xFC1CU,  5U, { 0xFCU, 0x01U, 0x00U, 0x01U, 0x01U } },
    /* 21 */ { 0xFC1CU,  5U, { 0xFCU, 0x01U, 0x00U, 0x01U, 0x00U } },
    /* 22 */ { 0xFC8BU,  3U, { 0x08U, 0x90U, 0x00U } },
    /* 23 */ { 0xFC8BU,  3U, { 0x08U, 0x90U, 0x02U } },
};

static btstack_packet_callback_registration_t s_hci_cb_reg;
static btstack_timer_source_t s_probe_timer;
static uint8_t s_waiting_resp = 0U;
static uint8_t s_cmd_buf[32];

static void probe_send_next(void);

static void probe_timer_handler(btstack_timer_source_t *ts)
{
    (void)ts;

    if (!g_if310_probe.started || g_if310_probe.done) {
        return;
    }

    if (s_waiting_resp) {
        uint8_t idx = g_if310_probe.current_index;
        if (idx < IF310_PROBE_MAX_CMDS) {
            g_if310_probe.cmds[idx].resp_type = 3U; /* Timeout */
            g_if310_probe.cmds[idx].status    = 0xFFU;
        }
        s_waiting_resp = 0U;
        g_if310_probe.current_index++;
    }

    probe_send_next();
}

static void probe_send_next(void)
{
    uint8_t idx = g_if310_probe.current_index;
    if (idx >= IF310_PROBE_MAX_CMDS) {
        g_if310_probe.done = 1U;
        IF310_BisTest_Start();
        return;
    }

    if (!hci_can_send_command_packet_now()) {
        btstack_run_loop_remove_timer(&s_probe_timer);
        btstack_run_loop_set_timer(&s_probe_timer, 50U);
        btstack_run_loop_add_timer(&s_probe_timer);
        return;
    }

    const ProbeCmdDef_t *def = &s_probe_cmds[idx];
    s_cmd_buf[0] = (uint8_t)(def->opcode & 0xFFU);
    s_cmd_buf[1] = (uint8_t)((def->opcode >> 8) & 0xFFU);
    s_cmd_buf[2] = def->param_len;
    if (def->param_len > 0U) {
        memcpy(&s_cmd_buf[3], def->params, def->param_len);
    }

    g_if310_probe.cmds[idx].opcode    = def->opcode;
    g_if310_probe.cmds[idx].sent      = 1U;
    g_if310_probe.cmds[idx].resp_type = 0U;
    g_if310_probe.cmds[idx].status    = 0xFFU;
    g_if310_probe.cmds[idx].ret_len   = 0U;

    s_waiting_resp = 1U;
    (void)hci_send_cmd_packet(s_cmd_buf, (int)(3U + def->param_len));

    /* Timeout guard (1000 ms) in case a command never returns an event */
    btstack_run_loop_remove_timer(&s_probe_timer);
    btstack_run_loop_set_timer(&s_probe_timer, 1000U);
    btstack_run_loop_add_timer(&s_probe_timer);
}

static void probe_hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;

    if ((packet_type != HCI_EVENT_PACKET) || !g_if310_probe.started || g_if310_probe.done) {
        return;
    }

    uint8_t evt = hci_event_packet_get_type(packet);

    if (evt == HCI_EVENT_VENDOR_SPECIFIC) {
        uint8_t slot = g_if310_probe.vs_event_count;
        if (slot < IF310_PROBE_MAX_VS_EVENTS) {
            uint8_t copy_len = (size > 2U) ? (uint8_t)(size - 2U) : 0U;
            if (copy_len > IF310_PROBE_MAX_VS_BYTES) {
                copy_len = IF310_PROBE_MAX_VS_BYTES;
            }
            g_if310_probe.vs_events[slot].cmd_index = g_if310_probe.current_index;
            g_if310_probe.vs_events[slot].event_len = copy_len;
            if (copy_len > 0U) {
                memcpy((void *)g_if310_probe.vs_events[slot].data, &packet[2], copy_len);
            }
            g_if310_probe.vs_event_count = (uint8_t)(slot + 1U);
        }
        return;
    }

    if (!s_waiting_resp) {
        return;
    }

    uint8_t idx = g_if310_probe.current_index;
    if (idx >= IF310_PROBE_MAX_CMDS) {
        return;
    }

    uint16_t expected_opcode = s_probe_cmds[idx].opcode;

    if (evt == HCI_EVENT_COMMAND_COMPLETE) {
        uint16_t opcode = hci_event_command_complete_get_command_opcode(packet);
        if (opcode != expected_opcode) {
            return;
        }
        /* Event layout: [0]=0x0E, [1]=param_len, [2]=num_hci_cmd_pkts, [3..4]=opcode, [5..]=return_params */
        uint8_t ret_len = (size > 5U) ? (uint8_t)(size - 5U) : 0U;
        uint8_t copy_len = (ret_len > IF310_PROBE_MAX_RET_BYTES) ? IF310_PROBE_MAX_RET_BYTES : ret_len;

        g_if310_probe.cmds[idx].resp_type = 1U;
        g_if310_probe.cmds[idx].ret_len   = copy_len;
        if (copy_len > 0U) {
            memcpy((void *)g_if310_probe.cmds[idx].ret_data, &packet[5], copy_len);
            g_if310_probe.cmds[idx].status = packet[5];
        } else {
            g_if310_probe.cmds[idx].status = 0xFFU;
        }

        s_waiting_resp = 0U;
        g_if310_probe.current_index++;

        /* Wait 30 ms before next command so any trailing VS event (e.g., UIPC_OPEN_RSP) is captured */
        btstack_run_loop_remove_timer(&s_probe_timer);
        btstack_run_loop_set_timer(&s_probe_timer, 30U);
        btstack_run_loop_add_timer(&s_probe_timer);
    } else if (evt == HCI_EVENT_COMMAND_STATUS) {
        uint16_t opcode = hci_event_command_status_get_command_opcode(packet);
        if (opcode != expected_opcode) {
            return;
        }
        g_if310_probe.cmds[idx].resp_type = 2U;
        g_if310_probe.cmds[idx].status    = hci_event_command_status_get_status(packet);
        g_if310_probe.cmds[idx].ret_len   = 1U;
        g_if310_probe.cmds[idx].ret_data[0] = g_if310_probe.cmds[idx].status;

        s_waiting_resp = 0U;
        g_if310_probe.current_index++;

        btstack_run_loop_remove_timer(&s_probe_timer);
        btstack_run_loop_set_timer(&s_probe_timer, 30U);
        btstack_run_loop_add_timer(&s_probe_timer);
    }
}

void IF310_OffloadProbe_Init(void)
{
    memset((void *)&g_if310_probe, 0, sizeof(g_if310_probe));
    g_if310_probe.magic        = IF310_PROBE_MAGIC;
    g_if310_probe.patchram_tag = IF310_PATCHRAM_TAG;
    g_if310_probe.total_cmds   = IF310_PROBE_MAX_CMDS;
    s_waiting_resp             = 0U;

    s_hci_cb_reg.callback = &probe_hci_packet_handler;
    hci_add_event_handler(&s_hci_cb_reg);

    btstack_run_loop_set_timer_handler(&s_probe_timer, &probe_timer_handler);
}

void IF310_OffloadProbe_Start(void)
{
    if (g_if310_probe.started) {
        return;
    }
    g_if310_probe.started       = 1U;
    g_if310_probe.done          = 0U;
    g_if310_probe.current_index = 0U;
    s_waiting_resp              = 0U;

    /* Delay 500 ms so initial inquiry TX power command finishes cleanly */
    btstack_run_loop_set_timer(&s_probe_timer, 500U);
    btstack_run_loop_add_timer(&s_probe_timer);
}
