#ifndef ALFA_SBC_BRIDGE_H
#define ALFA_SBC_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AlfaSBCEncoder AlfaSBCEncoder;

AlfaSBCEncoder *AlfaSBCEncoderCreate(
    uint8_t frequency,
    uint8_t channel_mode,
    uint8_t block_length,
    uint8_t subbands,
    uint8_t allocation,
    uint8_t bitpool);
void AlfaSBCEncoderDestroy(AlfaSBCEncoder *encoder);
size_t AlfaSBCEncoderCodeSize(const AlfaSBCEncoder *encoder);
size_t AlfaSBCEncoderFrameLength(const AlfaSBCEncoder *encoder);
int AlfaSBCEncoderEncode(
    AlfaSBCEncoder *encoder,
    const void *input,
    size_t input_size,
    void *output,
    size_t output_size,
    size_t *input_consumed,
    size_t *output_written);

#ifdef __cplusplus
}
#endif

#endif
