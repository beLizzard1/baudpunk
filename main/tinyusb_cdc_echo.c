#include "sdkconfig.h"

#include <stdbool.h>
#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#include "baudpunk_usb_mode.h"
#include "baudpunk_control.h"
#include "modem_dsp.h"
#include "esp_log.h"
#include "esp_private/usb_phy.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/usb_reg.h"
#include "soc/usb_struct.h"
#include "tusb.h"
#include "usb_http_api.h"
#include "usb_lwip_netif.h"

#define BAUDPUNK_USB_RHPORT      0

enum {
    BAUDPUNK_CMD_LINK_UP      = 0x10,
    BAUDPUNK_CMD_LINK_DOWN    = 0x11,
    BAUDPUNK_CMD_AUDIO_ON     = 0x20,
    BAUDPUNK_CMD_AUDIO_OFF    = 0x21
};

#if CFG_TUD_AUDIO
enum {
    UAC2_ENTITY_CLOCK            = 0x04,
    UAC2_ENTITY_SPK_FEATURE_UNIT = 0x02,
};

enum {
    BAUDPUNK_AUDIO_VOLUME_0_DB  = 0,
    BAUDPUNK_AUDIO_VOLUME_50_DB = 12800,
};
#endif

static const char *TAG = "baudpunk_usb";

uint8_t tud_network_mac_address[6] = {0x02, 0x42, 0x50, 0x10, 0x00, 0x01};

static usb_phy_handle_t s_usb_phy;

static struct {
    bool mounted;
    bool link_up;
    bool pending_usb_mode_switch;
    uint8_t last_command;
    baudpunk_usb_mode_t usb_mode;
    baudpunk_usb_mode_t next_usb_mode;
    uint32_t rx_packets;
    uint32_t rx_bytes;
    TickType_t usb_mode_switch_at;
#if CFG_TUD_AUDIO
    uint32_t audio_sample_rate;
    int8_t audio_mute[2];
    int16_t audio_volume[2];
    uint8_t audio_rx[CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX];
    uint8_t audio_tx[CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX];
    baudpunk_modem_dsp_state_t modem_dsp;
#endif
} s_state;

static void queue_status_report(uint8_t reason)
{
    s_state.last_command = reason;
}

static void set_link_state(bool up)
{
    s_state.link_up = up;

    if (tud_ready()) {
        tud_network_link_state(BAUDPUNK_USB_RHPORT, up);
    }

    baudpunk_usb_net_set_link(up);

    ESP_LOGI(TAG, "network link %s", up ? "up" : "down");
}

static void schedule_usb_mode_switch(baudpunk_usb_mode_t mode)
{
    if (s_state.usb_mode == mode && !s_state.pending_usb_mode_switch) {
        ESP_LOGI(TAG, "USB mode already %u", (unsigned) mode);
        return;
    }

    baudpunk_usb_mode_set(mode);
    s_state.next_usb_mode = mode;
    s_state.pending_usb_mode_switch = true;
    s_state.usb_mode_switch_at = xTaskGetTickCount() + pdMS_TO_TICKS(250);
    ESP_LOGI(TAG, "scheduled reboot into USB mode %u", (unsigned) mode);
}

#if CFG_TUD_AUDIO
static void sync_dsp_audio_controls(void)
{
    baudpunk_modem_dsp_set_audio_controls(
        &s_state.modem_dsp,
        s_state.audio_mute[0] != 0,
        s_state.audio_volume[0]
    );
}

static void service_audio_loopback(void)
{
    if (s_state.usb_mode != BAUDPUNK_USB_MODE_AUDIO) {
        return;
    }

    uint16_t available = tud_audio_available();

    if (!available) {
        return;
    }

    uint16_t const max_frame = sizeof(s_state.audio_rx) < sizeof(s_state.audio_tx)
                                   ? (uint16_t) sizeof(s_state.audio_rx)
                                   : (uint16_t) sizeof(s_state.audio_tx);

    if (available > max_frame) {
        available = max_frame;
    }

    available = tud_audio_read(s_state.audio_rx, available);
    if (!available) {
        return;
    }

    if ((available & 0x1u) != 0u) {
        available--;
    }

    if (!available) {
        return;
    }

    size_t const sample_count = available / sizeof(int16_t);

    baudpunk_modem_dsp_process_i16(
        &s_state.modem_dsp,
        (int16_t const *) s_state.audio_rx,
        (int16_t *) s_state.audio_tx,
        sample_count
    );

    (void) tud_audio_write(s_state.audio_tx, available);
}

static bool audio_clock_get_request(uint8_t rhport, audio_control_request_t const *request)
{
    if (request->bControlSelector == AUDIO_CS_CTRL_SAM_FREQ) {
        if (request->bRequest == AUDIO_CS_REQ_CUR) {
            audio_control_cur_4_t curf = { (int32_t) tu_htole32(CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE) };
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &curf, sizeof(curf));
        }

        if (request->bRequest == AUDIO_CS_REQ_RANGE) {
            audio_control_range_4_n_t(1) rangef = {
                .wNumSubRanges = tu_htole16(1),
                .subrange = {
                    {
                        .bMin = (int32_t) CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE,
                        .bMax = (int32_t) CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE,
                        .bRes = 0,
                    },
                },
            };
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &rangef, sizeof(rangef));
        }
    }

    if (request->bControlSelector == AUDIO_CS_CTRL_CLK_VALID &&
        request->bRequest == AUDIO_CS_REQ_CUR) {
        audio_control_cur_1_t cur_valid = { .bCur = 1 };
        return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &cur_valid, sizeof(cur_valid));
    }

    ESP_LOGW(TAG, "unsupported audio clock get selector=%u req=%u", request->bControlSelector, request->bRequest);
    return false;
}

static bool audio_clock_set_request(audio_control_request_t const *request, uint8_t const *buf)
{
    uint32_t const requested_sample_rate = (uint32_t) ((audio_control_cur_4_t const *) buf)->bCur;

    if (request->bControlSelector != AUDIO_CS_CTRL_SAM_FREQ ||
        request->bRequest != AUDIO_CS_REQ_CUR ||
        request->wLength != sizeof(audio_control_cur_4_t)) {
        ESP_LOGW(TAG, "unsupported audio clock set selector=%u req=%u len=%u",
                 request->bControlSelector, request->bRequest, request->wLength);
        return false;
    }

    if (requested_sample_rate != CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE) {
        ESP_LOGW(TAG,
                 "rejecting audio sample rate change to %" PRIu32 "; fixed telephony rate is %u Hz",
                 requested_sample_rate,
                 CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE);
        return false;
    }

    s_state.audio_sample_rate = CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE;
    baudpunk_modem_dsp_set_sample_rate(&s_state.modem_dsp, s_state.audio_sample_rate);
    ESP_LOGI(TAG, "audio sample rate locked at %u Hz telephony profile", CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE);
    return true;
}

static bool audio_feature_unit_get_request(uint8_t rhport, audio_control_request_t const *request)
{
    if (request->bChannelNumber >= TU_ARRAY_SIZE(s_state.audio_mute)) {
        return false;
    }

    if (request->bControlSelector == AUDIO_FU_CTRL_MUTE &&
        request->bRequest == AUDIO_CS_REQ_CUR) {
        audio_control_cur_1_t mute = { .bCur = s_state.audio_mute[request->bChannelNumber] };
        return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &mute, sizeof(mute));
    }

    if (request->bControlSelector == AUDIO_FU_CTRL_VOLUME) {
        if (request->bRequest == AUDIO_CS_REQ_CUR) {
            audio_control_cur_2_t cur_vol = { .bCur = tu_htole16(s_state.audio_volume[request->bChannelNumber]) };
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &cur_vol, sizeof(cur_vol));
        }

        if (request->bRequest == AUDIO_CS_REQ_RANGE) {
            audio_control_range_2_n_t(1) range_vol = {
                .wNumSubRanges = tu_htole16(1),
                .subrange = {
                    {
                        .bMin = tu_htole16(-BAUDPUNK_AUDIO_VOLUME_50_DB),
                        .bMax = tu_htole16(BAUDPUNK_AUDIO_VOLUME_0_DB),
                        .bRes = tu_htole16(256),
                    },
                },
            };
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *) request, &range_vol, sizeof(range_vol));
        }
    }

    ESP_LOGW(TAG, "unsupported audio feature get selector=%u req=%u", request->bControlSelector, request->bRequest);
    return false;
}

static bool audio_feature_unit_set_request(audio_control_request_t const *request, uint8_t const *buf)
{
    if (request->bChannelNumber >= TU_ARRAY_SIZE(s_state.audio_mute) ||
        request->bRequest != AUDIO_CS_REQ_CUR) {
        return false;
    }

    if (request->bControlSelector == AUDIO_FU_CTRL_MUTE &&
        request->wLength == sizeof(audio_control_cur_1_t)) {
        s_state.audio_mute[request->bChannelNumber] = ((audio_control_cur_1_t const *) buf)->bCur;
        if (request->bChannelNumber == 0) {
            sync_dsp_audio_controls();
        }
        ESP_LOGI(TAG, "audio mute ch%u=%d", request->bChannelNumber, s_state.audio_mute[request->bChannelNumber]);
        return true;
    }

    if (request->bControlSelector == AUDIO_FU_CTRL_VOLUME &&
        request->wLength == sizeof(audio_control_cur_2_t)) {
        s_state.audio_volume[request->bChannelNumber] = ((audio_control_cur_2_t const *) buf)->bCur;
        if (request->bChannelNumber == 0) {
            sync_dsp_audio_controls();
        }
        ESP_LOGI(TAG, "audio volume ch%u=%d", request->bChannelNumber, s_state.audio_volume[request->bChannelNumber]);
        return true;
    }

    ESP_LOGW(TAG, "unsupported audio feature set selector=%u req=%u len=%u",
             request->bControlSelector, request->bRequest, request->wLength);
    return false;
}

bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    audio_control_request_t const *request = (audio_control_request_t const *) p_request;

    if (request->bEntityID == UAC2_ENTITY_CLOCK) {
        return audio_clock_get_request(rhport, request);
    }

    if (request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT) {
        return audio_feature_unit_get_request(rhport, request);
    }

    ESP_LOGW(TAG, "unhandled audio get entity=%u selector=%u req=%u",
             request->bEntityID, request->bControlSelector, request->bRequest);
    return false;
}

bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buf)
{
    audio_control_request_t const *request = (audio_control_request_t const *) p_request;
    (void) rhport;

    if (request->bEntityID == UAC2_ENTITY_CLOCK) {
        return audio_clock_set_request(request, buf);
    }

    if (request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT) {
        return audio_feature_unit_set_request(request, buf);
    }

    ESP_LOGW(TAG, "unhandled audio set entity=%u selector=%u req=%u",
             request->bEntityID, request->bControlSelector, request->bRequest);
    return false;
}

bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void) rhport;
    ESP_LOGI(TAG, "audio set interface itf=%u alt=%u",
             tu_u16_low(tu_le16toh(p_request->wIndex)),
             tu_u16_low(tu_le16toh(p_request->wValue)));
    return true;
}

bool tud_audio_set_itf_close_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void) rhport;
    ESP_LOGI(TAG, "audio close interface itf=%u alt=%u",
             tu_u16_low(tu_le16toh(p_request->wIndex)),
             tu_u16_low(tu_le16toh(p_request->wValue)));
    return true;
}
#endif

static void log_usb_regs_if_changed(void)
{
    static struct {
        uint32_t gintsts;
        uint32_t gintmsk;
        uint32_t gotgint;
        uint32_t daint;
        uint32_t dcfg;
        uint32_t dctl;
        uint32_t dsts;
        bool valid;
    } prev;

    struct {
        uint32_t gintsts;
        uint32_t gintmsk;
        uint32_t gotgint;
        uint32_t daint;
        uint32_t dcfg;
        uint32_t dctl;
        uint32_t dsts;
    } cur = {
        .gintsts = USB0.gintsts,
        .gintmsk = USB0.gintmsk,
        .gotgint = USB0.gotgint,
        .daint = USB0.daint,
        .dcfg = USB0.dcfg,
        .dctl = USB0.dctl,
        .dsts = USB0.dsts,
    };

    if (!prev.valid ||
        prev.gintsts != cur.gintsts ||
        prev.gintmsk != cur.gintmsk ||
        prev.gotgint != cur.gotgint ||
        prev.daint != cur.daint ||
        prev.dcfg != cur.dcfg ||
        prev.dctl != cur.dctl ||
        prev.dsts != cur.dsts) {
        ESP_LOGI(TAG,
                 "USB regs gintsts=0x%08" PRIx32 " gintmsk=0x%08" PRIx32 " gotgint=0x%08" PRIx32
                 " daint=0x%08" PRIx32 " dcfg=0x%08" PRIx32 " dctl=0x%08" PRIx32 " dsts=0x%08" PRIx32,
                 cur.gintsts, cur.gintmsk, cur.gotgint, cur.daint, cur.dcfg, cur.dctl, cur.dsts);
        prev.gintsts = cur.gintsts;
        prev.gintmsk = cur.gintmsk;
        prev.gotgint = cur.gotgint;
        prev.daint = cur.daint;
        prev.dcfg = cur.dcfg;
        prev.dctl = cur.dctl;
        prev.dsts = cur.dsts;
        prev.valid = true;
    }
}

static void tinyusb_task(void *arg)
{
    (void) arg;
    TickType_t last_usb_reg_log = 0;

    while (1) {
        tud_task();
#if CFG_TUD_AUDIO
        service_audio_loopback();
#endif
        baudpunk_usb_net_poll();

        TickType_t const now = xTaskGetTickCount();
        if (s_state.pending_usb_mode_switch && (int32_t) (now - s_state.usb_mode_switch_at) >= 0) {
            ESP_LOGI(TAG, "restarting into USB mode %u", (unsigned) s_state.next_usb_mode);
            vTaskDelay(pdMS_TO_TICKS(20));
            esp_restart();
        }

        if (now - last_usb_reg_log >= pdMS_TO_TICKS(1000)) {
            last_usb_reg_log = now;
            log_usb_regs_if_changed();
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void tud_mount_cb(void)
{
    s_state.mounted = true;
    set_link_state(s_state.link_up);
    queue_status_report(0x01);
    ESP_LOGI(TAG, "USB host mounted device");
}

void tud_umount_cb(void)
{
    s_state.mounted = false;
    ESP_LOGI(TAG, "USB host unmounted device");
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    ESP_LOGI(TAG, "USB suspended, remote_wakeup=%u", remote_wakeup_en ? 1 : 0);
}

void tud_resume_cb(void)
{
    ESP_LOGI(TAG, "USB resumed");
    set_link_state(s_state.link_up);
}

void tud_network_init_cb(void)
{
    ESP_LOGI(TAG, "network callback init");
    baudpunk_usb_net_init();
    baudpunk_http_api_init();
    if (tud_ready()) {
        tud_network_link_state(BAUDPUNK_USB_RHPORT, s_state.link_up);
    }
    baudpunk_usb_net_set_link(s_state.link_up);
}

bool tud_network_recv_cb(const uint8_t *src, uint16_t size)
{
    bool const ok = baudpunk_usb_net_recv(src, size);

    s_state.rx_packets = baudpunk_usb_usb_rx_packets();
    s_state.rx_bytes = baudpunk_usb_usb_rx_bytes();
    if ((s_state.rx_packets % 256u) == 1u) {
        ESP_LOGI(TAG, "network rx packet=%" PRIu32 " bytes=%u", s_state.rx_packets, size);
    }
    return ok;
}

uint16_t tud_network_xmit_cb(uint8_t *dst, void *ref, uint16_t arg)
{
    return baudpunk_usb_net_xmit(dst, ref, arg);
}

void tinyusb_baudpunk_init(void)
{
    memset(&s_state, 0, sizeof(s_state));
    s_state.usb_mode = baudpunk_usb_mode_get();
    s_state.next_usb_mode = s_state.usb_mode;
#if CFG_TUD_AUDIO
    s_state.audio_sample_rate = CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE;
    baudpunk_modem_dsp_init(&s_state.modem_dsp, s_state.audio_sample_rate);
    sync_dsp_audio_controls();
#endif
    ESP_LOGI(TAG, "USB mode at boot: %s", s_state.usb_mode == BAUDPUNK_USB_MODE_AUDIO ? "audio" : "base");

    usb_phy_config_t phy_conf = {
        .controller = USB_PHY_CTRL_OTG,
        .target = USB_PHY_TARGET_INT,
        .otg_mode = USB_OTG_MODE_DEVICE,
        .otg_speed = USB_PHY_SPEED_UNDEFINED,
        .ext_io_conf = NULL,
        .otg_io_conf = NULL,
    };
    ESP_ERROR_CHECK(usb_new_phy(&phy_conf, &s_usb_phy));

    tusb_rhport_init_t dev_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_AUTO,
    };
    tusb_init(BAUDPUNK_USB_RHPORT, &dev_init);
    baudpunk_usb_net_init();
    baudpunk_http_api_init();
    set_link_state(true);

    xTaskCreatePinnedToCore(
        tinyusb_task,
        "tinyusb_task",
        4096,
        NULL,
        tskIDLE_PRIORITY + 5,
        NULL,
        0
    );
}

void baudpunk_control_get_status(baudpunk_control_status_t *status)
{
    if (status == NULL) {
        return;
    }

    memset(status, 0, sizeof(*status));
    status->mounted = s_state.mounted;
    status->link_up = s_state.link_up;
    status->management_only = baudpunk_usb_net_management_only();
    baudpunk_usb_net_get_status(&status->net_status);
    status->last_command = s_state.last_command;
    status->usb_mode = s_state.usb_mode;
    status->pending_usb_mode_switch = s_state.pending_usb_mode_switch;
    status->next_usb_mode = s_state.next_usb_mode;
    status->rx_packets = s_state.rx_packets;
    status->rx_bytes = s_state.rx_bytes;
#if CFG_TUD_AUDIO
    status->audio_sample_rate = s_state.audio_sample_rate;
    status->audio_mute = (uint8_t) s_state.audio_mute[0];
    status->dsp_phase = (uint8_t) s_state.modem_dsp.phase;
    status->dsp_role = (uint8_t) s_state.modem_dsp.role;
    status->dsp_last_negotiation_failure = (uint8_t) s_state.modem_dsp.last_negotiation_failure;
    status->dsp_call_tone_detected = s_state.modem_dsp.call_tone_detected ? 1u : 0u;
    status->dsp_stable_call_tone_frames = s_state.modem_dsp.stable_call_tone_frames;
    status->dsp_stable_ansam_frames = s_state.modem_dsp.stable_ansam_frames;
    status->dsp_ci_retry_count = s_state.modem_dsp.ci_retry_count;
    status->dsp_phase_sample_count = s_state.modem_dsp.phase_sample_count;
    status->dsp_current_tx_freq_hz = s_state.modem_dsp.current_tx_freq_hz;
    status->dsp_last_p1300 = s_state.modem_dsp.last_p1300;
    status->dsp_last_p2100 = s_state.modem_dsp.last_p2100;
    status->dsp_data_tx_symbols = s_state.modem_dsp.data_tx_symbols;
    status->dsp_data_rx_symbols = s_state.modem_dsp.data_rx_symbols;
    status->dsp_data_tx_bytes = s_state.modem_dsp.data_tx_bytes;
    status->dsp_data_rx_bytes = s_state.modem_dsp.data_rx_bytes;
    status->dsp_data_rx_frame_errors = s_state.modem_dsp.data_rx_frame_errors;
    status->dsp_data_rx_sync_locked = s_state.modem_dsp.data_rx_sync_locked ? 1u : 0u;
    status->dsp_data_retrain_events = s_state.modem_dsp.data_retrain_events;
    status->dsp_data_carrier_detected = s_state.modem_dsp.data_carrier_detected ? 1u : 0u;
    status->dsp_data_last_tx_symbol = s_state.modem_dsp.data_last_tx_symbol;
    status->dsp_data_last_rx_symbol = s_state.modem_dsp.data_last_rx_symbol;
    status->dsp_data_rx_carrier_power = s_state.modem_dsp.data_rx_carrier_power;
    status->dsp_loopback_enabled = s_state.modem_dsp.data_loopback_enabled ? 1u : 0u;
    status->dsp_audio_loopback_enabled = s_state.modem_dsp.audio_loopback_enabled ? 1u : 0u;
#endif
}

void baudpunk_control_set_link(bool up)
{
    set_link_state(up);
    queue_status_report(up ? BAUDPUNK_CMD_LINK_UP : BAUDPUNK_CMD_LINK_DOWN);
}

void baudpunk_control_set_management_only(bool management_only)
{
    baudpunk_usb_net_set_management_only(management_only);
    queue_status_report(management_only ? 0x30 : 0x31);
}

void baudpunk_control_set_dsp_loopback(bool enabled)
{
#if CFG_TUD_AUDIO
    baudpunk_modem_dsp_set_loopback_mode(&s_state.modem_dsp, enabled);
    queue_status_report(enabled ? 0x40 : 0x41);
#else
    (void) enabled;
#endif
}

void baudpunk_control_set_dsp_audio_loopback(bool enabled)
{
#if CFG_TUD_AUDIO
    baudpunk_modem_dsp_set_audio_loopback_mode(&s_state.modem_dsp, enabled);
    queue_status_report(enabled ? 0x42 : 0x43);
#else
    (void) enabled;
#endif
}

void baudpunk_control_request_usb_mode(baudpunk_usb_mode_t mode)
{
    queue_status_report(mode == BAUDPUNK_USB_MODE_AUDIO ? BAUDPUNK_CMD_AUDIO_ON : BAUDPUNK_CMD_AUDIO_OFF);
    schedule_usb_mode_switch(mode);
}
