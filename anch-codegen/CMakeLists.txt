# Internal code generation helpers of the generators (anch-oas, anch-xsd): C++ names, literals and comments. Object
# library compiled in each generator library: neither installed nor exported.
if((ANCH_BUILD_XML AND ANCH_BUILD_XSD) OR ANCH_BUILD_OAS)
  add_library(anch-codegen OBJECT src/codegen/naming.cpp src/codegen/text.cpp)
  anch_target_build_options(anch-codegen)
  target_compile_features(anch-codegen PRIVATE cxx_std_23)
  set_target_properties(anch-codegen PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden)
  target_include_directories(anch-codegen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/internal-inc)
endif()
