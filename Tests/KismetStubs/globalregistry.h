// SPDX-License-Identifier: GPL-2.0-or-later
// Test-only compatibility stub modeled against Kismet globalregistry.h.
// Audit revision: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
#ifndef ALFA_TEST_GLOBAL_REGISTRY_H
#define ALFA_TEST_GLOBAL_REGISTRY_H

#include <memory>
#include <string>

class global_registry {
public:
  std::shared_ptr<void> fetch_global(const std::string &) {
    return nullptr;
  }
};

#endif
