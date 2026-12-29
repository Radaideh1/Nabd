// SPDX-License-Identifier: GPL-3.0-or-later
// In the simulator nothing is encrypted, but as on a real board the program has to
// say whom it trusts.
#include <WiFiClient.h>

class WiFiClientSecure : public WiFiClient {
public:
  void setInsecure() { trusts_ = true; }
  void setCACert(const char *certificate) { trusts_ = true; }
  void setCertificate(const char *certificate) { }
  void setPrivateKey(const char *key) { }
  void setHandshakeTimeout(unsigned long seconds) { }
  int connect(IPAddress address, uint16_t port, int32_t timeout = 3000) override {
    if (trusts_) return WiFiClient::connect(address, port, timeout);
    __remark("WiFiClientSecure trusts nobody yet. Call setInsecure() or setCACert() before connect().");
    return 0;
  }

private:
  bool trusts_ = false;
};
typedef WiFiClientSecure NetworkClientSecure;
