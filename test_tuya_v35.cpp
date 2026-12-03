// Vectors from tools/gen_tuya_vectors.py (tinytuya 1.20).
// Run: c++ -std=c++17 -I$(brew --prefix mbedtls@3)/include test_tuya_v35.cpp \
//        -L$(brew --prefix mbedtls@3)/lib -lmbedcrypto -o /tmp/tt && /tmp/tt
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "tuya_v35.h"

static std::vector<uint8_t> hex(const std::string &s) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i < s.size(); i += 2) out.push_back(std::stoi(s.substr(i, 2), nullptr, 16));
  return out;
}

static const uint8_t KEY[16] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
static const uint8_t IV[12] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L'};
static const char CONTROL_JSON[] = R"({"protocol":5,"t":1700000000,"data":{"dps":{"1":true,"9":900}}})";

int main() {
  uint8_t remote[16];
  for (int i = 0; i < 16; i++) remote[i] = i;
  uint8_t session[16];
  tuya_session_key(KEY, KEY, remote, session);
  auto want_session = hex("52723dcb1e501db933331c8debb3c89a");
  assert(std::equal(want_session.begin(), want_session.end(), session));  // session_key_matches_tinytuya

  uint8_t frame[256];
  size_t n = tuya_pack(frame, sizeof(frame), 1, TUYA_NEG_START, KEY, IV, KEY, 16);
  auto want_start = hex("00006699000000000001000000030000002c4142434445464748494a4b4c83c6e87c48695dc8d02b2f4cfe5f4e0eff53b70bcb36e29c73bce1e5a2d1bd3400009966");
  assert(n == want_start.size() && std::equal(want_start.begin(), want_start.end(), frame));  // pack_matches_tinytuya

  std::string pt = std::string("3.5") + std::string(12, '\0') + CONTROL_JSON;
  n = tuya_pack(frame, sizeof(frame), 3, TUYA_CONTROL_NEW, session, IV, (const uint8_t *) pt.data(), pt.size());
  auto want_control = hex(
      "000066990000000000030000000d0000006a4142434445464748494a4b4c265fc87a89818091b7647dfc31578c9e9cc62adb1f871c8585e036"
      "c8520ad6a226a50898c26fb78c940c3e6a47e4cd954108f4b17d9ba0e1c5d5b7c06f5d717d7c6a73e62c5140224c8c6e951451aa44d057de0e"
      "329b6133017d31a0738200009966");
  assert(n == want_control.size() && std::equal(want_control.begin(), want_control.end(), frame));

  uint8_t out[256];
  uint32_t cmd = 0;
  int m = tuya_unpack(frame, n, session, &cmd, out, sizeof(out));  // unpack_roundtrip
  assert(m == (int) pt.size() && cmd == TUYA_CONTROL_NEW && memcmp(out, pt.data(), m) == 0);

  frame[n - 5] ^= 1;  // unpack_rejects_bad_tag
  assert(tuya_unpack(frame, n, session, &cmd, out, sizeof(out)) == -1);
  frame[n - 5] ^= 1;
  assert(tuya_unpack(frame, n - 10, session, &cmd, out, sizeof(out)) == -1);  // unpack_rejects_truncated

  std::string reply = std::string("\0\0\0\0", 4) + "3.5" + std::string(12, '\0') + R"({"dps":{}})";  // json_strips_retcode_and_header
  assert(std::string(tuya_json((const uint8_t *) reply.data(), reply.size())) == R"({"dps":{}})");
  std::string bare = R"({"dps":{"1":false}})";
  assert(std::string(tuya_json((const uint8_t *) bare.data(), bare.size())) == bare);

  puts("ok");
}
