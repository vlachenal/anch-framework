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
#include "ini/parser.hpp"

#include <regex>
#include <fstream>
#include <string_view>
#include <sstream>

#include "ini/section.hpp"

using anch::ini::Section;
using anch::ini::ParserError;


// Static intialization +
const std::regex SECTION_REGEX = std::regex("^( |\t)*\\[([^#; \t]+)\\]");
// Key does not end with spaces (spaces before '=' are not part of the key) ; value can be empty ; spaces after '='
// are captured on their own: a comment can start just after them
const std::regex KEYVAL_REGEX = std::regex("^[ \t]*([^=]*[^= \t])[ \t]*=([ \t]*)(.*)");
// Static intialization -

/*!
 * Parse value.\n
 * Spaces and tabs are kept between the characters of the value only. \c '#' and \c ';' start a comment after a
 * space, a tab or at the beginning of a line ; elsewhere, they are part of the value. \c '\\' escapes the next
 * character, \c "\\\\" followed by spaces only continues the value on the next line.
 *
 * \param value the value
 * \param input the input stream (next lines of a multiline value)
 * \param spaced \c true when the value follows a space, a tab or the beginning of a line
 *
 * \return the value
 *
 * \throw anch::ini::ParserError value which ends with a single \c '\\' , characters after \c "\\\\" or
 *        multiline value at the end of the file
 */
static std::string
parseValue(const std::string& value, std::istream& input, bool spaced) {
  std::ostringstream oss;
  std::string spaces;
  for(auto iter = value.cbegin() ; iter != value.cend() ; ++iter) {
    char car = *iter;
    if(car == ' ' || car == '\t') { // Put spaces into buffer
      spaces += car;
      continue;
    }
    if((car == '#' || car == ';') && (spaced || !spaces.empty())) { // Comment
      break;
    }
    if(car == '\\') { // Read next char
      ++iter;
      if(iter == value.cend()) {
	std::ostringstream err;
	err << value << " ends with \\";
	throw ParserError(err.str(), ParserError::ErrorCode::PARSING_ERROR);
      }
      if(*iter == '\\') {
	for(++iter ; iter != value.cend() ; ++iter) {
	  if(*iter != ' ' && *iter != '\t' ) {
	    std::ostringstream err;
	    err << "Multiline should not have any character but spaces after \\\\ (" << value << ')';
	    throw ParserError(err.str(), ParserError::ErrorCode::PARSING_ERROR);
	  }
	}
	if(input.eof()) {
	  throw ParserError("End of file as been reached altough multiline is requested",
			    ParserError::ErrorCode::PARSING_ERROR);
	}
	std::string line;
	std::getline(input, line);
	return oss.str() + parseValue(line, input, true);
      }
      car = *iter;
    }
    if(!spaces.empty()) {
      oss.write(spaces.data(), static_cast<std::streamsize>(spaces.size()));
      spaces.clear();
    }
    oss.put(car);
    spaced = false;
  }
  return oss.str();
}

/*!
 * Parse key to store value.\n
 * Key can contain sections delmited by '.'.
 *
 * \param key the key
 * \param value the value
 * \param spaced \c true when the value follows a space or a tab
 * \param section the current section
 * \param input the input stream
 */
static void
parseValue(const std::string& key, const std::string& value, bool spaced, Section& section, std::istream& input) {
  auto pos = key.find('.');
  if(pos != key.npos) {
    parseValue(key.substr(pos + 1), value, spaced, section.section(key.substr(0, pos)), input);
  } else {
    section.putValue(key, parseValue(value, input, spaced));
  }
}

/*!
 * Parse section
 *
 * \param name the section name
 * \param section the current section
 *
 * \return the found section
 */
static Section&
parseSection(const std::string& name, Section& section) {
  auto pos = name.find('.');
  if(pos != name.npos) {
    return parseSection(name.substr(pos + 1), section.section(name.substr(0, pos)));
  }
  return section.section(name);
}

/*!
 * Parse line
 *
 * \param line the read line as \c std::string
 * \param section the current \ref Section to fill
 * \param section the root \ref Section
 * \param input the input stream
 */
static Section*
parseLine(const std::string& line, Section& section, Section& root, std::istream& input) {
  std::smatch match;
  Section* res = &section;
  // Empty and comment lines are ignored (a commented line can contain '=') +
  const std::size_t first = line.find_first_not_of(" \t");
  if(first == std::string::npos || line[first] == '#' || line[first] == ';') {
    return res;
  }
  // Empty and comment lines are ignored -
  if(std::regex_search(line, match, SECTION_REGEX)) {
    res = &parseSection(match[2], root);

  } else if(std::regex_search(line, match, KEYVAL_REGEX)) {
    parseValue(match[1], match[3], match[2].length() > 0, section, input);
  }
  return res;
}

void
anch::ini::merge(const std::filesystem::path& path, anch::ini::Section& section) {
  if(!std::filesystem::exists(path)) {
    std::ostringstream oss;
    oss << "File " << path << " does not exists";
    throw ParserError(oss.str(), ParserError::ErrorCode::NOT_READABLE);
  }

  // Open file +
  std::ifstream file(path);
  if(!file.is_open()) {
    std::ostringstream oss;
    oss << "Can not read " << path;
    throw ParserError(oss.str(), ParserError::ErrorCode::NOT_READABLE);
  }
  // Open file -

  // Parse file +
  Section* current = &section;
  std::string line;
  while(std::getline(file, line)) {
    current = parseLine(line, *current, section, file);
  }
  if(file.bad()) { // the reading has failed before the end of the file: a directory can be opened, but not read
    std::ostringstream oss;
    oss << "Can not read " << path;
    throw ParserError(oss.str(), ParserError::ErrorCode::NOT_READABLE);
  }
  // Parse file -

  file.close();
}
