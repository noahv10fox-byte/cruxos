#ifndef CRYPTO_H
#define CRYPTO_H
#include <stdint.h>
#include <stddef.h>

void sha256(const uint8_t *data, size_t len, uint8_t out[32]);
void sha256_hex(const uint8_t *data, size_t len, char out[65]);
uint32_t crc32(const uint8_t *data, size_t len);
void crc32_hex(const uint8_t *data, size_t len, char out[9]);

/* rc4 stream cipher (in place) */
void rc4_crypt(const uint8_t *key, size_t key_len, uint8_t *data, size_t len);

/* file helpers on ramfs (XOR/RC4 based): returns 0 on success */
int crypto_encrypt_file(const char *path, const char *key);
int crypto_decrypt_file(const char *path, const char *key);

void aes128_encrypt_block(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]);
void aes128_decrypt_block(const uint8_t in[16], uint8_t out[16], const uint8_t key[16]);
int aes_self_test(void);

#endif
