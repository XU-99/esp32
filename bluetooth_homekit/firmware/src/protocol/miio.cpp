#include "miio.h"

#include <esp_random.h>
#include <lwip/sockets.h>
#include <mbedtls/aes.h>
#include <mbedtls/md5.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace miio {
namespace {
struct Packet {
  uint16_t magic, length;
  uint32_t reserved, deviceId, timestamp;
  uint8_t checksum[16], body[1024];
};
constexpr size_t kHeader = offsetof(Packet, body);
static_assert(kHeader == 32);

int exchange(int fd, uint32_t did, Packet &packet, size_t length) {
  packet.magic = htons(0x2131);
  packet.length = htons(length);
  if (send(fd, &packet, length, 0) != static_cast<int>(length)) return -1;
  const int size = recv(fd, &packet, sizeof(packet), 0);
  if (size < static_cast<int>(kHeader) || packet.magic != htons(0x2131) ||
      ntohs(packet.length) != size || ntohl(packet.deviceId) != did) return -1;
  return size;
}

bool crypt(int mode, const uint8_t key[16], const uint8_t iv[16],
           uint8_t *data, size_t size) {
  mbedtls_aes_context aes;
  uint8_t block[16];
  std::memcpy(block, iv, sizeof(block));
  mbedtls_aes_init(&aes);
  int err = mode == MBEDTLS_AES_ENCRYPT ? mbedtls_aes_setkey_enc(&aes, key, 128)
                                        : mbedtls_aes_setkey_dec(&aes, key, 128);
  if (!err) err = mbedtls_aes_crypt_cbc(&aes, mode, size, block, data, data);
  mbedtls_aes_free(&aes);
  return err == 0;
}
}  // namespace

Session::Session(const char *address, uint32_t deviceId, const uint8_t deviceToken[16])
    : did(deviceId), token(deviceToken) {
  sockaddr_in peer{};
  peer.sin_family = AF_INET;
  peer.sin_port = htons(54321);
  if (inet_pton(AF_INET, address, &peer.sin_addr) != 1) return;
  const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) return;
  const timeval timeout{0, 700000};
  Packet packet;
  std::memset(&packet, 0xff, kHeader);
  uint8_t seed[32];
  if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
      setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0 &&
      connect(sock, reinterpret_cast<sockaddr *>(&peer), sizeof(peer)) == 0 &&
      exchange(sock, did, packet, kHeader) == kHeader &&
      mbedtls_md5(token, 16, key) == 0) {
    timestamp = ntohl(packet.timestamp);
    std::memcpy(seed, key, 16);
    std::memcpy(seed + 16, token, 16);
    if (mbedtls_md5(seed, sizeof(seed), iv) == 0) {
      fd = sock;
      return;
    }
  }
  close(sock);
}

Session::~Session() {
  if (ready()) close(fd);
}

Json Session::call(const char *method, const char *params) {
  if (!ready()) return {};
  Packet p{};
  const uint32_t id = 1 + esp_random() % 0x7ffffffe;
  const int chars = std::snprintf(reinterpret_cast<char *>(p.body), sizeof(p.body),
      "{\"id\":%lu,\"method\":\"%s\",\"params\":%s}",
      static_cast<unsigned long>(id), method, params);
  if (chars < 0 || static_cast<size_t>(chars) + 17 > sizeof(p.body)) return {};
  const size_t clear = chars + 1;
  const size_t pad = 16 - clear % 16;
  const size_t total = kHeader + clear + pad;
  std::memset(p.body + clear, pad, pad);
  if (!crypt(MBEDTLS_AES_ENCRYPT, key, iv, p.body, clear + pad)) return {};

  p.magic = htons(0x2131);
  p.length = htons(total);
  p.deviceId = htonl(did);
  p.timestamp = htonl(timestamp + 1);
  std::memcpy(p.checksum, token, 16);
  uint8_t digest[16];
  if (mbedtls_md5(reinterpret_cast<const uint8_t *>(&p), total, digest) != 0) return {};
  std::memcpy(p.checksum, digest, 16);
  const int size = exchange(fd, did, p, total);
  if (size <= static_cast<int>(kHeader) || (size - kHeader) % 16) return {};
  const size_t encrypted = size - kHeader;
  uint8_t received[16];
  std::memcpy(received, p.checksum, 16);
  std::memcpy(p.checksum, token, 16);
  if (mbedtls_md5(reinterpret_cast<const uint8_t *>(&p), size, digest) != 0 ||
      std::memcmp(digest, received, 16) != 0 ||
      !crypt(MBEDTLS_AES_DECRYPT, key, iv, p.body, encrypted)) return {};
  const uint8_t padding = p.body[encrypted - 1];
  if (!padding || padding > 16) return {};
  for (size_t i = encrypted - padding; i < encrypted; ++i) {
    if (p.body[i] != padding) return {};
  }
  p.body[encrypted - padding] = 0;
  Json root(cJSON_Parse(reinterpret_cast<const char *>(p.body)));
  if (!root || cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(root.get(), "id")) != id)
    return {};
  timestamp = ntohl(p.timestamp);
  return Json(cJSON_DetachItemFromObjectCaseSensitive(root.get(), "result"));
}
}  // namespace miio
