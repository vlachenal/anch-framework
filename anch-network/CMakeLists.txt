# AnCH network: sockets, TCP streams, TLS connections (TLS API of anch-crypto) and UDP datagrams
anch_add_library(anch-network
  PUBLIC_DEPS anch::cutils anch::crypto)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
