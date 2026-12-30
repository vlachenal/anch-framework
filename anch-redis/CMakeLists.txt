# Internal Redis client of the Redis drivers (anch-msg-redis, anch-cache-redis): anch-network connections (TCP and
# TLS), hiredis commands formatting and replies parsing. Object library compiled in each driver: neither installed nor
# exported. ANCH_REDIS_CLIENT_ENABLED is set when hiredis is found.
set(ANCH_REDIS_CLIENT_ENABLED OFF)
if((ANCH_BUILD_MSG AND ANCH_MSG_REDIS) OR (ANCH_BUILD_CACHE AND ANCH_CACHE_REDIS))
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_search_module(Hiredis QUIET IMPORTED_TARGET GLOBAL hiredis)
  endif()
  if(TARGET PkgConfig::Hiredis)
    set(ANCH_REDIS_CLIENT_ENABLED ON)
    add_library(anch-redis-client OBJECT src/redis/client.cpp)
    anch_target_build_options(anch-redis-client)
    set_target_properties(anch-redis-client PROPERTIES
      POSITION_INDEPENDENT_CODE ON
      CXX_VISIBILITY_PRESET hidden)
    target_include_directories(anch-redis-client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/internal-inc)
    target_link_libraries(anch-redis-client PRIVATE anch::network anch::crypto anch::log PkgConfig::Hiredis)
  else()
    message(STATUS "hiredis not found: Redis drivers (anch-msg-redis, anch-cache-redis) are not built")
  endif()
endif()
set(ANCH_REDIS_CLIENT_ENABLED ${ANCH_REDIS_CLIENT_ENABLED} PARENT_SCOPE)
