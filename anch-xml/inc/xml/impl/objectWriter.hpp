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
#pragma once

#include <stdexcept>
#include <string>

namespace anch::val {

  // Output +
  inline bool
  CheckContext<anch::xml::detail::Output>::enabled(const anch::xml::detail::Output& context) noexcept {
    return context.options().serialize_check_constraints;
  }

  inline void
  CheckContext<anch::xml::detail::Output>::violation(const anch::xml::detail::Output&, const std::string& message) {
    throw anch::xml::MappingError(anch::xml::ErrorCode::CONSTRAINT_VIOLATION, message);
  }

  template<typename F>
  void
  CheckContext<anch::xml::detail::Output>::item(anch::xml::detail::Output&, std::string_view key, F&& check) {
    try {
      std::forward<F>(check)();
    } catch(anch::xml::MappingError& error) {
      error.prependKey(key);
      throw;
    }
  }

  template<typename F>
  void
  CheckContext<anch::xml::detail::Output>::item(anch::xml::detail::Output&, std::size_t index, F&& check) {
    try {
      std::forward<F>(check)();
    } catch(anch::xml::MappingError& error) {
      error.prependIndex(index + 1);
      throw;
    }
  }
  // Output -

}  // anch::val

namespace anch::xml::detail {

  /*!
   * Format a scalar value or raise an error
   *
   * \param value the value
   *
   * \return the text
   */
  template<anch::xml::Scalar V>
  std::string
  formatOrFail(const V& value) {
    try {
      return anch::xml::detail::format(value);
    } catch(const std::invalid_argument& error) { // value of a scalar mapping without text
      throw anch::xml::MappingError(anch::xml::ErrorCode::INVALID_FORMAT, error.what());
    }
  }

  template<typename V>
  void
  writeValue(const V& value, anch::xml::detail::Output& output, std::string_view local, std::string_view uri) {
    if constexpr (anch::val::isNullable<V>()) {
      if(value) {
	writeValue(*value, output, local, uri);
      }
    } else if constexpr (anch::xml::Scalar<V>) {
      const std::string text = formatOrFail(value);
      output.startElement(local, uri);
      output.text(text);
      output.endElement();
    } else if constexpr (anch::val::MapLike<V>) {
      static_assert(std::same_as<typename V::key_type, std::string>, "XML maps have string keys");
      output.startElement(local, uri);
      for(const auto& [key, item] : value) {
	try {
	  output.startElement("entry", uri);
	  writeValue(key, output, "key", uri);
	  writeValue(item, output, "value", uri);
	  output.endElement();
	} catch(anch::xml::MappingError& error) {
	  error.prependKey(key);
	  error.prependField("entry");
	  throw;
	}
      }
      output.endElement();
    } else if constexpr (anch::Described<V>) {
      output.startElement(local, uri);
      anch::xml::ObjectMapper<V>::instance().write(value, output, uri);
      output.endElement();
    } else if constexpr (anch::val::Collection<V>) {
      static_assert(sizeof(V) == 0, "XML collections are fields (repeated elements), they can not be nested");
    } else {
      static_assert(sizeof(V) == 0, "XML values are scalars (anch::xml::Scalar), described objects (anch::Mapping),"
		    " maps, std::optional or pointers of them");
    }
  }

}  // anch::xml::detail
