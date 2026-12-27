// SPDX-License-Identifier: GPL-3.0-or-later
#include <QApplication>
#include <catch2/catch_session.hpp>

int main(int argc, char *argv[]) {
  QApplication qtApp(argc, argv);
  return Catch::Session().run(argc, argv);
}
