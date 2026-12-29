// SPDX-License-Identifier: GPL-3.0-or-later
// Gives a board a name in its network: name.local
#include <WiFi.h>

class MDNSResponder {
public:
  bool begin(const char *name) {
    __netText(__NET_LOCAL_NAME, name, "");
    return true;
  }
  bool begin(const String &name) { return begin(name.c_str()); }
  void end() { __netText(__NET_LOCAL_NAME, "", ""); }
  bool addService(const char *service, const char *protocol, uint16_t port) { return true; }
  IPAddress queryHost(const char *name, uint32_t timeout = 2000) { return IPAddress((uint32_t)__netText(__NET_FIND, String(name) + ".local", "")); }
};
MDNSResponder MDNS;
