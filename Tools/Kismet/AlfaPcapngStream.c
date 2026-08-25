/* SPDX-License-Identifier: MIT */

#include "AlfaPcapngStream.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ALFA_PCAPNG_SECTION_HEADER_BLOCK 0x0a0d0d0aU
#define ALFA_PCAPNG_INTERFACE_BLOCK 1U
#define ALFA_PCAPNG_ENHANCED_PACKET_BLOCK 6U
#define ALFA_PCAPNG_BYTE_ORDER_MAGIC 0x1a2b3c4dU
#define ALFA_PCAPNG_RADIOTAP_LINK_TYPE 127U
#define ALFA_PCAPNG_MAX_BLOCK_SIZE (1024U * 1024U)

static void set_error(char *error, size_t error_size, const char *format, ...) {
  if (error == NULL || error_size == 0) {
    return;
  }
  va_list arguments;
  va_start(arguments, format);
  (void)vsnprintf(error, error_size, format, arguments);
  va_end(arguments);
}

static int read_exact(int file_descriptor, uint8_t *output, size_t length,
                      bool clean_end_allowed, char *error, size_t error_size) {
  size_t offset = 0;
  while (offset < length) {
    const ssize_t received =
        read(file_descriptor, output + offset, length - offset);
    if (received > 0) {
      offset += (size_t)received;
      continue;
    }
    if (received == 0) {
      if (offset == 0 && clean_end_allowed) {
        return 0;
      }
      set_error(error, error_size, "Truncated PCAPNG stream.");
      return -1;
    }
    if (errno == EINTR) {
      continue;
    }
    set_error(error, error_size, "Unable to read PCAPNG stream: %s.",
              strerror(errno));
    return -1;
  }
  return 1;
}

static uint16_t read_u16(const uint8_t *bytes, bool little_endian) {
  if (little_endian) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U);
  }
  return ((uint16_t)bytes[0] << 8U) | (uint16_t)bytes[1];
}

static uint32_t read_u32(const uint8_t *bytes, bool little_endian) {
  if (little_endian) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8U) |
           ((uint32_t)bytes[2] << 16U) | ((uint32_t)bytes[3] << 24U);
  }
  return ((uint32_t)bytes[0] << 24U) | ((uint32_t)bytes[1] << 16U) |
         ((uint32_t)bytes[2] << 8U) | (uint32_t)bytes[3];
}

static bool is_section_header(const uint8_t *header) {
  static const uint8_t section_type[4] = {0x0a, 0x0d, 0x0d, 0x0a};
  return memcmp(header, section_type, sizeof(section_type)) == 0;
}

static bool decode_section_endianness(const uint8_t *magic,
                                      bool *little_endian) {
  static const uint8_t little_magic[4] = {0x4d, 0x3c, 0x2b, 0x1a};
  static const uint8_t big_magic[4] = {0x1a, 0x2b, 0x3c, 0x4d};
  if (memcmp(magic, little_magic, sizeof(little_magic)) == 0) {
    *little_endian = true;
    return true;
  }
  if (memcmp(magic, big_magic, sizeof(big_magic)) == 0) {
    *little_endian = false;
    return true;
  }
  return false;
}

static bool validate_block_length(uint32_t total_length, size_t minimum_length,
                                  char *error, size_t error_size) {
  if (total_length < minimum_length || (total_length % 4U) != 0 ||
      total_length > ALFA_PCAPNG_MAX_BLOCK_SIZE) {
    set_error(error, error_size, "Invalid PCAPNG block length: %u.",
              total_length);
    return false;
  }
  return true;
}

static bool parse_interface_block(alfa_pcapng_stream_t *stream,
                                  const uint8_t *block, uint32_t total_length,
                                  char *error, size_t error_size) {
  if (stream->interface_count >= ALFA_PCAPNG_MAX_INTERFACES) {
    set_error(error, error_size, "PCAPNG stream contains too many interfaces.");
    return false;
  }
  alfa_pcapng_interface_t interface = {
      .link_type = read_u16(block + 8, stream->little_endian),
      .timestamp_resolution = 6,
      .valid = true,
  };

  const size_t options_end = total_length - 4U;
  size_t offset = 16;
  while (offset < options_end) {
    if (options_end - offset < 4U) {
      set_error(error, error_size, "Truncated PCAPNG interface option.");
      return false;
    }
    const uint16_t code = read_u16(block + offset, stream->little_endian);
    const uint16_t length =
        read_u16(block + offset + 2U, stream->little_endian);
    offset += 4U;
    if (code == 0) {
      if (length != 0) {
        set_error(error, error_size, "Malformed PCAPNG end-of-options marker.");
        return false;
      }
      break;
    }
    const size_t padded_length = ((size_t)length + 3U) & ~3U;
    if (padded_length > options_end - offset) {
      set_error(error, error_size,
                "PCAPNG interface option exceeds its block.");
      return false;
    }
    if (code == 9) {
      if (length != 1) {
        set_error(error, error_size,
                  "Invalid PCAPNG timestamp resolution option.");
        return false;
      }
      interface.timestamp_resolution = block[offset];
    }
    offset += padded_length;
  }

  stream->interfaces[stream->interface_count++] = interface;
  return true;
}

static bool timestamp_to_microseconds(uint64_t timestamp, uint8_t resolution,
                                      uint64_t *microseconds) {
  if ((resolution & 0x80U) != 0) {
    return false;
  }
  const uint8_t exponent = resolution & 0x7fU;
  if (exponent == 6) {
    *microseconds = timestamp;
    return true;
  }
  if (exponent > 6) {
    uint64_t divisor = 1;
    for (uint8_t index = 6; index < exponent; ++index) {
      if (divisor > UINT64_MAX / 10U) {
        return false;
      }
      divisor *= 10U;
    }
    *microseconds = timestamp / divisor;
    return true;
  }

  uint64_t multiplier = 1;
  for (uint8_t index = exponent; index < 6; ++index) {
    multiplier *= 10U;
  }
  if (timestamp > UINT64_MAX / multiplier) {
    return false;
  }
  *microseconds = timestamp * multiplier;
  return true;
}

static bool parse_enhanced_packet(const alfa_pcapng_stream_t *stream,
                                  const uint8_t *block, uint32_t total_length,
                                  alfa_pcapng_packet_t *packet, char *error,
                                  size_t error_size) {
  const uint32_t interface_identifier =
      read_u32(block + 8, stream->little_endian);
  if (interface_identifier >= stream->interface_count ||
      !stream->interfaces[interface_identifier].valid) {
    set_error(error, error_size,
              "PCAPNG packet references an unknown interface.");
    return false;
  }
  const alfa_pcapng_interface_t *interface =
      &stream->interfaces[interface_identifier];
  if (interface->link_type != ALFA_PCAPNG_RADIOTAP_LINK_TYPE) {
    set_error(error, error_size,
              "PCAPNG interface link type %u is not Radiotap.",
              interface->link_type);
    return false;
  }

  const uint32_t captured_length = read_u32(block + 20, stream->little_endian);
  const uint32_t original_length = read_u32(block + 24, stream->little_endian);
  const size_t padded_length = ((size_t)captured_length + 3U) & ~3U;
  if (captured_length == 0 || captured_length > ALFA_PCAPNG_MAX_PACKET_SIZE ||
      original_length < captured_length ||
      padded_length > (size_t)total_length - 32U) {
    set_error(error, error_size, "Invalid PCAPNG enhanced packet lengths.");
    return false;
  }

  const uint64_t timestamp =
      ((uint64_t)read_u32(block + 12, stream->little_endian) << 32U) |
      read_u32(block + 16, stream->little_endian);
  uint64_t timestamp_microseconds = 0;
  if (!timestamp_to_microseconds(timestamp, interface->timestamp_resolution,
                                 &timestamp_microseconds)) {
    set_error(error, error_size, "Unsupported PCAPNG timestamp resolution.");
    return false;
  }

  uint8_t *data = (uint8_t *)malloc(captured_length);
  if (data == NULL) {
    set_error(error, error_size,
              "Unable to allocate memory for a captured packet.");
    return false;
  }
  memcpy(data, block + 28, captured_length);
  packet->data = data;
  packet->captured_length = captured_length;
  packet->original_length = original_length;
  packet->timestamp_microseconds = timestamp_microseconds;
  return true;
}

void alfa_pcapng_stream_init(alfa_pcapng_stream_t *stream,
                             int file_descriptor) {
  if (stream == NULL) {
    return;
  }
  memset(stream, 0, sizeof(*stream));
  stream->file_descriptor = file_descriptor;
}

alfa_pcapng_result_t alfa_pcapng_stream_next(alfa_pcapng_stream_t *stream,
                                             alfa_pcapng_packet_t *packet,
                                             char *error, size_t error_size) {
  if (stream == NULL || packet == NULL || stream->file_descriptor < 0) {
    set_error(error, error_size, "Invalid PCAPNG stream state.");
    return ALFA_PCAPNG_RESULT_ERROR;
  }
  memset(packet, 0, sizeof(*packet));
  if (error != NULL && error_size != 0) {
    error[0] = '\0';
  }

  for (;;) {
    uint8_t header[12] = {0};
    const int header_result =
        read_exact(stream->file_descriptor, header, 8, true, error, error_size);
    if (header_result == 0) {
      return ALFA_PCAPNG_RESULT_END;
    }
    if (header_result < 0) {
      return ALFA_PCAPNG_RESULT_ERROR;
    }

    size_t prefix_length = 8;
    bool block_little_endian = stream->little_endian;
    if (is_section_header(header)) {
      if (read_exact(stream->file_descriptor, header + 8, 4, false, error,
                     error_size) < 0) {
        return ALFA_PCAPNG_RESULT_ERROR;
      }
      prefix_length = 12;
      if (!decode_section_endianness(header + 8, &block_little_endian)) {
        set_error(error, error_size, "Invalid PCAPNG byte-order magic.");
        return ALFA_PCAPNG_RESULT_ERROR;
      }
    } else if (!stream->section_seen) {
      set_error(error, error_size,
                "PCAPNG stream does not begin with a section header.");
      return ALFA_PCAPNG_RESULT_ERROR;
    }

    const uint32_t total_length = read_u32(header + 4, block_little_endian);
    const size_t minimum_length = prefix_length == 12 ? 28U : 12U;
    if (!validate_block_length(total_length, minimum_length, error,
                               error_size)) {
      return ALFA_PCAPNG_RESULT_ERROR;
    }

    uint8_t *block = (uint8_t *)malloc(total_length);
    if (block == NULL) {
      set_error(error, error_size,
                "Unable to allocate memory for a PCAPNG block.");
      return ALFA_PCAPNG_RESULT_ERROR;
    }
    memcpy(block, header, prefix_length);
    if (read_exact(stream->file_descriptor, block + prefix_length,
                   total_length - prefix_length, false, error,
                   error_size) < 0) {
      free(block);
      return ALFA_PCAPNG_RESULT_ERROR;
    }
    if (read_u32(block + total_length - 4U, block_little_endian) !=
        total_length) {
      free(block);
      set_error(error, error_size,
                "PCAPNG block length trailer does not match.");
      return ALFA_PCAPNG_RESULT_ERROR;
    }

    if (is_section_header(block)) {
      if (read_u32(block + 8, block_little_endian) !=
              ALFA_PCAPNG_BYTE_ORDER_MAGIC ||
          read_u16(block + 12, block_little_endian) != 1U) {
        free(block);
        set_error(error, error_size, "Unsupported PCAPNG section header.");
        return ALFA_PCAPNG_RESULT_ERROR;
      }
      stream->section_seen = true;
      stream->little_endian = block_little_endian;
      stream->interface_count = 0;
      memset(stream->interfaces, 0, sizeof(stream->interfaces));
      free(block);
      continue;
    }

    const uint32_t block_type = read_u32(block, stream->little_endian);
    if (block_type == ALFA_PCAPNG_INTERFACE_BLOCK) {
      if (!validate_block_length(total_length, 20U, error, error_size) ||
          !parse_interface_block(stream, block, total_length, error,
                                 error_size)) {
        free(block);
        return ALFA_PCAPNG_RESULT_ERROR;
      }
      free(block);
      continue;
    }
    if (block_type == ALFA_PCAPNG_ENHANCED_PACKET_BLOCK) {
      if (!validate_block_length(total_length, 32U, error, error_size) ||
          !parse_enhanced_packet(stream, block, total_length, packet, error,
                                 error_size)) {
        free(block);
        return ALFA_PCAPNG_RESULT_ERROR;
      }
      free(block);
      return ALFA_PCAPNG_RESULT_PACKET;
    }
    free(block);
  }
}

void alfa_pcapng_packet_release(alfa_pcapng_packet_t *packet) {
  if (packet == NULL) {
    return;
  }
  free(packet->data);
  memset(packet, 0, sizeof(*packet));
}
