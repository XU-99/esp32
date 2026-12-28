#pragma once

#include <stdint.h>

namespace climate {
constexpr unsigned kCount = 3;
constexpr unsigned kHeater = 2;
enum Mode { Auto, Cool, Dry, Heat, Fan };
enum TemperatureSource { NoRoomSensor, BluetoothSensor, HeaterSensor };

struct Snapshot {
  bool configured = false, online = false, on = false, heating = false;
  int mode = -1, target = -1, fan = -1, swing = -1, level = -1;
  float room = 0, watts = 0;
  uint32_t updatedAt = 0;
};

struct Command {
  int power = -1, mode = -1, target = -1, fan = -1, swing = -1, level = -1;
};

struct Endpoint {
  char address[16];
  uint32_t did;
  uint8_t token[16];
};

const char *name(unsigned index);
TemperatureSource roomSource(unsigned index);
bool loadEndpoints(Endpoint (&devices)[kCount]);
void begin();
Snapshot snapshot(unsigned index);
bool valid(unsigned index, const Command &command);
bool apply(unsigned index, const Command &command);
}  // namespace climate
