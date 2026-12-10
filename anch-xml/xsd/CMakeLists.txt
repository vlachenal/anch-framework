# AnCH XML schemas: model, generation from the descriptions of objects, reading, writing and validation of documents
anch_add_library(anch-xsd
  PUBLIC_DEPS anch::xml)

# Models generator +
anch_add_executable(anch-xsd-gen SOURCES utils/xsdGen.cpp
  LIBS anch::xsd anch::cli)
target_compile_definitions(anch-xsd-gen PRIVATE ANCH_XSD_VERSION="${PROJECT_VERSION}")
anch_install_executable(anch-xsd-gen)
# Models generator -

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
