/* SPDX-License-Identifier: MIT */

#ifndef ALFA_PCAPNG_STREAM_H
#define ALFA_PCAPNG_STREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALFA_PCAPNG_MAX_INTERFACES 16
#define ALFA_PCAPNG_MAX_PACKET_SIZE 65535

typedef struct {
  uint16_t link_type;
  uint8_t timestamp_resolution;
  bool valid;
} alfa_pcapng_interface_t;

typedef struct {
  int file_descriptor;
  bool section_seen;
  bool little_endian;
  size_t interface_count;
  alfa_pcapng_interface_t interfaces[ALFA_PCAPNG_MAX_INTERFACES];
} alfa_pcapng_stream_t;

typedef struct {
  uint8_t *data;
  uint32_t captured_length;
  uint32_t original_length;
  uint64_t timestamp_microseconds;
} alfa_pcapng_packet_t;

typedef enum {
  ALFA_PCAPNG_RESULT_ERROR = -1,
  ALFA_PCAPNG_RESULT_END = 0,
  ALFA_PCAPNG_RESULT_PACKET = 1,
} alfa_pcapng_result_t;

void alfa_pcapng_stream_init(alfa_pcapng_stream_t *stream, int file_descriptor);

alfa_pcapng_result_t alfa_pcapng_stream_next(alfa_pcapng_stream_t *stream,
                                             alfa_pcapng_packet_t *packet,
                                             char *error, size_t error_size);

void alfa_pcapng_packet_release(alfa_pcapng_packet_t *packet);

#endif
