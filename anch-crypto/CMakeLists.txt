# AnCH crypto: cryptography API (digests, MAC, AEAD, KDF, random bytes, secret keys) implemented by backends (OpenSSL
# by default), and the historical implementations (hash, HMAC, base64, AES and block cipher modes)
set(crypto_public_deps anch::utils)
set(crypto_public_definitions)
set(crypto_public_options)
if(ANCH_CPU_AES)
  list(APPEND crypto_public_definitions ANCH_CPU_AES)
  list(APPEND crypto_public_options -msse4 -maes)
elseif(ANCH_CPU_DETECTION)
  list(APPEND crypto_public_deps anch::device)
  list(APPEND crypto_public_definitions ANCH_CPU_AES ANCH_CPU_DETECTION)
  list(APPEND crypto_public_options -msse4 -maes)
endif()

# OpenSSL backend (default backend of the API): OpenSSL >= 3.0 is required, its headers are not included by public
# headers
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)

anch_add_library(anch-crypto
  PUBLIC_DEPS ${crypto_public_deps}
  PRIVATE_DEPS anch::uuid OpenSSL::Crypto
  PUBLIC_DEFINITIONS ${crypto_public_definitions})
# AES intrinsics are used in public headers
target_compile_options(anch-crypto PUBLIC ${crypto_public_options})

# Experimental backend: historical implementations behind the API (never the default backend) +
set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED OFF)
if(ANCH_CRYPTO_EXPERIMENTAL)
  set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED ON)
  anch_add_library(anch-crypto-experimental
    INCLUDE_DIRS experimental/inc
    SOURCES experimental/src/crypto/experimental.cpp
    PUBLIC_DEPS anch::crypto)
endif()
set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED ${ANCH_CRYPTO_EXPERIMENTAL_ENABLED} PARENT_SCOPE)
# Experimental backend -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
