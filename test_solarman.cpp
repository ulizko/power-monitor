// Frames generated with pysolarmanv5 (logger SN 2712345678, seq 1, registers 150..190).
// Run: c++ -std=c++17 test_solarman.cpp -o /tmp/t && /tmp/t
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "solarman_v5.h"

static std::vector<uint8_t> hex(const std::string &s) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i < s.size(); i += 2) out.push_back(std::stoi(s.substr(i, 2), nullptr, 16));
  return out;
}

int main() {
  auto want = hex("a51700104501004e1caba102000000000000000000000000000001030096002964388415");
  uint8_t req[36];
  size_t n = solarman_request(req, 2712345678UL, 1, 150, 41);
  assert(n == want.size() && std::equal(want.begin(), want.end(), req));

  auto resp = hex(
      "a56500101501004e1caba1020100000000000000000000000001035203e803e903ea03eb03ec03ed03ee03ef03f0"
      "03f103f203f303f403f503f603f703f803f903fa03fb03fc03fd03fe03ff040004010402040304040405040604070408"
      "0409040a040b040c040d040e040f04102938e315");
  uint16_t regs[41];
  assert(solarman_parse(resp.data(), resp.size(), 41, regs));
  for (int i = 0; i < 41; i++) assert(regs[i] == 1000 + i);
  assert(!solarman_parse(resp.data(), resp.size() - 10, 41, regs));

  puts("ok");
}
