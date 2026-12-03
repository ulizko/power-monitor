#pragma once
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h>
#endif

inline uint16_t modbus_crc(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}

inline size_t solarman_request(uint8_t *req, uint32_t logger_sn, uint8_t seq, uint16_t start, uint16_t count) {
  uint8_t rtu[8] = {1, 0x03, uint8_t(start >> 8), uint8_t(start), uint8_t(count >> 8), uint8_t(count)};
  uint16_t crc = modbus_crc(rtu, 6);
  rtu[6] = crc & 0xFF;
  rtu[7] = crc >> 8;

  size_t p = 0;
  req[p++] = 0xA5;
  req[p++] = 15 + sizeof(rtu);
  req[p++] = 0;
  req[p++] = 0x10;
  req[p++] = 0x45;
  req[p++] = seq;
  req[p++] = 0;
  for (int i = 0; i < 4; i++) req[p++] = uint8_t(logger_sn >> (8 * i));
  req[p++] = 0x02;
  memset(req + p, 0, 14);
  p += 14;
  memcpy(req + p, rtu, sizeof(rtu));
  p += sizeof(rtu);
  uint8_t sum = 0;
  for (size_t i = 1; i < p; i++) sum += req[i];
  req[p++] = sum;
  req[p++] = 0x15;
  return p;
}

inline bool solarman_parse(const uint8_t *buf, size_t len, uint16_t count, uint16_t *out) {
  if (len < 32u + 2 * count || buf[0] != 0xA5 || buf[26] != 0x03 || buf[27] != 2 * count) return false;
  for (uint16_t i = 0; i < count; i++) out[i] = (buf[28 + 2 * i] << 8) | buf[29 + 2 * i];
  return true;
}

// ponytail: blocking socket in the main loop (up to ~3 s when the logger is down); move to a task if the UI stutters.
inline bool solarman_read(const char *ip, uint32_t logger_sn, uint16_t start, uint16_t count, uint16_t *out) {
  static uint8_t seq = 0;
  uint8_t req[36], buf[256];
  if (32u + 2 * count > sizeof(buf)) return false;
  size_t req_len = solarman_request(req, logger_sn, ++seq, start, count);

  int s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) return false;
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(8899);
  inet_pton(AF_INET, ip, &addr.sin_addr);
  timeval tv{1, 500000};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

  fcntl(s, F_SETFL, O_NONBLOCK);
  connect(s, (sockaddr *) &addr, sizeof(addr));
  fd_set wr;
  FD_ZERO(&wr);
  FD_SET(s, &wr);
  int err = 1;
  socklen_t err_len = sizeof(err);
  bool ok = select(s + 1, nullptr, &wr, nullptr, &tv) == 1 &&
            getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &err_len) == 0 && err == 0;
  fcntl(s, F_SETFL, 0);

  size_t len = 0;
  if (ok && send(s, req, req_len, 0) == (int) req_len) {
    size_t want = 32 + 2 * count;
    while (len < want) {
      int n = recv(s, buf + len, sizeof(buf) - len, 0);
      if (n <= 0) break;
      len += n;
    }
  }
  close(s);
  return ok && solarman_parse(buf, len, count, out);
}
