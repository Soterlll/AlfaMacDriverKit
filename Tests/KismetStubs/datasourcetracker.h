// SPDX-License-Identifier: GPL-2.0-or-later
// Test-only compatibility stub modeled against Kismet datasourcetracker.h.
// Audit revision: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
#ifndef ALFA_TEST_DATASOURCE_TRACKER_H
#define ALFA_TEST_DATASOURCE_TRACKER_H

#include "kis_datasource.h"

class datasource_tracker {
public:
  int register_datasource(shared_datasource_builder) { return 1; }
};

#endif
