set_property(DIRECTORY PROPERTY LABELS xml)

anch_add_executable(anch-xml-reader-test SOURCES testReader.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS elements prolog text attributes namespaces limits position accessors)
  add_test(NAME anch-xml-reader-${test} COMMAND anch-xml-reader-test -t ${test})
endforeach()

anch_add_executable(anch-xml-writer-test SOURCES testWriter.cpp LIBS anch::xml anch::ut)
foreach(test IN ITEMS write indent errors)
  add_test(NAME anch-xml-writer-${test} COMMAND anch-xml-writer-test -t ${test})
endforeach()
