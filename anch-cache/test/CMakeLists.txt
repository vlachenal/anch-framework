set_property(DIRECTORY PROPERTY LABELS cache)

anch_add_executable(anch-cache-local-test SOURCES testLocalCache.cpp LIBS anch::cache anch::ut)
foreach(test IN ITEMS basic put-if-absent lru weight expire-after-write expire-after-access listener stats get-or-load
    single-flight invalidated-load segments concurrent)
  add_test(NAME anch-cache-local-${test} COMMAND anch-cache-local-test -t local-${test})
endforeach()

anch_add_executable(anch-cache-remote-test SOURCES testRemoteCache.cpp LIBS anch::cache anch::ut)
foreach(test IN ITEMS basic keys ttl put-if-absent invalid-value failures get-or-load factory)
  add_test(NAME anch-cache-remote-${test} COMMAND anch-cache-remote-test -t remote-${test})
endforeach()

# memcached driver: protocol without server ; integration tests registered when ANCH_TEST_MEMCACHED_SERVERS (two
# servers, CMake or environment variable) is set at configuration time, authentication tests when
# ANCH_TEST_MEMCACHED_AUTH_SERVER is set (memcached -Y, user anch / anch), TLS tests when
# ANCH_TEST_MEMCACHED_TLS_SERVER is set (memcached -Z, certificates of cmake/tls-certificates.sh in
# ANCH_TEST_MEMCACHED_TLS_DIR, /etc/memcached/tls by default) +
if(ANCH_CACHE_MEMCACHED)
  anch_add_executable(anch-cache-memcached-protocol-test SOURCES testMemcachedProtocol.cpp
    LIBS anch::cache-memcached anch::ut)
  foreach(test IN ITEMS replies fragmented invalid ring keys commands)
    add_test(NAME anch-cache-memcached-${test} COMMAND anch-cache-memcached-protocol-test -t memcached-${test})
  endforeach()

  foreach(variable IN ITEMS SERVERS AUTH_SERVER TLS_SERVER TLS_DIR)
    if(NOT ANCH_TEST_MEMCACHED_${variable})
      set(ANCH_TEST_MEMCACHED_${variable} "$ENV{ANCH_TEST_MEMCACHED_${variable}}")
    endif()
  endforeach()
  if(NOT ANCH_TEST_MEMCACHED_TLS_DIR)
    set(ANCH_TEST_MEMCACHED_TLS_DIR /etc/memcached/tls)
  endif()
  if(ANCH_TEST_MEMCACHED_SERVERS)
    anch_add_executable(anch-cache-memcached-test SOURCES testMemcached.cpp LIBS anch::cache anch::ut)
    set(memcached_tests basic ttl get-all binary keys servers unavailable concurrent tls-configuration)
    if(ANCH_TEST_MEMCACHED_AUTH_SERVER)
      list(APPEND memcached_tests auth)
    endif()
    if(ANCH_TEST_MEMCACHED_TLS_SERVER)
      list(APPEND memcached_tests tls)
    endif()
    foreach(test IN LISTS memcached_tests)
      add_test(NAME anch-cache-memcached-server-${test} COMMAND anch-cache-memcached-test -t memcached-${test})
      set_tests_properties(anch-cache-memcached-server-${test} PROPERTIES
	LABELS "cache;memcached"
	ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-cache-memcached>;ANCH_TEST_MEMCACHED_SERVERS=${ANCH_TEST_MEMCACHED_SERVERS};ANCH_TEST_MEMCACHED_AUTH_SERVER=${ANCH_TEST_MEMCACHED_AUTH_SERVER};ANCH_TEST_MEMCACHED_TLS_SERVER=${ANCH_TEST_MEMCACHED_TLS_SERVER};ANCH_TEST_MEMCACHED_TLS_DIR=${ANCH_TEST_MEMCACHED_TLS_DIR}")
    endforeach()
  endif()
endif()
# memcached driver -
