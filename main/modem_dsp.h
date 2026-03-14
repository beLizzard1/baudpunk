#ifndef BAUDPUNK_MODEM_DSP_H
#define BAUDPUNK_MODEM_DSP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    BAUDPUNK_MODEM_DSP_PHASE_LISTEN = 0,  /* role-detection window, silent RX */
    BAUDPUNK_MODEM_DSP_PHASE_CI_TX,       /* originator: TX 1300 Hz CI tone */
    BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX,    /* answerer:   TX 2100 Hz ANSam + 15 Hz AM */
    BAUDPUNK_MODEM_DSP_PHASE_TRAINING,    /* both: TX S1 scrambled-1s at role carrier */
    BAUDPUNK_MODEM_DSP_PHASE_DATA,        /* full-duplex BPSK data */
} baudpunk_modem_dsp_phase_t;

typedef enum {
    BAUDPUNK_MODEM_ROLE_UNKNOWN = 0,
    BAUDPUNK_MODEM_ROLE_ORIGINATOR,  /* TX 1200 Hz, RX 2400 Hz */
    BAUDPUNK_MODEM_ROLE_ANSWERER,    /* TX 2400 Hz, RX 1200 Hz */
} baudpunk_modem_role_t;

typedef enum {
    BAUDPUNK_MODEM_NEG_FAIL_NONE = 0,
    BAUDPUNK_MODEM_NEG_FAIL_NO_CI,
    BAUDPUNK_MODEM_NEG_FAIL_NO_ANSAM,
    BAUDPUNK_MODEM_NEG_FAIL_ANSAM_AM_INVALID,
} baudpunk_modem_neg_fail_t;

#define BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES 32

typedef struct {
    uint32_t sample_rate_hz;
    baudpunk_modem_dsp_phase_t phase;
    baudpunk_modem_role_t role;
    baudpunk_modem_neg_fail_t last_negotiation_failure;
    bool call_tone_detected;

    float tx_nco_phase_rad;
    uint32_t phase_sample_count;
    uint32_t stable_call_tone_frames;
    uint32_t stable_ansam_frames;
    uint32_t ci_retry_count;
    uint32_t current_tx_freq_hz;
    uint32_t last_p1300;
    uint32_t last_p2100;
    uint32_t data_tx_symbols;
    uint32_t data_rx_symbols;
    uint32_t data_last_tx_symbol;
    uint32_t data_last_rx_symbol;
    uint32_t data_rx_carrier_power;
    uint32_t data_tx_bytes;
    uint32_t data_rx_bytes;
    uint32_t data_rx_frame_errors;
    uint32_t data_retrain_events;
    bool data_rx_sync_locked;
    bool data_carrier_detected;
    bool data_loopback_enabled;
    bool audio_loopback_enabled;
    float ansam_am_phase_rad;
    float ansam_env_avg;
    float ansam_env_dev_avg;
    uint16_t ansam_am_good_frames;
    float data_tx_carrier_hz;
    float data_rx_carrier_hz;

    float user_rx_gain;
    float user_tx_gain;
    bool user_mute;
    uint16_t data_tx_lfsr;
    float data_tx_symbol_phase_rad;
    float data_tx_symbol_clock;
    uint16_t data_tx_scrambler;
    uint16_t data_tx_sync_word;
    uint8_t data_tx_sync_bits_remaining;
    uint8_t data_tx_frame[BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES + 3];
    uint8_t data_tx_frame_len;
    uint8_t data_tx_frame_byte_index;
    uint8_t data_tx_frame_bit_index;
    float data_rx_carrier_phase_rad;
    float data_rx_symbol_clock;
    float data_rx_i_accum;
    float data_rx_q_accum;
    uint8_t data_rx_frame_byte;
    uint8_t data_rx_frame_bit_index;
    uint8_t data_rx_frame_expected_len;
    uint8_t data_rx_frame_payload_index;
    uint8_t data_rx_frame_state;
    uint8_t data_rx_frame_payload[BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES];
    uint16_t data_rx_sync_shift;
    uint16_t data_rx_descrambler;
    uint16_t data_rx_crc_calc;
    uint16_t data_rx_crc_recv;
    uint16_t data_rx_carrier_good_symbols;
    uint16_t data_rx_carrier_bad_symbols;
    uint8_t data_rx_valid_frame_streak;
    uint8_t data_rx_frame_error_streak;
    bool data_rx_in_frame;

    float rx_hpf_coeffs[5];
    float rx_hpf_w[2];
    float rx_lpf_coeffs[5];
    float rx_lpf_w[2];
    float tx_hpf_coeffs[5];
    float tx_hpf_w[2];
    float tx_lpf_coeffs[5];
    float tx_lpf_w[2];
} baudpunk_modem_dsp_state_t;

void baudpunk_modem_dsp_init(baudpunk_modem_dsp_state_t *state, uint32_t sample_rate_hz);
void baudpunk_modem_dsp_set_sample_rate(baudpunk_modem_dsp_state_t *state, uint32_t sample_rate_hz);
void baudpunk_modem_dsp_set_audio_controls(baudpunk_modem_dsp_state_t *state, bool mute, int16_t volume_q8_8);
void baudpunk_modem_dsp_set_loopback_mode(baudpunk_modem_dsp_state_t *state, bool enabled);
void baudpunk_modem_dsp_set_audio_loopback_mode(baudpunk_modem_dsp_state_t *state, bool enabled);

void baudpunk_modem_dsp_process_i16(
    baudpunk_modem_dsp_state_t *state,
    const int16_t *rx_samples,
    int16_t *tx_samples,
    size_t sample_count
);

#endif
