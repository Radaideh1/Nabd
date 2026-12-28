// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ast.h"
#include "lexer.h"

namespace mcu {

Tree parse(std::vector<Token> tokens);

} // namespace mcu
