# AnCH XML: XML 1.0 objects mapping, DOM, SAX reader, reader and writer contexts with namespaces (XML schemas: xsd/)
set(xml_public_deps anch::events anch::utils anch::val)
set(xml_public_definitions)
if(ANCH_UUID)
  list(APPEND xml_public_deps anch::uuid)
  list(APPEND xml_public_definitions ANCH_UUID)
endif()
if(ANCH_DATE)
  list(APPEND xml_public_deps anch::date)
  list(APPEND xml_public_definitions ANCH_DATE)
endif()

anch_add_library(anch-xml
  PUBLIC_DEPS ${xml_public_deps}
  PUBLIC_DEFINITIONS ${xml_public_definitions})

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

# XML schemas (anch-xsd) +
if(ANCH_BUILD_XSD)
  add_subdirectory(xsd)
endif()
# XML schemas (anch-xsd) -
