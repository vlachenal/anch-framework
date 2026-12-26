set_property(DIRECTORY PROPERTY LABELS yaml)

# YAML Test Suite (MIT license, see yaml-test-suite.txt)
anch_copy_test_files(yaml-test-suite.json)
anch_add_executable(anch-yaml-suite-test SOURCES testSuite.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS view stream json)
  add_test(NAME anch-yaml-suite-${test} COMMAND anch-yaml-suite-test -t ${test})
endforeach()

anch_add_executable(anch-yaml-scalars-test SOURCES testScalars.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS types numbers names tags raw plain quoted block)
  add_test(NAME anch-yaml-scalars-${test} COMMAND anch-yaml-scalars-test -t ${test})
endforeach()

anch_add_executable(anch-yaml-collections-test SOURCES testCollections.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS block flow syntax indentation duplicates keys)
  add_test(NAME anch-yaml-collections-${test} COMMAND anch-yaml-collections-test -t ${test})
endforeach()

anch_add_executable(anch-yaml-documents-test SOURCES testDocuments.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS documents directives tag-directives anchors)
  add_test(NAME anch-yaml-documents-${test} COMMAND anch-yaml-documents-test -t ${test})
endforeach()

anch_add_executable(anch-yaml-reader-context-test SOURCES testReaderContext.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS events skip streams errors characters limits hostile)
  add_test(NAME anch-yaml-reader-context-${test} COMMAND anch-yaml-reader-context-test -t ${test})
endforeach()
# Documents whose reading takes minutes with the sanitizers if the time is not proportional to their size
set_tests_properties(anch-yaml-reader-context-hostile PROPERTIES TIMEOUT 120)

anch_add_executable(anch-yaml-reader-test SOURCES testReader.cpp LIBS anch::yaml anch::ut)
foreach(test IN ITEMS events errors sizes)
  add_test(NAME anch-yaml-reader-${test} COMMAND anch-yaml-reader-test -t ${test})
endforeach()

anch_add_executable(anch-yaml-json-test SOURCES testJson.cpp LIBS anch::yaml anch::json anch::ut)
foreach(test IN ITEMS values documents numbers streams sizes errors)
  add_test(NAME anch-yaml-json-${test} COMMAND anch-yaml-json-test -t ${test})
endforeach()
