set_property(DIRECTORY PROPERTY LABELS xsd)

anch_add_example(xsd-schema SOURCES schema.cpp LIBS anch::xsd RUN)

# Models generated from library.xsd at build time (as in anch-xsd documentation) +
if(ANCH_DATE)
  set(models_dir ${CMAKE_CURRENT_BINARY_DIR}/models)
  add_custom_command(
    OUTPUT ${models_dir}/library.stamp
    BYPRODUCTS ${models_dir}/library.hpp ${models_dir}/library.cpp
    COMMAND anch-xsd-gen -i ${CMAKE_CURRENT_SOURCE_DIR}/library.xsd -o ${models_dir} -n library::model -f library
    COMMAND ${CMAKE_COMMAND} -E touch ${models_dir}/library.stamp
    DEPENDS anch-xsd-gen ${CMAKE_CURRENT_SOURCE_DIR}/library.xsd
    COMMENT "Generating library models of anch-xsd examples")
  add_custom_target(anch-xsd-examples-models DEPENDS ${models_dir}/library.stamp)
  anch_add_example(xsd-models SOURCES models.cpp ${models_dir}/library.cpp LIBS anch::xml RUN)
  add_dependencies(anch-example-xsd-models anch-xsd-examples-models)
  target_include_directories(anch-example-xsd-models PRIVATE ${models_dir})
endif()
# Models generated from library.xsd at build time -
