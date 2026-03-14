#include "modem_dsp.h"

#include <math.h>
#include <string.h>

#include "esp_dsp.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define BAUDPUNK_MODEM_MAX_FRAME_SAMPLES 256
#define BAUDPUNK_MODEM_TX_LEVEL            11000.0f
#define BAUDPUNK_MODEM_RX_FALLBACK_GAIN    1.20f
#define BAUDPUNK_MODEM_RX_MIX_GAIN         0.35f
#define BAUDPUNK_MODEM_CALL_TONE_HZ        1300.0f
#define BAUDPUNK_MODEM_ANSAM_HZ            2100.0f
#define BAUDPUNK_MODEM_CALL_TONE_THRESH    12000000.0f
#define BAUDPUNK_MODEM_ANSAM_THRESH        9000000.0f
#define BAUDPUNK_MODEM_CALL_TONE_FRAMES    8u
#define BAUDPUNK_MODEM_ANSAM_FRAMES        6u
#define BAUDPUNK_MODEM_ORIGINATE_CI_MS     2000u
#define BAUDPUNK_MODEM_LISTEN_WINDOW_MS      300u
#define BAUDPUNK_MODEM_CI_TX_TIMEOUT_MS      3000u
#define BAUDPUNK_MODEM_ANSAM_TX_DURATION_MS  3300u
#define BAUDPUNK_MODEM_ANSAM_AM_HZ           15.0f
#define BAUDPUNK_MODEM_ANSAM_AM_DEPTH        0.20f
#define BAUDPUNK_MODEM_ANSAM_AM_MIN_DEV      35.0f
#define BAUDPUNK_MODEM_ANSAM_AM_GOOD_FRAMES  4u
#define BAUDPUNK_MODEM_TRAINING_DURATION_MS  600u
#define BAUDPUNK_MODEM_ORIGINATOR_CARRIER_HZ 1200.0f
#define BAUDPUNK_MODEM_ANSWERER_CARRIER_HZ   2400.0f
#define BAUDPUNK_MODEM_DATA_SYMBOL_RATE      1200.0f
#define BAUDPUNK_MODEM_DATA_SYNC_MIN_VALID     4u
#define BAUDPUNK_MODEM_DATA_SYNC_WORD          0xDDAAu
#define BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED     0x1FFu
#define BAUDPUNK_MODEM_DATA_CARRIER_PWR_UP     1200000u
#define BAUDPUNK_MODEM_DATA_CARRIER_PWR_DOWN   220000u
#define BAUDPUNK_MODEM_DATA_CARRIER_GOOD_MIN   18u
#define BAUDPUNK_MODEM_DATA_CARRIER_BAD_MAX    60u
#define BAUDPUNK_MODEM_DATA_RETRAIN_ERR_BURST  6u
#define BAUDPUNK_MODEM_VOICE_HPF_HZ           250.0f
#define BAUDPUNK_MODEM_VOICE_LPF_HZ        3400.0f
#define BAUDPUNK_MODEM_VOICE_Q             0.70710678f
#define BAUDPUNK_MODEM_SOFT_LIMIT_LEVEL    18000.0f

enum {
    BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC = 0,
    BAUDPUNK_MODEM_RX_STATE_LEN,
    BAUDPUNK_MODEM_RX_STATE_PAYLOAD,
    BAUDPUNK_MODEM_RX_STATE_CRC_LO,
    BAUDPUNK_MODEM_RX_STATE_CRC_HI,
};

static uint8_t lfsr_next_bit(uint16_t *lfsr)
{
    uint16_t state = *lfsr;
    uint16_t const lsb = state & 1u;

    if (state == 0) {
        state = 0xACE1u;
    }

    state >>= 1;
    if (lsb != 0u) {
        state ^= 0xB400u;
    }

    *lfsr = state;
    return (uint8_t) (state & 1u);
}

static uint8_t lfsr_next_byte(uint16_t *lfsr)
{
    uint8_t byte = 0;

    for (uint8_t i = 0; i < 8u; ++i) {
        byte |= (uint8_t) (lfsr_next_bit(lfsr) << i);
    }

    return byte;
}

static uint16_t crc16_update(uint16_t crc, uint8_t data)
{
    crc ^= data;

    for (uint8_t i = 0; i < 8; ++i) {
        if ((crc & 1u) != 0u) {
            crc = (uint16_t) ((crc >> 1) ^ 0xA001u);
        } else {
            crc >>= 1;
        }
    }

    return crc;
}

static uint8_t scrambler_next(uint16_t *state)
{
    uint16_t s = *state;
    uint8_t const out = (uint8_t) (((s >> 4) ^ (s >> 8)) & 1u);

    if (s == 0u) {
        s = BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED;
    }

    s = (uint16_t) ((s >> 1) | ((uint16_t) out << 8));
    *state = s;
    return out;
}

static void build_tx_frame(baudpunk_modem_dsp_state_t *state)
{
    uint8_t const payload_len = BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES;
    uint16_t crc = 0xFFFFu;

    state->data_tx_frame[0] = payload_len;
    crc = crc16_update(crc, payload_len);

    for (uint8_t i = 0; i < payload_len; ++i) {
        uint8_t const b = lfsr_next_byte(&state->data_tx_lfsr);

        state->data_tx_frame[1u + i] = b;
        crc = crc16_update(crc, b);
    }

    state->data_tx_frame[1u + payload_len] = (uint8_t) (crc & 0xFFu);
    state->data_tx_frame[2u + payload_len] = (uint8_t) ((crc >> 8) & 0xFFu);
    state->data_tx_frame_len = (uint8_t) (payload_len + 3u);
    state->data_tx_frame_byte_index = 0;
    state->data_tx_frame_bit_index = 0;
    state->data_tx_scrambler = BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED;
    state->data_tx_sync_word = BAUDPUNK_MODEM_DATA_SYNC_WORD;
    state->data_tx_sync_bits_remaining = 16u;
}

static void reset_data_mode(baudpunk_modem_dsp_state_t *state)
{
    state->data_tx_symbols = 0;
    state->data_rx_symbols = 0;
    state->data_last_tx_symbol = 0;
    state->data_last_rx_symbol = 0;
    state->data_rx_carrier_power = 0;
    state->data_tx_bytes = 0;
    state->data_rx_bytes = 0;
    state->data_rx_frame_errors = 0;
    state->data_rx_sync_locked = false;
    state->data_tx_lfsr = 0xACE1u;
    state->data_tx_symbol_phase_rad = 0.0f;
    state->data_tx_symbol_clock = 0.0f;
    state->data_tx_scrambler = BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED;
    state->data_tx_sync_word = BAUDPUNK_MODEM_DATA_SYNC_WORD;
    state->data_tx_sync_bits_remaining = 16u;
    state->data_tx_frame_len = 0;
    state->data_tx_frame_byte_index = 0;
    state->data_tx_frame_bit_index = 0;
    state->data_rx_carrier_phase_rad = 0.0f;
    state->data_rx_symbol_clock = 0.0f;
    state->data_rx_i_accum = 0.0f;
    state->data_rx_q_accum = 0.0f;
    state->data_rx_frame_byte = 0;
    state->data_rx_frame_bit_index = 0;
    state->data_rx_frame_expected_len = 0;
    state->data_rx_frame_payload_index = 0;
    state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC;
    memset(state->data_rx_frame_payload, 0, sizeof(state->data_rx_frame_payload));
    state->data_rx_sync_shift = 0;
    state->data_rx_descrambler = BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED;
    state->data_rx_crc_calc = 0xFFFFu;
    state->data_rx_crc_recv = 0;
    state->data_rx_carrier_good_symbols = 0;
    state->data_rx_carrier_bad_symbols = 0;
    state->data_rx_valid_frame_streak = 0;
    state->data_rx_frame_error_streak = 0;
    state->data_rx_in_frame = false;
    state->data_carrier_detected = false;

    build_tx_frame(state);
}

static uint32_t next_tx_symbol(baudpunk_modem_dsp_state_t *state)
{
    uint8_t tx_bit;

    if (state->data_loopback_enabled && state->data_rx_symbols > 0u) {
        tx_bit = state->data_last_rx_symbol & 0x1u;
    } else {
        if (state->data_tx_frame_len == 0u || state->data_tx_frame_byte_index >= state->data_tx_frame_len) {
            build_tx_frame(state);
        }

        if (state->data_tx_sync_bits_remaining > 0u) {
            uint8_t const bit_index = (uint8_t) (state->data_tx_sync_bits_remaining - 1u);
            tx_bit = (uint8_t) ((state->data_tx_sync_word >> bit_index) & 0x1u);
            state->data_tx_sync_bits_remaining--;
        } else {
            uint8_t const frame_byte = state->data_tx_frame[state->data_tx_frame_byte_index];
            uint8_t const plain_bit = (uint8_t) ((frame_byte >> state->data_tx_frame_bit_index) & 0x1u);

            tx_bit = (uint8_t) (plain_bit ^ scrambler_next(&state->data_tx_scrambler));

            state->data_tx_frame_bit_index++;
            if (state->data_tx_frame_bit_index >= 8u) {
                state->data_tx_frame_bit_index = 0;
                state->data_tx_frame_byte_index++;
            }
        }
    }

    if (state->data_tx_frame_len >= 3u &&
        state->data_tx_sync_bits_remaining == 0u &&
        state->data_tx_frame_byte_index >= state->data_tx_frame_len) {
        if (state->data_tx_bytes < (UINT32_MAX - BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES)) {
            state->data_tx_bytes += BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES;
        } else {
            state->data_tx_bytes = UINT32_MAX;
        }
        build_tx_frame(state);
    }

    return tx_bit;
}

static void consume_rx_symbol(baudpunk_modem_dsp_state_t *state, uint32_t rx_symbol)
{
    uint8_t const bit = (uint8_t) (rx_symbol & 0x1u);

    if (state->data_rx_frame_state == BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC) {
        state->data_rx_sync_shift = (uint16_t) ((state->data_rx_sync_shift << 1) | bit);

        if (state->data_rx_sync_shift == BAUDPUNK_MODEM_DATA_SYNC_WORD) {
            state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_LEN;
            state->data_rx_frame_bit_index = 0;
            state->data_rx_frame_byte = 0;
            state->data_rx_frame_expected_len = 0;
            state->data_rx_frame_payload_index = 0;
            state->data_rx_crc_calc = 0xFFFFu;
            state->data_rx_crc_recv = 0;
            state->data_rx_descrambler = BAUDPUNK_MODEM_DATA_SCRAMBLER_SEED;
            state->data_rx_in_frame = true;
        }

        return;
    }

    {
        uint8_t const plain_bit = (uint8_t) (bit ^ scrambler_next(&state->data_rx_descrambler));
        state->data_rx_frame_byte |= (uint8_t) (plain_bit << state->data_rx_frame_bit_index);
        state->data_rx_frame_bit_index++;
    }

    if (state->data_rx_frame_bit_index < 8u) {
        return;
    }

    state->data_rx_frame_bit_index = 0;

    switch (state->data_rx_frame_state) {
    case BAUDPUNK_MODEM_RX_STATE_LEN:
        state->data_rx_frame_expected_len = state->data_rx_frame_byte;
        state->data_rx_crc_calc = crc16_update(state->data_rx_crc_calc, state->data_rx_frame_byte);
        state->data_rx_frame_byte = 0;

        if (state->data_rx_frame_expected_len == 0u ||
            state->data_rx_frame_expected_len > BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES) {
            if (state->data_rx_frame_errors < UINT32_MAX) {
                state->data_rx_frame_errors++;
            }
            if (state->data_rx_frame_error_streak < UINT8_MAX) {
                state->data_rx_frame_error_streak++;
            }
            state->data_rx_valid_frame_streak = 0;
            state->data_rx_sync_locked = false;
            state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC;
            state->data_rx_in_frame = false;
            break;
        }

        state->data_rx_frame_payload_index = 0;
        state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_PAYLOAD;
        break;

    case BAUDPUNK_MODEM_RX_STATE_PAYLOAD:
        if (state->data_rx_frame_payload_index < BAUDPUNK_MODEM_DATA_MAX_PAYLOAD_BYTES) {
            state->data_rx_frame_payload[state->data_rx_frame_payload_index] = state->data_rx_frame_byte;
        }
        state->data_rx_crc_calc = crc16_update(state->data_rx_crc_calc, state->data_rx_frame_byte);
        state->data_rx_frame_payload_index++;
        state->data_rx_frame_byte = 0;

        if (state->data_rx_frame_payload_index >= state->data_rx_frame_expected_len) {
            state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_CRC_LO;
        }
        break;

    case BAUDPUNK_MODEM_RX_STATE_CRC_LO:
        state->data_rx_crc_recv = state->data_rx_frame_byte;
        state->data_rx_frame_byte = 0;
        state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_CRC_HI;
        break;

    case BAUDPUNK_MODEM_RX_STATE_CRC_HI:
        state->data_rx_crc_recv |= (uint16_t) ((uint16_t) state->data_rx_frame_byte << 8);
        state->data_rx_frame_byte = 0;

        if (state->data_rx_crc_recv == state->data_rx_crc_calc) {
            if (state->data_rx_bytes < (UINT32_MAX - state->data_rx_frame_expected_len)) {
                state->data_rx_bytes += state->data_rx_frame_expected_len;
            } else {
                state->data_rx_bytes = UINT32_MAX;
            }
            if (state->data_rx_valid_frame_streak < UINT8_MAX) {
                state->data_rx_valid_frame_streak++;
            }
            state->data_rx_frame_error_streak = 0;
        } else {
            if (state->data_rx_frame_errors < UINT32_MAX) {
                state->data_rx_frame_errors++;
            }
            if (state->data_rx_frame_error_streak < UINT8_MAX) {
                state->data_rx_frame_error_streak++;
            }
            state->data_rx_valid_frame_streak = 0;
        }

        state->data_rx_sync_locked = state->data_rx_valid_frame_streak >= BAUDPUNK_MODEM_DATA_SYNC_MIN_VALID;
        state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC;
        state->data_rx_in_frame = false;
        break;

    default:
        state->data_rx_frame_state = BAUDPUNK_MODEM_RX_STATE_WAIT_SYNC;
        state->data_rx_frame_byte = 0;
        state->data_rx_frame_bit_index = 0;
        state->data_rx_in_frame = false;
        break;
    }
}

static void enter_phase(baudpunk_modem_dsp_state_t *state, baudpunk_modem_dsp_phase_t phase)
{
    state->phase = phase;
    state->phase_sample_count = 0;

    if (phase == BAUDPUNK_MODEM_DSP_PHASE_LISTEN) {
        state->stable_call_tone_frames = 0;
        state->stable_ansam_frames = 0;
        state->ansam_env_avg = 0.0f;
        state->ansam_env_dev_avg = 0.0f;
        state->ansam_am_good_frames = 0;
        state->call_tone_detected = false;
    }

    if (phase == BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX) {
        state->ansam_am_phase_rad = 0.0f;
    }

    if (phase == BAUDPUNK_MODEM_DSP_PHASE_TRAINING ||
        phase == BAUDPUNK_MODEM_DSP_PHASE_DATA) {
        if (state->role == BAUDPUNK_MODEM_ROLE_ANSWERER) {
            state->data_tx_carrier_hz = BAUDPUNK_MODEM_ANSWERER_CARRIER_HZ;
            state->data_rx_carrier_hz = BAUDPUNK_MODEM_ORIGINATOR_CARRIER_HZ;
        } else {
            state->data_tx_carrier_hz = BAUDPUNK_MODEM_ORIGINATOR_CARRIER_HZ;
            state->data_rx_carrier_hz = BAUDPUNK_MODEM_ANSWERER_CARRIER_HZ;
        }
    }

    if (phase == BAUDPUNK_MODEM_DSP_PHASE_DATA) {
        state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NONE;
        reset_data_mode(state);
    }
}

static void configure_voiceband_filters(baudpunk_modem_dsp_state_t *state)
{
    if (state == NULL || state->sample_rate_hz == 0) {
        return;
    }

    float const sample_rate = (float) state->sample_rate_hz;
    float const max_normalized = 0.49f;
    float hpf_f = BAUDPUNK_MODEM_VOICE_HPF_HZ / sample_rate;
    float lpf_f = BAUDPUNK_MODEM_VOICE_LPF_HZ / sample_rate;

    if (hpf_f < 0.0001f) {
        hpf_f = 0.0001f;
    }
    if (lpf_f > max_normalized) {
        lpf_f = max_normalized;
    }
    if (lpf_f <= hpf_f) {
        lpf_f = hpf_f + 0.05f;
        if (lpf_f > max_normalized) {
            lpf_f = max_normalized;
        }
    }

    (void) dsps_biquad_gen_hpf_f32(state->rx_hpf_coeffs, hpf_f, BAUDPUNK_MODEM_VOICE_Q);
    (void) dsps_biquad_gen_lpf_f32(state->rx_lpf_coeffs, lpf_f, BAUDPUNK_MODEM_VOICE_Q);
    (void) dsps_biquad_gen_hpf_f32(state->tx_hpf_coeffs, hpf_f, BAUDPUNK_MODEM_VOICE_Q);
    (void) dsps_biquad_gen_lpf_f32(state->tx_lpf_coeffs, lpf_f, BAUDPUNK_MODEM_VOICE_Q);

    memset(state->rx_hpf_w, 0, sizeof(state->rx_hpf_w));
    memset(state->rx_lpf_w, 0, sizeof(state->rx_lpf_w));
    memset(state->tx_hpf_w, 0, sizeof(state->tx_hpf_w));
    memset(state->tx_lpf_w, 0, sizeof(state->tx_lpf_w));
}

static float soft_limit(float sample)
{
    return tanhf(sample / BAUDPUNK_MODEM_SOFT_LIMIT_LEVEL) * BAUDPUNK_MODEM_SOFT_LIMIT_LEVEL;
}

static float volume_q8_8_to_linear(int16_t volume_q8_8)
{
    float const db = (float) volume_q8_8 / 256.0f;
    float const gain = powf(10.0f, db / 20.0f);
    if (gain < 0.0f) {
        return 0.0f;
    }
    if (gain > 1.0f) {
        return 1.0f;
    }
    return gain;
}

static inline int16_t clip_i16(float v)
{
    if (v > 32767.0f) {
        return 32767;
    }
    if (v < -32768.0f) {
        return -32768;
    }
    return (int16_t) v;
}

static uint32_t float_to_u32_sat(float v)
{
    if (v <= 0.0f) {
        return 0;
    }
    if (v >= (float) UINT32_MAX) {
        return UINT32_MAX;
    }
    return (uint32_t) v;
}

static bool ansam_am_qualified(baudpunk_modem_dsp_state_t *state, float p2100)
{
    float const env = sqrtf(p2100);
    float const alpha = 0.08f;

    state->ansam_env_avg += alpha * (env - state->ansam_env_avg);
    {
        float const dev = fabsf(env - state->ansam_env_avg);
        state->ansam_env_dev_avg += alpha * (dev - state->ansam_env_dev_avg);
    }

    if (state->ansam_env_dev_avg >= BAUDPUNK_MODEM_ANSAM_AM_MIN_DEV) {
        if (state->ansam_am_good_frames < UINT16_MAX) {
            state->ansam_am_good_frames++;
        }
    } else if (state->ansam_am_good_frames > 0u) {
        state->ansam_am_good_frames--;
    }

    return state->ansam_am_good_frames >= BAUDPUNK_MODEM_ANSAM_AM_GOOD_FRAMES;
}

void baudpunk_modem_dsp_init(baudpunk_modem_dsp_state_t *state, uint32_t sample_rate_hz)
{
    if (state == NULL) {
        return;
    }

    state->sample_rate_hz = sample_rate_hz;
    state->phase = BAUDPUNK_MODEM_DSP_PHASE_LISTEN;
    state->call_tone_detected = false;
    state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NONE;
    state->tx_nco_phase_rad = 0.0f;
    state->phase_sample_count = 0;
    state->stable_call_tone_frames = 0;
    state->stable_ansam_frames = 0;
    state->ci_retry_count = 0;
    state->current_tx_freq_hz = 0;
    state->last_p1300 = 0;
    state->last_p2100 = 0;
    state->data_tx_symbols = 0;
    state->data_rx_symbols = 0;
    state->data_last_tx_symbol = 0;
    state->data_last_rx_symbol = 0;
    state->data_rx_carrier_power = 0;
    state->data_tx_bytes = 0;
    state->data_rx_bytes = 0;
    state->data_rx_frame_errors = 0;
    state->data_retrain_events = 0;
    state->data_rx_sync_locked = false;
    state->data_loopback_enabled = false;
    state->audio_loopback_enabled = false;
    state->role = BAUDPUNK_MODEM_ROLE_UNKNOWN;
    state->data_tx_carrier_hz = BAUDPUNK_MODEM_ORIGINATOR_CARRIER_HZ;
    state->data_rx_carrier_hz = BAUDPUNK_MODEM_ANSWERER_CARRIER_HZ;
    state->ansam_am_phase_rad = 0.0f;
    state->ansam_env_avg = 0.0f;
    state->ansam_env_dev_avg = 0.0f;
    state->ansam_am_good_frames = 0;
    state->user_rx_gain = 1.0f;
    state->user_tx_gain = 1.0f;
    state->user_mute = false;
    reset_data_mode(state);

    configure_voiceband_filters(state);
}

void baudpunk_modem_dsp_set_sample_rate(baudpunk_modem_dsp_state_t *state, uint32_t sample_rate_hz)
{
    if (state == NULL || sample_rate_hz == 0) {
        return;
    }

    state->sample_rate_hz = sample_rate_hz;
    state->tx_nco_phase_rad = 0.0f;
    state->phase_sample_count = 0;
    state->stable_call_tone_frames = 0;
    state->data_retrain_events = 0;
    state->stable_ansam_frames = 0;
    state->current_tx_freq_hz = 0;
    state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NONE;
    state->ci_retry_count = 0;
    state->role = BAUDPUNK_MODEM_ROLE_UNKNOWN;
    state->data_tx_carrier_hz = BAUDPUNK_MODEM_ORIGINATOR_CARRIER_HZ;
    state->data_rx_carrier_hz = BAUDPUNK_MODEM_ANSWERER_CARRIER_HZ;
    state->ansam_am_phase_rad = 0.0f;
    state->ansam_env_avg = 0.0f;
    state->ansam_env_dev_avg = 0.0f;
    state->ansam_am_good_frames = 0;
    reset_data_mode(state);

    configure_voiceband_filters(state);
}

void baudpunk_modem_dsp_set_audio_controls(baudpunk_modem_dsp_state_t *state, bool mute, int16_t volume_q8_8)
{
    if (state == NULL) {
        return;
    }

    state->user_mute = mute;
    state->user_rx_gain = volume_q8_8_to_linear(volume_q8_8);
    state->user_tx_gain = state->user_rx_gain;
}

void baudpunk_modem_dsp_set_loopback_mode(baudpunk_modem_dsp_state_t *state, bool enabled)
{
    if (state == NULL) {
        return;
    }

    state->data_loopback_enabled = enabled;
}

void baudpunk_modem_dsp_set_audio_loopback_mode(baudpunk_modem_dsp_state_t *state, bool enabled)
{
    if (state == NULL) {
        return;
    }

    state->audio_loopback_enabled = enabled;
}

void baudpunk_modem_dsp_process_i16(
    baudpunk_modem_dsp_state_t *state,
    const int16_t *rx_samples,
    int16_t *tx_samples,
    size_t sample_count
)
{
    if (state == NULL || rx_samples == NULL || tx_samples == NULL || sample_count == 0) {
        return;
    }

    if (state->sample_rate_hz == 0) {
        state->sample_rate_hz = 16000;
    }

    float const sample_rate = (float) state->sample_rate_hz;
    float const tx_phase_step_data = (2.0f * (float) M_PI * state->data_tx_carrier_hz) / sample_rate;
    float const rx_phase_step_data = (2.0f * (float) M_PI * state->data_rx_carrier_hz) / sample_rate;
    float const symbol_step = BAUDPUNK_MODEM_DATA_SYMBOL_RATE / sample_rate;
    float phase = state->tx_nco_phase_rad;
    float data_rx_phase = state->data_rx_carrier_phase_rad;
    size_t offset = 0;

    while (offset < sample_count) {
        size_t const n = (sample_count - offset) > BAUDPUNK_MODEM_MAX_FRAME_SAMPLES ? BAUDPUNK_MODEM_MAX_FRAME_SAMPLES : (sample_count - offset);

        float rx_f[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float rx_voice[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float rx_scaled[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float rx_mix[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float tx_voice[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float ref_cos_1300[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float ref_sin_1300[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float ref_cos_2100[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];
        float ref_sin_2100[BAUDPUNK_MODEM_MAX_FRAME_SAMPLES];

        for (size_t i = 0; i < n; ++i) {
            rx_f[i] = (float) rx_samples[offset + i];
        }

        float const rx_gain = state->user_mute ? 0.0f : state->user_rx_gain;
        (void) dsps_mulc_f32_ansi(rx_f, rx_f, (int) n, rx_gain, 1, 1);
    (void) dsps_biquad_f32_ansi(rx_f, rx_voice, (int) n, state->rx_hpf_coeffs, state->rx_hpf_w);
    (void) dsps_biquad_f32_ansi(rx_voice, rx_voice, (int) n, state->rx_lpf_coeffs, state->rx_lpf_w);
    (void) dsps_mulc_f32_ansi(rx_voice, rx_scaled, (int) n, BAUDPUNK_MODEM_RX_FALLBACK_GAIN, 1, 1);
    (void) dsps_mulc_f32_ansi(rx_voice, rx_mix, (int) n, BAUDPUNK_MODEM_RX_MIX_GAIN, 1, 1);

        for (size_t i = 0; i < n; ++i) {
            float const sample_pos = (float) i;
            float const angle_1300 = (2.0f * (float) M_PI * BAUDPUNK_MODEM_CALL_TONE_HZ * sample_pos) / sample_rate;
            float const angle_2100 = (2.0f * (float) M_PI * BAUDPUNK_MODEM_ANSAM_HZ * sample_pos) / sample_rate;
            ref_cos_1300[i] = cosf(angle_1300);
            ref_sin_1300[i] = sinf(angle_1300);
            ref_cos_2100[i] = cosf(angle_2100);
            ref_sin_2100[i] = sinf(angle_2100);
        }

        float i1300 = 0.0f;
        float q1300 = 0.0f;
        float i2100 = 0.0f;
        float q2100 = 0.0f;

        (void) dsps_dotprod_f32_ansi(rx_voice, ref_cos_1300, &i1300, (int) n);
        (void) dsps_dotprod_f32_ansi(rx_voice, ref_sin_1300, &q1300, (int) n);
        (void) dsps_dotprod_f32_ansi(rx_voice, ref_cos_2100, &i2100, (int) n);
        (void) dsps_dotprod_f32_ansi(rx_voice, ref_sin_2100, &q2100, (int) n);

        float const p1300 = (i1300 * i1300) + (q1300 * q1300);
        float const p2100 = (i2100 * i2100) + (q2100 * q2100);
        state->last_p1300 = float_to_u32_sat(p1300);
        state->last_p2100 = float_to_u32_sat(p2100);

        if (p1300 > BAUDPUNK_MODEM_CALL_TONE_THRESH && p1300 > (p2100 * 1.4f)) {
            if (state->stable_call_tone_frames < UINT32_MAX) {
                state->stable_call_tone_frames++;
            }
        } else if (state->stable_call_tone_frames > 0) {
            state->stable_call_tone_frames--;
        }

        if (!state->call_tone_detected && state->stable_call_tone_frames >= BAUDPUNK_MODEM_CALL_TONE_FRAMES) {
            state->call_tone_detected = true;
        }

        if (p2100 > BAUDPUNK_MODEM_ANSAM_THRESH && p2100 > (p1300 * 1.2f)) {
            if (state->stable_ansam_frames < UINT32_MAX) {
                state->stable_ansam_frames++;
            }
            (void) ansam_am_qualified(state, p2100);
        } else if (state->stable_ansam_frames > 0) {
            state->stable_ansam_frames--;
            if (state->ansam_am_good_frames > 0u) {
                state->ansam_am_good_frames--;
            }
        }

        /* --- Role detection and phase transitions --- */
        switch (state->phase) {
        case BAUDPUNK_MODEM_DSP_PHASE_LISTEN: {
            uint32_t const listen_win =
                (state->sample_rate_hz * BAUDPUNK_MODEM_LISTEN_WINDOW_MS) / 1000u;
            if (state->stable_call_tone_frames >= BAUDPUNK_MODEM_CALL_TONE_FRAMES) {
                /* Heard CI from remote → we are answerer */
                state->role = BAUDPUNK_MODEM_ROLE_ANSWERER;
                state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NONE;
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX);
            } else if (state->phase_sample_count >= listen_win) {
                /* No CI in window → assume originator role */
                state->role = BAUDPUNK_MODEM_ROLE_ORIGINATOR;
                state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NO_CI;
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_CI_TX);
            }
            break;
        }
        case BAUDPUNK_MODEM_DSP_PHASE_CI_TX: {
            uint32_t const ci_timeout =
                (state->sample_rate_hz * BAUDPUNK_MODEM_CI_TX_TIMEOUT_MS) / 1000u;
            if (state->stable_ansam_frames >= BAUDPUNK_MODEM_ANSAM_FRAMES &&
                state->ansam_am_good_frames >= BAUDPUNK_MODEM_ANSAM_AM_GOOD_FRAMES) {
                /* ANSam with valid AM envelope detected → begin training */
                state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NONE;
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_TRAINING);
            } else if (state->stable_ansam_frames >= BAUDPUNK_MODEM_ANSAM_FRAMES &&
                       state->ansam_am_good_frames < BAUDPUNK_MODEM_ANSAM_AM_GOOD_FRAMES) {
                state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_ANSAM_AM_INVALID;
            } else if (state->phase_sample_count >= ci_timeout) {
                /* No response → reset and try again */
                if (state->ci_retry_count < UINT32_MAX) {
                    state->ci_retry_count++;
                }
                state->last_negotiation_failure = BAUDPUNK_MODEM_NEG_FAIL_NO_ANSAM;
                state->role = BAUDPUNK_MODEM_ROLE_UNKNOWN;
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_LISTEN);
            }
            break;
        }
        case BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX: {
            uint32_t const ansam_dur =
                (state->sample_rate_hz * BAUDPUNK_MODEM_ANSAM_TX_DURATION_MS) / 1000u;
            if (state->phase_sample_count >= ansam_dur) {
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_TRAINING);
            }
            break;
        }
        case BAUDPUNK_MODEM_DSP_PHASE_TRAINING: {
            uint32_t const train_dur =
                (state->sample_rate_hz * BAUDPUNK_MODEM_TRAINING_DURATION_MS) / 1000u;
            if (state->phase_sample_count >= train_dur) {
                enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_DATA);
            }
            break;
        }
        case BAUDPUNK_MODEM_DSP_PHASE_DATA:
        default:
            break;
        }

        float tx_freq = 0.0f;
        switch (state->phase) {
        case BAUDPUNK_MODEM_DSP_PHASE_LISTEN:   tx_freq = 0.0f;                         break;
        case BAUDPUNK_MODEM_DSP_PHASE_CI_TX:    tx_freq = BAUDPUNK_MODEM_CALL_TONE_HZ;  break;
        case BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX: tx_freq = BAUDPUNK_MODEM_ANSAM_HZ;      break;
        case BAUDPUNK_MODEM_DSP_PHASE_TRAINING: tx_freq = state->data_tx_carrier_hz;    break;
        case BAUDPUNK_MODEM_DSP_PHASE_DATA:     tx_freq = state->data_tx_carrier_hz;    break;
        default:
            tx_freq = 0.0f;
            enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_LISTEN);
            break;
        }

        if (state->audio_loopback_enabled) {
            state->current_tx_freq_hz = 0;
        } else {
            state->current_tx_freq_hz = float_to_u32_sat(tx_freq);
        }

        float const phase_step = (2.0f * (float) M_PI * tx_freq) / sample_rate;
        bool retrain_requested = false;

        for (size_t i = 0; i < n; ++i) {
            float out;
            float const in_scaled = rx_scaled[i];

            if (state->audio_loopback_enabled) {
                out = in_scaled;
            } else if (state->phase == BAUDPUNK_MODEM_DSP_PHASE_DATA) {
                float const rx_i = rx_voice[i] * cosf(data_rx_phase);
                float const rx_q = rx_voice[i] * -sinf(data_rx_phase);
                uint32_t carrier_power;

                state->data_rx_i_accum += rx_i;
                state->data_rx_q_accum += rx_q;
                state->data_rx_symbol_clock += symbol_step;

                while (state->data_rx_symbol_clock >= 1.0f) {
                    state->data_rx_symbol_clock -= 1.0f;
                    carrier_power = float_to_u32_sat(
                        (state->data_rx_i_accum * state->data_rx_i_accum) +
                        (state->data_rx_q_accum * state->data_rx_q_accum)
                    );
                    state->data_rx_carrier_power = carrier_power;
                    if (carrier_power >= BAUDPUNK_MODEM_DATA_CARRIER_PWR_UP) {
                        if (state->data_rx_carrier_good_symbols < UINT16_MAX) {
                            state->data_rx_carrier_good_symbols++;
                        }
                        state->data_rx_carrier_bad_symbols = 0;
                    } else if (carrier_power <= BAUDPUNK_MODEM_DATA_CARRIER_PWR_DOWN) {
                        if (state->data_rx_carrier_bad_symbols < UINT16_MAX) {
                            state->data_rx_carrier_bad_symbols++;
                        }
                        if (state->data_rx_carrier_good_symbols > 0u) {
                            state->data_rx_carrier_good_symbols--;
                        }
                    }

                    state->data_carrier_detected = state->data_rx_carrier_good_symbols >= BAUDPUNK_MODEM_DATA_CARRIER_GOOD_MIN;
                    state->data_last_rx_symbol = state->data_rx_i_accum >= 0.0f ? 1u : 0u;
                    consume_rx_symbol(state, state->data_last_rx_symbol);
                    if (state->data_rx_symbols < UINT32_MAX) {
                        state->data_rx_symbols++;
                    }
                    state->data_rx_i_accum = 0.0f;
                    state->data_rx_q_accum = 0.0f;
                }

                state->data_tx_symbol_clock += symbol_step;
                while (state->data_tx_symbol_clock >= 1.0f) {
                    uint32_t const tx_symbol = next_tx_symbol(state);

                    state->data_tx_symbol_clock -= 1.0f;
                    state->data_last_tx_symbol = tx_symbol;
                    state->data_tx_symbol_phase_rad = tx_symbol != 0u ? 0.0f : (float) M_PI;
                    if (state->data_tx_symbols < UINT32_MAX) {
                        state->data_tx_symbols++;
                    }
                }

                if (state->data_carrier_detected &&
                    (state->data_rx_carrier_bad_symbols >= BAUDPUNK_MODEM_DATA_CARRIER_BAD_MAX ||
                     state->data_rx_frame_error_streak >= BAUDPUNK_MODEM_DATA_RETRAIN_ERR_BURST)) {
                    if (state->data_retrain_events < UINT32_MAX) {
                        state->data_retrain_events++;
                    }
                    retrain_requested = true;
                    enter_phase(state, BAUDPUNK_MODEM_DSP_PHASE_TRAINING);
                    tx_freq = 0.0f;
                    state->current_tx_freq_hz = 0;
                }

                if (retrain_requested) {
                    out = in_scaled;
                } else {
                    float const carrier = sinf(phase + state->data_tx_symbol_phase_rad) * BAUDPUNK_MODEM_TX_LEVEL;
                    out = carrier + rx_mix[i];
                }

                phase += tx_phase_step_data;
                if (phase > (2.0f * (float) M_PI)) {
                    phase -= (2.0f * (float) M_PI);
                }
                data_rx_phase += rx_phase_step_data;
                if (data_rx_phase > (2.0f * (float) M_PI)) {
                    data_rx_phase -= (2.0f * (float) M_PI);
                }
            } else if (state->phase == BAUDPUNK_MODEM_DSP_PHASE_ANSAM_TX) {
                float const am_step =
                    (2.0f * (float) M_PI * BAUDPUNK_MODEM_ANSAM_AM_HZ) / sample_rate;
                state->ansam_am_phase_rad += am_step;
                if (state->ansam_am_phase_rad > (2.0f * (float) M_PI)) {
                    state->ansam_am_phase_rad -= (2.0f * (float) M_PI);
                }
                float const am =
                    1.0f + BAUDPUNK_MODEM_ANSAM_AM_DEPTH * sinf(state->ansam_am_phase_rad);
                out = sinf(phase) * am * BAUDPUNK_MODEM_TX_LEVEL + rx_mix[i];
                phase += phase_step;
                if (phase > (2.0f * (float) M_PI)) {
                    phase -= (2.0f * (float) M_PI);
                }
            } else if (state->phase == BAUDPUNK_MODEM_DSP_PHASE_TRAINING) {
                /* S1: constant mark symbol = continuous carrier at training freq */
                out = sinf(phase) * BAUDPUNK_MODEM_TX_LEVEL + rx_mix[i];
                phase += phase_step;
                if (phase > (2.0f * (float) M_PI)) {
                    phase -= (2.0f * (float) M_PI);
                }
            } else if (tx_freq > 0.0f) {
                float const tone = sinf(phase) * BAUDPUNK_MODEM_TX_LEVEL;
                out = tone + rx_mix[i];
                phase += phase_step;
                if (phase > (2.0f * (float) M_PI)) {
                    phase -= (2.0f * (float) M_PI);
                }
            } else {
                out = in_scaled;
            }

            tx_voice[i] = out * state->user_tx_gain;
        }

        (void) dsps_biquad_f32_ansi(tx_voice, tx_voice, (int) n, state->tx_hpf_coeffs, state->tx_hpf_w);
        (void) dsps_biquad_f32_ansi(tx_voice, tx_voice, (int) n, state->tx_lpf_coeffs, state->tx_lpf_w);

        for (size_t i = 0; i < n; ++i) {
            tx_samples[offset + i] = clip_i16(soft_limit(tx_voice[i]));
        }

        offset += n;
    }

    state->phase_sample_count += (uint32_t) sample_count;
    state->tx_nco_phase_rad = phase;
    state->data_rx_carrier_phase_rad = data_rx_phase;
}
