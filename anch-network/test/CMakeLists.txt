set_property(DIRECTORY PROPERTY LABELS network)

anch_add_executable(anch-network-test SOURCES testNetwork.cpp LIBS anch::network anch::ut)

add_test(NAME anch-network-tcp-echo COMMAND anch-network-test -t tcp-echo)
add_test(NAME anch-network-tcp-large COMMAND anch-network-test -t tcp-large)
add_test(NAME anch-network-tcp-eof COMMAND anch-network-test -t tcp-eof)
add_test(NAME anch-network-tcp-ipv6 COMMAND anch-network-test -t tcp-ipv6)
add_test(NAME anch-network-tcp-refused COMMAND anch-network-test -t tcp-refused)
add_test(NAME anch-network-tcp-connect-timeout COMMAND anch-network-test -t tcp-connect-timeout)
add_test(NAME anch-network-tcp-receive-timeout COMMAND anch-network-test -t tcp-receive-timeout)
add_test(NAME anch-network-socket-ownership COMMAND anch-network-test -t socket-ownership)
add_test(NAME anch-network-udp COMMAND anch-network-test -t udp)
add_test(NAME anch-network-udp-truncated COMMAND anch-network-test -t udp-truncated)
add_test(NAME anch-network-tls-parameters COMMAND anch-network-test -t tls-parameters)

# TLS: certificates created in the test directory by cmake/tls-certificates.sh (fixture, needs the openssl command) +
find_program(ANCH_OPENSSL_COMMAND openssl)
if(ANCH_OPENSSL_COMMAND)
  anch_add_executable(anch-network-tls-test SOURCES testTls.cpp LIBS anch::network anch::ut)
  add_test(NAME anch-network-tls-certificates
    COMMAND sh ${PROJECT_SOURCE_DIR}/cmake/tls-certificates.sh ${CMAKE_CURRENT_BINARY_DIR}/tls)
  set_tests_properties(anch-network-tls-certificates PROPERTIES FIXTURES_SETUP network-tls)
  set(tls_tests echo large eof truncated receive-timeout unknown-authority host-name mutual
    server-context not-tls version alpn threads provider)
  foreach(test IN LISTS tls_tests)
    add_test(NAME anch-network-tls-${test} COMMAND anch-network-tls-test -t tls-${test})
    set_tests_properties(anch-network-tls-${test} PROPERTIES FIXTURES_REQUIRED network-tls)
  endforeach()
else()
  message(STATUS "openssl command not found: anch-network TLS tests are not built")
endif()
# TLS -
