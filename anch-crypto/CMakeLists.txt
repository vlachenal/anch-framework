# AnCH crypto: cryptography API (digests, MAC, AEAD, KDF, random bytes, secret keys) implemented by backends (OpenSSL
# by default), TLS API (providers chosen at run time, OpenSSL by default), UUID providers (versions 3 and 5) and base64

# OpenSSL backend and TLS provider (defaults): OpenSSL >= 3.0 is required, its headers are not included by public
# headers
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto SSL)

anch_add_library(anch-crypto
  PUBLIC_DEPS anch::utils
  PRIVATE_DEPS anch::uuid OpenSSL::Crypto OpenSSL::SSL)

# Experimental backend: historical implementations (hash functions, AES and block cipher modes, paddings) in
# anch::crypto::experimental, behind the API (never the default backend) +
set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED OFF)
if(ANCH_CRYPTO_EXPERIMENTAL)
  set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED ON)
  set(experimental_public_deps anch::crypto)
  set(experimental_public_definitions)
  set(experimental_public_options)
  if(ANCH_CPU_AES)
    list(APPEND experimental_public_definitions ANCH_CPU_AES)
    list(APPEND experimental_public_options -msse4 -maes)
  elseif(ANCH_CPU_DETECTION)
    list(APPEND experimental_public_deps anch::device)
    list(APPEND experimental_public_definitions ANCH_CPU_AES ANCH_CPU_DETECTION)
    list(APPEND experimental_public_options -msse4 -maes)
  endif()
  file(GLOB_RECURSE experimental_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/experimental/src/*.cpp)
  anch_add_library(anch-crypto-experimental
    INCLUDE_DIRS experimental/inc
    SOURCES ${experimental_sources}
    PUBLIC_DEPS ${experimental_public_deps}
    PUBLIC_DEFINITIONS ${experimental_public_definitions})
  # AES intrinsics are used in public headers
  target_compile_options(anch-crypto-experimental PUBLIC ${experimental_public_options})
endif()
set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED ${ANCH_CRYPTO_EXPERIMENTAL_ENABLED} PARENT_SCOPE)
# Experimental backend -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
