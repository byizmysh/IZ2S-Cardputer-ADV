/* Standard lwIP TCP over the already authenticated ADV wireless link.
 * No router, DHCP client, NVS, alternate Switch receiver or save code here. */
#include "ldn_tcp.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_wifi.h"
#include "esp_private/wifi.h"
#include "lwip/netifapi.h"
#include "lwip/tcpip.h"
#include "lwip/etharp.h"
#include "lwip/pbuf.h"

static struct netif s_netif;
static atomic_bool s_active;
static uint8_t s_mac[6];

static err_t transmit(struct netif *netif, struct pbuf *packet) {
    (void)netif;
    /* lwIP invokes linkoutput from its single TCP/IP thread. */
    _Alignas(4) static uint8_t frame[1514];
    if (!atomic_load(&s_active) || packet->tot_len > sizeof(frame)) return ERR_IF;
    if (pbuf_copy_partial(packet, frame, packet->tot_len, 0) != packet->tot_len) return ERR_BUF;
    return esp_wifi_internal_tx(WIFI_IF_STA, frame, packet->tot_len) == ESP_OK ? ERR_OK : ERR_IF;
}

static err_t initialize(struct netif *netif) {
    netif->name[0] = 'l'; netif->name[1] = 'd';
    netif->hwaddr_len = 6;
    memcpy(netif->hwaddr, s_mac, 6);
    netif->mtu = 1500;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    netif->output = etharp_output;
    netif->linkoutput = transmit;
    return ERR_OK;
}

bool ldn_tcp_start(const uint8_t ip[4], const uint8_t host[4], const uint8_t mac[6]) {
    if (atomic_load(&s_active)) return false;
    ip4_addr_t local, mask, gateway;
    IP4_ADDR(&local, ip[0], ip[1], ip[2], ip[3]);
    IP4_ADDR(&mask, 255, 255, 0, 0);
    IP4_ADDR(&gateway, host[0], host[1], host[2], host[3]);
    memset(&s_netif, 0, sizeof(s_netif));
    memcpy(s_mac, mac, 6);
    if (netifapi_netif_add(&s_netif, &local, &mask, &gateway, NULL,
                          initialize, tcpip_input) != ERR_OK) return false;
    atomic_store(&s_active, true);
    if (netifapi_netif_set_default(&s_netif) != ERR_OK ||
        netifapi_netif_set_link_up(&s_netif) != ERR_OK ||
        netifapi_netif_set_up(&s_netif) != ERR_OK) {
        ldn_tcp_stop();
        return false;
    }
    return true;
}

void ldn_tcp_input(const void *frame, size_t length) {
    if (!atomic_load(&s_active) || length < 14 || length > 1514) return;
    struct pbuf *packet = pbuf_alloc(PBUF_RAW, (u16_t)length, PBUF_POOL);
    if (!packet) return; /* TCP retransmits a lost segment. */
    if (pbuf_take(packet, frame, (u16_t)length) != ERR_OK ||
        s_netif.input(packet, &s_netif) != ERR_OK) pbuf_free(packet);
}

void ldn_tcp_stop(void) {
    /* Caller first closes/drains the Wi-Fi RX gate. These synchronous netifapi
     * calls also run behind previously queued packets in the TCP/IP thread. */
    if (!atomic_exchange(&s_active, false)) return;
    netifapi_netif_set_down(&s_netif);
    netifapi_netif_set_link_down(&s_netif);
    netifapi_netif_remove(&s_netif);
}
