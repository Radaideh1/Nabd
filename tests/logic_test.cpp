// SPDX-License-Identifier: GPL-3.0-or-later
#include "circuit.h"

using namespace test;

TEST_CASE("net resolution for every pair of values") {
  // Rows and columns in the order 0, 1, Z, X.
  const Logic expected[4][4] = {
      {L0, LX, L0, LX},
      {LX, L1, L1, LX},
      {L0, L1, LZ, LX},
      {LX, LX, LX, LX},
  };
  for (int a = 0; a < 4; ++a)
    for (int b = 0; b < 4; ++b) {
      CAPTURE(kAll[a], kAll[b]);
      CHECK(resolve(kAll[a], kAll[b]) == expected[a][b]);

      // The same through the engine, with two real drivers on one net.
      Circuit c;
      const NetId net = c.net();
      c.add("switch", {net}, {.initial = kAll[a]});
      c.add("switch", {net}, {.initial = kAll[b]});
      Simulator sim = c.simulator();
      settle(sim);
      CHECK(sim.net(net) == expected[a][b]);
    }
}

TEST_CASE("resolution does not depend on the order of the drivers") {
  for (const Logic a : kAll)
    for (const Logic b : kAll)
      for (const Logic c : kAll) CHECK(resolve(resolve(a, b), c) == resolve(a, resolve(b, c)));
}

TEST_CASE("a net without drivers is Z") {
  Circuit c;
  const NetId net = c.net();
  Simulator sim = c.simulator();
  settle(sim);
  CHECK(sim.net(net) == LZ);
}
