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
#include "conf/detail/yaml.hpp"

#ifdef ANCH_CONF_YAML

#include <fstream>
#include <ios>
#include <string>
#include <string_view>

#include "conf/confError.hpp"
#include "yaml/readerContext.hpp"

using anch::conf::ConfError;
using anch::conf::Section;
using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::ReaderContext;

namespace {

  /*! Values are the texts of the file, whose type is chosen by the application: 01000 is not 1000 */
  constexpr anch::yaml::MappingOptions OPTIONS{.raw_scalars = true};

  /*!
   * Read a scalar
   *
   * \param reader the reader, on the scalar
   *
   * \return its text, empty for null
   */
  std::string
  readScalar(const ReaderContext& reader) {
    return std::string(reader.event() == EventType::VNULL ? std::string_view() : reader.text());
  }

  /*!
   * Read an array
   *
   * \param reader the reader, on the beginning of the array
   *
   * \return its values separated by commas, as the lists of the INI files
   *
   * \throw anch::yaml::MappingError object, array, or value which contains a comma
   */
  std::string
  readArray(ReaderContext& reader) {
    std::string res;
    for(bool first = true ; reader.next() != EventType::END_ARRAY ; first = false) {
      if(reader.event() == EventType::BEGIN_OBJECT || reader.event() == EventType::BEGIN_ARRAY) {
	reader.fail(ErrorCode::UNSUPPORTED, "objects and arrays are not supported in an array");
      }
      const std::string value = readScalar(reader);
      if(value.contains(',')) {
	reader.fail(ErrorCode::UNSUPPORTED, "',' is not supported in the values of an array: it separates them");
      }
      if(!first) {
	res += ',';
      }
      res += value;
    }
    return res;
  }

  /*!
   * Read an object
   *
   * \param reader the reader, on the beginning of the object
   * \param section the section to fill
   *
   * \throw anch::yaml::MappingError on invalid object
   */
  void
  readObject(ReaderContext& reader, Section& section) {
    while(reader.next() != EventType::END_OBJECT) {
      const std::string name(reader.text());
      if(name == "<<") {
	reader.fail(ErrorCode::UNSUPPORTED, "merge keys ('<<') are not supported");
      }
      // A name which contains '.' is a path, as in the INI files
      Section* parent = &section;
      std::string_view path(name);
      for(std::size_t pos = path.find('.') ; pos != std::string_view::npos ; pos = path.find('.')) {
	parent = &parent->section(std::string(path.substr(0, pos)));
	path.remove_prefix(pos + 1);
      }
      const std::string key(path);
      switch(reader.next()) {
      case EventType::BEGIN_OBJECT:
	readObject(reader, parent->section(key));
	break;
      case EventType::BEGIN_ARRAY:
	parent->putValue(key, readArray(reader));
	break;
      default:
	parent->putValue(key, readScalar(reader));
      }
    }
  }

  /*!
   * Read a file, which has one document at most
   *
   * \param reader the reader
   * \param section the section to fill
   *
   * \throw anch::yaml::MappingError on invalid file
   */
  void
  readFile(ReaderContext& reader, Section& section) {
    switch(reader.next()) {
    case EventType::END_STREAM: // empty file, or comments only
      return;
    case EventType::VNULL:
      break;
    case EventType::BEGIN_OBJECT:
      readObject(reader, section);
      break;
    default:
      reader.fail(ErrorCode::UNSUPPORTED, "the root of a configuration file must be an object");
    }
    reader.next(); // end of the document
    if(reader.next() != EventType::END_STREAM) {
      reader.fail(ErrorCode::UNSUPPORTED, "several documents are not supported in a configuration file");
    }
  }

}

void
anch::conf::detail::mergeYaml(const std::filesystem::path& path, Section& section) {
  std::ifstream input(path, std::ios::binary);
  if(!input) {
    throw ConfError("Can not read " + path.string(), ConfError::ErrorCode::NOT_READABLE);
  }
  try {
    ReaderContext reader(input, OPTIONS);
    readFile(reader, section);
  } catch(const anch::yaml::MappingError& error) {
    throw ConfError(path.string() + ": " + error.what(), ConfError::ErrorCode::PARSING_ERROR);
  } catch(const std::ios_base::failure&) { // a directory can be opened, but not read
    throw ConfError("Can not read " + path.string(), ConfError::ErrorCode::NOT_READABLE);
  }
}

#endif // ANCH_CONF_YAML
