/* Minimal, bounds-checked param.sfo string lookup. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t sfo_u32(const uint8_t *p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Returns 0 and a NUL-terminated string in out when key exists. */
static int
sfo_string(const uint8_t *d, size_t n, const char *key, char *out, size_t outsz) {
  if(n < 20 || memcmp(d, "\0PSF", 4) || !outsz) {
    return -1;
  }
  size_t keys = sfo_u32(d + 8), data = sfo_u32(d + 12), count = sfo_u32(d + 16);
  size_t klen = strlen(key) + 1;

  for(size_t i = 0; i < count && 20 + (i + 1) * 16 <= n; i++) {
    const uint8_t *e = d + 20 + i * 16;
    size_t k = keys + (e[0] | e[1] << 8);
    size_t len = sfo_u32(e + 4), off = data + sfo_u32(e + 12);

    if(k > n || klen > n - k || memcmp(d + k, key, klen)) {
      continue;
    }
    if(off > n || len > n - off) {
      return -1;
    }
    if(len >= outsz) {
      len = outsz - 1;
    }
    memcpy(out, d + off, len);
    out[len] = 0;
    return 0;
  }
  return -1;
}
