set_property(DIRECTORY PROPERTY LABELS xml)

anch_add_executable(anch-xml-reader-context-test SOURCES testReaderContext.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS elements prolog text attributes namespaces limits position accessors comments declarations)
  add_test(NAME anch-xml-reader-context-${test} COMMAND anch-xml-reader-context-test -t ${test})
endforeach()

anch_add_executable(anch-xml-writer-context-test SOURCES testWriterContext.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS write indent markup errors)
  add_test(NAME anch-xml-writer-context-${test} COMMAND anch-xml-writer-context-test -t ${test})
endforeach()

anch_add_executable(anch-xml-reader-test SOURCES testReader.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS events error size)
  add_test(NAME anch-xml-reader-${test} COMMAND anch-xml-reader-test -t ${test})
endforeach()

anch_add_executable(anch-xml-dom-test SOURCES testDom.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS parse whitespace round-trip build errors)
  add_test(NAME anch-xml-dom-${test} COMMAND anch-xml-dom-test -t ${test})
endforeach()

anch_add_executable(anch-xml-mapping-test SOURCES testMapping.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS write read round-trip errors collections format)
  add_test(NAME anch-xml-mapping-${test} COMMAND anch-xml-mapping-test -t ${test})
endforeach()

anch_add_executable(anch-xml-schema-test SOURCES testSchema.cpp LIBS anch::xml anch::ut)
anch_copy_test_files(xsd-main.xsd xsd-common.xsd xsd-types.xsd)
foreach(test IN ITEMS generate namespaces errors round-trip parse parse-errors)
  add_test(NAME anch-xml-schema-${test} COMMAND anch-xml-schema-test -t ${test})
endforeach()

anch_add_executable(anch-xml-validator-test SOURCES testValidator.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS generated generated-errors hand-written builtins schema-errors)
  add_test(NAME anch-xml-validator-${test} COMMAND anch-xml-validator-test -t ${test})
endforeach()
