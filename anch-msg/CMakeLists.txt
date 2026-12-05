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
    pkg_search_module(RabbitMQ QUIET IMPORTED_TARGET librabbitmq)
  endif()
  if(TARGET PkgConfig::RabbitMQ)
    set(ANCH_MSG_RABBITMQ_ENABLED ON)
    anch_add_library(anch-msg-rabbitmq
      INCLUDE_DIRS rabbitmq/inc
      SOURCES rabbitmq/src/msg/rabbitmq.cpp
      PUBLIC_DEPS anch::msg
      PRIVATE_DEPS anch::log PkgConfig::RabbitMQ)
  else()
    message(STATUS "librabbitmq-c not found: anch-msg-rabbitmq is not built")
  endif()
endif()
set(ANCH_MSG_RABBITMQ_ENABLED ${ANCH_MSG_RABBITMQ_ENABLED} PARENT_SCOPE)
# RabbitMQ driver -

# STOMP driver (anch-network, without external dependency), loaded by ConnectionFactory (libanch-msg-stomp.so) +
if(ANCH_MSG_STOMP)
  anch_add_library(anch-msg-stomp
    INCLUDE_DIRS stomp/inc
    SOURCES stomp/src/msg/stomp.cpp stomp/src/msg/stompFrame.cpp
    PUBLIC_DEPS anch::msg
    PRIVATE_DEPS anch::network)
endif()
# STOMP driver -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
