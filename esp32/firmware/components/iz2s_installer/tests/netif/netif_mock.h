#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef int err_t;
typedef uint16_t u16_t;
enum { ERR_OK=0, ERR_IF=-1, ERR_BUF=-2, ESP_OK=0, WIFI_IF_STA=0,
       NETIF_FLAG_BROADCAST=1, NETIF_FLAG_ETHARP=2, NETIF_FLAG_ETHERNET=4,
       PBUF_RAW=0, PBUF_POOL=0 };
typedef struct { uint8_t bytes[4]; } ip4_addr_t;
#define IP4_ADDR(p,a,b,c,d) (*(p)=(ip4_addr_t){{a,b,c,d}})
struct pbuf { u16_t tot_len; uint8_t *payload; };
struct netif {
    char name[2]; uint8_t hwaddr_len,hwaddr[6],flags; unsigned mtu;
    err_t (*output)(struct netif *,struct pbuf *,const ip4_addr_t *);
    err_t (*linkoutput)(struct netif *,struct pbuf *);
    err_t (*input)(struct pbuf *,struct netif *);
};
err_t netifapi_netif_add(struct netif *,const ip4_addr_t *,const ip4_addr_t *,const ip4_addr_t *,
                       void *,err_t (*)(struct netif *),err_t (*)(struct pbuf *,struct netif *));
err_t netifapi_netif_set_default(struct netif *);
err_t netifapi_netif_set_link_up(struct netif *);
err_t netifapi_netif_set_up(struct netif *);
err_t netifapi_netif_set_down(struct netif *);
err_t netifapi_netif_set_link_down(struct netif *);
err_t netifapi_netif_remove(struct netif *);
err_t tcpip_input(struct pbuf *,struct netif *);
err_t etharp_output(struct netif *,struct pbuf *,const ip4_addr_t *);
struct pbuf *pbuf_alloc(int,u16_t,int);
err_t pbuf_take(struct pbuf *,const void *,u16_t);
unsigned pbuf_free(struct pbuf *);
u16_t pbuf_copy_partial(const struct pbuf *,void *,u16_t,u16_t);
int esp_wifi_internal_tx(int,void *,uint16_t);
