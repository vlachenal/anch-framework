/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

  This file is part of ANCH Framework.

  ANCH Framework is free software: you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  ANCH Framework is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with ANCH Framework.  If not, see <https://www.gnu.org/licenses/>.
*/
#include "crypto/openssl.hpp"
#include "crypto/error.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>

using anch::crypto::CryptoError;
using anch::crypto::openssl::DigestContext;
using anch::crypto::openssl::HmacContext;
using anch::crypto::openssl::AeadContext;


namespace {

  // Errors +
  /*!
   * Throw a \ref CryptoError with the first error of the OpenSSL error queue (which is cleared)
   *
   * \param what the failed operation
   */
  [[noreturn]] void
  fail(std::string_view what) {
    std::string message(what);
    unsigned long code = ERR_get_error();
    if(code != 0) {
      char buffer[256];
      ERR_error_string_n(code, buffer, sizeof(buffer));
      message += ": ";
      message += buffer;
    }
    ERR_clear_error();
    throw CryptoError(message);
  }

  /*!
   * Check the result of an OpenSSL function (1 on success)
   *
   * \param result the result
   * \param what the operation
   */
  inline void
  check(int result, std::string_view what) {
    if(result != 1) {
      fail(what);
    }
  }
  // Errors -

  // Conversions +
  /*! Largest size given to OpenSSL functions which take an int */
  constexpr std::size_t MAX_CHUNK = std::size_t{1} << 30;

  /*!
   * OpenSSL bytes of a span
   *
   * \param bytes the bytes
   *
   * \return the OpenSSL bytes
   */
  inline const unsigned char*
  uchars(std::span<const std::byte> bytes) {
    return reinterpret_cast<const unsigned char*>(bytes.data());
  }

  /*!
   * OpenSSL bytes of a span
   *
   * \param bytes the bytes
   *
   * \return the OpenSSL bytes
   */
  inline unsigned char*
  uchars(std::span<std::byte> bytes) {
    return reinterpret_cast<unsigned char*>(bytes.data());
  }

  /*!
   * OpenSSL octet string parameter (OpenSSL does not change it)
   *
   * \param name the parameter name
   * \param bytes the bytes
   *
   * \return the parameter
   */
  inline OSSL_PARAM
  octets(const char* name, std::span<const std::byte> bytes) {
    return OSSL_PARAM_construct_octet_string(name, const_cast<std::byte*>(bytes.data()), bytes.size());
  }

  /*!
   * OpenSSL UTF-8 string parameter (OpenSSL does not change it)
   *
   * \param name the parameter name
   * \param value the string
   *
   * \return the parameter
   */
  inline OSSL_PARAM
  utf8(const char* name, const char* value) {
    return OSSL_PARAM_construct_utf8_string(name, const_cast<char*>(value), 0);
  }
  // Conversions -

  // Algorithms +
  /*!
   * Algorithms fetched once by name, never freed: OpenSSL frees its library context at exit (atexit handler
   * registered at initialization), before the destruction of static objects which would free them.
   */
  template<typename T, T* (*FETCH)(OSSL_LIB_CTX*, const char*, const char*)>
  T*
  fetch(const char* name) {
    static std::mutex mutex;
    static auto* fetched = new std::map<std::string, T*, std::less<>>(); // Never destroyed (see above)
    std::lock_guard lock(mutex);
    auto iter = fetched->find(std::string_view(name));
    if(iter != fetched->end()) {
      return iter->second;
    }
    T* algorithm = FETCH(nullptr, name, nullptr);
    if(algorithm == nullptr) {
      fail(std::format("OpenSSL algorithm {} is not available", name));
    }
    fetched->emplace(name, algorithm);
    return algorithm;
  }
  // Algorithms -

}


// Digest +
DigestContext::DigestContext(const char* name, std::size_t size):
  _md(fetch<EVP_MD, EVP_MD_fetch>(name)),
  _ctx(nullptr) {
  if(EVP_MD_get_size(_md) != static_cast<int>(size)) {
    throw CryptoError(std::format("OpenSSL digest {} size is {} instead of {}", name, EVP_MD_get_size(_md), size));
  }
  _ctx = EVP_MD_CTX_new();
  if(_ctx == nullptr) {
    fail("EVP_MD_CTX_new");
  }
  if(EVP_DigestInit_ex2(_ctx, _md, nullptr) != 1) {
    EVP_MD_CTX_free(_ctx);
    fail("EVP_DigestInit_ex2");
  }
}

DigestContext::DigestContext(DigestContext&& other) noexcept:
  _md(other._md),
  _ctx(std::exchange(other._ctx, nullptr)) {
  // Nothing to do
}

DigestContext::~DigestContext() noexcept {
  EVP_MD_CTX_free(_ctx);
}

DigestContext&
DigestContext::operator=(DigestContext&& other) noexcept {
  if(this != &other) {
    EVP_MD_CTX_free(_ctx);
    _md = other._md;
    _ctx = std::exchange(other._ctx, nullptr);
  }
  return *this;
}

void
DigestContext::update(std::span<const std::byte> data) {
  check(EVP_DigestUpdate(_ctx, data.data(), data.size()), "EVP_DigestUpdate");
}

void
DigestContext::finish(std::span<std::byte> output) {
  if(output.size() != static_cast<std::size_t>(EVP_MD_get_size(_md))) {
    throw CryptoError("digest output size");
  }
  unsigned int size = 0;
  check(EVP_DigestFinal_ex(_ctx, uchars(output), &size), "EVP_DigestFinal_ex");
  check(EVP_DigestInit_ex2(_ctx, _md, nullptr), "EVP_DigestInit_ex2");
}
// Digest -


// HMAC +
HmacContext::HmacContext(const char* digest, std::size_t size, std::span<const std::byte> key):
  _ctx(nullptr),
  _size(size) {
  static EVP_MAC* const hmac = fetch<EVP_MAC, EVP_MAC_fetch>("HMAC");
  _ctx = EVP_MAC_CTX_new(hmac);
  if(_ctx == nullptr) {
    fail("EVP_MAC_CTX_new");
  }
  OSSL_PARAM params[] = {utf8(OSSL_MAC_PARAM_DIGEST, digest), OSSL_PARAM_construct_end()};
  // A null key is not a key: an empty key is given as a valid pointer
  static const unsigned char EMPTY = 0;
  const unsigned char* keyBytes = key.empty() ? &EMPTY : uchars(key);
  if(EVP_MAC_init(_ctx, keyBytes, key.size(), params) != 1) {
    EVP_MAC_CTX_free(_ctx);
    fail(std::format("EVP_MAC_init (HMAC {})", digest));
  }
  if(EVP_MAC_CTX_get_mac_size(_ctx) != size) {
    EVP_MAC_CTX_free(_ctx);
    throw CryptoError(std::format("OpenSSL HMAC {} size is not {}", digest, size));
  }
}

HmacContext::HmacContext(HmacContext&& other) noexcept:
  _ctx(std::exchange(other._ctx, nullptr)),
  _size(other._size) {
  // Nothing to do
}

HmacContext::~HmacContext() noexcept {
  EVP_MAC_CTX_free(_ctx);
}

HmacContext&
HmacContext::operator=(HmacContext&& other) noexcept {
  if(this != &other) {
    EVP_MAC_CTX_free(_ctx);
    _ctx = std::exchange(other._ctx, nullptr);
    _size = other._size;
  }
  return *this;
}

void
HmacContext::update(std::span<const std::byte> data) {
  check(EVP_MAC_update(_ctx, uchars(data), data.size()), "EVP_MAC_update");
}

void
HmacContext::finish(std::span<std::byte> output) {
  if(output.size() != _size) {
    throw CryptoError("HMAC output size");
  }
  std::size_t size = 0;
  check(EVP_MAC_final(_ctx, uchars(output), &size, output.size()), "EVP_MAC_final");
  // Without key, HMAC initialization keeps the key of the context
  check(EVP_MAC_init(_ctx, nullptr, 0, nullptr), "EVP_MAC_init");
}
// HMAC -


// AEAD +
namespace {

  /*!
   * Add associated data, then encrypt or decrypt with an OpenSSL update function (int sizes)
   *
   * \param ctx the context
   * \param update the update function
   * \param aad the associated data
   * \param input the input
   * \param output the output (input size)
   *
   * \return the number of bytes written
   */
  template<typename Update>
  std::size_t
  process(EVP_CIPHER_CTX* ctx,
	  Update update,
	  std::span<const std::byte> aad,
	  std::span<const std::byte> input,
	  std::span<std::byte> output) {
    int size = 0;
    for(std::size_t offset = 0 ; offset < aad.size() ; offset += MAX_CHUNK) {
      std::span<const std::byte> chunk = aad.subspan(offset, std::min(MAX_CHUNK, aad.size() - offset));
      check(update(ctx, nullptr, &size, uchars(chunk), static_cast<int>(chunk.size())), "AEAD associated data");
    }
    std::size_t written = 0;
    for(std::size_t offset = 0 ; offset < input.size() ; offset += MAX_CHUNK) {
      std::span<const std::byte> chunk = input.subspan(offset, std::min(MAX_CHUNK, input.size() - offset));
      check(update(ctx, uchars(output.subspan(written)), &size, uchars(chunk), static_cast<int>(chunk.size())),
	    "AEAD update");
      written += static_cast<std::size_t>(size);
    }
    return written;
  }

}

AeadContext::AeadContext(const char* cipher, std::size_t nonceSize, std::span<const std::byte> key):
  _seal(nullptr),
  _open(nullptr) {
  EVP_CIPHER* algorithm = fetch<EVP_CIPHER, EVP_CIPHER_fetch>(cipher);
  if(EVP_CIPHER_get_key_length(algorithm) != static_cast<int>(key.size())) {
    throw CryptoError(std::format("OpenSSL cipher {} key size is {} instead of {}",
				  cipher, EVP_CIPHER_get_key_length(algorithm), key.size()));
  }
  if(EVP_CIPHER_get_iv_length(algorithm) != static_cast<int>(nonceSize)) {
    throw CryptoError(std::format("OpenSSL cipher {} nonce size is {} instead of {}",
				  cipher, EVP_CIPHER_get_iv_length(algorithm), nonceSize));
  }
  _seal = EVP_CIPHER_CTX_new();
  _open = EVP_CIPHER_CTX_new();
  if(_seal == nullptr || _open == nullptr
     || EVP_EncryptInit_ex2(_seal, algorithm, uchars(key), nullptr, nullptr) != 1
     || EVP_DecryptInit_ex2(_open, algorithm, uchars(key), nullptr, nullptr) != 1) {
    EVP_CIPHER_CTX_free(_seal);
    EVP_CIPHER_CTX_free(_open);
    fail(std::format("AEAD initialization ({})", cipher));
  }
}

AeadContext::AeadContext(AeadContext&& other) noexcept:
  _seal(std::exchange(other._seal, nullptr)),
  _open(std::exchange(other._open, nullptr)) {
  // Nothing to do
}

AeadContext::~AeadContext() noexcept {
  EVP_CIPHER_CTX_free(_seal);
  EVP_CIPHER_CTX_free(_open);
}

AeadContext&
AeadContext::operator=(AeadContext&& other) noexcept {
  if(this != &other) {
    EVP_CIPHER_CTX_free(_seal);
    EVP_CIPHER_CTX_free(_open);
    _seal = std::exchange(other._seal, nullptr);
    _open = std::exchange(other._open, nullptr);
  }
  return *this;
}

void
AeadContext::seal(std::span<const std::byte> nonce,
		  std::span<const std::byte> aad,
		  std::span<const std::byte> plaintext,
		  std::span<std::byte> ciphertext,
		  std::span<std::byte> tag) {
  // The key is kept: only the nonce is set
  check(EVP_EncryptInit_ex2(_seal, nullptr, nullptr, uchars(nonce), nullptr), "EVP_EncryptInit_ex2");
  std::size_t written = process(_seal, EVP_EncryptUpdate, aad, plaintext, ciphertext);
  unsigned char last[EVP_MAX_BLOCK_LENGTH];
  int size = 0;
  check(EVP_EncryptFinal_ex(_seal, last, &size), "EVP_EncryptFinal_ex");
  if(written + static_cast<std::size_t>(size) != plaintext.size()) {
    throw CryptoError("AEAD ciphertext size");
  }
  OSSL_PARAM params[] = {
    OSSL_PARAM_construct_octet_string(OSSL_CIPHER_PARAM_AEAD_TAG, tag.data(), tag.size()),
    OSSL_PARAM_construct_end()
  };
  check(EVP_CIPHER_CTX_get_params(_seal, params), "AEAD tag");
}

bool
AeadContext::open(std::span<const std::byte> nonce,
		  std::span<const std::byte> aad,
		  std::span<const std::byte> ciphertext,
		  std::span<const std::byte> tag,
		  std::span<std::byte> plaintext) {
  check(EVP_DecryptInit_ex2(_open, nullptr, nullptr, uchars(nonce), nullptr), "EVP_DecryptInit_ex2");
  OSSL_PARAM params[] = {octets(OSSL_CIPHER_PARAM_AEAD_TAG, tag), OSSL_PARAM_construct_end()};
  check(EVP_CIPHER_CTX_set_params(_open, params), "AEAD tag");
  process(_open, EVP_DecryptUpdate, aad, ciphertext, plaintext);
  unsigned char last[EVP_MAX_BLOCK_LENGTH];
  int size = 0;
  if(EVP_DecryptFinal_ex(_open, last, &size) <= 0) {
    ERR_clear_error();
    return false;
  }
  return true;
}
// AEAD -


// HKDF +
void
anch::crypto::openssl::hkdf(const char* digest,
			    std::span<const std::byte> key,
			    std::span<const std::byte> salt,
			    std::span<const std::byte> info,
			    std::span<std::byte> output) {
  static EVP_KDF* const algorithm = fetch<EVP_KDF, EVP_KDF_fetch>("HKDF");
  EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(algorithm);
  if(ctx == nullptr) {
    fail("EVP_KDF_CTX_new");
  }
  OSSL_PARAM params[5];
  std::size_t idx = 0;
  params[idx++] = utf8(OSSL_KDF_PARAM_DIGEST, digest);
  params[idx++] = octets(OSSL_KDF_PARAM_KEY, key);
  if(!salt.empty()) { // No salt: zeros (RFC 5869)
    params[idx++] = octets(OSSL_KDF_PARAM_SALT, salt);
  }
  if(!info.empty()) {
    params[idx++] = octets(OSSL_KDF_PARAM_INFO, info);
  }
  params[idx] = OSSL_PARAM_construct_end();
  int result = EVP_KDF_derive(ctx, uchars(output), output.size(), params);
  EVP_KDF_CTX_free(ctx);
  if(result != 1) {
    fail(std::format("HKDF {} of {} bytes", digest, output.size()));
  }
}
// HKDF -


// Random +
void
anch::crypto::openssl::randomBytes(std::span<std::byte> output) {
  for(std::size_t offset = 0 ; offset < output.size() ; offset += MAX_CHUNK) {
    std::span<std::byte> chunk = output.subspan(offset, std::min(MAX_CHUNK, output.size() - offset));
    check(RAND_bytes(uchars(chunk), static_cast<int>(chunk.size())), "RAND_bytes");
  }
}
// Random -
