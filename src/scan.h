/* Finds a title id such as CUSA00605 anywhere in a buffer. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static int
find_title_id(const uint8_t *d, size_t n, char id[10]) {
  id[0] = 0;
  for(size_t i = 0; i + 9 <= n; i++) {
    int ok = 1;
    for(int j = 0; j < 9 && ok; j++) {
      ok = j < 4 ? (d[i + j] >= 'A' && d[i + j] <= 'Z')
                 : (d[i + j] >= '0' && d[i + j] <= '9');
    }
    if(ok) {
      memcpy(id, d + i, 9);
      id[9] = 0;
      return 1;
    }
  }
  return 0;
}
