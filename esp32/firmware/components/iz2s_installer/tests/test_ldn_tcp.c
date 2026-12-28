#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "netif_mock.h"
#include "ldn_tcp.h"
static struct netif *interface;
static unsigned allocated,received,transmitted,step,fail_step,teardown;
static bool alloc_fail,take_fail,input_fail,tx_fail;
static uint8_t frame[1514];
static const uint8_t local[]={169,254,1,2},host[]={169,254,1,1},mac[]={2,3,4,5,6,7};
err_t netifapi_netif_add(struct netif *n,const ip4_addr_t *ip,const ip4_addr_t *mask,
    const ip4_addr_t *gw,void *arg,err_t (*init)(struct netif *),err_t (*input)(struct pbuf *,struct netif *)) {
    const uint8_t expected_mask[]={255,255,0,0};
    assert(!arg && !memcmp(ip->bytes,local,4) && !memcmp(gw->bytes,host,4));
    assert(!memcmp(mask->bytes,expected_mask,4));
    interface=n;step=1;teardown=0;
    if(fail_step==step)return ERR_IF;
    n->input=input;assert(init(n)==ERR_OK);
    assert(n->mtu==1500 && n->hwaddr_len==6 && !memcmp(n->hwaddr,mac,6));
    assert(n->output==etharp_output && n->linkoutput);
    return ERR_OK;
}
static err_t setup(struct netif *n) { assert(n==interface);return ++step==fail_step?ERR_IF:ERR_OK; }
err_t netifapi_netif_set_default(struct netif *n) { return setup(n); }
err_t netifapi_netif_set_link_up(struct netif *n) { return setup(n); }
err_t netifapi_netif_set_up(struct netif *n) { return setup(n); }
err_t netifapi_netif_set_down(struct netif *n) {
    assert(n==interface && teardown++==0);
    struct pbuf packet={sizeof(frame),frame};
    assert(n->linkoutput(n,&packet)==ERR_IF); /* Queued TX cannot outlive close. */
    return ERR_OK;
}
err_t netifapi_netif_set_link_down(struct netif *n) { assert(n==interface && teardown++==1);return ERR_OK; }
err_t netifapi_netif_remove(struct netif *n) { assert(n==interface && teardown++==2);return ERR_OK; }
struct pbuf *pbuf_alloc(int layer,u16_t length,int pool) {
    assert(layer==PBUF_RAW && pool==PBUF_POOL);
    if(alloc_fail)return NULL;
    struct pbuf *p=malloc(sizeof(*p));assert(p);p->tot_len=length;p->payload=malloc(length);assert(p->payload);
    ++allocated;return p;
}
err_t pbuf_take(struct pbuf *p,const void *bytes,u16_t length) {
    assert(p->tot_len==length);if(take_fail)return ERR_BUF;memcpy(p->payload,bytes,length);return ERR_OK;
}
unsigned pbuf_free(struct pbuf *p) { assert(allocated);--allocated;free(p->payload);free(p);return 1; }
u16_t pbuf_copy_partial(const struct pbuf *p,void *out,u16_t length,u16_t offset) {
    assert(offset==0 && length==p->tot_len);memcpy(out,p->payload,length);return length;
}
err_t tcpip_input(struct pbuf *p,struct netif *n) {
    assert(n==interface);if(input_fail)return ERR_IF;
    assert(p->tot_len==sizeof(frame) && !memcmp(p->payload,frame,sizeof(frame)));
    ++received;pbuf_free(p);return ERR_OK;
}
err_t etharp_output(struct netif *n,struct pbuf *p,const ip4_addr_t *ip) {
    (void)n;(void)p;(void)ip;return ERR_OK;
}
int esp_wifi_internal_tx(int iface,void *data,uint16_t length) {
    assert(iface==WIFI_IF_STA && length==sizeof(frame) && !memcmp(data,frame,length));
    ++transmitted;return tx_fail?ERR_IF:ESP_OK;
}
int main(void) {
    memset(frame,0x5a,sizeof(frame));
    ldn_tcp_input(frame,sizeof(frame));assert(!allocated && !received);ldn_tcp_stop();
    for(fail_step=1;fail_step<=4;++fail_step) {
        assert(!ldn_tcp_start(local,host,mac));
        if(fail_step>1)assert(teardown==3);
        ldn_tcp_stop();assert(!allocated);
    }
    fail_step=0;
    for(unsigned attempt=0;attempt<3;++attempt) {
        assert(ldn_tcp_start(local,host,mac));assert(!ldn_tcp_start(local,host,mac));
        ldn_tcp_input(frame,13);ldn_tcp_input(frame,1515);assert(!allocated);
        alloc_fail=true;ldn_tcp_input(frame,sizeof(frame));alloc_fail=false;
        take_fail=true;ldn_tcp_input(frame,sizeof(frame));take_fail=false;
        input_fail=true;ldn_tcp_input(frame,sizeof(frame));input_fail=false;assert(!allocated);
        ldn_tcp_input(frame,sizeof(frame));assert(!allocated && received==attempt+1);
        struct pbuf packet={sizeof(frame),frame};
        assert(interface->linkoutput(interface,&packet)==ERR_OK);
        tx_fail=true;assert(interface->linkoutput(interface,&packet)==ERR_IF);tx_fail=false;
        packet.tot_len=1515;assert(interface->linkoutput(interface,&packet)==ERR_IF);
        ldn_tcp_stop();assert(teardown==3);ldn_tcp_stop();
        ldn_tcp_input(frame,sizeof(frame));assert(!allocated && received==attempt+1);
    }
    assert(transmitted==6);puts("LDN TCP netif ownership, failures, close and repeat: PASS");
}
