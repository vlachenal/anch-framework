set_property(DIRECTORY PROPERTY LABELS jwt)

anch_add_executable(anch-json-jwt-test SOURCES testJwt.cpp LIBS anch::json-jwt anch::ut)
foreach(test IN ITEMS algorithms rfc7515 openssl-tokens round-trip refused dates issuer-audience keys jwks)
  add_test(NAME anch-jwt-${test} COMMAND anch-json-jwt-test -t ${test})
endforeach()
