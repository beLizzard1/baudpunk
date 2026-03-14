#ifndef BAUDPUNK_USB_LWIP_NETIF_H
#define BAUDPUNK_USB_LWIP_NETIF_H

#include <stdbool.h>
#include <stdint.h>

#define BAUDPUNK_USB_DHCP_LEASE_SLOTS 3

typedef struct {
	uint8_t ip[4];
	uint8_t mac[6];
	uint32_t lease_seconds;
	uint8_t active;
} baudpunk_usb_dhcp_lease_status_t;

typedef struct {
	uint8_t device_ip[4];
	uint8_t netmask[4];
	uint8_t gateway[4];
	uint8_t router[4];
	uint8_t dns[4];
	uint8_t dhcp_ready;
	uint8_t lease_count;
	baudpunk_usb_dhcp_lease_status_t leases[BAUDPUNK_USB_DHCP_LEASE_SLOTS];
} baudpunk_usb_net_status_t;

void baudpunk_usb_net_init(void);
void baudpunk_usb_net_poll(void);
void baudpunk_usb_net_get_status(baudpunk_usb_net_status_t *status);
void baudpunk_usb_net_set_link(bool up);
void baudpunk_usb_net_set_management_only(bool management_only);
bool baudpunk_usb_net_management_only(void);
bool baudpunk_usb_net_recv(const uint8_t *src, uint16_t size);
uint16_t baudpunk_usb_net_xmit(uint8_t *dst, void *ref, uint16_t arg);
uint32_t baudpunk_usb_usb_rx_packets(void);
uint32_t baudpunk_usb_usb_rx_bytes(void);
void baudpunk_usb_usb_rx_reset_stats(void);

#endif
