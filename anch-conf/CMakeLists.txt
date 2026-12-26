# AnCH configuration: configuration loading with profiles, placeholders and resolvers
anch_add_library(anch-conf
  PUBLIC_DEPS anch::ini anch::utils)
# YAML files with anch-yaml +
if(TARGET anch::yaml)
  target_link_libraries(anch-conf PRIVATE anch::yaml)
  target_compile_definitions(anch-conf PRIVATE ANCH_CONF_YAML)
endif()
# YAML files with anch-yaml -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
