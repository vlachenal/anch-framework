set_property(DIRECTORY PROPERTY LABELS oas)

# Generator tests +
anch_add_executable(anch-oas-generator-test SOURCES testGenerator.cpp LIBS anch::oas anch::ut)
# Generator tests -

# Validation of JSON values +
# JSON Schema Test Suite (MIT license, see json-schema-test-suite.txt)
anch_copy_test_files(petstore.json validator-cases.json response-cases.json json-schema-test-suite.json)
anch_add_executable(anch-oas-validator-test SOURCES testValidator.cpp LIBS anch::oas anch::ut)
foreach(test IN ITEMS cases messages order document formats threads)
  add_test(NAME oas-validator-${test} COMMAND anch-oas-validator-test -t ${test})
endforeach()
anch_add_executable(anch-oas-validator-limits-test SOURCES testValidatorLimits.cpp LIBS anch::oas anch::ut)
foreach(test IN ITEMS violations depth schemas duration patterns hostile)
  add_test(NAME oas-validator-limits-${test} COMMAND anch-oas-validator-limits-test -t ${test})
endforeach()
set_tests_properties(oas-validator-limits-hostile PROPERTIES TIMEOUT 120)
anch_add_executable(anch-oas-validator-responses-test SOURCES testValidatorResponses.cpp LIBS anch::oas anch::ut)
foreach(test IN ITEMS cases messages names limits hostile)
  add_test(NAME oas-validator-responses-${test} COMMAND anch-oas-validator-responses-test -t ${test})
endforeach()
set_tests_properties(oas-validator-responses-hostile PROPERTIES TIMEOUT 120)
anch_add_executable(anch-oas-validator-suite-test SOURCES testValidatorSuite.cpp LIBS anch::oas anch::ut)
add_test(NAME oas-validator-suite COMMAND anch-oas-validator-suite-test -t suite)
# Validation of JSON values -

# YAML documents (anch-yaml) +
if(TARGET anch::yaml)
  anch_copy_test_files(forms.json secured.json library.json invalid.yaml)
  anch_add_executable(anch-oas-yaml-test SOURCES testYaml.cpp LIBS anch::oas anch::yaml anch::ut)
  foreach(test IN ITEMS yaml-document yaml-json-documents yaml-errors yaml-format)
    add_test(NAME oas-${test} COMMAND anch-oas-yaml-test -t ${test})
  endforeach()
  add_test(NAME oas-yaml-command COMMAND anch-oas-gen -i invalid.yaml)
  set_tests_properties(oas-yaml-command PROPERTIES
    PASS_REGULAR_EXPRESSION "Invalid OpenAPI document: line 5, column 12: /info/version: unexpected number")
else()
  target_compile_definitions(anch-oas-generator-test PRIVATE ANCH_OAS_TEST_NO_YAML)
  add_test(NAME oas-spec-yaml-not-built COMMAND anch-oas-generator-test -t spec-yaml-not-built)
endif()
# YAML documents (anch-yaml) -

# Models generated from petstore.json at build time +
# anch-oas-gen does not rewrite unchanged files: a stamp file tracks the generation
set(models_dir ${CMAKE_CURRENT_BINARY_DIR}/gen)
add_custom_command(
  OUTPUT ${models_dir}/petstore.stamp
  BYPRODUCTS ${models_dir}/petstore.hpp ${models_dir}/petstore.cpp
    ${models_dir}/petstore-server.hpp ${models_dir}/petstore-server.cpp
    ${models_dir}/petstore-client.hpp ${models_dir}/petstore-client.cpp
    ${models_dir}/petstore-forms.hpp ${models_dir}/petstore-forms.cpp
  COMMAND anch-oas-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/petstore.json -o ${models_dir} -n petstore::model -f petstore
    --server --client
  COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/petstore.stamp
  DEPENDS anch-oas-gen ${CMAKE_CURRENT_SOURCE_DIR}/petstore.json
  COMMENT "Generating petstore models")
add_custom_target(anch-oas-petstore-models DEPENDS ${models_dir}/petstore.stamp)
anch_add_executable(anch-oas-models-test SOURCES testModels.cpp ${models_dir}/petstore.cpp
  LIBS anch::json anch::uuid anch::ut)
add_dependencies(anch-oas-models-test anch-oas-petstore-models)
target_include_directories(anch-oas-models-test PRIVATE ${models_dir})
# Models generated from petstore.json at build time -

# Endpoints generated from petstore.json (anch-rest server and client) +
if(TARGET anch::rest-server AND TARGET anch::rest-client)
  anch_add_executable(anch-oas-endpoints-test SOURCES testEndpoints.cpp ${models_dir}/petstore.cpp
    ${models_dir}/petstore-server.cpp ${models_dir}/petstore-client.cpp ${models_dir}/petstore-forms.cpp
    LIBS anch::rest-server anch::rest-client anch::uuid anch::ut)
  add_dependencies(anch-oas-endpoints-test anch-oas-petstore-models)
  target_include_directories(anch-oas-endpoints-test PRIVATE ${models_dir})
  add_test(NAME oas-endpoints-server COMMAND anch-oas-endpoints-test -t endpoints-server)
  add_test(NAME oas-endpoints-client COMMAND anch-oas-endpoints-test -t endpoints-client)
endif()
# Endpoints generated from petstore.json (anch-rest server and client) -

# Form bodies generated from forms.json (anch-rest server and client) +
if(TARGET anch::rest-server AND TARGET anch::rest-client)
  add_custom_command(
    OUTPUT ${models_dir}/photos.stamp
    BYPRODUCTS ${models_dir}/photos.hpp ${models_dir}/photos.cpp
      ${models_dir}/photos-server.hpp ${models_dir}/photos-server.cpp
      ${models_dir}/photos-client.hpp ${models_dir}/photos-client.cpp
      ${models_dir}/photos-forms.hpp ${models_dir}/photos-forms.cpp
    COMMAND anch-oas-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/forms.json -o ${models_dir} -n photos::model -f photos --server --client
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/photos.stamp
    DEPENDS anch-oas-gen ${CMAKE_CURRENT_SOURCE_DIR}/forms.json
    COMMENT "Generating pet photos models")
  add_custom_target(anch-oas-photos-models DEPENDS ${models_dir}/photos.stamp)
  anch_add_executable(anch-oas-forms-test SOURCES testForms.cpp ${models_dir}/photos.cpp
    ${models_dir}/photos-server.cpp ${models_dir}/photos-client.cpp ${models_dir}/photos-forms.cpp
    LIBS anch::rest-server anch::rest-client anch::ut)
  add_dependencies(anch-oas-forms-test anch-oas-photos-models)
  target_include_directories(anch-oas-forms-test PRIVATE ${models_dir})
  add_test(NAME oas-forms-server COMMAND anch-oas-forms-test -t forms-server)
  add_test(NAME oas-forms-client COMMAND anch-oas-forms-test -t forms-client)
endif()
# Form bodies generated from forms.json (anch-rest server and client) -

# Security generated from secured.json (anch-rest server and client) +
if(TARGET anch::rest-server AND TARGET anch::rest-client)
  add_custom_command(
    OUTPUT ${models_dir}/secured.stamp
    BYPRODUCTS ${models_dir}/secured.hpp ${models_dir}/secured.cpp
      ${models_dir}/secured-server.hpp ${models_dir}/secured-server.cpp
      ${models_dir}/secured-client.hpp ${models_dir}/secured-client.cpp
      ${models_dir}/secured-forms.hpp ${models_dir}/secured-forms.cpp
    COMMAND anch-oas-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/secured.json -o ${models_dir} -n secured::model -f secured --server --client
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/secured.stamp
    DEPENDS anch-oas-gen ${CMAKE_CURRENT_SOURCE_DIR}/secured.json
    COMMENT "Generating secured pets endpoints")
  add_custom_target(anch-oas-secured-models DEPENDS ${models_dir}/secured.stamp)
  anch_add_executable(anch-oas-security-test SOURCES testSecurity.cpp ${models_dir}/secured.cpp
    ${models_dir}/secured-server.cpp ${models_dir}/secured-client.cpp ${models_dir}/secured-forms.cpp
    LIBS anch::rest-server anch::rest-client anch::crypto anch::ut)
  add_dependencies(anch-oas-security-test anch-oas-secured-models)
  target_include_directories(anch-oas-security-test PRIVATE ${models_dir})
  add_test(NAME oas-security-server COMMAND anch-oas-security-test -t security-server)
  add_test(NAME oas-security-client COMMAND anch-oas-security-test -t security-client)
endif()
# Security generated from secured.json -

# XML models and endpoints generated from library.json (anch-xml, anch-codec-xml, anch-rest server and client) +
if(TARGET anch::rest-server AND TARGET anch::rest-client AND TARGET anch::codec-xml)
  # XML schemas of the models (anch-xsd): compared with anch::xsd::generate on the compiled models
  set(xsd_option)
  if(TARGET anch::xsd)
    set(xsd_option --xsd)
  endif()
  add_custom_command(
    OUTPUT ${models_dir}/library.stamp
    BYPRODUCTS ${models_dir}/library.hpp ${models_dir}/library.cpp
      ${models_dir}/library-server.hpp ${models_dir}/library-server.cpp
      ${models_dir}/library-client.hpp ${models_dir}/library-client.cpp
      ${models_dir}/library-forms.hpp ${models_dir}/library-forms.cpp
    COMMAND anch-oas-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/library.json -o ${models_dir} -n library::model -f library
      --server --client ${xsd_option}
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/library.stamp
    DEPENDS anch-oas-gen ${CMAKE_CURRENT_SOURCE_DIR}/library.json
    COMMENT "Generating library models")
  add_custom_target(anch-oas-library-models DEPENDS ${models_dir}/library.stamp)
  set(xml_sources testXml.cpp ${models_dir}/library.cpp
    ${models_dir}/library-server.cpp ${models_dir}/library-client.cpp ${models_dir}/library-forms.cpp)
  set(xml_libs anch::rest-server anch::rest-client anch::codec-xml anch::ut)
  # Every type and constraint which has an XML schema (schemas.json)
  if(TARGET anch::xsd)
    add_custom_command(
      OUTPUT ${models_dir}/schemas.stamp
      BYPRODUCTS ${models_dir}/schemas.hpp ${models_dir}/schemas.cpp
      COMMAND anch-oas-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/schemas.json -o ${models_dir} -n schemas::model -f schemas --xsd
      COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/schemas.stamp
      DEPENDS anch-oas-gen ${CMAKE_CURRENT_SOURCE_DIR}/schemas.json
      COMMENT "Generating models of every XML schema type")
    add_custom_target(anch-oas-schemas-models DEPENDS ${models_dir}/schemas.stamp)
    list(APPEND xml_sources ${models_dir}/schemas.cpp)
    list(APPEND xml_libs anch::xsd anch::oas)
  endif()
  anch_add_executable(anch-oas-xml-test SOURCES ${xml_sources} LIBS ${xml_libs})
  if(TARGET anch::xsd)
    target_compile_definitions(anch-oas-xml-test PRIVATE ANCH_OAS_TEST_XSD ANCH_OAS_TEST_MODELS_DIR="${models_dir}"
      ANCH_OAS_TEST_SPECS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_dependencies(anch-oas-xml-test anch-oas-schemas-models)
  endif()
  add_dependencies(anch-oas-xml-test anch-oas-library-models)
  target_include_directories(anch-oas-xml-test PRIVATE ${models_dir})
  foreach(test IN ITEMS xml-models xml-json-names xml-schema xml-generated-schemas xml-server xml-client)
    add_test(NAME oas-${test} COMMAND anch-oas-xml-test -t ${test})
  endforeach()
  if(TARGET anch::xsd)
    add_test(NAME oas-xml-schemas-types COMMAND anch-oas-xml-test -t xml-schemas-types)
  endif()
endif()
# XML models and endpoints generated from library.json -

add_test(NAME oas-spec-version COMMAND anch-oas-generator-test -t spec-version)
add_test(NAME oas-spec-invalid-json COMMAND anch-oas-generator-test -t spec-invalid-json)
add_test(NAME oas-gen-unknown-reference COMMAND anch-oas-generator-test -t gen-unknown-reference)
add_test(NAME oas-gen-external-reference COMMAND anch-oas-generator-test -t gen-external-reference)
add_test(NAME oas-gen-strict COMMAND anch-oas-generator-test -t gen-strict)
add_test(NAME oas-gen-options COMMAND anch-oas-generator-test -t gen-options)
add_test(NAME oas-gen-member-names COMMAND anch-oas-generator-test -t gen-member-names)
add_test(NAME oas-gen-type-names COMMAND anch-oas-generator-test -t gen-type-names)
add_test(NAME oas-gen-enum-values COMMAND anch-oas-generator-test -t gen-enum-values)
add_test(NAME oas-gen-recursive-alias COMMAND anch-oas-generator-test -t gen-recursive-alias)
add_test(NAME oas-gen-inherited-warnings COMMAND anch-oas-generator-test -t gen-inherited-warnings)
add_test(NAME oas-gen-recursive-allof COMMAND anch-oas-generator-test -t gen-recursive-allof)
add_test(NAME oas-gen-no-uuid COMMAND anch-oas-generator-test -t gen-no-uuid)
add_test(NAME oas-gen-no-date COMMAND anch-oas-generator-test -t gen-no-date)
add_test(NAME oas-gen-pointers COMMAND anch-oas-generator-test -t gen-pointers)
add_test(NAME oas-gen-required COMMAND anch-oas-generator-test -t gen-required)
add_test(NAME oas-gen-constraints COMMAND anch-oas-generator-test -t gen-constraints)
add_test(NAME oas-gen-constraints-warnings COMMAND anch-oas-generator-test -t gen-constraints-warnings)
add_test(NAME oas-gen-constraints-inconsistent COMMAND anch-oas-generator-test -t gen-constraints-inconsistent)
add_test(NAME oas-gen-trigraphs COMMAND anch-oas-generator-test -t gen-trigraphs)
add_test(NAME oas-gen-endpoints COMMAND anch-oas-generator-test -t gen-endpoints)
add_test(NAME oas-gen-endpoints-warnings COMMAND anch-oas-generator-test -t gen-endpoints-warnings)
add_test(NAME oas-gen-security-warnings COMMAND anch-oas-generator-test -t gen-security-warnings)
add_test(NAME oas-gen-forms COMMAND anch-oas-generator-test -t gen-forms)
add_test(NAME oas-gen-raw-body COMMAND anch-oas-generator-test -t gen-raw-body)
add_test(NAME oas-gen-xml COMMAND anch-oas-generator-test -t gen-xml)
if(TARGET anch::xsd) # XML schemas need anch-xsd
  add_test(NAME oas-gen-xsd COMMAND anch-oas-generator-test -t gen-xsd)
endif()
add_test(NAME oas-models-pet COMMAND anch-oas-models-test -t models-pet)
add_test(NAME oas-models-optional COMMAND anch-oas-models-test -t models-optional)
add_test(NAME oas-models-nullable-enum COMMAND anch-oas-models-test -t models-nullable-enum)
add_test(NAME oas-models-enum-values COMMAND anch-oas-models-test -t models-enum-values)
add_test(NAME oas-models-enum-invalid COMMAND anch-oas-models-test -t models-enum-invalid)
add_test(NAME oas-models-unknown-field COMMAND anch-oas-models-test -t models-unknown-field)
add_test(NAME oas-models-allof COMMAND anch-oas-models-test -t models-allof)
add_test(NAME oas-models-mutual-recursion COMMAND anch-oas-models-test -t models-mutual-recursion)
add_test(NAME oas-models-aliases COMMAND anch-oas-models-test -t models-aliases)
add_test(NAME oas-models-empty COMMAND anch-oas-models-test -t models-empty)
add_test(NAME oas-models-round-trip COMMAND anch-oas-models-test -t models-round-trip)
add_test(NAME oas-models-required-missing COMMAND anch-oas-models-test -t models-required-missing)
add_test(NAME oas-models-required-null COMMAND anch-oas-models-test -t models-required-null)
add_test(NAME oas-models-required-nullable COMMAND anch-oas-models-test -t models-required-nullable)
add_test(NAME oas-models-constraints COMMAND anch-oas-models-test -t models-constraints)
add_test(NAME oas-models-constraints-invalid COMMAND anch-oas-models-test -t models-constraints-invalid)
add_test(NAME oas-models-required-serialize COMMAND anch-oas-models-test -t models-required-serialize)
add_test(NAME oas-models-constraints-serialize COMMAND anch-oas-models-test -t models-constraints-serialize)
add_test(NAME oas-models-validate COMMAND anch-oas-models-test -t models-validate)
add_test(NAME oas-models-date-invalid COMMAND anch-oas-models-test -t models-date-invalid)
