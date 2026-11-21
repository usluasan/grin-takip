// Takvim tarihi (UTC) → Unix saniye
#pragma once
#include <stdint.h>

inline uint32_t civilToUnix(int y, int m, int d, int H, int M, int S) {
  int a = (14 - m) / 12; int yy = y + 4800 - a; int mm = m + 12 * a - 3;
  long jdn = d + (153 * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
  return (uint32_t)((jdn - 2440588L) * 86400L + H * 3600L + M * 60L + S);
}
