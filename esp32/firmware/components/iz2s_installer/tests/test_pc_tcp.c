/* Actual sender and control service; fragmented nonblocking socket mock.
 * The Node test independently executes and compares every captured PC program. */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/evp.h>
#include "lwip/inet.h"
#include "iz2s_events.h"
#include "installer.h"
#include "iz2s_layout.h"
#include "freertos/task.h"

static int64_t clock_us;
static unsigned random_value, sends, connections, captures;
static int mode;
static bool closed = true, final_program, late_cancel, rejected_start;
static char *program, response[256];
static size_t used, read_at;
static uint8_t payload[IZ2S_STORAGE_SIZE];
static const char *output;
enum { OK, RETRY, ERROR_REPLY, UNKNOWN, RESET_REPLY, TIMEOUT_REPLY,
       CANCEL_CONNECT, CANCEL_READY, LATE_CANCEL, SEND_FAIL, FINAL_SEND_FAIL, FALSE_MARKER };
static iz2s_install_snapshot_t snapshot(void) { iz2s_install_snapshot_t s;iz2s_installer_snapshot(&s);return s; }
int64_t esp_timer_get_time(void) { return clock_us; }
uint32_t esp_random(void) { return ++random_value; }
void vTaskDelay(TickType_t ticks) { clock_us+=(int64_t)ticks*1000; }
int xTaskCreate(void (*entry)(void *),const char *name,unsigned stack,void *arg,unsigned priority,void *handle) {
    (void)entry;(void)name;(void)stack;(void)arg;(void)priority;(void)handle;return pdPASS;
}
void iz2s_transport_run(void *arg) { (void)arg; }
int iz2s_storage_init(void) { return 0; }
int iz2s_storage_validate(void) { return 0; }
const char *iz2s_storage_error(void) { return ""; }
int iz2s_storage_read(uint32_t offset,void *bytes,size_t size) {
    assert(offset+size<=sizeof(payload));assert(((uintptr_t)bytes&3)==0);
    memcpy(bytes,payload+offset,size);return 0;
}
void civ7_get_local_ip(uint8_t out[4]) { const uint8_t ip[]={169,254,1,2};memcpy(out,ip,4); }
void civ7_get_host_ip(uint8_t out[4]) { const uint8_t ip[]={169,254,1,1};memcpy(out,ip,4); }
int mbedtls_base64_decode(unsigned char *dst,size_t capacity,size_t *actual,const unsigned char *src,size_t size) {
    assert(capacity>=size/4*3 && size%4==0);
    int n=EVP_DecodeBlock(dst,src,(int)size);
    if(n<0)return -1;
    if(size && src[size-1]=='=')--n;
    if(size>1 && src[size-2]=='=')--n;
    *actual=(size_t)n;return 0;
}
int pc_socket(int family,int type,int protocol) {
    assert(closed && family==AF_INET && type==SOCK_STREAM && protocol==IPPROTO_TCP);
    closed=false;used=read_at=0;response[0]=0;final_program=false;++connections;return 5;
}
int pc_bind(int fd,const struct sockaddr *address,socklen_t size) {
    const struct sockaddr_in *a=(const struct sockaddr_in *)address;
    const uint8_t ip[]={169,254,1,2};
    assert(fd==5 && size==sizeof(*a) && a->sin_port==0 && !memcmp(&a->sin_addr.s_addr,ip,4));return 0;
}
int pc_connect(int fd,const struct sockaddr *address,socklen_t size) {
    const struct sockaddr_in *a=(const struct sockaddr_in *)address;
    const uint8_t ip[]={169,254,1,1};
    assert(fd==5 && size==sizeof(*a) && ntohs(a->sin_port)==9026 && !memcmp(&a->sin_addr.s_addr,ip,4));
    if(mode==CANCEL_CONNECT || mode==CANCEL_READY)assert(iz2s_installer_request_cancel());
    if(mode==CANCEL_READY)return 0;
    errno=EINPROGRESS;return -1;
}
int pc_fcntl(int fd,int cmd,...) { assert(fd==5 && (cmd==F_GETFL || cmd==F_SETFL));return 0; }
int pc_getsockopt(int fd,int level,int opt,void *value,socklen_t *size) {
    assert(fd==5 && level==SOL_SOCKET && opt==SO_ERROR && *size==sizeof(int));*(int *)value=0;return 0;
}
int pc_select(int nfds,fd_set *read,fd_set *write,fd_set *except,struct timeval *timeout) {
    assert(nfds==6 && !except && timeout->tv_usec==20000);
    assert((read && FD_ISSET(5,read)) || (write && FD_ISSET(5,write)));
    if(read && final_program && mode==TIMEOUT_REPLY) { clock_us+=20000;return 0; }
    clock_us+=1000;return 1;
}
ssize_t pc_send(int fd,const void *bytes,size_t size,int flags) {
    assert(fd==5 && !closed && !flags && snapshot().busy && !snapshot().cancellable);
    ++sends;
    if(mode==LATE_CANCEL && !late_cancel) {
        assert(!iz2s_installer_request_cancel());late_cancel=true;
        assert(!iz2s_installer_request_install(IZ2S_MODE_FROM_SD));rejected_start=true;
    }
    if(mode==SEND_FAIL && sends==2) { errno=EIO;return -1; }
    if(mode==FINAL_SEND_FAIL && captures==5) { errno=ECONNRESET;return -1; }
    if(sends%7==0) { errno=EAGAIN;return -1; }
    if(size>997)size=997;
    assert(used+size<500000);
    memcpy(program+used,bytes,size);used+=size;program[used]=0;return (ssize_t)size;
}
int pc_shutdown(int fd,int how) {
    assert(fd==5 && how==SHUT_WR && used>0);
    char file[1024];assert(snprintf(file,sizeof(file),"%s/%u.js",output,captures)>0);
    FILE *f=fopen(file,"wb");assert(f);assert(fwrite(program,1,used,f)==used);assert(!fclose(f));
    ++captures;read_at=0;
    const char final_prefix[]="(async function(){try{await window.__cfsPersistInstaller.installFromTemplate()";
    final_program=!strncmp(program,final_prefix,sizeof(final_prefix)-1);
    if(captures==1)strcpy(response,"Executing payload...\nInstaller ready.\nExecuted successfully\n");
    else if(final_program) {
        if(mode==ERROR_REPLY)strcpy(response,"Installation failed: mock commit failure\nExecuted successfully\n");
        else if(mode==UNKNOWN)strcpy(response,"Executing payload...\n");
        else if(mode==FALSE_MARKER)strcpy(response,"not Installed. Restart the game, then open Load Game menu.\n");
        else strcpy(response,"Installed. Restart the game, then open Load Game menu.\nExecuted successfully\n");
    } else {
        unsigned index=0;
        assert(sscanf(program,"window.__cfsPersistInstaller.stageChunk(\"%*[^\"]\",%u,",&index)==1);
        if(mode==RETRY && captures==2)strcpy(response,"Installation failed: simulated partial command\n");
        else snprintf(response,sizeof(response),"Template %u/4 received.\nExecuted successfully\n",index);
    }
    return 0;
}
ssize_t pc_recv(int fd,void *bytes,size_t size,int flags) {
    assert(fd==5 && !flags);
    if(final_program && mode==RESET_REPLY) { errno=ECONNRESET;return -1; }
    size_t left=strlen(response)-read_at;
    if(size>7)size=7;
    if(size>left)size=left;
    memcpy(bytes,response+read_at,size);read_at+=size;return (ssize_t)size;
}
int pc_close(int fd) { assert(fd==5 && !closed);closed=true;return 0; }
int main(int argc,char **argv) {
    assert(argc==4);mode=atoi(argv[3]);output=argv[2];
    FILE *f=fopen(argv[1],"rb");assert(f);assert(fread(payload,1,sizeof(payload),f)==sizeof(payload));fclose(f);
    program=malloc(500000);assert(program);
    iz2s_installer_set_ready(true);assert(iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    assert(iz2s_installer_take_request());assert(installer_validate());
    bool ok=installer_tcp_run();iz2s_installer_finish(ok);
    iz2s_install_snapshot_t state=snapshot();
    assert(!state.busy && !state.cancellable && !state.cancel_pending && closed);
    if(mode==OK || mode==RETRY || mode==LATE_CANCEL)assert(ok && state.state==IZ2S_INSTALL_SUCCEEDED);
    else if(mode==CANCEL_CONNECT || mode==CANCEL_READY)assert(!ok && state.state==IZ2S_INSTALL_CANCELLED && captures==0 && sends==0);
    else if(mode==ERROR_REPLY || mode==SEND_FAIL)assert(!ok && state.state==IZ2S_INSTALL_FAILED);
    else assert(!ok && state.state==IZ2S_INSTALL_UNKNOWN);
    if(mode==LATE_CANCEL)assert(late_cancel && rejected_start);
    printf("{\"mode\":%d,\"state\":%d,\"programs\":%u,\"connections\":%u,\"busy\":%d}\n",mode,state.state,captures,connections,state.busy);
    installer_tcp_reset();free(program);return 0;
}
