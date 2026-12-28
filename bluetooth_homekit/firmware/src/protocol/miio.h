#pragma once

#include <cJSON.h>
#include <cstdint>
#include <memory>

namespace miio {
struct JsonDeleter {
  void operator()(cJSON *value) const { cJSON_Delete(value); }
};
using Json = std::unique_ptr<cJSON, JsonDeleter>;

class Session {
 public:
  Session(const char *address, uint32_t did, const uint8_t token[16]);
  ~Session();
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;
  bool ready() const { return fd >= 0; }
  Json call(const char *method, const char *params);

 private:
  int fd = -1;
  uint32_t did, timestamp = 0;
  const uint8_t *token;
  uint8_t key[16], iv[16];
};
}  // namespace miio
