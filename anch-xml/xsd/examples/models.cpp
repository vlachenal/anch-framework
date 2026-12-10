/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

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
// anch-xsd documentation examples (anch-xsd.dox): models generated from library.xsd by anch-xsd-gen
#include <iostream>
#include <sstream>

//! [models]
#include "library.hpp"
#include "xml/xml.hpp"

void
readBook(std::istream& input) {
  library::model::Book book = anch::xml::deserialize<library::model::Book>(input);
  std::cout << book.isbn << " " << book.title << " (" << book.author.size() << " author(s))" << std::endl;
}
//! [models]

int
main() {
  std::istringstream input(R"(<book xmlns="urn:example:library" isbn="978-0-441-01359-3" format="ebook">)"
			   R"(<title>Dune</title><author>Frank Herbert</author><published>1965-08-01</published></book>)");
  readBook(input);
  return 0;
}
