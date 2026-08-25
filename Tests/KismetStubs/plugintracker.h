// SPDX-License-Identifier: GPL-2.0-or-later
// Test-only compatibility stub modeled against Kismet plugintracker.h.
// Audit revision: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
#ifndef ALFA_TEST_PLUGIN_TRACKER_H
#define ALFA_TEST_PLUGIN_TRACKER_H

#define KIS_PLUGINTRACKER_VERSION 1

struct plugin_server_info {
  int plugin_api_version;
  int kismet_major;
  int kismet_minor;
  int kismet_tiny;
};

#endif
