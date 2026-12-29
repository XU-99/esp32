#pragma once

#include <stdint.h>

namespace plug {
// A write is followed by a read of the same relay.
bool exchangePower(const uint8_t token[16], const bool *requested, bool &actual);
}  // namespace plug
