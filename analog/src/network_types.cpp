// SPDX-License-Identifier: GPL-3.0-or-later
// Parts of a network and of a dashboard. They have no pins, so there is nothing
// to calculate; here is only what the user can set while the circuit runs. What
// they do is in net/, and io brings them together with the boards.
#include "blocks.h"

namespace analog {
namespace {

constexpr Parameter kRouter[] = {{"Internet", "", 1, 0, 1, false, "1: a time server answers, 0: there is no way out"}};
constexpr Parameter kRange[] = {{"Lowest value", "", 0, -1e6, 1e6}, {"Highest value", "", 100, -1e6, 1e6}};
constexpr Parameter kSeconds[] = {{"Shown time", "s", 60, 5, 3600}};

void nothing(const Part &, Builder &) {}

constexpr PartType plain(std::string_view id, std::span<const Parameter> parameters = {}, Setting setting = Setting::None, bool startsOn = false) {
  PartType t;
  t.id = id;
  t.pins = 0;
  t.parameters = parameters;
  t.build = nothing;
  t.setting = setting;
  t.startsOn = startsOn;
  return t;
}
constexpr PartType slider(std::string_view id, std::span<const Parameter> parameters, const Quantity &quantity) {
  PartType t = plain(id, parameters, Setting::Slider);
  t.quantity = quantity;
  return t;
}

constexpr PartType kTypes[] = {
    slider("router", kRouter, {"Signal", "dBm", -95, -30, false, 70}),
    plain("mqtt_broker", {}, Setting::Switch, true),
    plain("web_server", {}, Setting::Switch, true),
    plain("dash_value"),
    plain("dash_gauge", kRange),
    plain("dash_curve", kSeconds),
    plain("dash_switch", {}, Setting::Switch),
    slider("dash_slider", kRange, {"Place", "%", 0, 100, false, 0}),
};

} // namespace

std::span<const PartType> networkTypes() { return kTypes; }

} // namespace analog
