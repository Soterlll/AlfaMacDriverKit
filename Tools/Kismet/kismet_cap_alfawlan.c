// SPDX-License-Identifier: GPL-2.0-or-later

#define _POSIX_C_SOURCE 200809L

#include "AlfaPcapngStream.h"
#include "capture_framework.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#define ALFA_INTERFACE "wlan1"
#define ALFA_HARDWARE "MediaTek MT7921AU via AlfaMacDriver"
#define ALFA_UUID "A1FA7921-0000-0000-0000-00000000A001"
#define ALFA_DLT_RADIOTAP 127U
#define ALFA_MAX_CLI_OUTPUT 16384U
#define ALFA_MAX_CHANNEL_TEXT 15U
#define ALFA_INSTALLED_CLI                                                     \
  "/Applications/AlfaMacDriver.app/Contents/MacOS/AlfaMacDriver"

typedef struct {
  char value[ALFA_MAX_CHANNEL_TEXT + 1U];
} alfa_channel_t;

typedef struct {
  char *cli;
  pthread_mutex_t process_lock;
  pid_t capture_pid;
  int capture_descriptor;
  bool monitor_enabled_by_us;
} alfa_local_state_t;

typedef struct {
  alfa_local_state_t *state;
  pid_t pid;
  int descriptor;
} alfa_capture_process_t;

static bool valid_channel(const char *value) {
  if (value == NULL ||
      (value[0] != '2' && value[0] != '5' && value[0] != '6') ||
      value[1] != ':') {
    return false;
  }
  char *end = NULL;
  errno = 0;
  const unsigned long number = strtoul(value + 2, &end, 10);
  return errno == 0 && end != value + 2 && *end == '\0' && number >= 1 &&
         number <= 233;
}

static int wait_for_child(pid_t pid) {
  int status = 0;
  for (;;) {
    const pid_t result = waitpid(pid, &status, 0);
    if (result == pid) {
      break;
    }
    if (result < 0 && errno == EINTR) {
      continue;
    }
    return -1;
  }
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return 128;
}

static void terminate_child(pid_t pid) {
  if (pid <= 0) {
    return;
  }
  if (kill(pid, SIGTERM) != 0 && errno != ESRCH) {
    (void)kill(pid, SIGKILL);
  }

  const struct timespec delay = {
      .tv_sec = 0,
      .tv_nsec = 10000000,
  };
  for (unsigned int attempt = 0; attempt < 100U; ++attempt) {
    int status = 0;
    const pid_t result = waitpid(pid, &status, WNOHANG);
    if (result == pid || (result < 0 && errno == ECHILD)) {
      return;
    }
    if (result < 0 && errno != EINTR) {
      break;
    }
    (void)nanosleep(&delay, NULL);
  }
  (void)kill(pid, SIGKILL);
  (void)wait_for_child(pid);
}

static int spawn_with_output(const char *cli, char *const arguments[],
                             int output_descriptor, pid_t *pid) {
  posix_spawn_file_actions_t actions;
  int result = posix_spawn_file_actions_init(&actions);
  if (result != 0) {
    return result;
  }
  if (output_descriptor >= 0) {
    result = posix_spawn_file_actions_adddup2(&actions, output_descriptor,
                                              STDOUT_FILENO);
  } else {
    result = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO,
                                              "/dev/null", O_WRONLY, 0);
  }
  if (result == 0 && output_descriptor >= 0 &&
      output_descriptor != STDOUT_FILENO) {
    result = posix_spawn_file_actions_addclose(&actions, output_descriptor);
  }
  if (result == 0) {
    result = posix_spawnp(pid, cli, &actions, NULL, arguments, environ);
  }
  (void)posix_spawn_file_actions_destroy(&actions);
  return result;
}

static int run_cli(alfa_local_state_t *state, char *const arguments[]) {
  pid_t pid = -1;
  const int spawn_result = spawn_with_output(state->cli, arguments, -1, &pid);
  if (spawn_result != 0) {
    errno = spawn_result;
    return -1;
  }
  return wait_for_child(pid);
}

static int capture_cli_output(alfa_local_state_t *state,
                              char *const arguments[], char *output,
                              size_t output_size) {
  if (output == NULL || output_size < 2U) {
    return -1;
  }
  output[0] = '\0';
  int descriptors[2];
  if (pipe(descriptors) != 0) {
    return -1;
  }

  pid_t pid = -1;
  const int spawn_result =
      spawn_with_output(state->cli, arguments, descriptors[1], &pid);
  (void)close(descriptors[1]);
  if (spawn_result != 0) {
    (void)close(descriptors[0]);
    errno = spawn_result;
    return -1;
  }

  size_t used = 0;
  while (used + 1U < output_size) {
    const ssize_t received =
        read(descriptors[0], output + used, output_size - used - 1U);
    if (received > 0) {
      used += (size_t)received;
      continue;
    }
    if (received < 0 && errno == EINTR) {
      continue;
    }
    break;
  }
  output[used] = '\0';
  (void)close(descriptors[0]);
  const int status = wait_for_child(pid);
  return status == 0 ? 0 : -1;
}

static bool cli_available(alfa_local_state_t *state) {
  char output[32];
  char *const arguments[] = {state->cli, "interface", NULL};
  return capture_cli_output(state, arguments, output, sizeof(output)) == 0 &&
         strcmp(output, ALFA_INTERFACE "\n") == 0;
}

static int ensure_monitor_mode(alfa_local_state_t *state) {
  char output[2048];
  char *const status_arguments[] = {state->cli, "status", NULL};
  if (capture_cli_output(state, status_arguments, output, sizeof(output)) ==
          0 &&
      strstr(output, "radio=monitorReady\n") != NULL) {
    return 0;
  }
  char *const monitor_arguments[] = {state->cli, "monitor-on", NULL};
  const int result = run_cli(state, monitor_arguments);
  if (result == 0) {
    state->monitor_enabled_by_us = true;
  }
  return result;
}

static void free_channels(char **channels, size_t count) {
  if (channels == NULL) {
    return;
  }
  for (size_t index = 0; index < count; ++index) {
    free(channels[index]);
  }
  free(channels);
}

static int load_channels(alfa_local_state_t *state, char ***channels,
                         size_t *channel_count) {
  char output[ALFA_MAX_CLI_OUTPUT];
  char *const arguments[] = {state->cli, "channels", NULL};
  if (capture_cli_output(state, arguments, output, sizeof(output)) != 0) {
    return -1;
  }

  char **result = (char **)calloc(128U, sizeof(char *));
  if (result == NULL) {
    return -1;
  }
  size_t count = 0;
  char *save = NULL;
  for (char *line = strtok_r(output, "\n", &save); line != NULL;
       line = strtok_r(NULL, "\n", &save)) {
    char *separator = strpbrk(line, "\t ");
    if (separator != NULL) {
      *separator = '\0';
    }
    if (!valid_channel(line) || count >= 128U) {
      free_channels(result, count);
      return -1;
    }
    bool duplicate = false;
    for (size_t index = 0; index < count; ++index) {
      if (strcmp(result[index], line) == 0) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) {
      free_channels(result, count);
      return -1;
    }
    result[count] = strdup(line);
    if (result[count] == NULL) {
      free_channels(result, count);
      return -1;
    }
    ++count;
  }
  if (count == 0) {
    free(result);
    return -1;
  }
  *channels = result;
  *channel_count = count;
  return 0;
}

static int list_callback(kis_capture_handler_t *caph, uint32_t seqno,
                         char *message,
                         cf_params_list_interface_t ***interfaces) {
  (void)seqno;
  alfa_local_state_t *state = (alfa_local_state_t *)caph->userdata;
  if (!cli_available(state)) {
    (void)snprintf(message, STATUS_MAX, "The alfa-wlan CLI is not available.");
    *interfaces = NULL;
    return 0;
  }

  cf_params_list_interface_t **result =
      (cf_params_list_interface_t **)calloc(1, sizeof(*result));
  if (result == NULL) {
    (void)snprintf(message, STATUS_MAX, "Unable to allocate interface list.");
    return -1;
  }
  result[0] = (cf_params_list_interface_t *)calloc(1, sizeof(*result[0]));
  if (result[0] == NULL) {
    free(result);
    (void)snprintf(message, STATUS_MAX, "Unable to allocate interface record.");
    return -1;
  }
  result[0]->interface = strdup(ALFA_INTERFACE);
  result[0]->hardware = strdup(ALFA_HARDWARE);
  if (result[0]->interface == NULL || result[0]->hardware == NULL) {
    free(result[0]->interface);
    free(result[0]->hardware);
    free(result[0]);
    free(result);
    (void)snprintf(message, STATUS_MAX,
                   "Unable to allocate interface metadata.");
    return -1;
  }
  *interfaces = result;
  (void)snprintf(message, STATUS_MAX,
                 "Found AlfaMacDriver logical interface wlan1.");
  return 1;
}

static int parse_supported_interface(char *definition, char **interface) {
  char *value = NULL;
  const int length = cf_parse_interface(&value, definition);
  if (length <= 0) {
    return -1;
  }
  *interface = strndup(value, (size_t)length);
  if (*interface == NULL) {
    return -1;
  }
  return strcmp(*interface, ALFA_INTERFACE) == 0 ? 1 : 0;
}

static int probe_callback(kis_capture_handler_t *caph, uint32_t seqno,
                          char *definition, char *message, char **uuid,
                          cf_params_interface_t **return_interface,
                          cf_params_spectrum_t **return_spectrum) {
  (void)seqno;
  *uuid = NULL;
  *return_interface = NULL;
  *return_spectrum = NULL;

  char *interface = NULL;
  const int supported = parse_supported_interface(definition, &interface);
  free(interface);
  if (supported <= 0) {
    return supported;
  }
  alfa_local_state_t *state = (alfa_local_state_t *)caph->userdata;
  if (!cli_available(state)) {
    (void)snprintf(message, STATUS_MAX, "The alfa-wlan CLI is not available.");
    return 0;
  }

  *return_interface = cf_params_interface_new();
  if (*return_interface == NULL) {
    (void)snprintf(message, STATUS_MAX, "Unable to allocate probe metadata.");
    return -1;
  }
  (*return_interface)->capif = strdup(ALFA_INTERFACE);
  (*return_interface)->hardware = strdup(ALFA_HARDWARE);
  *uuid = strdup(ALFA_UUID);
  if ((*return_interface)->capif == NULL ||
      (*return_interface)->hardware == NULL || *uuid == NULL) {
    (void)snprintf(message, STATUS_MAX, "Unable to allocate probe metadata.");
    return -1;
  }
  (void)snprintf(message, STATUS_MAX, "AlfaMacDriver wlan1 is supported.");
  return 1;
}

static void *channel_translate_callback(kis_capture_handler_t *caph,
                                        const char *channel) {
  (void)caph;
  if (!valid_channel(channel) || strlen(channel) > ALFA_MAX_CHANNEL_TEXT) {
    return NULL;
  }
  alfa_channel_t *result = (alfa_channel_t *)calloc(1, sizeof(*result));
  if (result == NULL) {
    return NULL;
  }
  (void)snprintf(result->value, sizeof(result->value), "%s", channel);
  return result;
}

static int channel_control_callback(kis_capture_handler_t *caph, uint32_t seqno,
                                    void *private_channel, char *message) {
  (void)seqno;
  if (private_channel == NULL) {
    return 0;
  }
  alfa_local_state_t *state = (alfa_local_state_t *)caph->userdata;
  const alfa_channel_t *channel = (const alfa_channel_t *)private_channel;
  char *const arguments[] = {state->cli, "set-channel", "--channel",
                             (char *)channel->value, NULL};
  if (run_cli(state, arguments) != 0) {
    (void)snprintf(message, STATUS_MAX, "Unable to tune wlan1 to channel %s.",
                   channel->value);
    return 0;
  }
  (void)snprintf(message, STATUS_MAX, "%s", channel->value);
  return 1;
}

static int open_callback(kis_capture_handler_t *caph, uint32_t seqno,
                         char *definition, char *message, uint32_t *dlt,
                         char **uuid, cf_params_interface_t **return_interface,
                         cf_params_spectrum_t **return_spectrum) {
  (void)seqno;
  *dlt = 0;
  *uuid = NULL;
  *return_interface = NULL;
  *return_spectrum = NULL;

  char *interface = NULL;
  const int supported = parse_supported_interface(definition, &interface);
  free(interface);
  if (supported <= 0) {
    (void)snprintf(message, STATUS_MAX,
                   "Only the wlan1 logical interface is supported.");
    return -1;
  }

  alfa_local_state_t *state = (alfa_local_state_t *)caph->userdata;
  char **channels = NULL;
  size_t channel_count = 0;
  if (load_channels(state, &channels, &channel_count) != 0) {
    (void)snprintf(message, STATUS_MAX,
                   "Unable to read initialized channels from AlfaMacDriver.");
    return -1;
  }
  if (ensure_monitor_mode(state) != 0) {
    free_channels(channels, channel_count);
    (void)snprintf(
        message, STATUS_MAX,
        "Unable to enable monitor mode; initialize the radio first.");
    return -1;
  }

  char *channel_value = NULL;
  const int channel_length =
      cf_find_flag(&channel_value, "channel", definition);
  if (channel_length > 0) {
    char *initial_channel = strndup(channel_value, (size_t)channel_length);
    alfa_channel_t *translated =
        (alfa_channel_t *)channel_translate_callback(caph, initial_channel);
    free(initial_channel);
    if (translated == NULL ||
        channel_control_callback(caph, 0, translated, message) <= 0) {
      free(translated);
      free_channels(channels, channel_count);
      return -1;
    }
    free(translated);
  }

  *return_interface = cf_params_interface_new();
  if (*return_interface == NULL) {
    free_channels(channels, channel_count);
    (void)snprintf(message, STATUS_MAX, "Unable to allocate source metadata.");
    return -1;
  }
  (*return_interface)->capif = strdup(ALFA_INTERFACE);
  (*return_interface)->hardware = strdup(ALFA_HARDWARE);
  (*return_interface)->channels = channels;
  (*return_interface)->channels_len = channel_count;
  *uuid = strdup(ALFA_UUID);
  if ((*return_interface)->capif == NULL ||
      (*return_interface)->hardware == NULL || *uuid == NULL) {
    (void)snprintf(message, STATUS_MAX, "Unable to allocate source metadata.");
    return -1;
  }
  *dlt = ALFA_DLT_RADIOTAP;
  (void)snprintf(message, STATUS_MAX, "Capturing Radiotap packets from wlan1.");
  return 1;
}

static int spawn_capture(alfa_local_state_t *state,
                         alfa_capture_process_t *process) {
  int descriptors[2];
  if (pipe(descriptors) != 0) {
    return -1;
  }
  char *const arguments[] = {state->cli, "capture", "--stdout", NULL};
  pid_t pid = -1;
  const int spawn_result =
      spawn_with_output(state->cli, arguments, descriptors[1], &pid);
  (void)close(descriptors[1]);
  if (spawn_result != 0) {
    (void)close(descriptors[0]);
    errno = spawn_result;
    return -1;
  }

  process->state = state;
  process->pid = pid;
  process->descriptor = descriptors[0];
  (void)pthread_mutex_lock(&state->process_lock);
  state->capture_pid = pid;
  state->capture_descriptor = descriptors[0];
  (void)pthread_mutex_unlock(&state->process_lock);
  return 0;
}

static void capture_process_cleanup(void *context) {
  alfa_capture_process_t *process = (alfa_capture_process_t *)context;
  if (process->descriptor >= 0) {
    (void)close(process->descriptor);
    process->descriptor = -1;
  }
  if (process->pid > 0) {
    terminate_child(process->pid);
  }
  (void)pthread_mutex_lock(&process->state->process_lock);
  if (process->state->capture_pid == process->pid) {
    process->state->capture_pid = -1;
    process->state->capture_descriptor = -1;
  }
  (void)pthread_mutex_unlock(&process->state->process_lock);
}

static void request_capture_stop(alfa_local_state_t *state) {
  (void)pthread_mutex_lock(&state->process_lock);
  const pid_t pid = state->capture_pid;
  (void)pthread_mutex_unlock(&state->process_lock);
  if (pid > 0) {
    (void)kill(pid, SIGTERM);
  }
}

static bool wait_for_capture_stop(alfa_local_state_t *state) {
  const struct timespec delay = {
      .tv_sec = 0,
      .tv_nsec = 10000000,
  };
  for (unsigned int attempt = 0; attempt < 200U; ++attempt) {
    (void)pthread_mutex_lock(&state->process_lock);
    const bool stopped = state->capture_pid <= 0;
    (void)pthread_mutex_unlock(&state->process_lock);
    if (stopped) {
      return true;
    }
    (void)nanosleep(&delay, NULL);
  }
  return false;
}

static void capture_callback(kis_capture_handler_t *caph) {
  alfa_local_state_t *state = (alfa_local_state_t *)caph->userdata;
  alfa_capture_process_t process = {
      .state = state,
      .pid = -1,
      .descriptor = -1,
  };
  if (spawn_capture(state, &process) != 0) {
    cf_send_error(caph, 0, "Unable to start alfa-wlan capture.");
    cf_handler_spindown(caph);
    return;
  }

  pthread_cleanup_push(capture_process_cleanup, &process);
  alfa_pcapng_stream_t stream;
  alfa_pcapng_stream_init(&stream, process.descriptor);
  for (;;) {
    alfa_pcapng_packet_t packet;
    char error[STATUS_MAX];
    const alfa_pcapng_result_t result =
        alfa_pcapng_stream_next(&stream, &packet, error, sizeof(error));
    if (result == ALFA_PCAPNG_RESULT_END) {
      cf_send_error(caph, 0, "alfa-wlan capture stream closed.");
      cf_handler_spindown(caph);
      break;
    }
    if (result == ALFA_PCAPNG_RESULT_ERROR) {
      cf_send_error(caph, 0, error);
      cf_handler_spindown(caph);
      break;
    }

    struct timeval timestamp = {
        .tv_sec = (time_t)(packet.timestamp_microseconds / 1000000U),
        .tv_usec = (suseconds_t)(packet.timestamp_microseconds % 1000000U),
    };
    int send_result = 0;
    do {
      send_result = cf_send_data(
          caph, NULL, MSGFLAG_INFO, NULL, NULL, timestamp, ALFA_DLT_RADIOTAP,
          packet.original_length, packet.captured_length, packet.data);
      if (send_result == 0) {
        cf_handler_wait_ringbuffer(caph);
      }
    } while (send_result == 0);
    alfa_pcapng_packet_release(&packet);
    if (send_result < 0) {
      cf_send_error(caph, 0, "Unable to forward a packet to Kismet.");
      cf_handler_spindown(caph);
      break;
    }
  }
  pthread_cleanup_pop(1);
}

int main(int argc, char *argv[]) {
  const char *configured_cli = getenv("ALFA_WLAN_BIN");
  const char *default_cli =
      access(ALFA_INSTALLED_CLI, X_OK) == 0 ? ALFA_INSTALLED_CLI : "alfa-wlan";
  alfa_local_state_t state = {
      .cli = strdup(configured_cli != NULL ? configured_cli : default_cli),
      .process_lock = PTHREAD_MUTEX_INITIALIZER,
      .capture_pid = -1,
      .capture_descriptor = -1,
      .monitor_enabled_by_us = false,
  };
  if (state.cli == NULL) {
    return 1;
  }

  kis_capture_handler_t *caph = cf_handler_init("alfawlan");
  if (caph == NULL) {
    free(state.cli);
    return 1;
  }
  cf_handler_set_userdata(caph, &state);
  cf_handler_set_listdevices_cb(caph, list_callback);
  cf_handler_set_probe_cb(caph, probe_callback);
  cf_handler_set_open_cb(caph, open_callback);
  cf_handler_set_chantranslate_cb(caph, channel_translate_callback);
  cf_handler_set_chancontrol_cb(caph, channel_control_callback);
  cf_handler_set_capture_cb(caph, capture_callback);
  cf_handler_set_hop_shuffle_spacing(caph, 4);

  const int option_result = cf_handler_parse_opts(caph, argc, argv);
  if (option_result == 0) {
    cf_handler_free(caph);
    free(state.cli);
    return 0;
  }
  if (option_result < 0) {
    cf_print_help(caph, argv[0]);
    cf_handler_free(caph);
    free(state.cli);
    return 1;
  }

  cf_handler_remote_capture(caph);
  (void)cf_handler_loop(caph);
  request_capture_stop(&state);
  const bool capture_stopped = wait_for_capture_stop(&state);
  cf_handler_shutdown(caph);
  if (!capture_stopped && !wait_for_capture_stop(&state)) {
    return 1;
  }
  cf_handler_free(caph);

  if (state.monitor_enabled_by_us) {
    char *const monitor_arguments[] = {state.cli, "monitor-off", NULL};
    (void)run_cli(&state, monitor_arguments);
  }
  (void)pthread_mutex_destroy(&state.process_lock);
  free(state.cli);
  return 0;
}
