#ifndef BAUDPUNK_CONTROL_H
#define BAUDPUNK_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#include "baudpunk_usb_mode.h"
#include "usb_lwip_netif.h"

typedef struct {
    bool mounted;
    bool link_up;
    bool management_only;
    uint8_t last_command;
    baudpunk_usb_mode_t usb_mode;
    bool pending_usb_mode_switch;
    baudpunk_usb_mode_t next_usb_mode;
    uint32_t rx_packets;
    uint32_t rx_bytes;
    uint32_t audio_sample_rate;
    uint8_t audio_mute;
    baudpunk_usb_net_status_t net_status;
    uint8_t dsp_phase;
    uint8_t dsp_role;
    uint8_t dsp_last_negotiation_failure;
    uint8_t dsp_call_tone_detected;
    uint32_t dsp_stable_call_tone_frames;
    uint32_t dsp_stable_ansam_frames;
    uint32_t dsp_ci_retry_count;
    uint32_t dsp_phase_sample_count;
    uint32_t dsp_current_tx_freq_hz;
    uint32_t dsp_last_p1300;
    uint32_t dsp_last_p2100;
    uint32_t dsp_data_tx_symbols;
    uint32_t dsp_data_rx_symbols;
    uint32_t dsp_data_tx_bytes;
    uint32_t dsp_data_rx_bytes;
    uint32_t dsp_data_rx_frame_errors;
    uint8_t dsp_data_rx_sync_locked;
    uint32_t dsp_data_retrain_events;
    uint8_t dsp_data_carrier_detected;
    uint32_t dsp_data_last_tx_symbol;
    uint32_t dsp_data_last_rx_symbol;
    uint32_t dsp_data_rx_carrier_power;
    uint8_t dsp_loopback_enabled;
    uint8_t dsp_audio_loopback_enabled;
} baudpunk_control_status_t;

void baudpunk_control_get_status(baudpunk_control_status_t *status);
void baudpunk_control_set_link(bool up);
void baudpunk_control_set_management_only(bool management_only);
void baudpunk_control_set_dsp_loopback(bool enabled);
void baudpunk_control_set_dsp_audio_loopback(bool enabled);
void baudpunk_control_request_usb_mode(baudpunk_usb_mode_t mode);

#endif
