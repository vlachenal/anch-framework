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
// anch-xml documentation examples (anch-xml.dox): reader and writer
#include "xml/reader.hpp"
#include "xml/writer.hpp"

#include <iostream>
#include <sstream>

int
main() {
  //! [writer]
  std::ostringstream out;
  anch::xml::MappingOptions options;
  options.prettify_nbs = 2;
  anch::xml::Writer writer(out, options);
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
  //! [reader]
  std::istringstream input(out.str());
  anch::xml::Reader reader(input);
  while(reader.next() != anch::xml::Event::END_DOCUMENT) {
    if(reader.event() == anch::xml::Event::START_ELEMENT && reader.name().local == "pet") {
      // name().uri is "urn:example:pets" (default namespace)
      std::cout << "pet " << reader.attribute("id").value_or("?") << ": ";
    } else if(reader.event() == anch::xml::Event::TEXT && !reader.whitespace()) {
      std::cout << reader.text() << std::endl; // Rex & Médor
    }
  }
  //! [reader]
  return 0;
}
