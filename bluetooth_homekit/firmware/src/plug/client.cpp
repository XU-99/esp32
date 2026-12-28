#include "client.h"

#include <cstdio>

#include "../protocol/miio.h"
#include "plug.h"

namespace plug {
namespace {
bool numberIs(const cJSON *obj, const char *field, int value) {
  return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(obj, field)) == value;
}

bool property(miio::Session &session, const bool *requested, bool &actual) {
  char params[80];
  const char *value = requested ? (*requested ? ",\"value\":true" : ",\"value\":false") : "";
  std::snprintf(params, sizeof(params), "[{\"did\":\"%lu\",\"siid\":2,\"piid\":1%s}]",
                static_cast<unsigned long>(kDeviceId), value);
  auto rows = session.call(requested ? "set_properties" : "get_properties", params);
  const cJSON *row = cJSON_GetArrayItem(rows.get(), 0);
  if (!cJSON_IsArray(rows.get()) || cJSON_GetArraySize(rows.get()) != 1 ||
      !numberIs(row, "siid", 2) || !numberIs(row, "piid", 1) || !numberIs(row, "code", 0))
    return false;
  if (!requested) {
    const auto *on = cJSON_GetObjectItemCaseSensitive(row, "value");
    if (!cJSON_IsBool(on)) return false;
    actual = cJSON_IsTrue(on);
  }
  return true;
}
}  // namespace

bool exchangePower(const uint8_t token[16], const bool *requested, bool &actual) {
  miio::Session session(kAddress, kDeviceId, token);
  return session.ready() && (!requested || property(session, requested, actual)) &&
         property(session, nullptr, actual);
}
}  // namespace plug
