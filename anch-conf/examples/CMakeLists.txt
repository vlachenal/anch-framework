set_property(DIRECTORY PROPERTY LABELS conf)

anch_copy_test_files(application.ini application-dev.ini database.ini security.ini)
anch_add_example(conf SOURCES conf.cpp LIBS anch::conf RUN)
set(tests example-conf)

# Same configuration in YAML
if(TARGET anch::yaml)
  anch_copy_test_files(DESTINATION yaml
    yaml/application.yaml yaml/application-dev.yaml yaml/database.yaml yaml/security.yaml)
  add_test(NAME example-conf-yaml COMMAND anch-example-conf WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/yaml)
  set_tests_properties(example-conf-yaml PROPERTIES LABELS "conf;examples")
  list(APPEND tests example-conf-yaml)
endif()
# http://example:8081/ is expected. PASS_REGULAR_EXPRESSION would ignore the exit code (errors of the sanitizers).
set_tests_properties(${tests} PROPERTIES
  ENVIRONMENT HOST=example
  FAIL_REGULAR_EXPRESSION "<none>;localhost;:8080/")
