# AnCH cache: common cache API, local cache (header only), distributed caches over stores (values serialized by
# anch-codec) and their drivers (see anch-cache.todo)
anch_add_library(anch-cache
  SOURCES src/cache/store.cpp src/cache/storeFactory.cpp
  PUBLIC_DEPS anch::codec anch::conf Threads::Threads
  PRIVATE_DEPS anch::log ${CMAKE_DL_LIBS})

# memcached driver (meta protocol over anch-network: TCP and TLS, without external dependency), loaded by
# StoreFactory (libanch-cache-memcached.so) +
if(ANCH_CACHE_MEMCACHED)
  anch_add_library(anch-cache-memcached
    INCLUDE_DIRS memcached/inc
    SOURCES memcached/src/cache/memcached.cpp memcached/src/cache/memcachedProtocol.cpp
    PUBLIC_DEPS anch::cache
    PRIVATE_DEPS anch::network anch::crypto anch::log)
endif()
# memcached driver -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
