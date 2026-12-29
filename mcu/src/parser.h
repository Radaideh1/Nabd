// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ast.h"
#include "lexer.h"
#include "mcu/board.h"

namespace mcu {

std::unique_ptr<Source> parse(std::vector<Token> tokens, const Board &board);

} // namespace mcu
