#define _POSIX_C_SOURCE 200809L
#include "iz2s_events.h"
#include "freertos/task.h"
#include <assert.h>
#include <stdatomic.h>
#include <time.h>
#include <stdio.h>
void vTaskDelay(TickType_t ticks) {
    struct timespec delay = {ticks / 1000, (long)(ticks % 1000) * 1000000};
    nanosleep(&delay, NULL);
}
int xTaskCreate(void (*entry)(void *), const char *name, unsigned stack, void *arg, unsigned priority, void *handle) {
    (void)entry; (void)name; (void)stack; (void)arg; (void)priority; (void)handle; return pdPASS;
}
void iz2s_transport_run(void *arg) { (void)arg; }
static iz2s_install_snapshot_t snapshot(void) { iz2s_install_snapshot_t s; iz2s_installer_snapshot(&s); return s; }
static pthread_barrier_t race;
static bool cancel_won, transfer_won;
static void *cancel(void *p) { (void)p; pthread_barrier_wait(&race); cancel_won = iz2s_installer_request_cancel(); return NULL; }
static void *transfer(void *p) { (void)p; pthread_barrier_wait(&race); transfer_won = iz2s_installer_begin_transfer(); return NULL; }
static atomic_bool closing, closed;
static void *close_rx(void *p) { (void)p; atomic_store(&closing,true); iz2s_installer_rx_close(); atomic_store(&closed,true); return NULL; }
int main(void) {
    assert(!iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    iz2s_installer_set_ready(true);
    // Esc immediately after Enter, before worker even consumes the start.
    assert(iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    assert(snapshot().busy && snapshot().cancellable && snapshot().mode == IZ2S_MODE_FROM_SD);
    assert(iz2s_installer_request_cancel());
    assert(iz2s_installer_request_cancel());
    iz2s_installer_publish(IZ2S_INSTALL_SCANNING, 5, "late progress");
    assert(snapshot().state == IZ2S_INSTALL_CANCELLING && snapshot().cancel_pending);
    assert(iz2s_installer_take_request());
    assert(!iz2s_installer_begin_transfer());
    assert(!iz2s_installer_wait(5000));
    assert(!iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    iz2s_installer_rx_close(); iz2s_installer_finish(false);
    assert(snapshot().state == IZ2S_INSTALL_CANCELLED && !snapshot().busy);
    assert(!iz2s_installer_take_request());
    // Repeat immediately, cleanup cannot drain the new request.
    assert(iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    assert(iz2s_installer_take_request());
    iz2s_installer_publish(IZ2S_INSTALL_FAILED, 12, "connection error");
    assert(snapshot().busy);
    iz2s_installer_rx_open(); assert(iz2s_installer_rx_enter());
    pthread_t cleanup; pthread_create(&cleanup,NULL,close_rx,NULL);
    while (!atomic_load(&closing)) vTaskDelay(1);
    vTaskDelay(5);
    assert(!atomic_load(&closed) && snapshot().busy);
    assert(!iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    iz2s_installer_rx_leave(); pthread_join(cleanup,NULL);
    assert(atomic_load(&closed) && !iz2s_installer_rx_enter());
    iz2s_installer_finish(false);
    assert(snapshot().state == IZ2S_INSTALL_FAILED && !snapshot().busy);
    // A held BOOT release from the old attempt never starts a new one.
    iz2s_install_snapshot_t old = snapshot();
    iz2s_installer_button(old.attempt, true);
    assert(!snapshot().busy);
    assert(iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
    assert(iz2s_installer_take_request());
    iz2s_installer_button(old.attempt,false);
    assert(!snapshot().cancel_pending);
    assert(iz2s_installer_begin_transfer());
    assert(!iz2s_installer_request_cancel());
    assert(snapshot().busy && !snapshot().cancellable && !snapshot().cancel_pending);
    iz2s_installer_finish(false);
    assert(snapshot().state == IZ2S_INSTALL_UNKNOWN);
    // True concurrent cancellation/irreversible-boundary race: exactly one wins.
    for (int i=0;i<200;++i) {
        assert(iz2s_installer_request_install(IZ2S_MODE_FROM_SD));
        assert(iz2s_installer_take_request());
        pthread_barrier_init(&race,NULL,2);
        pthread_t a,b; pthread_create(&a,NULL,cancel,NULL); pthread_create(&b,NULL,transfer,NULL);
        pthread_join(a,NULL); pthread_join(b,NULL); pthread_barrier_destroy(&race);
        assert(cancel_won != transfer_won);
        iz2s_installer_finish(transfer_won);
        assert(snapshot().state == (cancel_won ? IZ2S_INSTALL_CANCELLED : IZ2S_INSTALL_SUCCEEDED));
        assert(!iz2s_installer_take_request());
    }
    puts("Installer: early/double cancel, busy cleanup, late RX, restart, BOOT release, unknown result and 200 boundary races passed");
}
