#pragma once

namespace homekit {

// Call from the Arduino loop task. The callback can redraw the display while
// the setup access point or the control-button menu is running.
void begin(void (*statusChanged)() = nullptr);
void poll();
bool paired();
bool setupActive();

// The pairing code is formatted as XXX-XX-XXX. An empty string means that the
// active code was set outside this module and cannot be displayed here.
const char *pairingCode();
const char *setupSsid();
const char *setupPassword();
const char *statusText();

}  // namespace homekit
