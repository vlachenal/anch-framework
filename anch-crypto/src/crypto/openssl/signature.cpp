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
#include <memory>

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>

using anch::crypto::openssl::PrivateKey;
using anch::crypto::openssl::PublicKey;
using anch::crypto::openssl::RsaPadding;
using anch::crypto::openssl::SignatureParameters;
using anch::crypto::openssl::detail::check;
using anch::crypto::openssl::detail::fail;
using anch::crypto::openssl::detail::uchars;


namespace {

  /*! Digest context */
  struct MdCtx {
    /*! Context */
    EVP_MD_CTX* ctx;

    /*! \ref MdCtx constructor */
    MdCtx(): ctx(EVP_MD_CTX_new()) {
      if(ctx == nullptr) {
	fail("EVP_MD_CTX_new");
      }
    }

    /*! \ref MdCtx destructor */
    ~MdCtx() noexcept {
      EVP_MD_CTX_free(ctx);
    }

    /*! Not copyable */
    MdCtx(const MdCtx&) = delete;

    /*! Not copyable */
    MdCtx& operator=(const MdCtx&) = delete;
  };

  /*! ECDSA signature */
  using EcdsaSig = std::unique_ptr<ECDSA_SIG, decltype([](ECDSA_SIG* sig) { ECDSA_SIG_free(sig); })>;

  /*! Data given to OpenSSL when it is empty (OpenSSL refuses null pointers) */
  const unsigned char EMPTY = 0;

  /*!
   * OpenSSL bytes of data, never null
   *
   * \param data the data
   *
   * \return the bytes
   */
  const unsigned char*
  bytesOf(std::span<const std::byte> data) {
    return data.empty() ? &EMPTY : uchars(data);
  }

  /*!
   * Set the RSA padding of a signature context
   *
   * \param ctx the key context
   * \param padding the padding
   */
  void
  setPadding(EVP_PKEY_CTX* ctx, RsaPadding padding) {
    switch(padding) {
    case RsaPadding::PKCS1:
      check(EVP_PKEY_CTX_set_rsa_padding(ctx, RSA_PKCS1_PADDING), "EVP_PKEY_CTX_set_rsa_padding");
      break;
    case RsaPadding::PSS:
      check(EVP_PKEY_CTX_set_rsa_padding(ctx, RSA_PKCS1_PSS_PADDING), "EVP_PKEY_CTX_set_rsa_padding");
      check(EVP_PKEY_CTX_set_rsa_pss_saltlen(ctx, RSA_PSS_SALTLEN_DIGEST), "EVP_PKEY_CTX_set_rsa_pss_saltlen");
      break;
    case RsaPadding::NONE:
      break;
    }
  }

  /*!
   * ECDSA signature r||s of its DER form
   *
   * \param der the DER signature
   * \param size the size of a coordinate
   *
   * \return the signature r||s
   */
  std::vector<std::byte>
  rawOf(std::span<const std::byte> der, std::size_t size) {
    const unsigned char* input = uchars(der);
    EcdsaSig sig(d2i_ECDSA_SIG(nullptr, &input, static_cast<long>(der.size())));
    if(!sig) {
      fail("d2i_ECDSA_SIG");
    }
    const BIGNUM* r = nullptr;
    const BIGNUM* s = nullptr;
    ECDSA_SIG_get0(sig.get(), &r, &s);
    std::vector<std::byte> raw(2 * size);
    unsigned char* output = reinterpret_cast<unsigned char*>(raw.data());
    if(BN_bn2binpad(r, output, static_cast<int>(size)) < 0
       || BN_bn2binpad(s, output + size, static_cast<int>(size)) < 0) {
      fail("BN_bn2binpad");
    }
    return raw;
  }

  /*!
   * DER form of an ECDSA signature r||s
   *
   * \param raw the signature r||s (2 coordinates)
   * \param size the size of a coordinate
   *
   * \return the DER signature
   */
  std::vector<std::byte>
  derOf(std::span<const std::byte> raw, std::size_t size) {
    EcdsaSig sig(ECDSA_SIG_new());
    BIGNUM* r = BN_bin2bn(uchars(raw), static_cast<int>(size), nullptr);
    BIGNUM* s = BN_bin2bn(uchars(raw.subspan(size)), static_cast<int>(size), nullptr);
    if(!sig || r == nullptr || s == nullptr || ECDSA_SIG_set0(sig.get(), r, s) != 1) {
      BN_free(r);
      BN_free(s);
      fail("ECDSA_SIG_set0");
    }
    int length = i2d_ECDSA_SIG(sig.get(), nullptr);
    if(length <= 0) {
      fail("i2d_ECDSA_SIG");
    }
    std::vector<std::byte> der(static_cast<std::size_t>(length));
    unsigned char* output = reinterpret_cast<unsigned char*>(der.data());
    if(i2d_ECDSA_SIG(sig.get(), &output) != length) {
      fail("i2d_ECDSA_SIG");
    }
    return der;
  }

}


std::vector<std::byte>
anch::crypto::openssl::sign(const PrivateKey& key,
			    const SignatureParameters& parameters,
			    std::span<const std::byte> data) {
  MdCtx md;
  EVP_PKEY_CTX* ctx = nullptr;
  check(EVP_DigestSignInit_ex(md.ctx, &ctx, parameters.digest, nullptr, nullptr, key.handle(), nullptr),
	"EVP_DigestSignInit_ex");
  setPadding(ctx, parameters.padding);
  std::size_t size = 0;
  check(EVP_DigestSign(md.ctx, nullptr, &size, bytesOf(data), data.size()), "EVP_DigestSign");
  std::vector<std::byte> signature(size);
  check(EVP_DigestSign(md.ctx, reinterpret_cast<unsigned char*>(signature.data()), &size, bytesOf(data), data.size()),
	"EVP_DigestSign");
  signature.resize(size);
  if(parameters.ecSize != 0) {
    return rawOf(signature, parameters.ecSize);
  }
  return signature;
}

bool
anch::crypto::openssl::verify(const PublicKey& key,
			      const SignatureParameters& parameters,
			      std::span<const std::byte> data,
			      std::span<const std::byte> signature) {
  std::vector<std::byte> der;
  if(parameters.ecSize != 0) {
    if(signature.size() != 2 * parameters.ecSize || parameters.ecSize > static_cast<std::size_t>(INT_MAX)) {
      return false;
    }
    der = derOf(signature, parameters.ecSize);
    signature = der;
  }
  MdCtx md;
  EVP_PKEY_CTX* ctx = nullptr;
  check(EVP_DigestVerifyInit_ex(md.ctx, &ctx, parameters.digest, nullptr, nullptr, key.handle(), nullptr),
	"EVP_DigestVerifyInit_ex");
  setPadding(ctx, parameters.padding);
  if(EVP_DigestVerify(md.ctx, bytesOf(signature), signature.size(), bytesOf(data), data.size()) != 1) {
    // Wrong (0) or malformed (< 0) signature
    ERR_clear_error();
    return false;
  }
  return true;
}
