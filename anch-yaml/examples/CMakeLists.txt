set_property(DIRECTORY PROPERTY LABELS yaml)

anch_add_example(yaml SOURCES yaml.cpp LIBS anch::yaml anch::json RUN)
