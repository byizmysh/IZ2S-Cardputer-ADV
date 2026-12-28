#pragma once
#include <stddef.h>
#include <stdint.h>
#include <openssl/evp.h>
typedef int psa_status_t;
typedef struct { EVP_MD_CTX *ctx; } psa_hash_operation_t;
#define PSA_HASH_OPERATION_INIT { NULL }
#define PSA_SUCCESS 0
#define PSA_ALG_SHA_256 1
static inline psa_status_t psa_crypto_init(void) { return PSA_SUCCESS; }
static inline psa_status_t psa_hash_setup(psa_hash_operation_t *op, int algorithm) {
    if (algorithm != PSA_ALG_SHA_256) return -1;
    op->ctx = EVP_MD_CTX_new();
    return op->ctx && EVP_DigestInit_ex(op->ctx, EVP_sha256(), NULL) == 1 ? 0 : -1;
}
static inline psa_status_t psa_hash_update(psa_hash_operation_t *op, const uint8_t *data, size_t size) {
    return EVP_DigestUpdate(op->ctx, data, size) == 1 ? 0 : -1;
}
static inline psa_status_t psa_hash_finish(psa_hash_operation_t *op, uint8_t *out, size_t size, size_t *written) {
    unsigned int length = 0;
    if (size < 32 || EVP_DigestFinal_ex(op->ctx, out, &length) != 1) return -1;
    *written = length;
    return 0;
}
static inline psa_status_t psa_hash_abort(psa_hash_operation_t *op) {
    EVP_MD_CTX_free(op->ctx);
    op->ctx = NULL;
    return 0;
}
