set_property(DIRECTORY PROPERTY LABELS xsd)

anch_add_example(xsd-schema SOURCES schema.cpp LIBS anch::xsd RUN)
