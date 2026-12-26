/*
 * sha256.h
 *
 *  Created on: 25-Dec-2026
 *      Author: Ansh
 */

#ifndef SHA256_H
#define SHA256_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t state[8];      /* running hash value            */
    uint64_t bitlen;        /* total length so far, in bits  */
    uint8_t  buf[64];       /* collects one 64-byte block    */
    uint32_t buflen;        /* bytes waiting in buf          */
} sha256_ctx;

void sha256_init  (sha256_ctx *c);
void sha256_update(sha256_ctx *c, const uint8_t *data, size_t len);
void sha256_final (sha256_ctx *c, uint8_t out[32]);

#endif
