#include "AlfaBluetoothCryptoBridge.h"

#include <CommonCrypto/CommonCryptor.h>
#include <string.h>

static void AlfaBluetoothLeftShift(const uint8_t input[16], uint8_t output[16]) {
  uint8_t carry = 0;
  for (int index = 15; index >= 0; --index) {
    const uint8_t next_carry = (uint8_t)(input[index] >> 7);
    output[index] = (uint8_t)((input[index] << 1) | carry);
    carry = next_carry;
  }
}

static void AlfaBluetoothGenerateSubkeys(
    const uint8_t key[16],
    uint8_t first[16],
    uint8_t second[16]) {
  static const uint8_t zero[16] = {0};
  uint8_t encrypted[16];
  (void)AlfaBluetoothAES128Encrypt(key, zero, encrypted);

  const uint8_t first_msb = (uint8_t)(encrypted[0] & 0x80);
  AlfaBluetoothLeftShift(encrypted, first);
  if (first_msb != 0) {
    first[15] ^= 0x87;
  }

  const uint8_t second_msb = (uint8_t)(first[0] & 0x80);
  AlfaBluetoothLeftShift(first, second);
  if (second_msb != 0) {
    second[15] ^= 0x87;
  }
}

int AlfaBluetoothAES128Encrypt(
    const uint8_t key[16],
    const uint8_t input[16],
    uint8_t output[16]) {
  if (key == NULL || input == NULL || output == NULL) {
    return -1;
  }
  size_t written = 0;
  const CCCryptorStatus status = CCCrypt(
      kCCEncrypt,
      kCCAlgorithmAES,
      kCCOptionECBMode,
      key,
      kCCKeySizeAES128,
      NULL,
      input,
      kCCBlockSizeAES128,
      output,
      kCCBlockSizeAES128,
      &written);
  return status == kCCSuccess && written == kCCBlockSizeAES128 ? 0 : -1;
}

int AlfaBluetoothAESCMAC(
    const uint8_t key[16],
    const uint8_t *message,
    size_t message_size,
    uint8_t output[16]) {
  if (key == NULL || output == NULL || (message == NULL && message_size != 0)) {
    return -1;
  }

  uint8_t first_subkey[16];
  uint8_t second_subkey[16];
  AlfaBluetoothGenerateSubkeys(key, first_subkey, second_subkey);

  size_t block_count = (message_size + 15) / 16;
  const int complete_last_block = message_size != 0 && message_size % 16 == 0;
  if (block_count == 0) {
    block_count = 1;
  }

  uint8_t last[16] = {0};
  if (complete_last_block) {
    memcpy(last, message + (block_count - 1) * 16, 16);
    for (size_t index = 0; index < 16; ++index) {
      last[index] ^= first_subkey[index];
    }
  } else {
    const size_t remainder = message_size % 16;
    if (remainder != 0) {
      memcpy(last, message + (block_count - 1) * 16, remainder);
    }
    last[remainder] = 0x80;
    for (size_t index = 0; index < 16; ++index) {
      last[index] ^= second_subkey[index];
    }
  }

  uint8_t state[16] = {0};
  uint8_t block[16];
  for (size_t block_index = 0; block_index + 1 < block_count; ++block_index) {
    for (size_t index = 0; index < 16; ++index) {
      block[index] = state[index] ^ message[block_index * 16 + index];
    }
    if (AlfaBluetoothAES128Encrypt(key, block, state) != 0) {
      return -1;
    }
  }
  for (size_t index = 0; index < 16; ++index) {
    block[index] = state[index] ^ last[index];
  }
  return AlfaBluetoothAES128Encrypt(key, block, output);
}
