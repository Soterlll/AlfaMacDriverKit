// SPDX-License-Identifier: GPL-2.0-or-later

#include <config.h>

#include <memory>

#include <datasourcetracker.h>
#include <globalregistry.h>
#include <plugintracker.h>
#include <version.h>

#include "datasource_alfawlan.h"

extern "C" {

int kis_plugin_version_check(struct plugin_server_info *server_info) {
  server_info->plugin_api_version = KIS_PLUGINTRACKER_VERSION;
  server_info->kismet_major = VERSION_MAJOR;
  server_info->kismet_minor = VERSION_MINOR;
  server_info->kismet_tiny = VERSION_TINY;
  return 1;
}

int kis_plugin_activate(global_registry *global_registry) {
  (void)global_registry;
  return 1;
}

int kis_plugin_finalize(global_registry *global_registry) {
  if (global_registry == nullptr) {
    return -1;
  }
  auto tracker = std::static_pointer_cast<datasource_tracker>(
      global_registry->fetch_global("DATASOURCETRACKER"));
  if (tracker == nullptr) {
    return -1;
  }
  return tracker->register_datasource(
      std::make_shared<datasource_alfawlan_builder>());
}

}
