// SPDX-License-Identifier: GPL-2.0-or-later
// Test-only compatibility stub modeled against Kismet kis_datasource.h.
// Audit revision: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
#ifndef ALFA_TEST_KIS_DATASOURCE_H
#define ALFA_TEST_KIS_DATASOURCE_H

#include <memory>
#include <string>

class tracker_element_map;
class kis_datasource;
class kis_datasource_builder;

using shared_datasource = std::shared_ptr<kis_datasource>;
using shared_datasource_builder =
    std::shared_ptr<kis_datasource_builder>;

class kis_datasource_builder {
public:
  kis_datasource_builder() = default;
  explicit kis_datasource_builder(int) {}
  kis_datasource_builder(int, std::shared_ptr<tracker_element_map>) {}
  virtual ~kis_datasource_builder() = default;
  virtual shared_datasource
  build_datasource(shared_datasource_builder) {
    return nullptr;
  }
  virtual void initialize() {}

protected:
  void register_fields() {}
  void reserve_fields(std::shared_ptr<tracker_element_map>) {}
  void set_source_type(const std::string &) {}
  void set_source_description(const std::string &) {}
  void set_probe_capable(bool) {}
  void set_list_capable(bool) {}
  void set_local_capable(bool) {}
  void set_remote_capable(bool) {}
  void set_passive_capable(bool) {}
  void set_tune_capable(bool) {}
  void set_hop_capable(bool) {}
};

class kis_datasource {
public:
  explicit kis_datasource(shared_datasource_builder) {}
  virtual ~kis_datasource() = default;

protected:
  void set_int_source_ipc_binary(const std::string &) {}
};

#endif
