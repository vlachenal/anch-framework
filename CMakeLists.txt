cmake_minimum_required(VERSION 3.25)

# Project anch framework
# ANother C++ Hack
# Build every AnCH Framework components
project(anch-framework
  VERSION 0.5.0
  DESCRIPTION "AnCH Framework - Another C++ Hack"
  HOMEPAGE_URL "https://vlachenal.github.io/anch-framework/"
  LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(AnchHelpers)

# Check compiler +
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13.0)
  message(FATAL_ERROR "GCC ${CMAKE_CXX_COMPILER_VERSION} < 13.0. AnCH Framework is based on C++23 standard.")
endif()
# Check compiler -

# Options +
# Build
option(BUILD_SHARED_LIBS "Build shared libraries (static libraries otherwise)" ON)
option(ANCH_BUILD_TESTS "Build AnCH unit tests" ${PROJECT_IS_TOP_LEVEL})
option(ANCH_BUILD_EXAMPLES "Build (and test) documentation examples (<module>/examples, included with \\snippet)" ${ANCH_BUILD_TESTS})
option(ANCH_WARNINGS_AS_ERRORS "Treat compilation warnings as errors" ON)
option(ANCH_HARDENING "Enable hardening compilation and link options" ON)
set(ANCH_OPTIMIZATION_LEVEL 3 CACHE STRING "Optimization level of Release builds (-O<level>), instead of CMake default")
set_property(CACHE ANCH_OPTIMIZATION_LEVEL PROPERTY STRINGS 1 2 3)
option(ANCH_NATIVE_ARCH "Optimize for the build machine (-march=native): binaries may not run on other CPUs" OFF)
option(ANCH_BUILD_FUZZ "Build libFuzzer targets (Clang, see fuzz preset)" OFF)
option(ANCH_BUILD_BENCH "Build micro-benchmarks (bench/, see bench preset)" OFF)
option(ANCH_INSTALL_RPATH "Relative RPATH on installed binaries: libraries find their dependencies and SQL drivers next to them" ON)

# Optional modules
option(ANCH_BUILD_CSV "Build anch-csv" ON)
option(ANCH_BUILD_XML "Build anch-xml" ON)
option(ANCH_BUILD_XSD "Build anch-xsd (XML schemas: generation, reading, validation; needs anch-xml)" ON)
option(ANCH_BUILD_YAML "Build anch-yaml (needed by anch-conf and anch-oas to read YAML files)" ON)
option(ANCH_BUILD_SQL "Build anch-sql" ON)
option(ANCH_BUILD_REST "Build anch-rest" ON)
option(ANCH_BUILD_MSG "Build anch-msg (messaging API, memory provider)" ON)
option(ANCH_BUILD_CACHE "Build anch-cache (cache API, local cache, distributed caches)" ON)
option(ANCH_BUILD_APP "Build anch-app" OFF)
option(ANCH_BUILD_OAS "Build anch-oas (OpenAPI models generator, JSON values and HTTP responses validator)" ON)

# Features
option(ANCH_UUID "AnCH UUID support in formats (anch-json, anch-csv, anch-sql)" ON)
option(ANCH_DATE "AnCH date support in anch-json (RFC 3339 date-time and full-date)" ON)
option(ANCH_JSON_UTILS "Build anch-json utilities (JSON formatter)" ON)
option(ANCH_JSON_JWT "Build anch-json-jwt (JSON Web Tokens: reading, verification and signing ; needs anch-crypto)" ON)
option(ANCH_CPU_AES "Activate native AES support (anch-crypto experimental backend)" OFF)
option(ANCH_CPU_DETECTION "Activate CPU features detection (AES-NI of the anch-crypto experimental backend)" ON)
option(ANCH_CRYPTO_EXPERIMENTAL "Build anch-crypto experimental backend (historical implementations, not audited ; ON in debug presets)" OFF)
option(ANCH_LOG_LOGSTASH "Build anch-log Logstash module (direct TCP or TLS connection, needs anch-network)" ON)
option(ANCH_SQL_MYSQL "AnCH MySQL support" ON)
option(ANCH_SQL_POSTGRESQL "AnCH PostgreSQL support" ON)
option(ANCH_SQL_SQLITE3 "AnCH SQLite3 support" ON)
option(ANCH_CODEC_JSON "Build anch-codec JSON plugin (anch-codec-json, needed by anch-rest)" ON)
option(ANCH_CODEC_CSV "Build anch-codec CSV plugin (anch-codec-csv, needs anch-csv)" ON)
option(ANCH_CODEC_XML "Build anch-codec XML plugin (anch-codec-xml, needs anch-xml)" ON)
option(ANCH_CODEC_PROTOBUF "Build anch-codec Protocol Buffers plugin (disabled when Protobuf is not found)" ON)
option(ANCH_CODEC_THRIFT "Build anch-codec Apache Thrift plugin (disabled when Thrift or Boost is not found)" ON)
option(ANCH_MSG_RABBITMQ "Build anch-msg RabbitMQ driver (disabled when librabbitmq-c >= 0.14 is not found)" ON)
option(ANCH_MSG_STOMP "Build anch-msg STOMP driver (RabbitMQ, ActiveMQ, Artemis)" ON)
option(ANCH_MSG_KAFKA "Build anch-msg Kafka driver (disabled when librdkafka is not found)" ON)
option(ANCH_MSG_REDIS "Build anch-msg Redis streams driver (disabled when hiredis is not found)" ON)
option(ANCH_CACHE_MEMCACHED "Build anch-cache memcached driver" ON)
option(ANCH_CACHE_REDIS "Build anch-cache Redis driver (disabled when hiredis is not found)" ON)
option(ANCH_REST_SERVER_LIB "Build anch-rest server library" ON)
option(ANCH_REST_CLIENT_LIB "Build anch-rest client library" ON)
option(ANCH_REST_CURL "Build anch-rest libcurl transport (disabled when libcurl is not found)" ON)
option(ANCH_REST_NGINX "Build anch-rest nginx applications bridge" ON)
option(ANCH_REST_THRIFT "Build anch-rest Apache Thrift RPC (disabled when anch-codec-thrift is not built)" ON)
option(ANCH_REST_PROTOBUF "Build anch-rest Protocol Buffers RPC: Connect, gRPC-Web (disabled when anch-codec-protobuf is not built)" ON)
option(ANCH_REST_GRPC "Build anch-rest gRPC server (disabled when gRPC or anch-rest-protobuf is not found)" ON)
set(ANCH_LOG_MIN_LEVEL TRACE CACHE STRING "anch-log compile-time level: messages in lower levels are removed")
set_property(CACHE ANCH_LOG_MIN_LEVEL PROPERTY STRINGS TRACE DEBUG INFO WARN ERROR FATAL)
# Options -

# Global settings +
# Default to optimized build for single configuration generators
get_property(multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT multi_config AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release RelWithDebInfo MinSizeRel)
endif()

if(NOT ANCH_OPTIMIZATION_LEVEL MATCHES "^[123]$")
  message(FATAL_ERROR "ANCH_OPTIMIZATION_LEVEL must be 1, 2 or 3 (found '${ANCH_OPTIMIZATION_LEVEL}')")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/lib)

if(WIN32)
  set(ANCH_PLATFORM_DEFINITION ANCH_WINDOWS)
else()
  set(ANCH_PLATFORM_DEFINITION ANCH_POSIX)
endif()

find_package(Threads REQUIRED)

if(ANCH_BUILD_TESTS OR ANCH_BUILD_EXAMPLES)
  enable_testing()
endif()
# Global settings -

# Modules (in dependency order) +
add_subdirectory(anch-utils)
add_subdirectory(anch-cli)
add_subdirectory(anch-events)
add_subdirectory(anch-cutils)
add_subdirectory(anch-uuid)
add_subdirectory(anch-device)
# anch-crypto (cryptography and TLS APIs, OpenSSL >= 3.0) and its experimental backend actually built (set by
# anch-crypto)
set(ANCH_CRYPTO_EXPERIMENTAL_ENABLED OFF)
add_subdirectory(anch-crypto)
add_subdirectory(anch-network)
add_subdirectory(anch-ut)
add_subdirectory(anch-date)
add_subdirectory(anch-ini)
add_subdirectory(anch-val)
add_subdirectory(anch-json)
if(ANCH_BUILD_CSV)
  add_subdirectory(anch-csv)
endif()
# Internal code generation helpers of anch-oas and anch-xsd
add_subdirectory(anch-codegen)
if(ANCH_BUILD_XML)
  add_subdirectory(anch-xml)
endif()
if(ANCH_BUILD_YAML)
  add_subdirectory(anch-yaml)
endif()
add_subdirectory(anch-conf)
add_subdirectory(anch-log)
if(ANCH_BUILD_SQL)
  add_subdirectory(anch-sql)
endif()
# Codecs (anch-rest, anch-msg, anch-cache) and their format plugins actually built (set by anch-codec)
set(ANCH_CODEC_JSON_ENABLED OFF)
set(ANCH_CODEC_CSV_ENABLED OFF)
set(ANCH_CODEC_XML_ENABLED OFF)
set(ANCH_CODEC_PROTOBUF_ENABLED OFF)
set(ANCH_CODEC_THRIFT_ENABLED OFF)
if(ANCH_BUILD_REST)
  if(NOT ANCH_CODEC_JSON)
    message(FATAL_ERROR "anch-rest needs anch-codec-json: set ANCH_CODEC_JSON or disable ANCH_BUILD_REST")
  endif()
endif()
if(ANCH_BUILD_REST OR ANCH_BUILD_MSG OR ANCH_BUILD_CACHE)
  add_subdirectory(anch-codec)
endif()
# Internal Redis client of the Redis drivers (set ANCH_REDIS_CLIENT_ENABLED)
add_subdirectory(anch-redis)
set(ANCH_MSG_RABBITMQ_ENABLED OFF)
set(ANCH_MSG_KAFKA_ENABLED OFF)
set(ANCH_MSG_REDIS_ENABLED OFF)
set(ANCH_CACHE_REDIS_ENABLED OFF)
if(ANCH_BUILD_MSG)
  add_subdirectory(anch-msg)
endif()
if(ANCH_BUILD_CACHE)
  add_subdirectory(anch-cache)
endif()
# Optional anch-rest libraries actually built (set by anch-rest)
set(ANCH_REST_CURL_ENABLED OFF)
set(ANCH_REST_JWT_ENABLED OFF)
set(ANCH_REST_PROTOBUF_ENABLED OFF)
set(ANCH_REST_GRPC_ENABLED OFF)
set(ANCH_REST_THRIFT_ENABLED OFF)
if(ANCH_BUILD_REST)
  add_subdirectory(anch-rest)
endif()
if(ANCH_BUILD_APP)
  add_subdirectory(anch-app)
endif()
if(ANCH_BUILD_OAS)
  add_subdirectory(anch-oas)
endif()
if(ANCH_BUILD_FUZZ)
  add_subdirectory(fuzz)
endif()
if(ANCH_BUILD_BENCH)
  add_subdirectory(bench)
endif()
# Modules -

# Package export +
include(CMakePackageConfigHelpers)
set(ANCH_CMAKE_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/Anch)

install(EXPORT AnchTargets
  NAMESPACE anch::
  DESTINATION ${ANCH_CMAKE_INSTALL_DIR})

configure_package_config_file(cmake/AnchConfig.cmake.in
  ${PROJECT_BINARY_DIR}/AnchConfig.cmake
  INSTALL_DESTINATION ${ANCH_CMAKE_INSTALL_DIR})
write_basic_package_version_file(${PROJECT_BINARY_DIR}/AnchConfigVersion.cmake
  COMPATIBILITY SameMinorVersion)

install(FILES
  ${PROJECT_BINARY_DIR}/AnchConfig.cmake
  ${PROJECT_BINARY_DIR}/AnchConfigVersion.cmake
  DESTINATION ${ANCH_CMAKE_INSTALL_DIR})
# Package export -
