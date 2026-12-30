set_property(DIRECTORY PROPERTY LABELS msg)

anch_copy_test_files(msg.ini)

anch_add_executable(anch-msg-memory-test SOURCES testMemory.cpp LIBS anch::msg anch::ut)

add_test(NAME msg-message-codec COMMAND anch-msg-memory-test -t msg-message-codec)
add_test(NAME msg-queue COMMAND anch-msg-memory-test -t msg-queue)
add_test(NAME msg-queue-competing COMMAND anch-msg-memory-test -t msg-queue-competing)
add_test(NAME msg-receive-timeout COMMAND anch-msg-memory-test -t msg-receive-timeout)
add_test(NAME msg-topic-temporary COMMAND anch-msg-memory-test -t msg-topic-temporary)
add_test(NAME msg-topic-durable COMMAND anch-msg-memory-test -t msg-topic-durable)
add_test(NAME msg-topic-shared COMMAND anch-msg-memory-test -t msg-topic-shared)
add_test(NAME msg-client-acknowledge COMMAND anch-msg-memory-test -t msg-client-acknowledge)
add_test(NAME msg-reject COMMAND anch-msg-memory-test -t msg-reject)
add_test(NAME msg-priority COMMAND anch-msg-memory-test -t msg-priority)
add_test(NAME msg-expiration-delay COMMAND anch-msg-memory-test -t msg-expiration-delay)
add_test(NAME msg-capabilities COMMAND anch-msg-memory-test -t msg-capabilities)
add_test(NAME msg-listener COMMAND anch-msg-memory-test -t msg-listener)
add_test(NAME msg-listener-retry COMMAND anch-msg-memory-test -t msg-listener-retry)
add_test(NAME msg-listener-dead-letter COMMAND anch-msg-memory-test -t msg-listener-dead-letter)

anch_add_executable(anch-msg-factory-test SOURCES testFactory.cpp LIBS anch::msg anch::ini anch::ut)
add_test(NAME msg-factory-memory COMMAND anch-msg-factory-test -t msg-factory-memory)
add_test(NAME msg-factory-dotted-parameters COMMAND anch-msg-factory-test -t msg-factory-dotted-parameters)
add_test(NAME msg-factory-registered-driver COMMAND anch-msg-factory-test -t msg-factory-registered-driver)
add_test(NAME msg-factory-library COMMAND anch-msg-factory-test -t msg-factory-library)

# anch-events adapter +
anch_add_executable(anch-msg-events-test SOURCES testEvents.cpp LIBS anch::msg anch::ut)
foreach(test IN ITEMS bus-to-observable observable-to-bus loop invalid-body send-error threads)
  add_test(NAME msg-events-${test} COMMAND anch-msg-events-test -t msg-events-${test})
endforeach()
# anch-events adapter -

# RabbitMQ driver: needs a running broker (ANCH_TEST_RABBITMQ_URL, amqp://guest:guest@localhost:5672/ by default) ;
# TLS tests need its TLS listener (.github/scripts/rabbitmq-tls.sh) +
if(ANCH_MSG_RABBITMQ_ENABLED)
  # The driver is loaded with dlopen by the connections factory
  anch_add_executable(anch-msg-rabbitmq-test SOURCES testRabbitMQ.cpp LIBS anch::msg anch::ut)
  add_dependencies(anch-msg-rabbitmq-test anch-msg-rabbitmq)
  set(rabbitmq_tests connect queue competing topic shared acknowledge priority-expiration transaction listener
    tls-authority tls-hostname tls-client-certificate tls-configuration)
  foreach(test IN LISTS rabbitmq_tests)
    add_test(NAME msg-rabbitmq-${test} COMMAND anch-msg-rabbitmq-test -t msg-rabbitmq-${test})
    set_tests_properties(msg-rabbitmq-${test} PROPERTIES
      LABELS "msg;rabbitmq"
      ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-msg-rabbitmq>")
  endforeach()
endif()
# RabbitMQ driver -

# STOMP driver: frames without broker ; integration tests with RabbitMQ (plugin rabbitmq_stomp,
# ANCH_TEST_STOMP_URL at test time, stomp://guest:guest@localhost:61613/ by default ; TLS listener on port 61614,
# ANCH_TEST_STOMP_TLS_URL and ANCH_TEST_RABBITMQ_TLS_DIR), and with ActiveMQ / Artemis
# when ANCH_TEST_ACTIVEMQ_URL / ANCH_TEST_ARTEMIS_URL (CMake or environment variables) are set at configuration
# time +
if(ANCH_MSG_STOMP)
  anch_add_executable(anch-msg-stomp-frame-test SOURCES testStompFrame.cpp LIBS anch::msg-stomp anch::ut)
  target_include_directories(anch-msg-stomp-frame-test PRIVATE ../stomp/internal-inc)
  foreach(test IN ITEMS round-trip incremental invalid)
    add_test(NAME msg-stomp-frame-${test} COMMAND anch-msg-stomp-frame-test -t msg-stomp-frame-${test})
  endforeach()

  # The driver is loaded with dlopen by the connections factory
  anch_add_executable(anch-msg-stomp-test SOURCES testStomp.cpp LIBS anch::msg anch::ut)
  add_dependencies(anch-msg-stomp-test anch-msg-stomp)
  set(stomp_brokers rabbitmq)
  set(stomp_url_rabbitmq "$ENV{ANCH_TEST_STOMP_URL}")
  if(NOT stomp_url_rabbitmq)
    set(stomp_url_rabbitmq "stomp://guest:guest@localhost:61613/")
  endif()
  foreach(broker IN ITEMS ACTIVEMQ ARTEMIS)
    if(NOT ANCH_TEST_${broker}_URL AND DEFINED ENV{ANCH_TEST_${broker}_URL})
      set(ANCH_TEST_${broker}_URL "$ENV{ANCH_TEST_${broker}_URL}")
    endif()
  endforeach()
  if(ANCH_TEST_ACTIVEMQ_URL)
    list(APPEND stomp_brokers activemq)
    set(stomp_url_activemq "${ANCH_TEST_ACTIVEMQ_URL}")
  endif()
  if(ANCH_TEST_ARTEMIS_URL)
    list(APPEND stomp_brokers artemis)
    set(stomp_url_artemis "${ANCH_TEST_ARTEMIS_URL}")
  endif()
  set(stomp_tests connect queue competing topic shared acknowledge priority-expiration transaction listener)
  foreach(broker IN LISTS stomp_brokers)
    foreach(test IN LISTS stomp_tests)
      add_test(NAME msg-stomp-${broker}-${test} COMMAND anch-msg-stomp-test -t msg-stomp-${test})
      set_tests_properties(msg-stomp-${broker}-${test} PROPERTIES
	LABELS "msg;stomp;${broker}"
	ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-msg-stomp>;ANCH_TEST_STOMP_BROKER=${broker};ANCH_TEST_STOMP_URL=${stomp_url_${broker}}")
    endforeach()
  endforeach()
  # TLS: RabbitMQ TLS listener of the STOMP plugin (port 61614, .github/scripts/rabbitmq-tls.sh)
  foreach(test IN ITEMS authority hostname client-certificate configuration)
    add_test(NAME msg-stomp-rabbitmq-tls-${test} COMMAND anch-msg-stomp-test -t msg-stomp-tls-${test})
    set_tests_properties(msg-stomp-rabbitmq-tls-${test} PROPERTIES
      LABELS "msg;stomp;rabbitmq"
      ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-msg-stomp>;ANCH_TEST_STOMP_BROKER=rabbitmq;ANCH_TEST_STOMP_URL=${stomp_url_rabbitmq}")
  endforeach()
endif()
# STOMP driver -

# Kafka driver: tests registered when ANCH_TEST_KAFKA_URL (CMake or environment variable) is set at configuration
# time, once by queues mode (consumer groups, and share groups when librdkafka has them) +
if(ANCH_MSG_KAFKA_ENABLED)
  if(NOT ANCH_TEST_KAFKA_URL AND DEFINED ENV{ANCH_TEST_KAFKA_URL})
    set(ANCH_TEST_KAFKA_URL "$ENV{ANCH_TEST_KAFKA_URL}")
  endif()
  # The driver is loaded with dlopen by the connections factory
  anch_add_executable(anch-msg-kafka-test SOURCES testKafka.cpp LIBS anch::msg anch::ut)
  add_dependencies(anch-msg-kafka-test anch-msg-kafka)
  if(ANCH_TEST_KAFKA_URL AND CMAKE_CXX_FLAGS MATCHES "-fsanitize=thread")
    # librdkafka creates its threads with thrd_create, which ThreadSanitizer does not intercept (crash)
    message(STATUS "ThreadSanitizer: anch-msg Kafka driver tests are not registered (librdkafka threads)")
  elseif(ANCH_TEST_KAFKA_URL)
    set(kafka_modes consumer-group)
    if(ANCH_MSG_KAFKA_SHARE_ENABLED)
      list(APPEND kafka_modes share)
    endif()
    set(kafka_tests connect queue competing topic shared acknowledge requeue-order expiration listener)
    foreach(mode IN LISTS kafka_modes)
      foreach(test IN LISTS kafka_tests)
	add_test(NAME msg-kafka-${mode}-${test} COMMAND anch-msg-kafka-test -t msg-kafka-${test})
	set_tests_properties(msg-kafka-${mode}-${test} PROPERTIES
	  LABELS "msg;kafka"
	  ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-msg-kafka>;ANCH_TEST_KAFKA_URL=${ANCH_TEST_KAFKA_URL};ANCH_TEST_KAFKA_QUEUES=${mode}")
      endforeach()
    endforeach()
  endif()
endif()
# Kafka driver -

# Redis streams driver: tests registered for each server whose URL (CMake or environment variable) is set at
# configuration time: ANCH_TEST_VALKEY_URL (commands of Valkey), ANCH_TEST_REDIS_URL (Redis 8: XNACK, and commands of
# Redis 6.2 with commands=compatible), ANCH_TEST_VALKEY_TLS_URL (rediss://, Valkey TLS port, certificates of
# cmake/tls-certificates.sh in ANCH_TEST_VALKEY_TLS_DIR, /etc/valkey/tls by default: every test and TLS tests) +
if(ANCH_MSG_REDIS_ENABLED)
  foreach(server IN ITEMS VALKEY REDIS VALKEY_TLS)
    if(NOT ANCH_TEST_${server}_URL AND DEFINED ENV{ANCH_TEST_${server}_URL})
      set(ANCH_TEST_${server}_URL "$ENV{ANCH_TEST_${server}_URL}")
    endif()
  endforeach()
  # The driver is loaded with dlopen by the connections factory
  anch_add_executable(anch-msg-redis-test SOURCES testRedis.cpp LIBS anch::msg anch::ut)
  add_dependencies(anch-msg-redis-test anch-msg-redis)
  set(redis_runs)
  if(ANCH_TEST_VALKEY_URL)
    list(APPEND redis_runs valkey)
    set(redis_url_valkey "${ANCH_TEST_VALKEY_URL}")
    set(redis_commands_valkey auto)
    set(redis_nack_valkey 0)
  endif()
  if(ANCH_TEST_REDIS_URL)
    list(APPEND redis_runs redis redis-compatible)
    set(redis_url_redis "${ANCH_TEST_REDIS_URL}")
    set(redis_commands_redis auto)
    set(redis_nack_redis 1)
    set(redis_url_redis-compatible "${ANCH_TEST_REDIS_URL}")
    set(redis_commands_redis-compatible compatible)
    set(redis_nack_redis-compatible 0)
  endif()
  if(ANCH_TEST_VALKEY_TLS_URL)
    if(NOT ANCH_TEST_VALKEY_TLS_DIR)
      set(ANCH_TEST_VALKEY_TLS_DIR "$ENV{ANCH_TEST_VALKEY_TLS_DIR}")
    endif()
    if(NOT ANCH_TEST_VALKEY_TLS_DIR)
      set(ANCH_TEST_VALKEY_TLS_DIR /etc/valkey/tls)
    endif()
    list(APPEND redis_runs valkey-tls)
    set(redis_url_valkey-tls "${ANCH_TEST_VALKEY_TLS_URL}")
    set(redis_commands_valkey-tls auto)
    set(redis_nack_valkey-tls 0)
  endif()
  set(redis_tests connect queue competing topic shared acknowledge abandoned transaction expiration listener)
  foreach(run IN LISTS redis_runs)
    set(run_tests ${redis_tests})
    if(run STREQUAL "valkey-tls")
      list(APPEND run_tests tls-authority tls-hostname tls-client-certificate tls-configuration)
    endif()
    foreach(test IN LISTS run_tests)
      add_test(NAME msg-redis-${run}-${test} COMMAND anch-msg-redis-test -t msg-redis-${test})
      set_tests_properties(msg-redis-${run}-${test} PROPERTIES
	LABELS "msg;redis"
	ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:anch-msg-redis>;ANCH_TEST_REDIS_URL=${redis_url_${run}};ANCH_TEST_REDIS_COMMANDS=${redis_commands_${run}};ANCH_TEST_REDIS_NACK=${redis_nack_${run}};ANCH_TEST_REDIS_TLS_DIR=${ANCH_TEST_VALKEY_TLS_DIR}")
    endforeach()
  endforeach()
endif()
# Redis streams driver -
