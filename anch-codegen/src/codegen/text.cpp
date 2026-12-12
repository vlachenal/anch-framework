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
#include "codegen/text.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

std::string
anch::codegen::literal(const std::string& value) {
  std::ostringstream oss;
  oss << '"';
  char previous = '\0';
  for(const char c : value) {
    switch(c) {
    case '"':
      oss << "\\\"";
      break;
    case '\\':
      oss << "\\\\";
      break;
    case '\n':
      oss << "\\n";
      break;
    case '\r':
      oss << "\\r";
      break;
    case '\t':
      oss << "\\t";
      break;
    case '?': // ?? could start a trigraph (-Wtrigraphs)
      oss << (previous == '?' ? "\\?" : "?");
      break;
    default:
      if(static_cast<unsigned char>(c) < 0x20) {
	oss << '\\' << std::oct << std::setw(3) << std::setfill('0') << static_cast<int>(c) << std::dec;
      } else {
	oss << c;
      }
    }
    previous = c;
  }
  oss << '"';
  return oss.str();
}

std::string
anch::codegen::commentSafe(std::string text) {
  std::size_t pos = 0;
  while((pos = text.find("*/", pos)) != std::string::npos) {
    text.replace(pos, 2, "* /");
  }
  pos = 0;
  while((pos = text.find("??", pos)) != std::string::npos) {
    text.replace(pos, 2, "? ?");
  }
  return text;
}

void
anch::codegen::writeDoc(std::ostream& out, const std::string& indent, const std::string& text,
			anch::codegen::DocLines lines) {
  if(text.empty()) {
    return;
  }
  out << indent << "/*!\n";
  std::istringstream input(commentSafe(text));
  std::string line;
  while(std::getline(input, line)) {
    while(!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
      line.pop_back();
    }
    if(lines == anch::codegen::DocLines::TRIM) {
      line.erase(0, std::min(line.find_first_not_of(" \t"), line.size()));
    }
    out << indent << " *" << (line.empty() ? "" : " ") << line << '\n';
  }
  out << indent << " */\n";
}

std::string
anch::codegen::join(const std::vector<std::string>& values, std::string_view separator) {
  std::string res;
  for(const std::string& value : values) {
    if(!res.empty()) {
      res += separator;
    }
    res += value;
  }
  return res;
}

std::string
anch::codegen::trim(const std::string& value) {
  const std::size_t start = value.find_first_not_of(" \t\r\n");
  if(start == std::string::npos) {
    return {};
  }
  return value.substr(start, value.find_last_not_of(" \t\r\n") + 1 - start);
}
