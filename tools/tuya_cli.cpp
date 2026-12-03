// Talks to the Tuya plug from the Mac with the same code as the firmware. Key comes from secrets.yaml (tuya_key).
// Build: c++ -std=c++17 -I$(brew --prefix mbedtls@3)/include tools/tuya_cli.cpp \
//          -L$(brew --prefix mbedtls@3)/lib -lmbedcrypto -o /tmp/tuya_cli
// Run:   /tmp/tuya_cli <ip> status | on | off | countdown <s>     [SECRETS=path/to/secrets.yaml]
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include "../tuya_v35.h"

static std::string secret_key() {
  const char *path = getenv("SECRETS") ? getenv("SECRETS") : "secrets.yaml";
  std::ifstream f(path);
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("tuya_key:", 0) != 0) continue;
    auto a = line.find('"'), b = line.rfind('"');
    return a != b ? line.substr(a + 1, b - a - 1) : "";
  }
  return "";
}

int main(int argc, char **argv) {
  std::string op = argc > 2 ? argv[2] : "";
  if (op != "status" && op != "on" && op != "off" && !(op == "countdown" && argc > 3))
    return fprintf(stderr, "usage: %s <ip> status|on|off|countdown <s>\n", argv[0]), 2;
  std::string key = secret_key();
  if (key.size() != 16) return fprintf(stderr, "tuya_key in secrets.yaml must be 16 chars\n"), 2;
  bool ok;
  if (op == "status") {
    TuyaStatus st;
    ok = tuya_query(argv[1], key.c_str(), &st);
    if (ok) printf("on=%d power=%.1f W countdown=%d s\n", st.on, st.power_w, st.countdown_s);
  } else {
    ok = op == "countdown" ? tuya_set_dp(argv[1], key.c_str(), 9, argv[3])
                           : tuya_set_dp(argv[1], key.c_str(), 1, op == "on" ? "true" : "false");
    if (ok) puts("set ok");
  }
  if (!ok) fprintf(stderr, "plug did not answer\n");
  return ok ? 0 : 1;
}
