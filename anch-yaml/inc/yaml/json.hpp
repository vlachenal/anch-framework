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
#pragma once

#include "anch-yaml-export.hpp"

#include <istream>
#include <ostream>
#include <string>
#include <string_view>

#include "yaml/mappingError.hpp"
#include "yaml/mappingOptions.hpp"

namespace anch::yaml {

  /*!
   * Convert a YAML document to JSON.\n
   * The JSON text is written without white spaces, with the fields in the order of the document. Values are the ones
   * of \ref ReaderContext : numbers keep all their digits, names of the fields are strings, aliases are replaced by
   * their nodes.\n
   * An input without document gives \c null . Documents which JSON can not have are refused ( \c UNSUPPORTED ):
   * several documents, infinite numbers and \c .nan .\n
   * The JSON text can be larger than the document: up to about 6 times the size of the text and of the aliased
   * values (escaped control characters, names of the fields without value), which the options limit.
   *
   * \param yaml the text of the document
   * \param json the output stream. It has received the beginning of the JSON text when an error is raised.
   * \param options the options (limits ; \ref MappingOptions::raw_scalars "raw_scalars" is ignored)
   *
   * \throw anch::yaml::MappingError on invalid document, on limit, or on document which JSON can not have
   *
   * \since 0.5
   */
  ANCH_YAML_EXPORT void toJson(std::string_view yaml, std::ostream& json,
			       const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Convert a YAML document to JSON, as \ref toJson(std::string_view,std::ostream&,const MappingOptions&) "above"
   *
   * \param yaml the input stream, read until its end
   * \param json the output stream. It has received the beginning of the JSON text when an error is raised.
   * \param options the options (limits)
   *
   * \throw anch::yaml::MappingError on invalid document, on limit, or on document which JSON can not have
   *
   * \since 0.5
   */
  ANCH_YAML_EXPORT void toJson(std::istream& yaml, std::ostream& json,
			       const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Convert a YAML document to JSON, as \ref toJson(std::string_view,std::ostream&,const MappingOptions&) "above"
   *
   * \param yaml the text of the document
   * \param options the options (limits)
   *
   * \return the JSON text
   *
   * \throw anch::yaml::MappingError on invalid document, on limit, or on document which JSON can not have
   *
   * \since 0.5
   */
  ANCH_YAML_EXPORT std::string toJson(std::string_view yaml, const anch::yaml::MappingOptions& options
				      = anch::yaml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Convert a YAML document to JSON, as \ref toJson(std::string_view,std::ostream&,const MappingOptions&) "above"
   *
   * \param yaml the input stream, read until its end
   * \param options the options (limits)
   *
   * \return the JSON text
   *
   * \throw anch::yaml::MappingError on invalid document, on limit, or on document which JSON can not have
   *
   * \since 0.5
   */
  ANCH_YAML_EXPORT std::string toJson(std::istream& yaml, const anch::yaml::MappingOptions& options
				      = anch::yaml::DEFAULT_MAPPING_OPTIONS);

}  // anch::yaml
