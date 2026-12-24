# AnCH YAML: YAML 1.2 reader (core schema): pull reader, SAX reader, conversion to JSON
anch_add_library(anch-yaml
  PUBLIC_DEPS anch::events
  PRIVATE_DEPS anch::json)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
