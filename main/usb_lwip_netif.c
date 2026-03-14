#include "usb_lwip_netif.h"

#include <inttypes.h>
#include <string.h>

#include "dhserver.h"
#include "esp_log.h"
#include "lwip/err.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/ip4.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "tusb.h"

#define INIT_IP4(a, b, c, d) { PP_HTONL(LWIP_MAKEU32(a, b, c, d)) }

static const char *TAG = "baudpunk_net";

static struct netif s_netif;
static bool s_tcpip_ready;
static bool s_lwip_ready;
static bool s_link_up;
static bool s_dhcp_ready;
static bool s_management_only = false;
static uint32_t s_usb_rx_packets;
static uint32_t s_usb_rx_bytes;

#define BAUDPUNK_RX_LOG_EVERY_N_PACKETS 256u

extern uint8_t tud_network_mac_address[6];

#define BAUDPUNK_USB_SUBNET_A 172
#define BAUDPUNK_USB_SUBNET_B 16
#define BAUDPUNK_USB_SUBNET_C 42

static const ip4_addr_t s_ipaddr = INIT_IP4(BAUDPUNK_USB_SUBNET_A, BAUDPUNK_USB_SUBNET_B, BAUDPUNK_USB_SUBNET_C, 1);
static const ip4_addr_t s_netmask = INIT_IP4(255, 255, 255, 0);
static const ip4_addr_t s_gateway = INIT_IP4(0, 0, 0, 0);

static dhcp_entry_t s_dhcp_entries[] = {
    {{0}, INIT_IP4(BAUDPUNK_USB_SUBNET_A, BAUDPUNK_USB_SUBNET_B, BAUDPUNK_USB_SUBNET_C, 2), 24 * 60 * 60},
    {{0}, INIT_IP4(BAUDPUNK_USB_SUBNET_A, BAUDPUNK_USB_SUBNET_B, BAUDPUNK_USB_SUBNET_C, 3), 24 * 60 * 60},
    {{0}, INIT_IP4(BAUDPUNK_USB_SUBNET_A, BAUDPUNK_USB_SUBNET_B, BAUDPUNK_USB_SUBNET_C, 4), 24 * 60 * 60},
};

static dhcp_config_t s_dhcp_config = {
    .router = INIT_IP4(0, 0, 0, 0),
    .port = 67,
    .dns = INIT_IP4(0, 0, 0, 0),
    "usb",
    TU_ARRAY_SIZE(s_dhcp_entries),
    s_dhcp_entries,
};

static void copy_ip4_to_octets(uint8_t dst[4], ip4_addr_t const *src)
{
    dst[0] = ip4_addr1(src);
    dst[1] = ip4_addr2(src);
    dst[2] = ip4_addr3(src);
    dst[3] = ip4_addr4(src);
}

static void baudpunk_usb_apply_dhcp_profile(void)
{
    err_t err = ERR_OK;

    if (!s_lwip_ready) {
        return;
    }

    if (s_management_only) {
        s_dhcp_config.router = (ip4_addr_t) INIT_IP4(0, 0, 0, 0);
        s_dhcp_config.dns = (ip4_addr_t) INIT_IP4(0, 0, 0, 0);
    } else {
        s_dhcp_config.router = s_ipaddr;
        s_dhcp_config.dns = s_ipaddr;
    }

    if (s_dhcp_ready) {
        dhserv_free();
        s_dhcp_ready = false;
    }

    do {
        err = dhserv_init(&s_dhcp_config);
    } while (err == ERR_INPROGRESS);

    if (err != ERR_OK) {
        ESP_LOGW(TAG, "dhserv_init failed err=%d", err);
    } else {
        s_dhcp_ready = true;
        ESP_LOGI(TAG, "dhcp profile=%s", s_management_only ? "management-only" : "full-routing");
    }
}

static void log_rx_frame(const uint8_t *src, uint16_t size)
{
#if CONFIG_LOG_DEFAULT_LEVEL >= 3
    if (size < 14) {
        ESP_LOGI(TAG, "rx short frame len=%u", (unsigned) size);
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, src, size, ESP_LOG_INFO);
        return;
    }

    uint16_t const ethertype = ((uint16_t) src[12] << 8) | src[13];
    if (ethertype == 0x0806 && size >= 42) {
        uint16_t const arp_op = ((uint16_t) src[20] << 8) | src[21];
        uint32_t const spa = ((uint32_t) src[28] << 24) | ((uint32_t) src[29] << 16) | ((uint32_t) src[30] << 8) | src[31];
        uint32_t const tpa = ((uint32_t) src[38] << 24) | ((uint32_t) src[39] << 16) | ((uint32_t) src[40] << 8) | src[41];
        ESP_LOGI(TAG,
                 "rx arp op=%u %u.%u.%u.%u -> %u.%u.%u.%u",
                 arp_op,
                 (unsigned) ((spa >> 24) & 0xff), (unsigned) ((spa >> 16) & 0xff), (unsigned) ((spa >> 8) & 0xff), (unsigned) (spa & 0xff),
                 (unsigned) ((tpa >> 24) & 0xff), (unsigned) ((tpa >> 16) & 0xff), (unsigned) ((tpa >> 8) & 0xff), (unsigned) (tpa & 0xff));
        return;
    }

    if (ethertype == 0x0800 && size >= 34) {
        uint8_t const proto = src[23];
        uint32_t const dip = ((uint32_t) src[30] << 24) | ((uint32_t) src[31] << 16) | ((uint32_t) src[32] << 8) | src[33];
        uint32_t const sip = ((uint32_t) src[26] << 24) | ((uint32_t) src[27] << 16) | ((uint32_t) src[28] << 8) | src[29];
        ESP_LOGI(TAG,
                 "rx ipv4 proto=%u %u.%u.%u.%u -> %u.%u.%u.%u len=%u",
                 (unsigned) proto,
                 (unsigned) ((sip >> 24) & 0xff), (unsigned) ((sip >> 16) & 0xff), (unsigned) ((sip >> 8) & 0xff), (unsigned) (sip & 0xff),
                 (unsigned) ((dip >> 24) & 0xff), (unsigned) ((dip >> 16) & 0xff), (unsigned) ((dip >> 8) & 0xff), (unsigned) (dip & 0xff),
                 (unsigned) size);
        return;
    }

    ESP_LOGI(TAG, "rx ethertype=0x%04x len=%u", (unsigned) ethertype, (unsigned) size);
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, src, size < 64 ? size : 64, ESP_LOG_INFO);
#else
    (void) src;
    (void) size;
#endif
}

static err_t baudpunk_usb_linkoutput(struct netif *netif, struct pbuf *p)
{
    (void) netif;

    if (!tud_ready() || !s_link_up) {
        ESP_LOGW(TAG, "tx blocked tud_ready=%d link_up=%d len=%u", tud_ready(), s_link_up, (unsigned) p->tot_len);
        return ERR_USE;
    }

    if (!tud_network_can_xmit(p->tot_len)) {
        ESP_LOGW(TAG, "tx blocked ncm busy len=%u", (unsigned) p->tot_len);
        return ERR_USE;
    }

    ESP_LOGD(TAG, "tx ethernet frame len=%u", (unsigned) p->tot_len);
    tud_network_xmit(p, 0);
    return ERR_OK;
}

static err_t baudpunk_usb_output(struct netif *netif, struct pbuf *p, const ip4_addr_t *addr)
{
    return etharp_output(netif, p, addr);
}

static err_t baudpunk_usb_netif_init(struct netif *netif)
{
    netif->mtu = CFG_TUD_NET_MTU;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->state = NULL;
    netif->name[0] = 'B';
    netif->name[1] = 'P';
    netif->linkoutput = baudpunk_usb_linkoutput;
    netif->output = baudpunk_usb_output;
    return ERR_OK;
}

void baudpunk_usb_net_init(void)
{
    struct netif *netif = &s_netif;
    if (s_lwip_ready) {
        return;
    }

    if (!s_tcpip_ready) {
        tcpip_init(NULL, NULL);
        s_tcpip_ready = true;
    }

    memset(netif, 0, sizeof(*netif));
    netif->hwaddr_len = sizeof(tud_network_mac_address);
    memcpy(netif->hwaddr, tud_network_mac_address, sizeof(tud_network_mac_address));
    netif->hwaddr[5] ^= 0x01;

    if (netif_add(netif, &s_ipaddr, &s_netmask, &s_gateway, NULL, baudpunk_usb_netif_init, tcpip_input) == NULL) {
        ESP_LOGE(TAG, "netif_add failed");
        return;
    }

    netif_set_default(netif);
    netif_set_up(netif);
    netif_set_link_down(netif);

    s_lwip_ready = true;
    baudpunk_usb_apply_dhcp_profile();
    ESP_LOGI(TAG,
             "lwIP USB netif up ip=%u.%u.%u.%u mac=%02x:%02x:%02x:%02x:%02x:%02x mtu=%u",
             ip4_addr1(&s_ipaddr), ip4_addr2(&s_ipaddr), ip4_addr3(&s_ipaddr), ip4_addr4(&s_ipaddr),
             netif->hwaddr[0], netif->hwaddr[1], netif->hwaddr[2], netif->hwaddr[3], netif->hwaddr[4], netif->hwaddr[5],
             (unsigned) netif->mtu);
}

void baudpunk_usb_net_poll(void)
{
    (void) s_lwip_ready;
}

void baudpunk_usb_net_get_status(baudpunk_usb_net_status_t *status)
{
    int active_count = 0;

    if (status == NULL) {
        return;
    }

    memset(status, 0, sizeof(*status));
    copy_ip4_to_octets(status->device_ip, &s_ipaddr);
    copy_ip4_to_octets(status->netmask, &s_netmask);
    copy_ip4_to_octets(status->gateway, &s_gateway);
    copy_ip4_to_octets(status->router, &s_dhcp_config.router);
    copy_ip4_to_octets(status->dns, &s_dhcp_config.dns);
    status->dhcp_ready = s_dhcp_ready ? 1u : 0u;

    for (int i = 0; i < BAUDPUNK_USB_DHCP_LEASE_SLOTS; ++i) {
        baudpunk_usb_dhcp_lease_status_t *lease = &status->leases[i];
        dhcp_entry_t const *entry = &s_dhcp_entries[i];
        bool const active = memcmp(entry->mac, "\0\0\0\0\0\0", sizeof(entry->mac)) != 0;

        copy_ip4_to_octets(lease->ip, &entry->addr);
        memcpy(lease->mac, entry->mac, sizeof(lease->mac));
        lease->lease_seconds = entry->lease;
        lease->active = active ? 1u : 0u;
        if (active) {
            active_count++;
        }
    }

    status->lease_count = (uint8_t) active_count;
}

void baudpunk_usb_net_set_link(bool up)
{
    if (!s_lwip_ready) {
        return;
    }

    s_link_up = up;
    ESP_LOGI(TAG, "lwip link %s", up ? "up" : "down");
    if (up) {
        netif_set_link_up(&s_netif);
    } else {
        netif_set_link_down(&s_netif);
    }
}

void baudpunk_usb_net_set_management_only(bool management_only)
{
    if (s_management_only == management_only && s_dhcp_ready) {
        return;
    }

    s_management_only = management_only;
    baudpunk_usb_apply_dhcp_profile();
}

bool baudpunk_usb_net_management_only(void)
{
    return s_management_only;
}

bool baudpunk_usb_net_recv(const uint8_t *src, uint16_t size)
{
    struct pbuf *p;
    err_t err;

    if (!s_lwip_ready) {
        tud_network_recv_renew();
        return true;
    }

    s_usb_rx_packets++;
    s_usb_rx_bytes += size;

    if (size == 0) {
        tud_network_recv_renew();
        return true;
    }

    if ((s_usb_rx_packets % BAUDPUNK_RX_LOG_EVERY_N_PACKETS) == 1u) {
        log_rx_frame(src, size);
    }

    p = pbuf_alloc(PBUF_RAW, size, PBUF_POOL);
    if (p == NULL) {
        ESP_LOGW(TAG, "pbuf_alloc failed for %u bytes", size);
        tud_network_recv_renew();
        return true;
    }

    pbuf_take(p, src, size);
    err = s_netif.input(p, &s_netif);
    if (err != ERR_OK) {
        ESP_LOGW(TAG, "netif input failed err=%d len=%u", err, (unsigned) size);
        pbuf_free(p);
    } else if ((s_usb_rx_packets % BAUDPUNK_RX_LOG_EVERY_N_PACKETS) == 1u) {
        ESP_LOGI(TAG, "netif input ok len=%u packets=%" PRIu32, (unsigned) size, s_usb_rx_packets);
    }

    tud_network_recv_renew();
    return true;
}

uint16_t baudpunk_usb_net_xmit(uint8_t *dst, void *ref, uint16_t arg)
{
    struct pbuf *p = (struct pbuf *) ref;

    (void) arg;
    return pbuf_copy_partial(p, dst, p->tot_len, 0);
}

uint32_t baudpunk_usb_usb_rx_packets(void)
{
    return s_usb_rx_packets;
}

uint32_t baudpunk_usb_usb_rx_bytes(void)
{
    return s_usb_rx_bytes;
}

void baudpunk_usb_usb_rx_reset_stats(void)
{
    s_usb_rx_packets = 0;
    s_usb_rx_bytes = 0;
}
