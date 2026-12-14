# AnCH JSON Web Tokens: JWT (RFC 7519) reading, verification and signing (JWS compact serialization, RFC 7515),
# JWK and JWK sets (RFC 7517)
anch_add_library(anch-json-jwt
  PUBLIC_DEPS anch::json anch::crypto)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
