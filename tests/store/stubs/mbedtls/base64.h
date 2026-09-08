#pragma once
#include <openssl/evp.h>
inline int mbedtls_base64_encode(unsigned char *out, size_t capacity,
                                 size_t *length, const unsigned char *src,
                                 size_t size) {
  if (capacity < (size + 2) / 3 * 4 + 1)
    return -1;
  *length = EVP_EncodeBlock(out, src, (int)size);
  return 0;
}
inline int mbedtls_base64_decode(unsigned char *out, size_t capacity,
                                 size_t *length, const unsigned char *src,
                                 size_t size) {
  if (size % 4 || capacity < size / 4 * 3)
    return -1;
  int n = EVP_DecodeBlock(out, src, (int)size);
  if (n < 0)
    return -1;
  if (size && src[size - 1] == '=')
    n--;
  if (size > 1 && src[size - 2] == '=')
    n--;
  *length = n;
  return 0;
}
