set_property(DIRECTORY PROPERTY LABELS xsd)

anch_add_executable(anch-xsd-schema-test SOURCES testSchema.cpp LIBS anch::xsd anch::ut)
anch_copy_test_files(xsd-main.xsd xsd-common.xsd xsd-types.xsd)
foreach(test IN ITEMS generate namespaces errors round-trip parse parse-errors)
  add_test(NAME anch-xsd-schema-${test} COMMAND anch-xsd-schema-test -t ${test})
endforeach()

anch_add_executable(anch-xsd-validator-test SOURCES testValidator.cpp LIBS anch::xsd anch::ut)
foreach(test IN ITEMS generated generated-errors hand-written builtins schema-errors)
  add_test(NAME anch-xsd-validator-${test} COMMAND anch-xsd-validator-test -t ${test})
endforeach()

anch_add_executable(anch-xsd-models-test SOURCES testModels.cpp LIBS anch::xsd anch::ut)
foreach(test IN ITEMS hand-written generated types names strict errors)
  add_test(NAME anch-xsd-models-${test} COMMAND anch-xsd-models-test -t ${test})
endforeach()
