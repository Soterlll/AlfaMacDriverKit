// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef ALFA_KISMET_DATASOURCE_H
#define ALFA_KISMET_DATASOURCE_H

#include <memory>
#include <string>

#include <kis_datasource.h>

class kis_datasource_alfawlan;
using shared_datasource_alfawlan =
    std::shared_ptr<kis_datasource_alfawlan>;

class kis_datasource_alfawlan : public kis_datasource {
public:
  explicit kis_datasource_alfawlan(
      shared_datasource_builder builder)
      : kis_datasource(builder) {
    set_int_source_ipc_binary("kismet_cap_alfawlan");
  }

  ~kis_datasource_alfawlan() override = default;
};

class datasource_alfawlan_builder : public kis_datasource_builder {
public:
  datasource_alfawlan_builder() : kis_datasource_builder() {
    register_fields();
    reserve_fields(nullptr);
    initialize();
  }

  explicit datasource_alfawlan_builder(int identifier)
      : kis_datasource_builder(identifier) {
    register_fields();
    reserve_fields(nullptr);
    initialize();
  }

  datasource_alfawlan_builder(
      int identifier, std::shared_ptr<tracker_element_map> element)
      : kis_datasource_builder(identifier, element) {
    register_fields();
    reserve_fields(element);
    initialize();
  }

  ~datasource_alfawlan_builder() override = default;

  shared_datasource build_datasource(
      shared_datasource_builder builder) override {
    return std::make_shared<kis_datasource_alfawlan>(builder);
  }

  void initialize() override {
    set_source_type("alfawlan");
    set_source_description(
        "AlfaMacDriver MT7921AU monitor source for macOS");
    set_probe_capable(true);
    set_list_capable(true);
    set_local_capable(true);
    set_remote_capable(true);
    set_passive_capable(false);
    set_tune_capable(true);
    set_hop_capable(true);
  }
};

#endif
