#include "../App/AlfaSBCBridge.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
  AlfaSBCEncoder *encoder = AlfaSBCEncoderCreate(
      0x10,
      0x01,
      0x10,
      0x04,
      0x01,
      51);
  assert(encoder != NULL);

  const size_t code_size = AlfaSBCEncoderCodeSize(encoder);
  const size_t frame_length = AlfaSBCEncoderFrameLength(encoder);
  assert(code_size == 512);
  assert(frame_length > 4 && frame_length < code_size);

  uint8_t pcm[512];
  uint8_t output[512];
  memset(pcm, 0, sizeof(pcm));
  memset(output, 0, sizeof(output));
  size_t consumed = 0;
  size_t written = 0;
  assert(
      AlfaSBCEncoderEncode(
          encoder,
          pcm,
          sizeof(pcm),
          output,
          sizeof(output),
          &consumed,
          &written) == 0);
  assert(consumed == code_size);
  assert(written == frame_length);
  assert(output[0] == 0x9c);

  AlfaSBCEncoderDestroy(encoder);
  return 0;
}
