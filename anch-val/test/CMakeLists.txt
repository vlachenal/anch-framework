set_property(DIRECTORY PROPERTY LABELS val)

anch_add_executable(anch-val-test SOURCES testConstraints.cpp LIBS anch::val anch::ut)
# uuid and date formats are registered when anch-val is built with them
if(ANCH_UUID)
  target_compile_definitions(anch-val-test PRIVATE ANCH_TEST_UUID)
endif()
if(ANCH_DATE)
  target_compile_definitions(anch-val-test PRIVATE ANCH_TEST_DATE)
endif()

add_test(NAME anch-val-strings COMMAND anch-val-test -t strings)
add_test(NAME anch-val-numbers COMMAND anch-val-test -t numbers)
add_test(NAME anch-val-collections COMMAND anch-val-test -t collections)
add_test(NAME anch-val-others COMMAND anch-val-test -t others)
add_test(NAME anch-val-formats COMMAND anch-val-test -t formats)
add_test(NAME anch-val-pattern-compiler COMMAND anch-val-test -t pattern-compiler)
add_test(NAME anch-val-validation-context COMMAND anch-val-test -t validation-context)
add_test(NAME anch-val-check-context COMMAND anch-val-test -t check-context)
add_test(NAME anch-val-length COMMAND anch-val-test -t length)
add_test(NAME anch-val-digits COMMAND anch-val-test -t digits)
add_test(NAME anch-val-xsd-pattern COMMAND anch-val-test -t xsd-pattern)
add_test(NAME anch-val-validate COMMAND anch-val-test -t validate)
add_test(NAME anch-val-scalar-mapping COMMAND anch-val-test -t scalar-mapping)

anch_add_executable(anch-val-regex-test SOURCES testRegex.cpp LIBS anch::val anch::ut)
foreach(test IN ITEMS characters tolerated groups conditions usual invalid-texts refused limits hostile deadline threads)
  add_test(NAME anch-val-regex-${test} COMMAND anch-val-regex-test -t ${test})
endforeach()
# Patterns whose search takes years with backtracking, or minutes with the sanitizers if the time is not proportional to
# the size of the text
set_tests_properties(anch-val-regex-hostile PROPERTIES TIMEOUT 120)
