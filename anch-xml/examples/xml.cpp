/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

  This file is part of ANCH Framework.

  ANCH Framework is free software: you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  ANCH Framework is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with ANCH Framework.  If not, see <https://www.gnu.org/licenses/>.
*/
// anch-xml documentation examples (anch-xml.dox): SAX reader, reader and writer contexts
#include "xml/reader.hpp"
#include "xml/readerContext.hpp"
#include "xml/writerContext.hpp"

#include "events/observer.hpp"

#include <iostream>
#include <sstream>

//! [sax observers]
// Prints the pets of a document
class PetsObserver: public anch::events::Observer<anch::xml::XMLItem> {
  void
  handle(const anch::events::Event<anch::xml::XMLItem>& event) noexcept override {
    const anch::xml::XMLItem& item = event.body;
    if(item.getType() == anch::xml::EventType::START_ELEMENT && item.getName().local == "pet") {
      std::cout << "SAX pet " << item.getAttribute("id").value_or("?") << std::endl;
    }
  }
};

// Errors are notified to their observers: parse() does not throw
class ErrorObserver: public anch::events::Observer<anch::xml::MappingError> {
  void
  handle(const anch::events::Event<anch::xml::MappingError>& event) noexcept override {
    std::cerr << "Invalid document: " << event.body.what() << std::endl;
  }
};
//! [sax observers]

int
main() {
  //! [writer]
  std::ostringstream out;
  anch::xml::MappingOptions options;
  options.prettify_nbs = 2;
  anch::xml::WriterContext writer(out, options);
  writer.declaration();
  writer.startElement("pets");
  writer.namespaceDeclaration("", "urn:example:pets");
  writer.startElement("pet");
  writer.attribute("id", "1");
  writer.text("Rex & Médor");
  writer.endElement();
  writer.end(); // closes pets
  //! [writer]
  std::cout << out.str();
  //! [context]
  std::istringstream input(out.str());
  anch::xml::ReaderContext reader(input);
  while(reader.next() != anch::xml::EventType::END_DOCUMENT) {
    if(reader.event() == anch::xml::EventType::START_ELEMENT && reader.name().local == "pet") {
      // name().uri is "urn:example:pets" (default namespace)
      std::cout << "pet " << reader.attribute("id").value_or("?") << ": ";
    } else if(reader.event() == anch::xml::EventType::TEXT && !reader.whitespace()) {
      std::cout << reader.text() << std::endl; // Rex & Médor
    }
  }
  //! [context]
  //! [sax]
  std::istringstream document(out.str());
  anch::xml::Reader sax(document);
  PetsObserver pets;
  sax.itemObs().addObserver(pets);
  ErrorObserver errors;
  sax.errorObs().addObserver(errors);
  sax.parse();
  //! [sax]
  return 0;
}
