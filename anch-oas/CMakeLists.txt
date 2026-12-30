# AnCH OAS: code generation from OpenAPI 3.0 documents, validation of JSON values and of HTTP responses by OpenAPI and
# Swagger documents
anch_add_library(anch-oas
  PUBLIC_DEPS anch::json)
# C++ names, literals and comments of the generated code (internal anch-codegen) +
target_sources(anch-oas PRIVATE $<TARGET_OBJECTS:anch-codegen>)
target_include_directories(anch-oas PRIVATE ${PROJECT_SOURCE_DIR}/anch-codegen/internal-inc)
# C++ names, literals and comments of the generated code (internal anch-codegen) -
# XML schemas of the models (--xsd) with anch-xsd +
if(TARGET anch::xsd)
  target_link_libraries(anch-oas PRIVATE anch::xsd)
  target_compile_definitions(anch-oas PRIVATE ANCH_OAS_XSD)
endif()
# XML schemas of the models (--xsd) with anch-xsd -
# YAML documents with anch-yaml +
if(TARGET anch::yaml)
  target_link_libraries(anch-oas PRIVATE anch::yaml)
  target_compile_definitions(anch-oas PRIVATE ANCH_OAS_YAML)
endif()
# YAML documents with anch-yaml -

# Models generator +
anch_add_executable(anch-oas-gen SOURCES utils/oasGen.cpp
  LIBS anch::oas anch::cli)
target_compile_definitions(anch-oas-gen PRIVATE ANCH_OAS_VERSION="${PROJECT_VERSION}")
anch_install_executable(anch-oas-gen)
# Models generator -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
set_property(DIRECTORY PROPERTY LABELS oas)
