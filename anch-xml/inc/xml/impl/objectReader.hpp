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

#include <algorithm>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace anch::val {

  // Reader context +
  inline bool
  CheckContext<anch::xml::ReaderContext>::enabled(const anch::xml::ReaderContext& context) noexcept {
    return context.options().deserialize_check_constraints;
  }

  inline void
  CheckContext<anch::xml::ReaderContext>::violation(const anch::xml::ReaderContext& context,
						    const std::string& message) {
    context.fail(anch::xml::ErrorCode::CONSTRAINT_VIOLATION, message);
  }

  template<typename F>
  void
  CheckContext<anch::xml::ReaderContext>::item(anch::xml::ReaderContext&, std::string_view key, F&& check) {
    try {
      std::forward<F>(check)();
    } catch(anch::xml::MappingError& error) {
      error.prependKey(key);
      throw;
    }
  }

  template<typename F>
  void
  CheckContext<anch::xml::ReaderContext>::item(anch::xml::ReaderContext&, std::size_t index, F&& check) {
    try {
      std::forward<F>(check)();
    } catch(anch::xml::MappingError& error) {
      error.prependIndex(index + 1);
      throw;
    }
  }
  // Reader context -

}  // anch::val

namespace anch::xml::detail {

  /*!
   * Parse a scalar value or raise an error
   *
   * \param text the text
   * \param value the value
   * \param reader the reader context
   * \param collapse collapse the white spaces of a string
   */
  template<anch::xml::Scalar V>
  void
  parseOrFail(std::string_view text, V& value, const anch::xml::ReaderContext& reader, bool collapse = false) {
    bool parsed;
    if constexpr (std::same_as<V, std::string>) {
      parsed = true;
      if(collapse) {
	value = anch::xml::detail::collapse(text);
      } else {
	value.assign(text);
      }
    } else {
      static_cast<void>(collapse);
      parsed = anch::xml::detail::parse(text, value);
    }
    if(!parsed) {
      reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "invalid value '" + std::string(text) + "'");
    }
  }

  /*!
   * Check the \c xsi attributes of a value which is not nil: \c xsi:type is not supported, \c xsi:nil="true" is
   * refused (value which is not nullable), other ones are \c xsi:schemaLocation and
   * \c xsi:noNamespaceSchemaLocation
   *
   * \param reader the reader context
   */
  inline void
  checkXsi(const anch::xml::ReaderContext& reader) {
    for(const anch::xml::Attribute& attribute : reader.attributes()) {
      if(attribute.name.uri != XSI_URI) {
	continue;
      }
      const std::string_view local = attribute.name.local;
      if(local == "type") {
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "xsi:type is not supported");
      }
      if(local == "nil") {
	const std::string_view value = trim(attribute.value);
	if(value == "true" || value == "1") {
	  reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "xsi:nil on a value which is not nullable");
	}
	if(value != "false" && value != "0") {
	  reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "xsi:nil is not a boolean");
	}
      } else if(local != "schemaLocation" && local != "noNamespaceSchemaLocation") {
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "unknown attribute 'xsi:" + std::string(local) + "'");
      }
    }
  }

  /*!
   * Check the attributes of an element which has no attribute field: \c xsi and \c xml attributes only
   *
   * \param reader the reader context
   */
  inline void
  checkNoAttribute(const anch::xml::ReaderContext& reader) {
    checkXsi(reader);
    if(reader.options().deserialize_ignore_unknown_field) {
      return;
    }
    for(const anch::xml::Attribute& attribute : reader.attributes()) {
      if(attribute.name.uri != XSI_URI && attribute.name.uri != XML_URI) {
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "unknown attribute '" + std::string(attribute.name.local) + "'");
      }
    }
  }

  /*!
   * Read the text of an element which has no child element (the reader is on its start, it is on its end after the
   * call)
   *
   * \param reader the reader context
   *
   * \return the text
   */
  inline std::string
  readText(anch::xml::ReaderContext& reader) {
    checkNoAttribute(reader);
    std::string text;
    while(true) {
      switch(reader.next()) {
      case anch::xml::EventType::TEXT:
	text += reader.text();
	break;
      case anch::xml::EventType::START_ELEMENT:
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD,
		    "unexpected element '" + std::string(reader.name().local) + "' in a value");
      case anch::xml::EventType::END_ELEMENT:
	return text;
      default:
	break;
      }
    }
  }

  /*!
   * Check if the current element is nil ( \c xsi:nil="true" )
   *
   * \param reader the reader context
   *
   * \return \c true for a nil element
   */
  inline bool
  isNil(const anch::xml::ReaderContext& reader) {
    const std::optional<std::string_view> nil = reader.attribute("nil", XSI_URI);
    return nil && (trim(*nil) == "true" || trim(*nil) == "1");
  }

  /*!
   * Read a nil element: \c xsi and \c xml attributes only (other ones are unknown fields), no content (as XML
   * Schema: no text, even white spaces, and no element)
   *
   * \param reader the reader context (on the element start, on its end after the call)
   */
  inline void
  readNil(anch::xml::ReaderContext& reader) {
    for(const anch::xml::Attribute& attribute : reader.attributes()) {
      if(attribute.name.uri == XSI_URI && attribute.name.local == "type") {
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "xsi:type is not supported");
      }
      if(attribute.name.uri != XSI_URI && attribute.name.uri != XML_URI
	 && !reader.options().deserialize_ignore_unknown_field) {
	reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "unknown attribute '" + std::string(attribute.name.local)
		    + "' of a nil element");
      }
    }
    while(true) {
      switch(reader.next()) {
      case anch::xml::EventType::END_ELEMENT:
	return;
      case anch::xml::EventType::TEXT:
      case anch::xml::EventType::START_ELEMENT:
	reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "a nil element has no content");
      default:
	break;
      }
    }
  }

  /*!
   * Handle an unknown element: skip it or raise an error
   *
   * \param reader the reader context
   */
  inline void
  unknownElement(anch::xml::ReaderContext& reader) {
    if(!reader.options().deserialize_ignore_unknown_field) {
      reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "unknown element '" + std::string(reader.name().local) + "'");
    }
    reader.skip();
  }

  /*!
   * Insert an item at the end of a collection
   *
   * \param collection the collection
   * \param item the item
   */
  template<typename P, typename I>
  void
  insertItem(P& collection, I&& item) {
    if constexpr (requires { collection.push_back(std::forward<I>(item)); }) {
      collection.push_back(std::forward<I>(item));
    } else {
      collection.insert(std::forward<I>(item));
    }
  }

  /*!
   * Read a map: entries with a key and a value
   *
   * \param value the map
   * \param reader the reader context
   */
  template<typename V>
  void
  readMap(V& value, anch::xml::ReaderContext& reader) {
    static_assert(std::same_as<typename V::key_type, std::string>, "XML maps have string keys");
    checkNoAttribute(reader);
    const std::string uri(reader.name().uri);
    while(true) {
      const anch::xml::EventType event = reader.next();
      if(event == anch::xml::EventType::END_ELEMENT) {
	return;
      }
      if(event == anch::xml::EventType::TEXT) {
	if(!reader.whitespace()) {
	  reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "unexpected text in a map");
	}
	continue;
      }
      if(event != anch::xml::EventType::START_ELEMENT) {
	continue;
      }
      if(reader.name().local != "entry" || reader.name().uri != uri) {
	unknownElement(reader);
	continue;
      }
      checkNoAttribute(reader);
      std::optional<std::string> key;
      std::optional<typename V::mapped_type> item;
      try {
	while(true) {
	  const anch::xml::EventType entry = reader.next();
	  if(entry == anch::xml::EventType::END_ELEMENT) {
	    break;
	  }
	  if(entry == anch::xml::EventType::TEXT) {
	    if(!reader.whitespace()) {
	      reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "unexpected text in a map entry");
	    }
	    continue;
	  }
	  if(entry != anch::xml::EventType::START_ELEMENT) {
	    continue;
	  }
	  if(reader.name().uri == uri && reader.name().local == "key" && !key && !item) {
	    key = readText(reader);
	  } else if(reader.name().uri == uri && reader.name().local == "value" && key && !item) {
	    item.emplace();
	    try {
	      readValue(*item, reader);
	    } catch(anch::xml::MappingError& error) {
	      error.prependField("value");
	      error.prependKey(*key);
	      throw;
	    }
	  } else if(reader.name().uri == uri && (reader.name().local == "key" || reader.name().local == "value")) {
	    reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD, "map entry has a key then a value");
	  } else {
	    unknownElement(reader);
	  }
	}
	if(!key || !item) {
	  reader.fail(anch::xml::ErrorCode::MISSING_FIELD, "map entry has a key then a value");
	}
      } catch(anch::xml::MappingError& error) {
	error.prependField("entry");
	throw;
      }
      value.insert_or_assign(std::move(*key), std::move(*item));
    }
  }

  template<typename V>
  void
  readValue(V& value, anch::xml::ReaderContext& reader) {
    if constexpr (anch::val::isNullable<V>()) {
      using U = anch::val::detail::Unwrap<V>;
      if(isNil(reader)) {
	value = V();
	readNil(reader);
	return;
      }
      if constexpr (std::is_pointer_v<V>) {
	std::unique_ptr<U> item = std::make_unique<U>();
	readValue(*item, reader);
	value = item.release();
      } else if constexpr (requires { value.emplace(); }) {
	value.emplace();
	readValue(*value, reader);
      } else if constexpr (requires { std::shared_ptr<U>(value); }) {
	value = std::make_shared<U>();
	readValue(*value, reader);
      } else {
	value = std::make_unique<U>();
	readValue(*value, reader);
      }
    } else if constexpr (anch::xml::Scalar<V>) {
      const std::string text = readText(reader);
      parseOrFail(text, value, reader);
    } else if constexpr (anch::val::MapLike<V>) {
      readMap(value, reader);
    } else if constexpr (anch::Described<V>) {
      anch::xml::ObjectMapper<V>::instance().read(value, reader);
    } else if constexpr (anch::val::Collection<V>) {
      static_assert(sizeof(V) == 0, "XML collections are fields (repeated elements), they can not be nested");
    } else {
      static_assert(sizeof(V) == 0, "XML values are scalars (anch::xml::Scalar), described objects (anch::Mapping),"
		    " maps, std::optional or pointers of them");
    }
  }

}  // anch::xml::detail
