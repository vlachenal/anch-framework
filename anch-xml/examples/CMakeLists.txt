set_property(DIRECTORY PROPERTY LABELS xml)

anch_add_example(xml SOURCES xml.cpp LIBS anch::xml RUN)
anch_add_example(xml-mapping SOURCES mapping.cpp LIBS anch::xml RUN)
anch_add_example(xml-schema SOURCES schema.cpp LIBS anch::xml RUN)
