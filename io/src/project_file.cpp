// SPDX-License-Identifier: GPL-3.0-or-later
#include "io/project_file.h"

#include "core/instrument_components.h"
#include "io/boards.h"
#include "io/circuit.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>

namespace io {
namespace {

// Keeps the fields in the order in which they are written.
using Json = nlohmann::ordered_json;

constexpr const char *kFormat = "logic-circuit";
constexpr std::int64_t kMaxCoordinate = 1'000'000; // far away from overflow
constexpr std::int64_t kMaxId = 1'000'000'000;

const char *const kValueNames[] = {"0", "1", "Z", "X"};

// --- Writing ---

Json pointToJson(Point p) { return Json::array({p.x, p.y}); }

Json endToJson(const WireEnd &end) {
  if (end.kind == WireEnd::Kind::Junction) return Json::object({{"junction", end.item}});
  return Json::object({{"component", end.item}, {"pin", end.pin}});
}

constexpr std::string_view kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string toBase64(const std::vector<std::uint8_t> &bytes) {
  std::string text;
  text.reserve((bytes.size() + 2) / 3 * 4);
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    std::uint32_t group = 0;
    const std::size_t count = std::min<std::size_t>(3, bytes.size() - i);
    for (std::size_t k = 0; k < 3; ++k) group = group << 8 | (k < count ? bytes[i + k] : 0u);
    for (std::size_t k = 0; k < 4; ++k) text += k <= count ? kBase64[group >> (18 - 6 * k) & 63] : '=';
  }
  return text;
}

// --- Reading ---

[[noreturn]] void fail(const std::string &where, const std::string &why) { throw LoadError(where + ": " + why); }

const Json &field(const Json &object, const char *name, const std::string &where) {
  if (!object.is_object()) fail(where, "is not an object");
  const auto it = object.find(name);
  if (it == object.end()) fail(where, std::string("\"") + name + "\" is missing");
  return *it;
}

std::int64_t integer(const Json &value, std::int64_t low, std::int64_t high, const std::string &where) {
  if (!value.is_number_integer()) fail(where, "a whole number is expected");
  // Large unsigned numbers would turn negative as int64.
  const bool fits = !value.is_number_unsigned() || value.get<std::uint64_t>() <= static_cast<std::uint64_t>(INT64_MAX);
  const std::int64_t number = fits ? value.get<std::int64_t>() : 0;
  if (!fits || number < low || number > high) fail(where, "the number is out of range");
  return number;
}

std::int64_t integerField(const Json &object, const char *name, std::int64_t low, std::int64_t high,
                          const std::string &where) {
  return integer(field(object, name, where), low, high, where + ", \"" + name + "\"");
}

const Json &arrayField(const Json &object, const char *name, const std::string &where) {
  const Json &value = field(object, name, where);
  if (!value.is_array()) fail(where, std::string("\"") + name + "\" is not a list");
  return value;
}

Point pointFrom(const Json &value, const std::string &where) {
  if (!value.is_array() || value.size() != 2) fail(where, "a position needs two numbers");
  return {static_cast<int>(integer(value[0], -kMaxCoordinate, kMaxCoordinate, where)),
          static_cast<int>(integer(value[1], -kMaxCoordinate, kMaxCoordinate, where))};
}

std::string textField(const Json &object, const char *name, const std::string &where) {
  const Json &value = field(object, name, where);
  if (!value.is_string()) fail(where, std::string("\"") + name + "\" is not a text");
  return value.get<std::string>();
}

WireEnd endFrom(const Json &value, const std::string &where) {
  if (value.is_object() && value.contains("junction"))
    return WireEnd::ofJunction(static_cast<ItemId>(integerField(value, "junction", 1, kMaxId, where)));
  return WireEnd::ofPin(static_cast<ItemId>(integerField(value, "component", 1, kMaxId, where)),
                        static_cast<std::uint32_t>(integerField(value, "pin", 0, kMaxId, where)));
}

std::vector<std::uint8_t> fromBase64(const std::string &text, const std::string &where) {
  static const std::array<std::uint8_t, 256> kValues = [] {
    std::array<std::uint8_t, 256> all{};
    all.fill(255);
    for (std::size_t i = 0; i < kBase64.size(); ++i) all[static_cast<std::uint8_t>(kBase64[i])] = static_cast<std::uint8_t>(i);
    return all;
  }();
  const std::size_t missing = text.ends_with("==") ? 2 : text.ends_with("=") ? 1 : 0;
  std::vector<std::uint8_t> bytes;
  bytes.reserve(text.size() / 4 * 3);
  bool good = text.size() % 4 == 0;
  std::uint32_t group = 0;
  for (std::size_t i = 0; good && i < text.size() - missing; ++i) {
    const std::uint8_t value = kValues[static_cast<std::uint8_t>(text[i])];
    good = value != 255;
    group = group << 6 | value;
    if (i % 4 != 0) bytes.push_back(static_cast<std::uint8_t>(group >> (6 - 2 * (i % 4)) & 0xFF));
  }
  // The bits that are left over in the last letter are 0.
  if (!good || (missing > 0 && (group & (missing == 1 ? 3u : 15u)) != 0)) fail(where, "\"memory\" is damaged");
  return bytes;
}

void checkAnalog(Component &c, const analog::PartType &type, const Json &value, const std::string &where) {
  // Boards of earlier files have no values: they were always on the USB cable.
  if (!type.parameters.empty() && !(findBoard(type.id) && !value.contains("values"))) {
    const Json &values = arrayField(value, "values", where);
    if (values.size() != type.parameters.size()) fail(where, "\"values\" has the wrong length");
    for (std::size_t i = 0; i < values.size(); ++i) {
      if (!values[i].is_number()) fail(where, "a value is not a number");
      const double number = values[i].get<double>();
      if (!(number >= type.parameters[i].low && number <= type.parameters[i].high)) fail(where, "a value is out of range");
      c.values.push_back(number);
    }
  }
  if (type.setting == analog::Setting::Slider && (c.params.data.size() != type.sliders() || std::any_of(c.params.data.begin(), c.params.data.end(), [](std::uint8_t percent) { return percent > 100; })))
    fail(where, "each slider needs a number from 0 to 100");
}

Component componentFrom(const Json &value, const core::Registry &registry, const std::string &where) {
  Component c;
  c.type = textField(value, "type", where);
  const core::ComponentType *type = registry.find(c.type);
  const analog::PartType *analogType = analog::findPartType(c.type);
  if (!type && !analogType) fail(where, "unknown component type \"" + c.type + "\"");
  c.position = pointFrom(field(value, "position", where), where);
  c.rotation = static_cast<int>(integerField(value, "rotation", 0, 3, where));
  c.params.inputs = static_cast<std::uint32_t>(integerField(value, "inputs", 0, 64, where));
  const auto maxDelay = static_cast<std::int64_t>(core::kMaxDelay);
  c.params.delay = static_cast<core::Tick>(integerField(value, "delay", 0, maxDelay, where));
  c.params.halfPeriod = static_cast<core::Tick>(integerField(value, "halfPeriod", 1, maxDelay, where));
  const std::string initial = textField(value, "initial", where);
  const auto name = std::find(std::begin(kValueNames), std::end(kValueNames), initial);
  if (name == std::end(kValueNames)) fail(where, "unknown value \"" + initial + "\"");
  c.params.initial = static_cast<core::Logic>(name - std::begin(kValueNames));
  if (value.contains("data")) {
    const Json &data = arrayField(value, "data", where);
    if (data.size() > core::kMaxData) fail(where, "\"data\" is too long");
    for (const Json &byte : data) c.params.data.push_back(static_cast<std::uint8_t>(integer(byte, 0, 255, where + ", \"data\"")));
  }
  if (value.contains("label")) {
    c.label = textField(value, "label", where);
    const bool control = std::any_of(c.label.begin(), c.label.end(), [](char ch) { return static_cast<unsigned char>(ch) < 0x20; });
    if (c.label.size() > kMaxLabelBytes || control) fail(where, "the name is too long or has unusable characters");
  }
  for (const auto &[key, text, longest] : {std::tuple("code", &c.code, kMaxCodeBytes), std::tuple("codeFile", &c.codeFile, kMaxCodeFileBytes)}) {
    if (!value.contains(key)) continue;
    if (!findBoard(c.type)) fail(where, "only a board can have a program");
    *text = textField(value, key, where);
    if (text->size() > longest) fail(where, std::string("\"") + key + "\" is too long");
  }
  if (value.contains("moreCode")) {
    if (!findBoard(c.type)) fail(where, "only a board can have a program");
    const Json &files = value["moreCode"];
    if (!files.is_object()) fail(where, "\"moreCode\" is not an object");
    if (files.size() > kMaxMoreCode) fail(where, "the program has too many files");
    std::size_t size = c.code.size();
    for (const auto &[file, text] : files.items()) {
      if (!isCodeName(file)) fail(where, "a file of the program has an unusable name");
      if (!text.is_string()) fail(where, "a file of the program is not a text");
      c.moreCode[file] = text.get<std::string>();
      if (size += c.moreCode[file].size(); size > kMaxCodeBytes) fail(where, "the program is too long");
    }
  }
  if (value.contains("memory")) {
    if (!keepsMemory(c.type)) fail(where, "this part keeps nothing");
    const std::string text = textField(value, "memory", where);
    if (text.size() > (kMaxMemoryBytes + 2) / 3 * 4) fail(where, "\"memory\" is too long");
    c.memory = fromBase64(text, where);
  }
  if (value.contains("texts")) {
    const NetworkPart *part = findNetworkPart(c.type);
    const Json &texts = value["texts"];
    if (!part) fail(where, "this part has no \"texts\"");
    if (!texts.is_object()) fail(where, "\"texts\" is not an object");
    std::size_t pages = 0;
    for (const auto &[key, text] : texts.items()) {
      const bool isPage = part->hasPages && isPagePath(key);
      if (!isPage && std::none_of(part->texts.begin(), part->texts.end(), [&](const NetworkPart::Text &t) { return t.key == key; })) fail(where, "\"texts\" has an unknown name");
      if (!text.is_string()) fail(where, "one of \"texts\" is not a text");
      const std::string &s = c.texts[key] = text.get<std::string>();
      const bool control = !isPage && std::any_of(s.begin(), s.end(), [](char ch) { return static_cast<unsigned char>(ch) < 0x20; });
      if (s.size() > (isPage ? kMaxTextBytes : 1000) || control || (isPage && ++pages > kMaxPages)) fail(where, "one of \"texts\" is too long or has unusable characters");
    }
  }
  // Before anything relies on the number of pins.
  if (analogType) {
    checkAnalog(c, *analogType, value, where);
  } else if (type->check) {
    if (const std::string_view error = type->check(c.params); !error.empty()) fail(where, std::string(error));
  }
  return c;
}

Document documentFrom(const Json &root, const core::Registry &registry) {
  const std::string file = "Project";
  if (!root.is_object() || !root.contains("format") || !root["format"].is_string() ||
      root["format"].get<std::string>() != kFormat)
    throw LoadError("This is not a circuit project.");
  const std::int64_t version = integerField(root, "formatVersion", 1, INT64_MAX, file);
  if (version > kFormatVersion) throw LoadError("This project was saved by a newer version of the program.");

  Document doc;
  doc.nextId = static_cast<ItemId>(integerField(root, "nextId", 1, kMaxId, file));
  const auto newId = [&](const Json &value, const std::string &where) {
    const auto id = static_cast<ItemId>(integerField(value, "id", 1, kMaxId, where));
    if (id >= doc.nextId) fail(where, "the id is not below \"nextId\"");
    if (doc.components.contains(id) || doc.junctions.contains(id) || doc.wires.contains(id))
      fail(where, "the id is used twice");
    return id;
  };
  const auto forEach = [&](const char *list, const char *what, auto read) {
    std::size_t number = 0;
    for (const Json &value : arrayField(root, list, file)) {
      const std::string where = std::string(what) + " " + std::to_string(++number);
      read(newId(value, where), value, where);
    }
  };
  forEach("components", "Component", [&](ItemId id, const Json &value, const std::string &where) {
    doc.components[id] = componentFrom(value, registry, where);
  });
  forEach("junctions", "Junction", [&](ItemId id, const Json &value, const std::string &where) {
    doc.junctions[id] = {pointFrom(field(value, "position", where), where)};
  });
  forEach("wires", "Wire", [&](ItemId id, const Json &value, const std::string &where) {
    Wire wire{endFrom(field(value, "from", where), where), endFrom(field(value, "to", where), where), {}};
    for (const Json &bend : arrayField(value, "bends", where)) wire.bends.push_back(pointFrom(bend, where));
    doc.wires[id] = std::move(wire);
  });
  return doc;
}

} // namespace

bool isCodeName(std::string_view name) {
  constexpr std::string_view kEndings[] = {".h", ".hpp", ".c", ".cpp", ".ino"};
  if (name.size() > 200 || std::none_of(std::begin(kEndings), std::end(kEndings), [&](std::string_view e) { return name.ends_with(e); })) return false;
  if (std::any_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || std::string_view(":\\*?\"<>|").find(c) != std::string_view::npos; })) return false;
  for (std::size_t at = 0; at <= name.size();) {
    const std::size_t end = std::min(name.find('/', at), name.size());
    if (end == at || name[at] == '.' || name[end - 1] == ' ') return false; // also ".." and hidden files
    at = end + 1;
  }
  return true;
}

bool keepsMemory(std::string_view type) {
  const devices::DeviceType *device = devices::findDeviceType(type);
  return findBoard(type) || (device && device->keeps == devices::DeviceType::Keeps::Always);
}

std::string toJson(const Document &doc) {
  Json root;
  root["format"] = kFormat;
  const bool several = std::any_of(doc.components.begin(), doc.components.end(), [](const auto &c) { return !c.second.moreCode.empty(); });
  const bool keeps = std::any_of(doc.components.begin(), doc.components.end(), [](const auto &c) { return !c.second.memory.empty(); });
  const bool network = std::any_of(doc.components.begin(), doc.components.end(), [](const auto &c) { return !c.second.texts.empty(); });
  root["formatVersion"] = network ? kFormatVersion : keeps ? 4 : several ? 3 : 2;
  root["nextId"] = doc.nextId;
  Json &components = root["components"] = Json::array();
  for (const auto &[id, c] : doc.components) {
    // All params are written, so that a changed default cannot change old files.
    components.push_back({{"id", id},
                          {"type", c.type},
                          {"position", pointToJson(c.position)},
                          {"rotation", c.rotation},
                          {"inputs", c.params.inputs},
                          {"delay", c.params.delay},
                          {"halfPeriod", c.params.halfPeriod},
                          {"initial", kValueNames[static_cast<int>(c.params.initial)]}});
    if (!c.params.data.empty()) components.back()["data"] = c.params.data;
    if (!c.values.empty()) components.back()["values"] = c.values;
    if (!c.label.empty()) components.back()["label"] = c.label;
    if (!c.code.empty()) components.back()["code"] = c.code;
    if (!c.codeFile.empty()) components.back()["codeFile"] = c.codeFile;
    if (!c.moreCode.empty()) components.back()["moreCode"] = c.moreCode;
    if (!c.texts.empty()) components.back()["texts"] = c.texts;
    if (!c.memory.empty()) components.back()["memory"] = toBase64(c.memory);
  }
  Json &junctions = root["junctions"] = Json::array();
  for (const auto &[id, j] : doc.junctions) junctions.push_back({{"id", id}, {"position", pointToJson(j.position)}});
  Json &wires = root["wires"] = Json::array();
  for (const auto &[id, wire] : doc.wires) {
    Json bends = Json::array();
    for (const Point p : wire.bends) bends.push_back(pointToJson(p));
    wires.push_back({{"id", id}, {"from", endToJson(wire.a)}, {"to", endToJson(wire.b)}, {"bends", std::move(bends)}});
  }
  return root.dump(1, ' ') + '\n';
}

Document fromJson(std::string_view text, const core::Registry &registry) {
  try {
    const Document doc = documentFrom(Json::parse(text), registry);
    buildNetlist(findCircuit(doc, registry), registry); // checks pins and connections
    return doc;
  } catch (const Json::parse_error &error) {
    throw LoadError("The file is damaged or is not a circuit project (at character " + std::to_string(error.byte) + ").");
  } catch (const Json::exception &error) {
    throw LoadError(std::string("The project cannot be read: ") + error.what());
  } catch (const std::invalid_argument &error) {
    throw LoadError(std::string("The project cannot be used: ") + error.what());
  }
}

} // namespace io
