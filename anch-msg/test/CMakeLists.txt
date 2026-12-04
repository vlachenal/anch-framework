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
