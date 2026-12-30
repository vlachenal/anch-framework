/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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
#include "crypto/opensslKeys.hpp"
#include "crypto/error.hpp"
#include "crypto/openssl/detail/evp.hpp"

#include <climits>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

using anch::crypto::KeyType;
using anch::crypto::openssl::Key;
using anch::crypto::openssl::PrivateKey;
using anch::crypto::openssl::PublicKey;
using anch::crypto::openssl::detail::fail;
using anch::crypto::openssl::detail::uchars;


namespace {

  // OpenSSL objects +
  /*! OpenSSL object freed by a function */
  template<typename T, void (*FREE)(T*)>
  struct Deleter {
    void operator()(T* object) const noexcept {
      FREE(object);
    }
  };

  /*!
   * Free a memory buffer ( \c BIO_free returns an int)
   *
   * \param bio the buffer
   */
  void
  freeBio(BIO* bio) {
    BIO_free(bio);
  }

  /*! Memory buffer */
  using Bio = std::unique_ptr<BIO, Deleter<BIO, freeBio>>;
  /*! Key */
  using Pkey = std::unique_ptr<EVP_PKEY, Deleter<EVP_PKEY, EVP_PKEY_free>>;
  /*! Key context */
  using PkeyCtx = std::unique_ptr<EVP_PKEY_CTX, Deleter<EVP_PKEY_CTX, EVP_PKEY_CTX_free>>;
  /*! Big number */
  using Bignum = std::unique_ptr<BIGNUM, Deleter<BIGNUM, BN_free>>;
  /*! Parameters builder */
  using ParamBuilder = std::unique_ptr<OSSL_PARAM_BLD, Deleter<OSSL_PARAM_BLD, OSSL_PARAM_BLD_free>>;
  /*! Parameters */
  using Params = std::unique_ptr<OSSL_PARAM, Deleter<OSSL_PARAM, OSSL_PARAM_free>>;
  // OpenSSL objects -

  // Errors +
  /*!
   * Throw a \c std::invalid_argument (the OpenSSL error queue is cleared)
   *
   * \param message the error message
   */
  [[noreturn]] void
  invalid(const char* message) {
    ERR_clear_error();
    throw std::invalid_argument(message);
  }
  // Errors -

  // Curves +
  /*!
   * OpenSSL name of a curve
   *
   * \param curve the curve
   *
   * \return the curve name
   *
   * \throw std::invalid_argument not a curve
   */
  const char*
  groupName(KeyType curve) {
    switch(curve) {
    case KeyType::P256:
      return "P-256";
    case KeyType::P384:
      return "P-384";
    case KeyType::P521:
      return "P-521";
    default:
      invalid("Not an elliptic curve key type");
    }
  }

  /*!
   * Size of a coordinate of a curve
   *
   * \param curve the curve
   *
   * \return the size in bytes
   *
   * \throw std::invalid_argument not a curve
   */
  std::size_t
  coordinateSize(KeyType curve) {
    switch(curve) {
    case KeyType::P256:
      return 32;
    case KeyType::P384:
      return 48;
    case KeyType::P521:
      return 66;
    default:
      invalid("Not an elliptic curve key");
    }
  }

  /*!
   * Type of an OpenSSL key
   *
   * \param key the key
   *
   * \return the key type
   *
   * \throw std::invalid_argument unsupported key type
   */
  KeyType
  typeOf(EVP_PKEY* key) {
    if(EVP_PKEY_is_a(key, "RSA") == 1) {
      return KeyType::RSA;
    }
    if(EVP_PKEY_is_a(key, "ED25519") == 1) {
      return KeyType::ED25519;
    }
    if(EVP_PKEY_is_a(key, "EC") == 1) {
      char name[64];
      std::size_t size = 0;
      if(EVP_PKEY_get_utf8_string_param(key, OSSL_PKEY_PARAM_GROUP_NAME, name, sizeof(name), &size) == 1) {
	const std::string_view group(name, size);
	if(group == "prime256v1" || group == "P-256") {
	  return KeyType::P256;
	}
	if(group == "secp384r1" || group == "P-384") {
	  return KeyType::P384;
	}
	if(group == "secp521r1" || group == "P-521") {
	  return KeyType::P521;
	}
      }
      invalid("Unsupported elliptic curve (P-256, P-384 and P-521 are supported)");
    }
    invalid("Unsupported key type (RSA, EC and Ed25519 are supported)");
  }
  // Curves -

  // Conversions +
  /*!
   * Memory buffer which reads a text (the text is not copied)
   *
   * \param text the text
   *
   * \return the buffer
   */
  Bio
  reader(std::string_view text) {
    if(text.size() > static_cast<std::size_t>(INT_MAX)) {
      invalid("Key too large");
    }
    Bio bio(BIO_new_mem_buf(text.data(), static_cast<int>(text.size())));
    if(!bio) {
      fail("BIO_new_mem_buf");
    }
    return bio;
  }

  /*!
   * Memory buffer to write into
   *
   * \param secret the buffer contains a secret: it is erased when it is freed
   *
   * \return the buffer
   */
  Bio
  writer(bool secret) {
    Bio bio(BIO_new(secret ? BIO_s_secmem() : BIO_s_mem()));
    if(!bio) {
      fail("BIO_new");
    }
    return bio;
  }

  /*!
   * Text written in a memory buffer
   *
   * \param bio the buffer
   *
   * \return the text
   */
  std::string
  text(BIO* bio) {
    char* data = nullptr;
    long size = BIO_get_mem_data(bio, &data);
    return std::string(data, static_cast<std::size_t>(size));
  }

  /*!
   * Big number of big endian bytes
   *
   * \param bytes the bytes
   *
   * \return the big number
   */
  Bignum
  bignum(std::span<const std::byte> bytes) {
    if(bytes.size() > static_cast<std::size_t>(INT_MAX)) {
      invalid("Key component too large");
    }
    Bignum bn(BN_bin2bn(uchars(bytes), static_cast<int>(bytes.size()), nullptr));
    if(!bn) {
      fail("BN_bin2bn");
    }
    return bn;
  }

  /*!
   * Big number parameter of a key
   *
   * \param key the key
   * \param name the parameter name
   * \param size the size of the bytes (0: without leading zero)
   *
   * \return the big endian bytes
   */
  std::vector<std::byte>
  bignumParam(EVP_PKEY* key, const char* name, std::size_t size) {
    BIGNUM* raw = nullptr;
    if(EVP_PKEY_get_bn_param(key, name, &raw) != 1) {
      fail(name);
    }
    Bignum bn(raw);
    std::size_t length = static_cast<std::size_t>(BN_num_bytes(bn.get()));
    if(size == 0) {
      size = length;
    }
    if(length > size) {
      throw anch::crypto::CryptoError("Key component too large");
    }
    std::vector<std::byte> bytes(size);
    if(BN_bn2binpad(bn.get(), reinterpret_cast<unsigned char*>(bytes.data()), static_cast<int>(size)) < 0) {
      fail("BN_bn2binpad");
    }
    return bytes;
  }

  /*!
   * Key of parameters
   *
   * \param type the OpenSSL key type
   * \param builder the parameters
   *
   * \return the public key
   */
  Pkey
  fromData(const char* type, OSSL_PARAM_BLD* builder) {
    Params params(OSSL_PARAM_BLD_to_param(builder));
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, type, nullptr));
    if(!params || !ctx || EVP_PKEY_fromdata_init(ctx.get()) != 1) {
      fail("EVP_PKEY_fromdata_init");
    }
    EVP_PKEY* key = nullptr;
    if(EVP_PKEY_fromdata(ctx.get(), &key, EVP_PKEY_PUBLIC_KEY, params.get()) != 1) {
      invalid("Invalid public key components");
    }
    return Pkey(key);
  }

  /*!
   * Check a public key (point on the curve, RSA modulus)
   *
   * \param key the key
   *
   * \return the key
   *
   * \throw std::invalid_argument invalid key
   */
  Pkey
  checked(Pkey key) {
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, key.get(), nullptr));
    if(!ctx) {
      fail("EVP_PKEY_CTX_new_from_pkey");
    }
    if(EVP_PKEY_public_check(ctx.get()) != 1) {
      invalid("Invalid public key");
    }
    return key;
  }

  /*!
   * DER public key ( \c SubjectPublicKeyInfo )
   *
   * \param key the key
   *
   * \return the DER bytes
   */
  std::vector<std::byte>
  publicDer(EVP_PKEY* key) {
    int size = i2d_PUBKEY(key, nullptr);
    if(size <= 0) {
      fail("i2d_PUBKEY");
    }
    std::vector<std::byte> der(static_cast<std::size_t>(size));
    unsigned char* out = reinterpret_cast<unsigned char*>(der.data());
    if(i2d_PUBKEY(key, &out) != size) {
      fail("i2d_PUBKEY");
    }
    return der;
  }

  /*!
   * Password of an encrypted PEM private key ( \c pem_password_cb )
   *
   * \param buffer the password buffer
   * \param size the buffer size
   * \param rwflag 0 when reading
   * \param user the password ( \c std::string_view )
   *
   * \return the password size, -1 without password
   */
  int
  password(char* buffer, int size, int rwflag, void* user) {
    static_cast<void>(rwflag);
    const auto* pass = static_cast<const std::string_view*>(user);
    if(pass->empty() || size < 0 || pass->size() > static_cast<std::size_t>(size)) {
      return -1;
    }
    std::memcpy(buffer, pass->data(), pass->size());
    return static_cast<int>(pass->size());
  }
  // Conversions -

}


// Key +
Key::Key(EVP_PKEY* key): _key(key), _type(KeyType::RSA) {
  if(key == nullptr) {
    invalid("Null key");
  }
  try {
    _type = typeOf(key);
  } catch(...) {
    EVP_PKEY_free(key);
    throw;
  }
}

Key::Key(const Key& other) noexcept: _key(other._key), _type(other._type) {
  if(_key != nullptr) {
    EVP_PKEY_up_ref(_key);
  }
}

Key::Key(Key&& other) noexcept: _key(std::exchange(other._key, nullptr)), _type(other._type) {
  // Nothing to do
}

Key::~Key() noexcept {
  EVP_PKEY_free(_key);
}

Key&
Key::operator=(const Key& other) noexcept {
  if(this != &other) {
    if(other._key != nullptr) {
      EVP_PKEY_up_ref(other._key);
    }
    EVP_PKEY_free(_key);
    _key = other._key;
    _type = other._type;
  }
  return *this;
}

Key&
Key::operator=(Key&& other) noexcept {
  if(this != &other) {
    EVP_PKEY_free(_key);
    _key = std::exchange(other._key, nullptr);
    _type = other._type;
  }
  return *this;
}

KeyType
Key::type() const noexcept {
  return _type;
}

std::size_t
Key::bits() const noexcept {
  return (_key == nullptr) ? 0 : static_cast<std::size_t>(EVP_PKEY_get_bits(_key));
}

EVP_PKEY*
Key::handle() const {
  if(_key == nullptr) {
    throw std::invalid_argument("Moved key");
  }
  return _key;
}
// Key -


// Public key +
PublicKey::PublicKey(EVP_PKEY* key): Key(key) {
  // Nothing to do
}

PublicKey
PublicKey::fromPem(std::string_view pem) {
  Bio bio = reader(pem);
  EVP_PKEY* key = PEM_read_bio_PUBKEY(bio.get(), nullptr, nullptr, nullptr);
  if(key == nullptr) {
    invalid("Invalid PEM public key");
  }
  return PublicKey(checked(Pkey(key)).release());
}

PublicKey
PublicKey::fromDer(std::span<const std::byte> der) {
  if(der.size() > static_cast<std::size_t>(LONG_MAX)) {
    invalid("Key too large");
  }
  const unsigned char* input = uchars(der);
  EVP_PKEY* key = d2i_PUBKEY(nullptr, &input, static_cast<long>(der.size()));
  if(key == nullptr || input != uchars(der) + der.size()) {
    EVP_PKEY_free(key);
    invalid("Invalid DER public key");
  }
  return PublicKey(checked(Pkey(key)).release());
}

PublicKey
PublicKey::fromRsa(std::span<const std::byte> modulus, std::span<const std::byte> exponent) {
  if(modulus.empty() || exponent.empty()) {
    invalid("Empty RSA key component");
  }
  Bignum n = bignum(modulus);
  Bignum e = bignum(exponent);
  ParamBuilder builder(OSSL_PARAM_BLD_new());
  if(!builder
     || OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_N, n.get()) != 1
     || OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_E, e.get()) != 1) {
    fail("RSA key parameters");
  }
  return PublicKey(checked(fromData("RSA", builder.get())).release());
}

PublicKey
PublicKey::fromEc(KeyType curve, std::span<const std::byte> x, std::span<const std::byte> y) {
  const std::size_t size = coordinateSize(curve);
  if(x.size() != size || y.size() != size) {
    invalid("Wrong elliptic curve coordinate size");
  }
  // Uncompressed point (SEC 1): 0x04 || x || y
  std::vector<std::byte> point;
  point.reserve(1 + 2 * size);
  point.push_back(std::byte{0x04});
  point.insert(point.end(), x.begin(), x.end());
  point.insert(point.end(), y.begin(), y.end());
  ParamBuilder builder(OSSL_PARAM_BLD_new());
  if(!builder
     || OSSL_PARAM_BLD_push_utf8_string(builder.get(), OSSL_PKEY_PARAM_GROUP_NAME, groupName(curve), 0) != 1
     || OSSL_PARAM_BLD_push_octet_string(builder.get(), OSSL_PKEY_PARAM_PUB_KEY, point.data(), point.size()) != 1) {
    fail("EC key parameters");
  }
  return PublicKey(checked(fromData("EC", builder.get())).release());
}

PublicKey
PublicKey::fromEd25519(std::span<const std::byte> bytes) {
  if(bytes.size() != 32) {
    invalid("Ed25519 public key is not 32 bytes");
  }
  EVP_PKEY* key = EVP_PKEY_new_raw_public_key_ex(nullptr, "ED25519", nullptr, uchars(bytes), bytes.size());
  if(key == nullptr) {
    invalid("Invalid Ed25519 public key");
  }
  return PublicKey(key);
}

std::string
PublicKey::toPem() const {
  Bio bio = writer(false);
  if(PEM_write_bio_PUBKEY(bio.get(), handle()) != 1) {
    fail("PEM_write_bio_PUBKEY");
  }
  return text(bio.get());
}

std::vector<std::byte>
PublicKey::toDer() const {
  return publicDer(handle());
}

std::vector<std::byte>
PublicKey::rsaModulus() const {
  if(type() != KeyType::RSA) {
    invalid("Not an RSA key");
  }
  return bignumParam(handle(), OSSL_PKEY_PARAM_RSA_N, 0);
}

std::vector<std::byte>
PublicKey::rsaExponent() const {
  if(type() != KeyType::RSA) {
    invalid("Not an RSA key");
  }
  return bignumParam(handle(), OSSL_PKEY_PARAM_RSA_E, 0);
}

std::vector<std::byte>
PublicKey::ecX() const {
  return bignumParam(handle(), OSSL_PKEY_PARAM_EC_PUB_X, coordinateSize(type()));
}

std::vector<std::byte>
PublicKey::ecY() const {
  return bignumParam(handle(), OSSL_PKEY_PARAM_EC_PUB_Y, coordinateSize(type()));
}

std::vector<std::byte>
PublicKey::ed25519() const {
  if(type() != KeyType::ED25519) {
    invalid("Not an Ed25519 key");
  }
  std::vector<std::byte> bytes(32);
  std::size_t size = bytes.size();
  if(EVP_PKEY_get_raw_public_key(handle(), reinterpret_cast<unsigned char*>(bytes.data()), &size) != 1
     || size != bytes.size()) {
    fail("EVP_PKEY_get_raw_public_key");
  }
  return bytes;
}
// Public key -


// Private key +
PrivateKey::PrivateKey(EVP_PKEY* key): Key(key) {
  // Nothing to do
}

PrivateKey
PrivateKey::fromPem(std::string_view pem, std::string_view pass) {
  Bio bio = reader(pem);
  EVP_PKEY* key = PEM_read_bio_PrivateKey(bio.get(), nullptr, password, &pass);
  if(key == nullptr) {
    invalid("Invalid PEM private key or wrong password");
  }
  return PrivateKey(key);
}

PrivateKey
PrivateKey::fromDer(std::span<const std::byte> der) {
  if(der.size() > static_cast<std::size_t>(LONG_MAX)) {
    invalid("Key too large");
  }
  const unsigned char* input = uchars(der);
  EVP_PKEY* key = d2i_AutoPrivateKey(nullptr, &input, static_cast<long>(der.size()));
  if(key == nullptr || input != uchars(der) + der.size()) {
    EVP_PKEY_free(key);
    invalid("Invalid DER private key");
  }
  return PrivateKey(key);
}

PrivateKey
PrivateKey::generate(KeyType type, std::size_t bits) {
  EVP_PKEY* key = nullptr;
  switch(type) {
  case KeyType::RSA:
    if(bits < 2048) {
      throw std::invalid_argument("RSA keys of less than 2048 bits are not generated");
    }
    key = EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", bits);
    break;
  case KeyType::ED25519:
    key = EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519");
    break;
  default:
    key = EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", groupName(type));
  }
  if(key == nullptr) {
    fail("Key generation");
  }
  return PrivateKey(key);
}

PublicKey
PrivateKey::publicKey() const {
  // The DER public key has no private component
  const std::vector<std::byte> der = publicDer(handle());
  const unsigned char* input = uchars(der);
  EVP_PKEY* key = d2i_PUBKEY(nullptr, &input, static_cast<long>(der.size()));
  if(key == nullptr) {
    fail("d2i_PUBKEY");
  }
  return PublicKey(key);
}

std::string
PrivateKey::toPem() const {
  Bio bio = writer(true);
  if(PEM_write_bio_PKCS8PrivateKey(bio.get(), handle(), nullptr, nullptr, 0, nullptr, nullptr) != 1) {
    fail("PEM_write_bio_PKCS8PrivateKey");
  }
  return text(bio.get());
}
// Private key -
