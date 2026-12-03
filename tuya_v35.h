#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#ifdef ESP_PLATFORM
#include <esp_random.h>
#include <lwip/sockets.h>
#define tuya_random esp_fill_random
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <unistd.h>
#define tuya_random arc4random_buf
#endif
#ifdef esph_log_w
#define TUYA_LOGW esph_log_w
#else
#define TUYA_LOGW(...)
#endif

constexpr uint32_t TUYA_NEG_START = 3, TUYA_NEG_RESP = 4, TUYA_NEG_FINISH = 5, TUYA_CONTROL_NEW = 0x0d,
                   TUYA_DP_QUERY_NEW = 0x10;
constexpr size_t TUYA_HEADER = 18, TUYA_OVERHEAD = TUYA_HEADER + 12 + 16 + 4;

inline void tuya_be32(uint8_t *p, uint32_t v) {
  p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v;
}
inline uint32_t tuya_rd32(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

inline bool tuya_gcm(bool encrypt, const uint8_t key[16], const uint8_t iv[12], const uint8_t *aad, size_t aad_len,
                     const uint8_t *in, size_t len, uint8_t *out, uint8_t tag[16]) {
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  int rc = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 128);
  if (rc == 0)
    rc = encrypt ? mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, len, iv, 12, aad, aad_len, in, out, 16, tag)
                 : mbedtls_gcm_auth_decrypt(&ctx, len, iv, 12, aad, aad_len, tag, 16, in, out);
  mbedtls_gcm_free(&ctx);
  return rc == 0;
}

inline size_t tuya_pack(uint8_t *out, size_t cap, uint32_t seq, uint32_t cmd, const uint8_t key[16],
                        const uint8_t iv[12], const uint8_t *pt, size_t pt_len) {
  if (pt_len + TUYA_OVERHEAD > cap) return 0;
  tuya_be32(out, 0x6699);
  out[4] = out[5] = 0;
  tuya_be32(out + 6, seq);
  tuya_be32(out + 10, cmd);
  tuya_be32(out + 14, 12 + pt_len + 16);
  memcpy(out + TUYA_HEADER, iv, 12);
  uint8_t *ct = out + TUYA_HEADER + 12;
  if (!tuya_gcm(true, key, iv, out + 4, TUYA_HEADER - 4, pt, pt_len, ct, ct + pt_len)) return 0;
  tuya_be32(ct + pt_len + 16, 0x9966);
  return pt_len + TUYA_OVERHEAD;
}

// Writes a NUL after the plaintext, so cap must exceed the plaintext length.
inline int tuya_unpack(const uint8_t *frame, size_t len, const uint8_t key[16], uint32_t *cmd, uint8_t *pt,
                       size_t cap) {
  if (len < TUYA_OVERHEAD || tuya_rd32(frame) != 0x6699) return -1;
  uint32_t body = tuya_rd32(frame + 14);
  if (body < 28 || len < TUYA_HEADER + body + 4 || tuya_rd32(frame + TUYA_HEADER + body) != 0x9966) return -1;
  size_t ct_len = body - 28;
  if (ct_len >= cap) return -1;
  const uint8_t *iv = frame + TUYA_HEADER;
  uint8_t tag[16];
  memcpy(tag, iv + 12 + ct_len, 16);
  if (!tuya_gcm(false, key, iv, frame + 4, TUYA_HEADER - 4, iv + 12, ct_len, pt, tag)) return -1;
  pt[ct_len] = 0;
  *cmd = tuya_rd32(frame + 10);
  return ct_len;
}

inline void tuya_session_key(const uint8_t local_key[16], const uint8_t local_nonce[16],
                             const uint8_t remote_nonce[16], uint8_t out[16]) {
  uint8_t x[16], tag[16];
  for (int i = 0; i < 16; i++) x[i] = local_nonce[i] ^ remote_nonce[i];
  tuya_gcm(true, local_key, local_nonce, nullptr, 0, x, 16, out, tag);
}

inline void tuya_hmac(const uint8_t key[16], const uint8_t *msg, size_t len, uint8_t out[32]) {
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, 16, msg, len, out);
}

// Device payloads may carry a 4-byte retcode and/or a "3.5"+12x0 header before the JSON.
inline const char *tuya_json(const uint8_t *pt, size_t len) {
  const void *p = memchr(pt, '{', len);
  return p ? (const char *) p : nullptr;
}

struct TuyaStatus { bool on; float power_w; int countdown_s; };

inline bool tuya_send(int s, uint32_t seq, uint32_t cmd, const uint8_t key[16], const uint8_t *pt, size_t len) {
  uint8_t iv[12], frame[256];
  tuya_random(iv, sizeof(iv));
  size_t n = tuya_pack(frame, sizeof(frame), seq, cmd, key, iv, pt, len);
  return n && send(s, frame, n, 0) == (int) n;
}

inline bool tuya_recv_all(int s, uint8_t *buf, size_t want) {
  for (size_t got = 0; got < want;) {
    int n = recv(s, buf + got, want - got, 0);
    if (n <= 0) return false;
    got += n;
  }
  return true;
}

inline int tuya_recv(int s, const uint8_t key[16], uint32_t *cmd, uint8_t *pt, size_t cap) {
  uint8_t frame[512];
  if (!tuya_recv_all(s, frame, TUYA_HEADER)) return -1;
  uint32_t body = tuya_rd32(frame + 14);
  if (body + 4 > sizeof(frame) - TUYA_HEADER || !tuya_recv_all(s, frame + TUYA_HEADER, body + 4)) return -1;
  return tuya_unpack(frame, TUYA_HEADER + body + 4, key, cmd, pt, cap);
}

inline int tuya_connect(const char *ip) {
  int s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) return -1;
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(6668);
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
  if (!ok) close(s);
  return ok ? s : -1;
}

inline void tuya_parse(const char *json, TuyaStatus *st) {
  const char *p;
  if ((p = strstr(json, "\"1\":"))) st->on = strncmp(p + 4 + strspn(p + 4, " "), "true", 4) == 0;
  if ((p = strstr(json, "\"9\":"))) st->countdown_s = atoi(p + 4);
  if ((p = strstr(json, "\"22\":"))) st->power_w = atoi(p + 5) / 10.0f;
}

// ponytail: blocking socket in the main loop (up to ~3 s when the plug is down), like solarman_read.
// One connection per call: negotiate a session key, send cmd, read until want_reply arrives.
inline bool tuya_call(const char *ip, const char *local_key, uint32_t cmd, const char *json, uint32_t want_reply,
                      TuyaStatus *st) {
  const uint8_t *key = (const uint8_t *) local_key;
  if (strlen(local_key) != 16) return false;
  int s = tuya_connect(ip);
  if (s < 0) {
    TUYA_LOGW("tuya", "connect %s failed", ip);
    return false;
  }
  uint8_t nonce[16], pt[512], mac[32], session[16];
  uint32_t got;
  tuya_random(nonce, sizeof(nonce));
  // NEG_RESP plaintext: retcode(4) + remote_nonce(16) + HMAC(local_key, local_nonce)(32)
  got = 0;
  int n = tuya_send(s, 1, TUYA_NEG_START, key, nonce, 16) ? tuya_recv(s, key, &got, pt, sizeof(pt)) : -2;
  bool ok = n >= 52 && got == TUYA_NEG_RESP;
  if (ok) {
    tuya_hmac(key, nonce, 16, mac);
    ok = memcmp(pt + 20, mac, 32) == 0;
  }
  if (!ok) TUYA_LOGW("tuya", "negotiation failed: n=%d cmd=%u", n, (unsigned) got);
  if (ok) {
    uint8_t remote[16];
    memcpy(remote, pt + 4, 16);
    tuya_hmac(key, remote, 16, mac);
    tuya_session_key(key, nonce, remote, session);
    size_t hdr = cmd == TUYA_CONTROL_NEW ? 15 : 0;
    memcpy(pt, "3.5\0\0\0\0\0\0\0\0\0\0\0\0", hdr);
    size_t len = strlen(json);
    ok = hdr + len < sizeof(pt) && tuya_send(s, 2, TUYA_NEG_FINISH, key, mac, 32);
    if (ok) {
      memcpy(pt + hdr, json, len);
      ok = tuya_send(s, 3, cmd, session, pt, hdr + len);
    }
    if (!ok) TUYA_LOGW("tuya", "send after negotiation failed");
  }
  bool replied = false;
  for (int i = 0; ok && !replied && i < 4; i++) {
    int n = tuya_recv(s, session, &got, pt, sizeof(pt));
    if (n < 0) break;
    const char *j = tuya_json(pt, n);
    if (j && st) tuya_parse(j, st);
    replied = got == want_reply;
  }
  close(s);
  if (ok && !replied) TUYA_LOGW("tuya", "no reply to cmd %u, last cmd %u", (unsigned) cmd, (unsigned) got);
  return replied;
}

inline bool tuya_query(const char *ip, const char *local_key, TuyaStatus *st) {
  *st = {false, NAN, -1};
  return tuya_call(ip, local_key, TUYA_DP_QUERY_NEW, "{}", TUYA_DP_QUERY_NEW, st);
}

inline bool tuya_set_dp(const char *ip, const char *local_key, int dp, const char *value) {
  char json[80];
  snprintf(json, sizeof(json), R"({"protocol":5,"t":0,"data":{"dps":{"%d":%s}}})", dp, value);
  return tuya_call(ip, local_key, TUYA_CONTROL_NEW, json, TUYA_CONTROL_NEW, nullptr);
}
