# AnCH messaging: JMS-like messaging API (queues, topics, acknowledgements, listeners) with interchangeable providers
# (in-process memory provider in the library ; network providers as drivers, see anch-msg.todo)
anch_add_library(anch-msg
  PUBLIC_DEPS anch::codec anch::conf anch::events anch::uuid anch::date Threads::Threads
  PRIVATE_DEPS anch::log ${CMAKE_DL_LIBS})

# RabbitMQ driver (librabbitmq-c), loaded by ConnectionFactory (libanch-msg-rabbitmq.so) or linked +
set(ANCH_MSG_RABBITMQ_ENABLED OFF)
if(ANCH_MSG_RABBITMQ)
  # pkg-config: the CMake package of some distributions references a static library which is not installed
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    # 0.14: first version which gives access to the trusted authorities of the system (TLS)
    pkg_search_module(RabbitMQ QUIET IMPORTED_TARGET librabbitmq>=0.14)
  endif()
  if(TARGET PkgConfig::RabbitMQ)
    set(ANCH_MSG_RABBITMQ_ENABLED ON)
    anch_add_library(anch-msg-rabbitmq
      INCLUDE_DIRS rabbitmq/inc
      SOURCES rabbitmq/src/msg/rabbitmq.cpp rabbitmq/src/msg/rabbitmq/channel.cpp
      PUBLIC_DEPS anch::msg
      PRIVATE_DEPS anch::log anch::network PkgConfig::RabbitMQ)
  else()
    message(STATUS "librabbitmq-c >= 0.14 not found: anch-msg-rabbitmq is not built")
  endif()
endif()
set(ANCH_MSG_RABBITMQ_ENABLED ${ANCH_MSG_RABBITMQ_ENABLED} PARENT_SCOPE)
# RabbitMQ driver -

# STOMP driver (anch-network: TCP and TLS, without external dependency), loaded by ConnectionFactory
# (libanch-msg-stomp.so) +
if(ANCH_MSG_STOMP)
  anch_add_library(anch-msg-stomp
    INCLUDE_DIRS stomp/inc
    SOURCES stomp/src/msg/stomp.cpp stomp/src/msg/stomp/settings.cpp stomp/src/msg/stomp/link.cpp stomp/src/msg/stomp/receiver.cpp stomp/src/msg/stompFrame.cpp
    PUBLIC_DEPS anch::msg
    PRIVATE_DEPS anch::network anch::log)
endif()
# STOMP driver -

# Kafka driver (librdkafka), loaded by ConnectionFactory (libanch-msg-kafka.so) or linked ; share groups (KIP-932)
# when librdkafka has the share consumer +
set(ANCH_MSG_KAFKA_ENABLED OFF)
set(ANCH_MSG_KAFKA_SHARE_ENABLED OFF)
if(ANCH_MSG_KAFKA)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_search_module(RdKafka QUIET IMPORTED_TARGET rdkafka)
  endif()
  if(TARGET PkgConfig::RdKafka)
    set(ANCH_MSG_KAFKA_ENABLED ON)
    anch_add_library(anch-msg-kafka
      INCLUDE_DIRS kafka/inc
      SOURCES kafka/src/msg/kafka.cpp kafka/src/msg/kafka/settings.cpp kafka/src/msg/kafka/core.cpp kafka/src/msg/kafka/groupReceiver.cpp kafka/src/msg/kafka/shareReceiver.cpp
      PUBLIC_DEPS anch::msg
      PRIVATE_DEPS anch::log PkgConfig::RdKafka)
    include(CheckSymbolExists)
    set(CMAKE_REQUIRED_INCLUDES ${RdKafka_INCLUDE_DIRS})
    set(CMAKE_REQUIRED_LIBRARIES PkgConfig::RdKafka)
    check_symbol_exists(rd_kafka_share_consumer_new "librdkafka/rdkafka.h" ANCH_MSG_KAFKA_SHARE_FOUND)
    unset(CMAKE_REQUIRED_INCLUDES)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(ANCH_MSG_KAFKA_SHARE_FOUND)
      set(ANCH_MSG_KAFKA_SHARE_ENABLED ON)
      target_compile_definitions(anch-msg-kafka PRIVATE ANCH_MSG_KAFKA_SHARE)
    else()
      message(STATUS "librdkafka without share consumer: anch-msg-kafka is built without share groups")
    endif()
  else()
    message(STATUS "librdkafka not found: anch-msg-kafka is not built")
  endif()
endif()
set(ANCH_MSG_KAFKA_ENABLED ${ANCH_MSG_KAFKA_ENABLED} PARENT_SCOPE)
# Kafka driver -

# Redis streams driver (anch-network: TCP and TLS ; hiredis: commands and replies), loaded by ConnectionFactory
# (libanch-msg-redis.so) or linked +
# (connections of the internal Redis client, anch-redis)
set(ANCH_MSG_REDIS_ENABLED OFF)
if(ANCH_MSG_REDIS AND ANCH_REDIS_CLIENT_ENABLED)
  set(ANCH_MSG_REDIS_ENABLED ON)
  anch_add_library(anch-msg-redis
    INCLUDE_DIRS redis/inc
    SOURCES redis/src/msg/redis.cpp redis/src/msg/redis/receiver.cpp $<TARGET_OBJECTS:anch-redis-client>
    PUBLIC_DEPS anch::msg
    PRIVATE_DEPS anch::log anch::network anch::crypto PkgConfig::Hiredis)
  target_include_directories(anch-msg-redis PRIVATE ${PROJECT_SOURCE_DIR}/anch-redis/internal-inc)
endif()
set(ANCH_MSG_REDIS_ENABLED ${ANCH_MSG_REDIS_ENABLED} PARENT_SCOPE)
# Redis streams driver -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
