set_property(DIRECTORY PROPERTY LABELS xsd)

anch_add_executable(anch-xsd-schema-test SOURCES testSchema.cpp LIBS anch::xsd anch::ut)
anch_copy_test_files(xsd-main.xsd xsd-common.xsd xsd-types.xsd xsd-order.xml xsd-zoo.xml)
foreach(test IN ITEMS generate namespaces errors descriptions round-trip parse parse-errors)
  add_test(NAME anch-xsd-schema-${test} COMMAND anch-xsd-schema-test -t ${test})
endforeach()

anch_add_executable(anch-xsd-validator-test SOURCES testValidator.cpp LIBS anch::xsd anch::ut)
foreach(test IN ITEMS generated names generated-errors hand-written builtins schema-errors)
  add_test(NAME anch-xsd-validator-${test} COMMAND anch-xsd-validator-test -t ${test})
endforeach()

anch_add_executable(anch-xsd-models-test SOURCES testModels.cpp LIBS anch::xsd anch::ut)
foreach(test IN ITEMS hand-written generated types names strict errors)
  add_test(NAME anch-xsd-models-${test} COMMAND anch-xsd-models-test -t ${test})
endforeach()

# Round trip: schema -> models (anch-xsd-gen) -> schemas (anch::xsd::generate) -> models +
# The models of the tests use UUID and dates
if(ANCH_UUID AND ANCH_DATE)
  # anch-xsd-gen and the schemas writer do not rewrite unchanged files: stamp files track the generations
  set(models_dir ${CMAKE_CURRENT_BINARY_DIR}/gen)
  # Models of the hand-written schema
  add_custom_command(
    OUTPUT ${models_dir}/shop.stamp
    BYPRODUCTS ${models_dir}/shop.hpp ${models_dir}/shop.cpp
    COMMAND anch-xsd-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/xsd-main.xsd -o ${models_dir} -n shop::hand -f shop
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/shop.stamp
    DEPENDS anch-xsd-gen ${CMAKE_CURRENT_SOURCE_DIR}/xsd-main.xsd ${CMAKE_CURRENT_SOURCE_DIR}/xsd-common.xsd
      ${CMAKE_CURRENT_SOURCE_DIR}/xsd-types.xsd
    COMMENT "Generating shop models")
  add_custom_target(anch-xsd-shop-models DEPENDS ${models_dir}/shop.stamp)
  # Schemas generated from the models described by hand (zoo.hpp) and from the shop models
  anch_add_executable(anch-xsd-schemas-writer SOURCES schemasWriter.cpp ${models_dir}/shop.cpp LIBS anch::xsd)
  add_dependencies(anch-xsd-schemas-writer anch-xsd-shop-models)
  target_include_directories(anch-xsd-schemas-writer PRIVATE ${models_dir} ${CMAKE_CURRENT_SOURCE_DIR})
  add_custom_command(
    OUTPUT ${models_dir}/schemas.stamp
    BYPRODUCTS ${models_dir}/schemas/zoo/urn_zoo.xsd ${models_dir}/schemas/zoo/urn_notes.xsd
      ${models_dir}/schemas/shop/urn_shop.xsd ${models_dir}/schemas/shop/urn_types.xsd
    COMMAND anch-xsd-schemas-writer ${models_dir}/schemas
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/schemas.stamp
    DEPENDS anch-xsd-schemas-writer
    COMMENT "Generating zoo and shop schemas")
  # Models of the generated schemas
  add_custom_command(
    OUTPUT ${models_dir}/generated.stamp
    BYPRODUCTS ${models_dir}/zoo-gen.hpp ${models_dir}/zoo-gen.cpp ${models_dir}/shop-gen.hpp ${models_dir}/shop-gen.cpp
    COMMAND anch-xsd-gen -i ${models_dir}/schemas/zoo/urn_zoo.xsd -o ${models_dir} -n zoo::gen -f zoo-gen
    COMMAND anch-xsd-gen -i ${models_dir}/schemas/shop/urn_shop.xsd -o ${models_dir} -n shop::gen -f shop-gen
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/generated.stamp
    DEPENDS anch-xsd-gen ${models_dir}/schemas.stamp
    COMMENT "Generating models of the generated schemas")
  add_custom_target(anch-xsd-generated-models DEPENDS ${models_dir}/generated.stamp)
  anch_add_executable(anch-xsd-round-trip-test SOURCES testRoundTrip.cpp ${models_dir}/shop.cpp ${models_dir}/zoo-gen.cpp
    ${models_dir}/shop-gen.cpp LIBS anch::xsd anch::ut)
  add_dependencies(anch-xsd-round-trip-test anch-xsd-generated-models)
  target_include_directories(anch-xsd-round-trip-test PRIVATE ${models_dir} ${CMAKE_CURRENT_SOURCE_DIR})
  foreach(test IN ITEMS schemas models hand-written-documents generated-documents invalid-documents)
    add_test(NAME anch-xsd-round-trip-${test} COMMAND anch-xsd-round-trip-test -t ${test})
  endforeach()
endif()
# Round trip: schema -> models (anch-xsd-gen) -> schemas (anch::xsd::generate) -> models -
