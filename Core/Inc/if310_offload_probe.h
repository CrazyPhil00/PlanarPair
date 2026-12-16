/**
 * @file    if310_offload_probe.h
 * @brief   Automated live HCI / VSC / LC3 offload probe for Ezurio Vela IF310 (CYW55310).
 *          Results are exposed in a volatile global struct `g_if310_probe` for live SWD HotPlug reads.
 */

#ifndef IF310_OFFLOAD_PROBE_H
#define IF310_OFFLOAD_PROBE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define IF310_PROBE_MAGIC          0x50524F42UL /* "PROB" */
#define IF310_PROBE_MAX_CMDS       24U
#define IF310_PROBE_MAX_RET_BYTES  48U
#define IF310_PROBE_MAX_VS_EVENTS  8U
#define IF310_PROBE_MAX_VS_BYTES   32U

typedef struct __attribute__((packed)) {
    uint16_t opcode;
    uint8_t  sent;
    uint8_t  resp_type; /* 0=pending, 1=CmdComplete, 2=CmdStatus, 3=Timeout */
    uint8_t  status;    /* HCI status byte (0x00=OK, 0x01=Unknown, 0x0C=Disallowed, 0x11=Unsupported, 0x12=InvalidParam) */
    uint8_t  ret_len;   /* Valid bytes in ret_data[] (includes status byte at index 0 for CmdComplete) */
    uint8_t  ret_data[IF310_PROBE_MAX_RET_BYTES];
} IF310_ProbeCmdResult_t;

typedef struct __attribute__((packed)) {
    uint8_t  cmd_index; /* Probe command index active when event arrived */
    uint8_t  event_len;
    uint8_t  data[IF310_PROBE_MAX_VS_BYTES];
} IF310_ProbeVsEvent_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t patchram_tag;     /* 211 = Ezurio 0211, 296 = Infineon 0296 */
    uint8_t  started;
    uint8_t  done;
    uint8_t  current_index;
    uint8_t  total_cmds;
    uint8_t  vs_event_count;
    uint8_t  reserved[3];
    IF310_ProbeCmdResult_t cmds[IF310_PROBE_MAX_CMDS];
    IF310_ProbeVsEvent_t   vs_events[IF310_PROBE_MAX_VS_EVENTS];
} IF310_ProbeResult_t;

extern volatile IF310_ProbeResult_t g_if310_probe;

/**
 * @brief Register the HCI event handler and initialize probe state.
 *        Call once during BTstack setup (before hci_power_control(HCI_POWER_ON)).
 */
void IF310_OffloadProbe_Init(void);

/**
 * @brief Start the automated probe sequence (call after HCI_STATE_WORKING is reached).
 */
void IF310_OffloadProbe_Start(void);

#ifdef __cplusplus
}
#endif

#endif /* IF310_OFFLOAD_PROBE_H */
