#ifndef ALFA_BLUETOOTH_CRYPTO_BRIDGE_H
#define ALFA_BLUETOOTH_CRYPTO_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int AlfaBluetoothAES128Encrypt(
    const uint8_t key[16],
    const uint8_t input[16],
    uint8_t output[16]);

int AlfaBluetoothAESCMAC(
    const uint8_t key[16],
    const uint8_t *message,
    size_t message_size,
    uint8_t output[16]);

#ifdef __cplusplus
}
#endif

#endif
