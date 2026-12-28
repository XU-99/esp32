#include "climate.h"

#include <Arduino.h>
#include <Preferences.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

#include <cstdio>
#include <cstring>

#if __has_include("../generated/climate_bundle.h")
#include "../generated/climate_bundle.h"
#endif

namespace climate {
namespace {
constexpr size_t kRecordSize = 24;  // Device ID (big endian), IPv4, token.
using Records = uint8_t[kCount * kRecordSize];

#ifdef CLIMATE_BUNDLE_AVAILABLE
bool unpack(Records &records) {
  constexpr char context[] = "room-climate/devices/v1";
  static_assert(sizeof(kClimateBundle) == 12 + sizeof(records) + 16);
  uint8_t aad[sizeof(context) - 1 + 6];
  std::memcpy(aad, context, sizeof(context) - 1);
  const uint64_t mac = ESP.getEfuseMac();
  for (unsigned i = 0; i < 6; ++i) aad[sizeof(context) - 1 + i] = mac >> (8 * i);

  Preferences lamp;
  uint8_t token[16]{}, key[32]{};
  if (!lamp.begin("room-plug", true)) return false;
  const size_t size = lamp.getBytes("token", token, sizeof(token));
  lamp.end();
  const auto *sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  bool ok = size == sizeof(token) && sha &&
            mbedtls_md_hmac(sha, token, sizeof(token), aad, sizeof(aad), key) == 0;
  mbedtls_gcm_context gcm;
  mbedtls_gcm_init(&gcm);
  ok = ok && mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
       mbedtls_gcm_auth_decrypt(&gcm, sizeof(records), kClimateBundle, 12, aad, sizeof(aad),
                                kClimateBundle + 12 + sizeof(records), 16,
                                kClimateBundle + 12, records) == 0;
  mbedtls_gcm_free(&gcm);
  mbedtls_platform_zeroize(key, sizeof(key));
  mbedtls_platform_zeroize(token, sizeof(token));
  return ok;
}
#endif
}  // namespace

const char *name(unsigned index) {
  constexpr const char *names[] = {"客厅空调", "卧室空调", "卧室电暖器"};
  return index < kCount ? names[index] : "";
}

TemperatureSource roomSource(unsigned index) {
  constexpr TemperatureSource sources[] = {NoRoomSensor, BluetoothSensor, HeaterSensor};
  return index < kCount ? sources[index] : NoRoomSensor;
}

bool loadEndpoints(Endpoint (&devices)[kCount]) {
  Preferences prefs;
  if (!prefs.begin("climate-devices", false)) return false;
  Records stored{};
  bool ok = prefs.getBytesLength("devices") == sizeof(stored) &&
            prefs.getBytes("devices", stored, sizeof(stored)) == sizeof(stored);
#ifdef CLIMATE_BUNDLE_AVAILABLE
  Records incoming{};
  if (unpack(incoming) && (!ok || std::memcmp(incoming, stored, sizeof(stored)) != 0)) {
    ok = prefs.putBytes("devices", incoming, sizeof(incoming)) == sizeof(incoming);
    if (ok) std::memcpy(stored, incoming, sizeof(stored));
  }
  mbedtls_platform_zeroize(incoming, sizeof(incoming));
#endif
  prefs.end();
  if (ok) {
    for (unsigned i = 0; i < kCount; ++i) {
      const uint8_t *p = stored + i * kRecordSize;
      auto &d = devices[i];
      d.did = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
      std::snprintf(d.address, sizeof(d.address), "%u.%u.%u.%u", p[4], p[5], p[6], p[7]);
      std::memcpy(d.token, p + 8, sizeof(d.token));
    }
  }
  mbedtls_platform_zeroize(stored, sizeof(stored));
  return ok;
}
}  // namespace climate
