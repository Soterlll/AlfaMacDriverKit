// SPDX-License-Identifier: GPL-2.0-or-later
// Test-only compatibility stub modeled against Kismet capture_framework.h.
// Audit revision: 7a3b5d207e6b15d7dcbb8fa916e121e51d3280e0
#ifndef ALFA_TEST_CAPTURE_FRAMEWORK_H
#define ALFA_TEST_CAPTURE_FRAMEWORK_H

#include <stddef.h>
#include <stdint.h>
#include <sys/time.h>

#define STATUS_MAX 1024
#define MSGFLAG_INFO 1U

typedef struct kis_capture_handler {
  void *userdata;
  int shutdown;
} kis_capture_handler_t;

typedef struct cf_params_interface {
  char *capif;
  char *chanset;
  char **channels;
  size_t channels_len;
  char *hardware;
} cf_params_interface_t;

typedef struct cf_params_list_interface {
  char *interface;
  char *flags;
  char *hardware;
} cf_params_list_interface_t;

typedef struct cf_params_spectrum cf_params_spectrum_t;

typedef int (*cf_callback_listdevices)(
    kis_capture_handler_t *, uint32_t, char *,
    cf_params_list_interface_t ***);
typedef int (*cf_callback_probe)(
    kis_capture_handler_t *, uint32_t, char *, char *, char **,
    cf_params_interface_t **, cf_params_spectrum_t **);
typedef int (*cf_callback_open)(
    kis_capture_handler_t *, uint32_t, char *, char *, uint32_t *,
    char **, cf_params_interface_t **, cf_params_spectrum_t **);
typedef void *(*cf_callback_chantranslate)(
    kis_capture_handler_t *, const char *);
typedef int (*cf_callback_chancontrol)(
    kis_capture_handler_t *, uint32_t, void *, char *);
typedef void (*cf_callback_capture)(kis_capture_handler_t *);

kis_capture_handler_t *cf_handler_init(const char *);
void cf_handler_free(kis_capture_handler_t *);
void cf_handler_shutdown(kis_capture_handler_t *);
void cf_handler_spindown(kis_capture_handler_t *);
void cf_handler_remote_capture(kis_capture_handler_t *);
int cf_handler_loop(kis_capture_handler_t *);
int cf_handler_parse_opts(kis_capture_handler_t *, int, char *[]);
void cf_print_help(kis_capture_handler_t *, const char *);
void cf_handler_set_userdata(kis_capture_handler_t *, void *);
void cf_handler_set_listdevices_cb(kis_capture_handler_t *,
                                   cf_callback_listdevices);
void cf_handler_set_probe_cb(kis_capture_handler_t *,
                             cf_callback_probe);
void cf_handler_set_open_cb(kis_capture_handler_t *,
                            cf_callback_open);
void cf_handler_set_chantranslate_cb(
    kis_capture_handler_t *, cf_callback_chantranslate);
void cf_handler_set_chancontrol_cb(
    kis_capture_handler_t *, cf_callback_chancontrol);
void cf_handler_set_capture_cb(kis_capture_handler_t *,
                               cf_callback_capture);
void cf_handler_set_hop_shuffle_spacing(kis_capture_handler_t *, int);
void cf_handler_wait_ringbuffer(kis_capture_handler_t *);
cf_params_interface_t *cf_params_interface_new(void);
int cf_parse_interface(char **, char *);
int cf_find_flag(char **, const char *, char *);
int cf_send_error(kis_capture_handler_t *, uint32_t, const char *);
int cf_send_data(kis_capture_handler_t *, const char *, unsigned int,
                 void *, void *, struct timeval, uint32_t, uint32_t,
                 uint32_t, uint8_t *);

#endif
