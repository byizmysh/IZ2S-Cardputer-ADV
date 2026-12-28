/* Send the unmodified PC installer's six TCP programs to the original loader.
 * The bootstrap and save template remain in the verified payload partition. */
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include "lwip/inet.h"
#include "mbedtls/base64.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "installer.h"
#include "civ7.h"
#include "iz2s_layout.h"
#include "iz2s_events.h"
#include "iz2s_storage.h"
#include "pc_commands.h"

static const char *TAG = "install";
enum { PC_PORT = 9026, PC_OK = 0, PC_ERROR = -1, PC_IO = -2 };
static uint32_t s_template_length, s_bootstrap_length;
static char s_token[33];

static uint32_t blob_length(uint32_t offset, uint32_t capacity) {
    uint32_t length = 0;
    if (iz2s_storage_read(offset, &length, 4) != ESP_OK ||
        !length || (length & 3) || length > capacity - 4) return 0;
    return length;
}

bool installer_validate(void) {
    return iz2s_storage_validate() == ESP_OK &&
        blob_length(IZ2S_TPL_OFF, IZ2S_TPL_REGION) &&
        blob_length(IZ2S_APPLY_OFF, IZ2S_APPLY_REGION);
}

static bool wait_socket(int fd, bool writing, int64_t deadline) {
    while (esp_timer_get_time() < deadline && !iz2s_installer_cancel_requested()) {
        fd_set set;
        FD_ZERO(&set); FD_SET(fd, &set);
        struct timeval timeout = {.tv_sec = 0, .tv_usec = 20000};
        int ready = select(fd + 1, writing ? NULL : &set,
                           writing ? &set : NULL, NULL, &timeout);
        if (ready > 0) return true;
        if (ready < 0 && errno != EINTR) return false;
    }
    return false;
}

static int connect_once(int64_t deadline) {
    uint8_t host[4], local[4];
    civ7_get_host_ip(host); civ7_get_local_ip(local);
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;
    struct sockaddr_in source = {.sin_family = AF_INET};
    memcpy(&source.sin_addr.s_addr, local, 4);
    struct sockaddr_in target = {.sin_family = AF_INET, .sin_port = htons(PC_PORT)};
    memcpy(&target.sin_addr.s_addr, host, 4);
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0 ||
        bind(fd, (struct sockaddr *)&source, sizeof(source)) < 0) goto failed;
    if (connect(fd, (struct sockaddr *)&target, sizeof(target)) == 0) return fd;
    if (errno != EINPROGRESS && errno != EWOULDBLOCK) goto failed;
    if (wait_socket(fd, true, deadline)) {
        int error = 0;
        socklen_t size = sizeof(error);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && !error) return fd;
    }
failed:
    close(fd);
    return -1;
}

static bool send_bytes(int fd, const void *bytes, size_t length, int64_t deadline) {
    const uint8_t *at = bytes;
    while (length) {
        if (!wait_socket(fd, true, deadline)) return false;
        ssize_t sent = send(fd, at, length, 0);
        if (sent > 0) { at += sent; length -= (size_t)sent; }
        else if (sent == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
    }
    return true;
}
static bool send_text(int fd, const char *text, int64_t deadline) {
    return send_bytes(fd, text, strlen(text), deadline);
}

static bool send_blob(int fd, uint32_t offset, uint32_t length, bool decode, int64_t deadline) {
    _Alignas(4) uint8_t encoded[4096], decoded[3072];
    while (length) {
        size_t count = length < sizeof(encoded) ? length : sizeof(encoded);
        if (iz2s_storage_read(offset, encoded, count) != ESP_OK) return false;
        if (decode) {
            size_t actual = 0;
            if (mbedtls_base64_decode(decoded, sizeof(decoded), &actual, encoded, count) != 0 ||
                !send_bytes(fd, decoded, actual, deadline)) return false;
        } else if (!send_bytes(fd, encoded, count, deadline)) return false;
        offset += (uint32_t)count; length -= (uint32_t)count;
    }
    return true;
}

static void response_line(char *line, const char *marker, bool *found, bool *failed) {
    if (!strcmp(line, marker)) *found = true;
    if (!strncmp(line, "Installation failed: ", 21) ||
        !strncmp(line, "Error in payload: ", 18)) *failed = true;
    ESP_LOGI(TAG, "Switch: %s", line);
}
static int receive_result(int fd, const char *marker, int64_t deadline) {
    char input[512], line[1024];
    size_t used = 0;
    bool found = false, failed = false, truncated = false;
    if (shutdown(fd, SHUT_WR) != 0) return PC_IO; /* PC socket.end(payload). */
    for (;;) {
        if (!wait_socket(fd, false, deadline)) return PC_IO;
        ssize_t count = recv(fd, input, sizeof(input), 0);
        if (count < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            return PC_IO;
        }
        if (count == 0) {
            if (used && !truncated) { line[used] = 0; response_line(line, marker, &found, &failed); }
            return failed ? PC_ERROR : found ? PC_OK : PC_IO;
        }
        for (ssize_t i = 0; i < count; ++i) {
            if (input[i] == '\r') continue;
            if (input[i] == '\n') {
                if (!truncated) { line[used] = 0; response_line(line, marker, &found, &failed); }
                used = 0; truncated = false;
            } else if (used + 1 < sizeof(line)) line[used++] = input[i];
            else truncated = true;
        }
    }
}

bool installer_tcp_run(void) {
    s_template_length = blob_length(IZ2S_TPL_OFF, IZ2S_TPL_REGION);
    s_bootstrap_length = blob_length(IZ2S_APPLY_OFF, IZ2S_APPLY_REGION);
    if (!s_template_length || !s_bootstrap_length) return false;
    snprintf(s_token, sizeof(s_token), "%08" PRIx32 "%08" PRIx32 "%08" PRIx32 "%08" PRIx32,
             esp_random(), esp_random(), esp_random(), esp_random());
    const int64_t ready_at = esp_timer_get_time(), ready_deadline = ready_at + 120000000LL;
    iz2s_installer_publish(IZ2S_INSTALL_CONNECTING, 22, "Waiting for PC IZ2S loader TCP 9026...");
    int fd = -1;
    while (esp_timer_get_time() < ready_deadline && !iz2s_installer_cancel_requested()) {
        fd = connect_once(esp_timer_get_time() + 300000);
        if (fd >= 0) break;
        if (!iz2s_installer_wait(100)) return false;
    }
    if (fd < 0) {
        iz2s_installer_publish(IZ2S_INSTALL_FAILED, 22, "PC loader not reachable. Check Switch network.");
        return false;
    }
    if (!iz2s_installer_begin_transfer()) { close(fd); return false; }
    ESP_LOGI(TAG, "TIMING receiver_ready_ms=%lld", (long long)((esp_timer_get_time()-ready_at)/1000));
    const int64_t transfer_at = esp_timer_get_time();
    int64_t deadline = transfer_at + 60000000LL;
    iz2s_installer_publish(IZ2S_INSTALL_SENDING, 25, "Sending installer");
    int result = PC_IO;
    if (send_blob(fd, IZ2S_APPLY_OFF + 4, s_bootstrap_length, true, deadline) &&
        send_text(fd, PC_BOOTSTRAP_SUFFIX, deadline))
        result = receive_result(fd, PC_BOOTSTRAP_MARKER, deadline);
    close(fd);
    if (result != PC_OK) goto before_save_failed;
    for (unsigned index = 0; index < sizeof(PC_STAGES)/sizeof(PC_STAGES[0]); ++index) {
        char prefix[160];
        int size = snprintf(prefix, sizeof(prefix), PC_STAGES[index].prefix, s_token);
        if (size < 0 || (size_t)size >= sizeof(prefix) ||
            PC_STAGES[index].offset + PC_STAGES[index].length > s_template_length) goto before_save_failed;
        result = PC_IO;
        /* Original PC retries only a template command, at most three times.
         * Its identical token/index/offset makes staging idempotent. */
        for (int attempt = 0; attempt < 3 && result != PC_OK; ++attempt) {
            deadline = esp_timer_get_time() + 60000000LL;
            fd = connect_once(deadline);
            if (fd < 0) continue;
            if (send_text(fd, prefix, deadline) &&
                send_blob(fd, IZ2S_TPL_OFF + 4 + PC_STAGES[index].offset,
                          PC_STAGES[index].length, false, deadline) &&
                send_text(fd, PC_STAGES[index].suffix, deadline))
                result = receive_result(fd, PC_STAGES[index].marker, deadline);
            close(fd);
        }
        if (result != PC_OK) goto before_save_failed;
        iz2s_installer_publish(IZ2S_INSTALL_SENDING, 35 + (index + 1) * 13, PC_STAGES[index].marker);
    }
    ESP_LOGI(TAG, "TIMING delivery_ms=%lld", (long long)((esp_timer_get_time()-transfer_at)/1000));
    deadline = esp_timer_get_time() + 300000000LL;
    fd = connect_once(deadline);
    if (fd < 0) goto before_save_failed;
    iz2s_installer_publish(IZ2S_INSTALL_INSTALLING, 90, "Original installer: writing and verifying...");
    const int64_t install_at = esp_timer_get_time();
    result = PC_IO;
    if (send_text(fd, PC_INSTALL, deadline))
        result = receive_result(fd, PC_INSTALL_MARKER, deadline);
    close(fd);
    /* Never resend installFromTemplate after a lost final response. */
    ESP_LOGI(TAG, "TIMING write_verify_ms=%lld result=%d",
             (long long)((esp_timer_get_time()-install_at)/1000), result);
    if (result != PC_OK)
        iz2s_installer_publish(result == PC_ERROR ? IZ2S_INSTALL_FAILED : IZ2S_INSTALL_UNKNOWN, 90,
            result == PC_ERROR ? "PC installer reported failure. Check Switch." :
                                "Final TCP reply lost. Save result unknown.");
    return result == PC_OK;
before_save_failed:
    iz2s_installer_publish(IZ2S_INSTALL_FAILED, 25, "PC transfer failed before install. Check Switch.");
    return false;
}

void installer_tcp_reset(void) {
    s_template_length = s_bootstrap_length = 0;
    memset(s_token, 0, sizeof(s_token));
}
void installer_set_stages(const char *value) {
    if (value && strcmp(value, "persist")) ESP_LOGW(TAG, "Only the original PC persistent installer is supported");
}
void installer_run(void) { ESP_LOGW(TAG, "Use ldn or boot to install through the PC loader"); }
void installer_loaderjs_run(void) { ESP_LOGW(TAG, "Standalone loader stages are disabled"); }
