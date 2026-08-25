#include "AlfaSBCBridge.h"

#include "../ThirdParty/libsbc/sbc.h"

#include <stdlib.h>

struct AlfaSBCEncoder {
  sbc_t codec;
};

static int AlfaSBCFrequency(uint8_t value, uint8_t *result) {
  switch (value) {
    case 0x80: *result = SBC_FREQ_16000; return 0;
    case 0x40: *result = SBC_FREQ_32000; return 0;
    case 0x20: *result = SBC_FREQ_44100; return 0;
    case 0x10: *result = SBC_FREQ_48000; return 0;
    default: return -1;
  }
}

static int AlfaSBCChannelMode(uint8_t value, uint8_t *result) {
  switch (value) {
    case 0x08: *result = SBC_MODE_MONO; return 0;
    case 0x04: *result = SBC_MODE_DUAL_CHANNEL; return 0;
    case 0x02: *result = SBC_MODE_STEREO; return 0;
    case 0x01: *result = SBC_MODE_JOINT_STEREO; return 0;
    default: return -1;
  }
}

static int AlfaSBCBlockLength(uint8_t value, uint8_t *result) {
  switch (value) {
    case 0x80: *result = SBC_BLK_4; return 0;
    case 0x40: *result = SBC_BLK_8; return 0;
    case 0x20: *result = SBC_BLK_12; return 0;
    case 0x10: *result = SBC_BLK_16; return 0;
    default: return -1;
  }
}

static int AlfaSBCSubbands(uint8_t value, uint8_t *result) {
  switch (value) {
    case 0x08: *result = SBC_SB_4; return 0;
    case 0x04: *result = SBC_SB_8; return 0;
    default: return -1;
  }
}

static int AlfaSBCAllocation(uint8_t value, uint8_t *result) {
  switch (value) {
    case 0x02: *result = SBC_AM_SNR; return 0;
    case 0x01: *result = SBC_AM_LOUDNESS; return 0;
    default: return -1;
  }
}

AlfaSBCEncoder *AlfaSBCEncoderCreate(
    uint8_t frequency,
    uint8_t channel_mode,
    uint8_t block_length,
    uint8_t subbands,
    uint8_t allocation,
    uint8_t bitpool) {
  AlfaSBCEncoder *encoder = calloc(1, sizeof(*encoder));
  if (encoder == NULL || sbc_init(&encoder->codec, 0) != 0) {
    free(encoder);
    return NULL;
  }
  if (AlfaSBCFrequency(frequency, &encoder->codec.frequency) != 0 ||
      AlfaSBCChannelMode(channel_mode, &encoder->codec.mode) != 0 ||
      AlfaSBCBlockLength(block_length, &encoder->codec.blocks) != 0 ||
      AlfaSBCSubbands(subbands, &encoder->codec.subbands) != 0 ||
      AlfaSBCAllocation(allocation, &encoder->codec.allocation) != 0) {
    sbc_finish(&encoder->codec);
    free(encoder);
    return NULL;
  }
  encoder->codec.bitpool = bitpool;
  encoder->codec.endian = SBC_LE;
  return encoder;
}

void AlfaSBCEncoderDestroy(AlfaSBCEncoder *encoder) {
  if (encoder == NULL) {
    return;
  }
  sbc_finish(&encoder->codec);
  free(encoder);
}

size_t AlfaSBCEncoderCodeSize(const AlfaSBCEncoder *encoder) {
  return encoder == NULL ? 0 : sbc_get_codesize((sbc_t *)&encoder->codec);
}

size_t AlfaSBCEncoderFrameLength(const AlfaSBCEncoder *encoder) {
  return encoder == NULL ? 0 : sbc_get_frame_length((sbc_t *)&encoder->codec);
}

int AlfaSBCEncoderEncode(
    AlfaSBCEncoder *encoder,
    const void *input,
    size_t input_size,
    void *output,
    size_t output_size,
    size_t *input_consumed,
    size_t *output_written) {
  if (encoder == NULL || input == NULL || output == NULL ||
      input_consumed == NULL || output_written == NULL) {
    return -1;
  }
  ssize_t written = 0;
  const ssize_t consumed = sbc_encode(
      &encoder->codec,
      input,
      input_size,
      output,
      output_size,
      &written);
  if (consumed < 0 || written < 0) {
    return -1;
  }
  *input_consumed = (size_t)consumed;
  *output_written = (size_t)written;
  return 0;
}
