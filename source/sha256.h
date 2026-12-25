// SPDX-License-Identifier: MIT
// Single-buffer SHA-256 for backup fingerprinting. FIPS 180-4, section 6.2.
// Adapted from Brad Conte's public domain sha256.c (provided as is).
// https://github.com/B-Con/crypto-algorithms/blob/master/sha256.c
// Upstream Git blob eb9c5c0733e7a6234998e1dff49300c4b58e7d71.
// Local changes include unsigned loads, no libc, and single-buffer padding.
// This digest is unkeyed. Keep the reference fingerprint outside the backup.
#ifndef C2_SHA256_H
#define C2_SHA256_H
#include "types.h"

static inline U32 c2_rotr32(U32 x, unsigned n) {
    return (x >> n) | (x << (32 - n));
}

static void c2_sha256_block(U32 state[8], const U8 data[64]) {
    static const U32 k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    U32 w[64];
    for (unsigned i = 0; i < 16; ++i) {
        const U8 *p = data + 4*i;
        w[i] = ((U32)p[0] << 24) | ((U32)p[1] << 16) | ((U32)p[2] << 8) | p[3];
    }
    for (unsigned i = 16; i < 64; ++i) {
        U32 x = w[i-15], y = w[i-2];
        U32 s0 = c2_rotr32(x,7) ^ c2_rotr32(x,18) ^ (x >> 3);
        U32 s1 = c2_rotr32(y,17) ^ c2_rotr32(y,19) ^ (y >> 10);
        w[i] = s1 + w[i-7] + s0 + w[i-16];
    }

    U32 a = state[0], b = state[1], c = state[2], d = state[3];
    U32 e = state[4], f = state[5], g = state[6], h = state[7];
    for (unsigned i = 0; i < 64; ++i) {
        U32 s1 = c2_rotr32(e,6) ^ c2_rotr32(e,11) ^ c2_rotr32(e,25);
        U32 s0 = c2_rotr32(a,2) ^ c2_rotr32(a,13) ^ c2_rotr32(a,22);
        U32 t1 = h + s1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
        U32 t2 = s0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static void sha256(const U8 *data, U32 len, U8 out[32]) {
    U32 state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    U64 bits = (U64)len * 8;
    while (len >= 64) {
        c2_sha256_block(state, data);
        data += 64;
        len -= 64;
    }
    U8 tail[64];
    unsigned i = 0;
    for (; i < len; ++i) tail[i] = data[i];
    tail[i++] = 0x80;
    if (i > 56) {
        while (i < 64) tail[i++] = 0;
        c2_sha256_block(state, tail);
        i = 0;
    }
    while (i < 56) tail[i++] = 0;
    for (i = 0; i < 8; ++i) tail[63-i] = (U8)(bits >> (8*i));
    c2_sha256_block(state, tail);
    for (i = 0; i < 32; ++i) out[i] = (U8)(state[i/4] >> (24 - 8*(i%4)));
}
#endif
