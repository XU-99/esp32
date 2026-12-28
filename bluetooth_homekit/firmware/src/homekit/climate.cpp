#include "climate.h"

#include <HomeSpan.h>
#include <cmath>

#include "../climate/climate.h"
#include "../sensor/state.h"

namespace homekit {
namespace {
using Current = Characteristic::CurrentHeaterCoolerState;
using Target = Characteristic::TargetHeaterCoolerState;

// HomeSpan copies the descriptor's flags when it constructs each characteristic.
template <class H>
struct Reported {
  H *field = nullptr;
  bool known = false;

  void create(HapChar &type, int initial = 0) {
    const auto flags = type.perms;
    type.perms = static_cast<PERMS>(flags | NV);
    field = new H(initial);
    type.perms = flags;
  }

  bool updated() const { return field && field->updated(); }

  template <typename T>
  void publish(T value) {
    if (!known) {
      field->removePerms(NV);
      known = true;
    } else if (field->template getVal<T>() == value) {
      return;
    }
    field->setVal(value);
  }
};

float roomTemperature(climate::TemperatureSource source) {
  if (source == climate::BluetoothSensor) {
    const auto sample = sensor::snapshot();
    if (sample.temperatureFresh(millis())) return sample.temperatureC;
  } else if (source == climate::HeaterSensor) {
    const auto sample = climate::snapshot(climate::kHeater);
    if (sample.online) return sample.room;
  }
  return NAN;
}

struct ClimateControl final : Service::HeaterCooler {
  const unsigned index;
  const bool heater;
  const climate::TemperatureSource source;
  Reported<Characteristic::Active> active;
  Reported<Characteristic::CurrentTemperature> room;
  Reported<Current> current;
  Reported<Target> mode;
  Reported<Characteristic::HeatingThresholdTemperature> heatTarget;
  Reported<Characteristic::CoolingThresholdTemperature> coolTarget;
  Reported<Characteristic::RotationSpeed> speed;
  Reported<Characteristic::SwingMode> swing;

  ClimateControl(unsigned i, climate::TemperatureSource roomSource)
      : index(i), heater(i == climate::kHeater), source(roomSource) {
    active.create(hapChars.Active);
    room.create(hapChars.CurrentTemperature);
    room.field->setRange(-40, 100, 0.01);
    current.create(hapChars.CurrentHeaterCoolerState, Current::INACTIVE);
    mode.create(hapChars.TargetHeaterCoolerState, heater ? Target::HEAT : Target::AUTO);
    heatTarget.create(hapChars.HeatingThresholdTemperature, 16);
    heatTarget.field->setRange(16, heater ? 28 : 30, 1);
    if (heater) {
      mode.field->setValidValues(1, Target::HEAT);
      mode.publish(static_cast<int>(Target::HEAT));
    } else {
      coolTarget.create(hapChars.CoolingThresholdTemperature, 16);
      coolTarget.field->setRange(16, 30, 1);
      speed.create(hapChars.RotationSpeed);
      swing.create(hapChars.SwingMode);
    }
    loop();
  }

  boolean update() override {
    const auto state = climate::snapshot(index);
    if (!state.online || !active.known) return false;
    climate::Command command;
    if (active.updated()) command.power = active.field->getNewVal<int>();
    if (mode.updated()) {
      const int value = mode.field->getNewVal<int>();
      if (value < Target::AUTO || value > Target::COOL || (heater && value != Target::HEAT)) return false;
      if (!heater) command.mode = value == Target::HEAT ? climate::Heat :
                                  value == Target::COOL ? climate::Cool : climate::Auto;
    }
    bool newHeat = heatTarget.updated();
    const bool newCool = coolTarget.updated();
    if (newHeat || newCool) {
      if (!heatTarget.known || state.target < 0) return false;
      // Each device has one set point shared by heating and cooling.
      if (newHeat && newCool && heatTarget.field->getNewVal<float>() != coolTarget.field->getNewVal<float>()) {
        newHeat = heatTarget.field->getNewVal<float>() != heatTarget.field->getVal<float>();
        if (newHeat && coolTarget.field->getNewVal<float>() != coolTarget.field->getVal<float>()) return false;
      }
      const float value = newHeat ? heatTarget.field->getNewVal<float>() : coolTarget.field->getNewVal<float>();
      if (!std::isfinite(value) || value < 16 || value > (heater ? 28 : 30) || std::floor(value) != value)
        return false;
      command.target = static_cast<int>(value);
    }
    if (speed.updated()) {
      const float percent = speed.field->getNewVal<float>();
      if (!std::isfinite(percent) || percent < 0 || percent > 100) return false;
      command.fan = std::lround(percent * 3 / 100);
    }
    if (swing.updated()) command.swing = swing.field->getNewVal<int>();
    if (heater && command.power < 0 && command.target < 0) return true;
    return climate::apply(index, command);
  }

  void loop() override {
    const float temperature = roomTemperature(source);
    if (std::isfinite(temperature) && temperature >= -40 && temperature <= 100) room.publish(temperature);
    const auto state = climate::snapshot(index);
    if (!state.online) return;
    active.publish(static_cast<int>(state.on));
    int activity = Current::IDLE;
    if (!state.on) activity = Current::INACTIVE;
    else if (heater ? state.heating : state.mode == climate::Heat) activity = Current::HEATING;
    else if (!heater && state.mode == climate::Cool) activity = Current::COOLING;
    current.publish(activity);
    if (state.target >= 16 && state.target <= (heater ? 28 : 30)) {
      heatTarget.publish(static_cast<float>(state.target));
      if (!heater) coolTarget.publish(static_cast<float>(state.target));
    }
    if (heater) return;
    if (state.mode == climate::Heat) mode.publish(static_cast<int>(Target::HEAT));
    if (state.mode == climate::Cool) mode.publish(static_cast<int>(Target::COOL));
    if (state.mode == climate::Auto) mode.publish(static_cast<int>(Target::AUTO));
    if (state.fan >= 0 && state.fan <= 3) speed.publish(static_cast<float>((state.fan * 100 + 1) / 3));
    if (state.swing == 0 || state.swing == 1) swing.publish(state.swing);
  }
};
}  // namespace

void createClimateService(unsigned index) {
  const auto source = index == climate::kHeater ? climate::HeaterSensor : climate::roomSource(index);
  new ClimateControl(index, source);
}
}  // namespace homekit
