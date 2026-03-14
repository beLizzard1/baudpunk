#include "baudpunk_control.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"

#define BAUDPUNK_HTTP_PORT 80
#define BAUDPUNK_HTTP_BUF_SIZE 2048
#define BAUDPUNK_HTTP_TASK_STACK 8192

static const char *TAG = "baudpunk_http";
static bool s_http_started;
static char s_http_req_buf[BAUDPUNK_HTTP_BUF_SIZE];
static char s_http_status_buf[BAUDPUNK_HTTP_BUF_SIZE];

static void send_response(int fd, const char *status, const char *content_type, const char *body)
{
    char header[192];
    int header_len = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %u\r\n"
        "Connection: close\r\n"
        "\r\n",
        status,
        content_type,
        (unsigned) strlen(body)
    );

    if (header_len > 0) {
        send(fd, header, (size_t) header_len, 0);
    }
    send(fd, body, strlen(body), 0);
}

static void send_status_json(int fd)
{
    static baudpunk_control_status_t status;
    const char *dsp_phase = "unknown";

    baudpunk_control_get_status(&status);

    const char *dsp_role = "unknown";
    const char *dsp_neg_failure = "none";
    switch (status.dsp_role) {
    case 1: dsp_role = "originator"; break;
    case 2: dsp_role = "answerer";   break;
    default: break;
    }
    switch (status.dsp_last_negotiation_failure) {
    case 1: dsp_neg_failure = "no_ci"; break;
    case 2: dsp_neg_failure = "no_ansam"; break;
    case 3: dsp_neg_failure = "ansam_am_invalid"; break;
    default: break;
    }
    switch (status.dsp_phase) {
    case 0: dsp_phase = "listen";   break;
    case 1: dsp_phase = "ci_tx";    break;
    case 2: dsp_phase = "ansam_tx"; break;
    case 3: dsp_phase = "training"; break;
    case 4: dsp_phase = "data";     break;
    default: break;
    }

    snprintf(
        s_http_status_buf,
        sizeof(s_http_status_buf),
        "{"
        "\"mounted\":%s,"
        "\"link_up\":%s,"
        "\"management_only\":%s,"
        "\"usb_mode\":\"%s\","
        "\"pending_usb_mode\":\"%s\","
        "\"last_command\":%u,"
        "\"rx_packets\":%lu,"
        "\"rx_bytes\":%lu,"
        "\"audio_sample_rate\":%lu,"
        "\"audio_mute\":%u,"
        "\"net\":{"
        "\"device_ip\":\"%u.%u.%u.%u\","
        "\"netmask\":\"%u.%u.%u.%u\","
        "\"gateway\":\"%u.%u.%u.%u\","
        "\"router\":\"%u.%u.%u.%u\","
        "\"dns\":\"%u.%u.%u.%u\","
        "\"dhcp_ready\":%s,"
        "\"lease_count\":%u,"
        "\"leases\":["
        "{\"active\":%s,\"ip\":\"%u.%u.%u.%u\",\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"lease_seconds\":%lu},"
        "{\"active\":%s,\"ip\":\"%u.%u.%u.%u\",\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"lease_seconds\":%lu},"
        "{\"active\":%s,\"ip\":\"%u.%u.%u.%u\",\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"lease_seconds\":%lu}"
        "]"
        "},"
        "\"dsp_phase\":\"%s\","
        "\"dsp_role\":\"%s\","
        "\"dsp_last_negotiation_failure\":\"%s\","
        "\"dsp_call_tone_detected\":%s,"
        "\"dsp_stable_call_tone_frames\":%lu,"
        "\"dsp_stable_ansam_frames\":%lu,"
        "\"dsp_ci_retry_count\":%lu,"
        "\"dsp_phase_sample_count\":%lu,"
        "\"dsp_current_tx_freq_hz\":%lu,"
        "\"dsp_last_p1300\":%lu,"
        "\"dsp_last_p2100\":%lu,"
        "\"dsp_data_tx_symbols\":%lu,"
        "\"dsp_data_rx_symbols\":%lu,"
        "\"dsp_data_tx_bytes\":%lu,"
        "\"dsp_data_rx_bytes\":%lu,"
        "\"dsp_data_rx_frame_errors\":%lu,"
        "\"dsp_data_rx_sync_locked\":%s,"
        "\"dsp_data_retrain_events\":%lu,"
        "\"dsp_data_carrier_detected\":%s,"
        "\"dsp_data_last_tx_symbol\":%lu,"
        "\"dsp_data_last_rx_symbol\":%lu,"
        "\"dsp_data_rx_carrier_power\":%lu,"
        "\"dsp_loopback_enabled\":%s,"
        "\"dsp_audio_loopback_enabled\":%s"
        "}\n",
        status.mounted ? "true" : "false",
        status.link_up ? "true" : "false",
        status.management_only ? "true" : "false",
        status.usb_mode == BAUDPUNK_USB_MODE_AUDIO ? "audio" : "base",
        status.pending_usb_mode_switch ? (status.next_usb_mode == BAUDPUNK_USB_MODE_AUDIO ? "audio" : "base") : "none",
        (unsigned) status.last_command,
        (unsigned long) status.rx_packets,
        (unsigned long) status.rx_bytes,
        (unsigned long) status.audio_sample_rate,
        (unsigned) status.audio_mute,
        (unsigned) status.net_status.device_ip[0],
        (unsigned) status.net_status.device_ip[1],
        (unsigned) status.net_status.device_ip[2],
        (unsigned) status.net_status.device_ip[3],
        (unsigned) status.net_status.netmask[0],
        (unsigned) status.net_status.netmask[1],
        (unsigned) status.net_status.netmask[2],
        (unsigned) status.net_status.netmask[3],
        (unsigned) status.net_status.gateway[0],
        (unsigned) status.net_status.gateway[1],
        (unsigned) status.net_status.gateway[2],
        (unsigned) status.net_status.gateway[3],
        (unsigned) status.net_status.router[0],
        (unsigned) status.net_status.router[1],
        (unsigned) status.net_status.router[2],
        (unsigned) status.net_status.router[3],
        (unsigned) status.net_status.dns[0],
        (unsigned) status.net_status.dns[1],
        (unsigned) status.net_status.dns[2],
        (unsigned) status.net_status.dns[3],
        status.net_status.dhcp_ready ? "true" : "false",
        (unsigned) status.net_status.lease_count,
        status.net_status.leases[0].active ? "true" : "false",
        (unsigned) status.net_status.leases[0].ip[0],
        (unsigned) status.net_status.leases[0].ip[1],
        (unsigned) status.net_status.leases[0].ip[2],
        (unsigned) status.net_status.leases[0].ip[3],
        (unsigned) status.net_status.leases[0].mac[0],
        (unsigned) status.net_status.leases[0].mac[1],
        (unsigned) status.net_status.leases[0].mac[2],
        (unsigned) status.net_status.leases[0].mac[3],
        (unsigned) status.net_status.leases[0].mac[4],
        (unsigned) status.net_status.leases[0].mac[5],
        (unsigned long) status.net_status.leases[0].lease_seconds,
        status.net_status.leases[1].active ? "true" : "false",
        (unsigned) status.net_status.leases[1].ip[0],
        (unsigned) status.net_status.leases[1].ip[1],
        (unsigned) status.net_status.leases[1].ip[2],
        (unsigned) status.net_status.leases[1].ip[3],
        (unsigned) status.net_status.leases[1].mac[0],
        (unsigned) status.net_status.leases[1].mac[1],
        (unsigned) status.net_status.leases[1].mac[2],
        (unsigned) status.net_status.leases[1].mac[3],
        (unsigned) status.net_status.leases[1].mac[4],
        (unsigned) status.net_status.leases[1].mac[5],
        (unsigned long) status.net_status.leases[1].lease_seconds,
        status.net_status.leases[2].active ? "true" : "false",
        (unsigned) status.net_status.leases[2].ip[0],
        (unsigned) status.net_status.leases[2].ip[1],
        (unsigned) status.net_status.leases[2].ip[2],
        (unsigned) status.net_status.leases[2].ip[3],
        (unsigned) status.net_status.leases[2].mac[0],
        (unsigned) status.net_status.leases[2].mac[1],
        (unsigned) status.net_status.leases[2].mac[2],
        (unsigned) status.net_status.leases[2].mac[3],
        (unsigned) status.net_status.leases[2].mac[4],
        (unsigned) status.net_status.leases[2].mac[5],
        (unsigned long) status.net_status.leases[2].lease_seconds,
        dsp_phase,
        dsp_role,
        dsp_neg_failure,
        status.dsp_call_tone_detected ? "true" : "false",
        (unsigned long) status.dsp_stable_call_tone_frames,
        (unsigned long) status.dsp_stable_ansam_frames,
        (unsigned long) status.dsp_ci_retry_count,
        (unsigned long) status.dsp_phase_sample_count,
        (unsigned long) status.dsp_current_tx_freq_hz,
        (unsigned long) status.dsp_last_p1300,
        (unsigned long) status.dsp_last_p2100,
        (unsigned long) status.dsp_data_tx_symbols,
        (unsigned long) status.dsp_data_rx_symbols,
        (unsigned long) status.dsp_data_tx_bytes,
        (unsigned long) status.dsp_data_rx_bytes,
        (unsigned long) status.dsp_data_rx_frame_errors,
        status.dsp_data_rx_sync_locked ? "true" : "false",
        (unsigned long) status.dsp_data_retrain_events,
        status.dsp_data_carrier_detected ? "true" : "false",
        (unsigned long) status.dsp_data_last_tx_symbol,
        (unsigned long) status.dsp_data_last_rx_symbol,
        (unsigned long) status.dsp_data_rx_carrier_power,
        status.dsp_loopback_enabled ? "true" : "false",
        status.dsp_audio_loopback_enabled ? "true" : "false"
    );

    send_response(fd, "200 OK", "application/json", s_http_status_buf);
}

static void handle_request(int fd, char *request)
{
    if (strncmp(request, "GET /api/status ", 16) == 0) {
        send_status_json(fd);
        return;
    }

    if (strncmp(request, "POST /api/link/up ", 18) == 0) {
        baudpunk_control_set_link(true);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"link_up\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/link/down ", 20) == 0) {
        baudpunk_control_set_link(false);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"link_up\":false}\n");
        return;
    }

    if (strncmp(request, "POST /api/mode/audio ", 21) == 0) {
        baudpunk_control_request_usb_mode(BAUDPUNK_USB_MODE_AUDIO);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"mode\":\"audio\",\"rebooting\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/mode/base ", 20) == 0) {
        baudpunk_control_request_usb_mode(BAUDPUNK_USB_MODE_BASE);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"mode\":\"base\",\"rebooting\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/routing/management ", 29) == 0) {
        baudpunk_control_set_management_only(true);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"management_only\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/routing/full ", 22) == 0) {
        baudpunk_control_set_management_only(false);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"management_only\":false}\n");
        return;
    }

    if (strncmp(request, "POST /api/dsp/loopback/data/on ", 31) == 0) {
        baudpunk_control_set_dsp_loopback(true);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"dsp_loopback_enabled\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/dsp/loopback/data/off ", 32) == 0) {
        baudpunk_control_set_dsp_loopback(false);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"dsp_loopback_enabled\":false}\n");
        return;
    }

    if (strncmp(request, "POST /api/dsp/loopback/audio/on ", 32) == 0) {
        baudpunk_control_set_dsp_audio_loopback(true);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"dsp_audio_loopback_enabled\":true}\n");
        return;
    }

    if (strncmp(request, "POST /api/dsp/loopback/audio/off ", 33) == 0) {
        baudpunk_control_set_dsp_audio_loopback(false);
        send_response(fd, "200 OK", "application/json", "{\"ok\":true,\"dsp_audio_loopback_enabled\":false}\n");
        return;
    }

    if (strncmp(request, "GET / ", 6) == 0) {
        send_response(
            fd,
            "200 OK",
            "text/plain; charset=utf-8",
            "baudpunk usb control\n"
            "GET /api/status\n"
            "POST /api/link/up\n"
            "POST /api/link/down\n"
            "POST /api/mode/audio\n"
            "POST /api/mode/base\n"
            "POST /api/routing/management\n"
            "POST /api/routing/full\n"
            "POST /api/dsp/loopback/data/on\n"
            "POST /api/dsp/loopback/data/off\n"
            "POST /api/dsp/loopback/audio/on\n"
            "POST /api/dsp/loopback/audio/off\n"
        );
        return;
    }

    send_response(fd, "404 Not Found", "application/json", "{\"ok\":false}\n");
}

static void baudpunk_http_task(void *arg)
{
    int listen_fd;
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(BAUDPUNK_HTTP_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    (void) arg;

    listen_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (listen_fd < 0) {
        ESP_LOGE(TAG, "socket failed errno=%d", errno);
        vTaskDelete(NULL);
        return;
    }

    {
        int opt = 1;
        setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    }

    if (bind(listen_fd, (struct sockaddr *) &addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "bind failed errno=%d", errno);
        close(listen_fd);
        vTaskDelete(NULL);
        return;
    }

    if (listen(listen_fd, 4) != 0) {
        ESP_LOGE(TAG, "listen failed errno=%d", errno);
        close(listen_fd);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "HTTP API listening on 0.0.0.0:%u", BAUDPUNK_HTTP_PORT);

    while (1) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        int len = recv(client_fd, s_http_req_buf, sizeof(s_http_req_buf) - 1, 0);
        if (len > 0) {
            s_http_req_buf[len] = '\0';
            handle_request(client_fd, s_http_req_buf);
        }
        close(client_fd);
    }
}

void baudpunk_http_api_init(void)
{
    if (s_http_started) {
        return;
    }

    s_http_started = true;
    xTaskCreate(baudpunk_http_task, "baudpunk_http", BAUDPUNK_HTTP_TASK_STACK, NULL, tskIDLE_PRIORITY + 2, NULL);
}
