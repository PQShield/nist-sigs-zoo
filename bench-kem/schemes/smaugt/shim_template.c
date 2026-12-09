/* Shim for @NAME@. Generated — edit params.tsv + shim_template.c, not this file. */
#include <stddef.h>
#include <stdint.h>
#include "../../scheme.h"

/* SMAUG-T namespaces its API per mode: the Makefile sets
 * -DSMAUGT_CONFIG_NAMESPACE_PREFIX_MODE=@NS@, so the symbols are @NS@keypair etc.
 * RTLD_LOCAL keeps the .so's identical bare-named wrappers below isolated. */
int @NS@keypair(uint8_t *pk, uint8_t *sk);
int @NS@enc(uint8_t *ct, uint8_t *ss, const uint8_t *pk);
int @NS@dec(uint8_t *ss, const uint8_t *ct, const uint8_t *sk);

static const bench_scheme_info_t INFO = { "@NAME@", @PK@, @SK@, @CT@, @SS@, @ITERS@ };
const bench_scheme_info_t *bench_info(void) { return &INFO; }

int crypto_kem_keypair(uint8_t *pk, uint8_t *sk) {
    return @NS@keypair(pk, sk);
}
int crypto_kem_enc(uint8_t *ct, uint8_t *ss, const uint8_t *pk) {
    return @NS@enc(ct, ss, pk);
}
int crypto_kem_dec(uint8_t *ss, const uint8_t *ct, const uint8_t *sk) {
    return @NS@dec(ss, ct, sk);
}
