# AnCH messaging: JMS-like messaging API (queues, topics, acknowledgements, listeners) with interchangeable providers
# (in-process memory provider in the library ; network providers as drivers, see anch-msg.todo)
anch_add_library(anch-msg
  PUBLIC_DEPS anch::codec anch::uuid anch::date Threads::Threads
  PRIVATE_DEPS anch::log)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
