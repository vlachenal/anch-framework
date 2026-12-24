# AnCH YAML: YAML 1.2 pull reader (core schema)
anch_add_library(anch-yaml)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
