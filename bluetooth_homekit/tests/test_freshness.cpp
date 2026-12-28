#include <cassert>
#include <cstdint>
#include <cstdio>

#include "../firmware/src/sensor/state.h"

int main() {
  sensor::Snapshot data;
  assert(!data.fresh(0));
  data.hasTemperature = data.hasHumidity = true;
  data.temperatureAt = 100;
  data.humidityAt = 200;
  assert(data.fresh(1000));
  // A new humidity or battery packet must not revive an old temperature.
  data.humidityAt = 120000;
  data.receivedAt = 120000;
  assert(!data.fresh(120100));
  assert(data.humidityFresh(120100));
  // Unsigned elapsed time remains correct across the millisecond counter wrap.
  data.temperatureAt = UINT32_MAX - 50;
  data.humidityAt = UINT32_MAX - 60;
  assert(data.fresh(50));
  assert(!data.fresh(sensor::kReadingTimeoutMs));
  data.hasBattery = true;
  data.batteryAt = 10;
  assert(data.batteryFresh(11));
  assert(!data.batteryFresh(sensor::kBatteryTimeoutMs + 10));
  std::puts("Freshness tests passed");
}
