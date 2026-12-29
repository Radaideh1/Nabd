// SPDX-License-Identifier: GPL-3.0-or-later
#include "ast.h"

#include <algorithm>

namespace mcu {

std::string spelled(const TypeName &type) {
  if (type.isNumber) return std::to_string(type.number);
  std::string text;
  if (type.function) {
    const FunctionShape &f = *type.function;
    text = spelled(f.result) + (f.holds ? "(" : "(*)(");
    for (std::size_t i = 0; i < f.parameters.size(); ++i) text += (i > 0 ? ", " : "") + spelled(f.parameters[i]);
    text += ")";
    if (f.holds) text = "std.function<" + text + ">";
  } else {
    text = (type.isConst ? "const " : "") + type.name;
    if (!type.arguments.empty()) {
      text += "<";
      for (std::size_t i = 0; i < type.arguments.size(); ++i) text += (i > 0 ? ", " : "") + spelled(type.arguments[i]);
      text += ">";
    }
  }
  text.append(static_cast<std::size_t>(type.pointers), '*');
  if (type.isReference) text += "&";
  if (type.array > 0) text += "[" + std::to_string(type.array) + "]";
  return text;
}

static std::size_t lastColons(std::string_view name) {
  int open = 0;
  for (std::size_t i = name.size(); i-- > 1;) {
    if (name[i] == '>') ++open;
    if (name[i] == '<') --open;
    if (open == 0 && name[i] == ':' && name[i - 1] == ':') return i - 1;
  }
  return std::string_view::npos;
}
std::string shortName(std::string_view name) {
  if (const std::size_t op = name.find("operator"); op != std::string_view::npos && (op == 0 || name[op - 1] == ':')) return std::string(name.substr(op)); // its sign can be < or >
  const std::size_t at = lastColons(name);
  return std::string(at == std::string_view::npos ? name : name.substr(at + 2));
}
std::string ownerOf(std::string_view name) {
  const std::size_t rest = shortName(name).size();
  return std::string(rest + 2 <= name.size() ? name.substr(0, name.size() - rest - 2) : std::string_view());
}

std::optional<std::int64_t> constantOf(const Expression &e, const std::function<std::optional<std::int64_t>(const std::string &)> &named) {
  using Kind = Expression::Kind;
  const auto part = [&](std::size_t i) { return constantOf(*e.parts[i], named); };
  const auto fit = [](std::int64_t v) { return static_cast<std::int64_t>(static_cast<std::int32_t>(v)); };
  switch (e.kind) {
  case Kind::Whole: return e.isLong || e.whole > UINT32_MAX ? std::nullopt : std::optional(static_cast<std::int64_t>(e.whole));
  case Kind::Character: return static_cast<std::int64_t>(e.whole);
  case Kind::Name: return named(e.text);
  case Kind::Unary: {
    const auto v = part(0);
    if (!v) return v;
    return e.text == "-" ? std::optional(fit(-*v)) : e.text == "+" ? v : e.text == "~" ? std::optional(fit(~*v)) : e.text == "!" ? std::optional<std::int64_t>(*v == 0) : std::nullopt;
  }
  case Kind::Binary: {
    const auto a = part(0), b = part(1);
    if (!a || !b) return std::nullopt;
    const std::string &s = e.text;
    if ((s == "/" || s == "%") && *b == 0) return std::nullopt;
    if ((s == "<<" || s == ">>") && (*b < 0 || *b > 31)) return std::nullopt;
    const std::int64_t v = s == "+" ? *a + *b : s == "-" ? *a - *b : s == "*" ? *a * *b : s == "/" ? *a / *b : s == "%" ? *a % *b : s == "<<" ? *a << *b : s == ">>" ? *a >> *b
                         : s == "&" ? *a & *b : s == "|" ? *a | *b : s == "^" ? *a ^ *b : s == "==" ? *a == *b : s == "!=" ? *a != *b : s == "<" ? *a < *b : s == ">" ? *a > *b
                         : s == "<=" ? *a <= *b : s == ">=" ? *a >= *b : s == "&&" ? *a && *b : *a || *b;
    // A larger one would need the rules for its type.
    return v >= INT32_MIN && v <= INT32_MAX ? std::optional(v) : std::nullopt;
  }
  default: return std::nullopt;
  }
}

} // namespace mcu
