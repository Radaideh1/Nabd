// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/component_type.h"

#include <stdexcept>
#include <utility>

namespace core {

void Registry::add(ComponentType type) {
  if (type.id.empty() || !type.pins || !type.evaluate)
    throw std::invalid_argument("incomplete component type '" + type.id + "'");
  if (type.defaultDelay < 1 || type.defaultDelay > kMaxDelay)
    throw std::invalid_argument("invalid delay for component type '" + type.id + "'");
  std::string id = type.id;
  if (!types_.try_emplace(id, std::move(type)).second)
    throw std::invalid_argument("duplicate component type '" + id + "'");
}

const ComponentType *Registry::find(std::string_view id) const {
  const auto it = types_.find(id);
  return it == types_.end() ? nullptr : &it->second;
}

const ComponentType &Registry::get(std::string_view id) const {
  if (const ComponentType *type = find(id)) return *type;
  throw std::invalid_argument("unknown component type '" + std::string(id) + "'");
}

} // namespace core
