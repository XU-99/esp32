#include "controller.h"

#include <Arduino.h>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace display {
namespace {
struct NetworkState {
  bool wifiConnected = false;
  bool paired = false;
  bool setupActive = false;
  char address[40] = "";
  char pairingCode[14] = "";
  char setupSsid[33] = "";
  char setupPassword[64] = "";
  char statusText[32] = "Starting sensor";
};

portMUX_TYPE networkMutex = portMUX_INITIALIZER_UNLOCKED;
NetworkState current;
TaskHandle_t updater = nullptr;

template <size_t N>
void copyText(char (&destination)[N], const char *source) {
  std::strncpy(destination, source ? source : "", N - 1);
  destination[N - 1] = '\0';
}

void updateTask(void *) {
  for (;;) {
    portENTER_CRITICAL(&networkMutex);
    const NetworkState state = current;
    portEXIT_CRITICAL(&networkMutex);
    const NetworkView view{state.wifiConnected, state.paired, state.setupActive,
                           state.address, state.pairingCode, state.setupSsid,
                           state.setupPassword, state.statusText};
    render(sensor::snapshot(), plug::snapshot(), view, millis());
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
  }
}
}  // namespace

bool startUpdater() {
  return xTaskCreatePinnedToCore(updateTask, "display", 4096, nullptr, 1,
                                &updater, 1) == pdPASS;
}

void updateNetwork(const NetworkView &view) {
  NetworkState next;
  next.wifiConnected = view.wifiConnected;
  next.paired = view.paired;
  next.setupActive = view.setupActive;
  copyText(next.address, view.address);
  copyText(next.pairingCode, view.pairingCode);
  copyText(next.setupSsid, view.setupSsid);
  copyText(next.setupPassword, view.setupPassword);
  copyText(next.statusText, view.statusText);
  portENTER_CRITICAL(&networkMutex);
  current = next;
  portEXIT_CRITICAL(&networkMutex);
  if (updater) xTaskNotifyGive(updater);
}
}  // namespace display
