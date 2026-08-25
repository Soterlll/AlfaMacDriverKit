#include "../Tools/Kismet/AlfaPcapngStream.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  uint8_t bytes[2048];
  size_t length;
} test_buffer_t;

static void append_u8(test_buffer_t *buffer, uint8_t value) {
  assert(buffer->length < sizeof(buffer->bytes));
  buffer->bytes[buffer->length++] = value;
}

static void append_u16(test_buffer_t *buffer, uint16_t value) {
  append_u8(buffer, (uint8_t)value);
  append_u8(buffer, (uint8_t)(value >> 8U));
}

static void append_u32(test_buffer_t *buffer, uint32_t value) {
  append_u16(buffer, (uint16_t)value);
  append_u16(buffer, (uint16_t)(value >> 16U));
}

static void append_u64(test_buffer_t *buffer, uint64_t value) {
  append_u32(buffer, (uint32_t)value);
  append_u32(buffer, (uint32_t)(value >> 32U));
}

static void replace_u32(test_buffer_t *buffer, size_t offset,
                        uint32_t value) {
  assert(offset + 4U <= buffer->length);
  buffer->bytes[offset] = (uint8_t)value;
  buffer->bytes[offset + 1U] = (uint8_t)(value >> 8U);
  buffer->bytes[offset + 2U] = (uint8_t)(value >> 16U);
  buffer->bytes[offset + 3U] = (uint8_t)(value >> 24U);
}

static size_t begin_block(test_buffer_t *buffer, uint32_t type) {
  const size_t start = buffer->length;
  append_u32(buffer, type);
  append_u32(buffer, 0);
  return start;
}

static void finish_block(test_buffer_t *buffer, size_t start) {
  while (((buffer->length - start) % 4U) != 0) {
    append_u8(buffer, 0);
  }
  append_u32(buffer, 0);
  const uint32_t length = (uint32_t)(buffer->length - start);
  replace_u32(buffer, start + 4U, length);
  replace_u32(buffer, buffer->length - 4U, length);
}

static void append_section(test_buffer_t *buffer) {
  const size_t start = begin_block(buffer, 0x0a0d0d0aU);
  append_u32(buffer, 0x1a2b3c4dU);
  append_u16(buffer, 1);
  append_u16(buffer, 0);
  append_u64(buffer, UINT64_MAX);
  finish_block(buffer, start);
}

static void append_interface(test_buffer_t *buffer, uint16_t link_type,
                             uint8_t resolution) {
  const size_t start = begin_block(buffer, 1);
  append_u16(buffer, link_type);
  append_u16(buffer, 0);
  append_u32(buffer, 65535);
  append_u16(buffer, 9);
  append_u16(buffer, 1);
  append_u8(buffer, resolution);
  while (((buffer->length - start) % 4U) != 0) {
    append_u8(buffer, 0);
  }
  append_u16(buffer, 0);
  append_u16(buffer, 0);
  finish_block(buffer, start);
}

static void append_unknown(test_buffer_t *buffer) {
  const size_t start = begin_block(buffer, 0x12345678U);
  append_u32(buffer, 0xabcdef01U);
  finish_block(buffer, start);
}

static void append_packet(test_buffer_t *buffer, uint64_t timestamp,
                          const uint8_t *packet, uint32_t length) {
  const size_t start = begin_block(buffer, 6);
  append_u32(buffer, 0);
  append_u32(buffer, (uint32_t)(timestamp >> 32U));
  append_u32(buffer, (uint32_t)timestamp);
  append_u32(buffer, length);
  append_u32(buffer, length);
  for (uint32_t index = 0; index < length; ++index) {
    append_u8(buffer, packet[index]);
  }
  finish_block(buffer, start);
}

static void write_all(int file_descriptor, const uint8_t *bytes,
                      size_t length) {
  size_t offset = 0;
  while (offset < length) {
    const ssize_t written =
        write(file_descriptor, bytes + offset, length - offset);
    assert(written > 0);
    offset += (size_t)written;
  }
}

static int stream_from_buffer(const test_buffer_t *buffer) {
  int descriptors[2];
  assert(pipe(descriptors) == 0);
  write_all(descriptors[1], buffer->bytes, buffer->length);
  assert(close(descriptors[1]) == 0);
  return descriptors[0];
}

static void test_valid_stream(void) {
  test_buffer_t buffer = {0};
  const uint8_t first[] = {0, 0, 8, 0, 1, 2, 3, 4};
  const uint8_t second[] = {5, 6, 7};
  append_section(&buffer);
  append_unknown(&buffer);
  append_interface(&buffer, 127, 6);
  append_packet(&buffer, 1234567, first, sizeof(first));
  append_packet(&buffer, 2234567, second, sizeof(second));

  const int descriptor = stream_from_buffer(&buffer);
  alfa_pcapng_stream_t stream;
  alfa_pcapng_stream_init(&stream, descriptor);
  alfa_pcapng_packet_t packet;
  char error[160];

  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_PACKET);
  assert(packet.timestamp_microseconds == 1234567);
  assert(packet.captured_length == sizeof(first));
  assert(packet.original_length == sizeof(first));
  assert(memcmp(packet.data, first, sizeof(first)) == 0);
  alfa_pcapng_packet_release(&packet);

  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_PACKET);
  assert(packet.timestamp_microseconds == 2234567);
  assert(packet.captured_length == sizeof(second));
  assert(memcmp(packet.data, second, sizeof(second)) == 0);
  alfa_pcapng_packet_release(&packet);

  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_END);
  assert(close(descriptor) == 0);
}

static void test_bad_trailer(void) {
  test_buffer_t buffer = {0};
  const uint8_t payload[] = {1, 2, 3, 4};
  append_section(&buffer);
  append_interface(&buffer, 127, 6);
  append_packet(&buffer, 1, payload, sizeof(payload));
  buffer.bytes[buffer.length - 4U] = 0;

  const int descriptor = stream_from_buffer(&buffer);
  alfa_pcapng_stream_t stream;
  alfa_pcapng_stream_init(&stream, descriptor);
  alfa_pcapng_packet_t packet;
  char error[160];
  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_ERROR);
  assert(strstr(error, "trailer") != NULL);
  assert(close(descriptor) == 0);
}

static void test_unsupported_link_type(void) {
  test_buffer_t buffer = {0};
  const uint8_t payload[] = {1, 2, 3, 4};
  append_section(&buffer);
  append_interface(&buffer, 1, 6);
  append_packet(&buffer, 1, payload, sizeof(payload));

  const int descriptor = stream_from_buffer(&buffer);
  alfa_pcapng_stream_t stream;
  alfa_pcapng_stream_init(&stream, descriptor);
  alfa_pcapng_packet_t packet;
  char error[160];
  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_ERROR);
  assert(strstr(error, "Radiotap") != NULL);
  assert(close(descriptor) == 0);
}

static void test_truncated_stream(void) {
  test_buffer_t buffer = {0};
  append_u32(&buffer, 0x0a0d0d0aU);
  append_u16(&buffer, 28);

  const int descriptor = stream_from_buffer(&buffer);
  alfa_pcapng_stream_t stream;
  alfa_pcapng_stream_init(&stream, descriptor);
  alfa_pcapng_packet_t packet;
  char error[160];
  assert(alfa_pcapng_stream_next(&stream, &packet, error,
                                 sizeof(error)) ==
         ALFA_PCAPNG_RESULT_ERROR);
  assert(strstr(error, "Truncated") != NULL);
  assert(close(descriptor) == 0);
}

int main(void) {
  test_valid_stream();
  test_bad_trailer();
  test_unsupported_link_type();
  test_truncated_stream();
  return 0;
}
