// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/version.h"
#include "io/project_file.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("core reports the project version") {
  CHECK(core::version() == EXPECTED_VERSION);
}

TEST_CASE("the first project file format is version 1") {
  STATIC_CHECK(io::kFormatVersion == 1);
}
