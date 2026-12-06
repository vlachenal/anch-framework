# AnCH XML: XML 1.0 reader and writer with namespaces (objects mapping and XSD generation: see anch-xml.todo)
anch_add_library(anch-xml
  PUBLIC_DEPS anch::utils)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
