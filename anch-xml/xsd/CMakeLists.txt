# AnCH XML schemas: model, generation from the descriptions of objects, reading, writing and validation of documents
anch_add_library(anch-xsd
  PUBLIC_DEPS anch::xml)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
