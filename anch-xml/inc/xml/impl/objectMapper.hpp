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

namespace anch::xml::detail {

  /*! Value type of a field: the type of a \c std::optional or a pointer, the field type otherwise */
  template<typename P>
  using ValueType = std::conditional_t<anch::val::isNullable<P>(), anch::val::detail::Unwrap<P>, P>;

  /*! Collection of values (repeated elements), strings and maps excluded */
  template<typename P>
  concept Repeated = anch::val::Collection<P> && !std::same_as<P, std::string>;

  /*! Field option in a pack */
  template<typename O, typename... C>
  constexpr bool
  hasOption() noexcept {
    return (std::same_as<std::remove_cvref_t<C>, O> || ...);
  }

  /*!
   * Wrapper name of a field
   *
   * \param constraints the constraints and options
   *
   * \return the wrapper name, empty without \ref anch::xml::wrapped option
   */
  template<typename... C>
  std::string
  wrapperOf(const C&... constraints) {
    std::string name;
    ([&name](const auto& constraint) {
      if constexpr (std::same_as<std::remove_cvref_t<decltype(constraint)>, anch::xml::WrappedOption>) {
	name = constraint.name;
      }
    }(constraints), ...);
    return name;
  }

  /*!
   * XML name of a field
   *
   * \param field the field name
   * \param constraints the constraints and options
   *
   * \return the name of the \ref anch::xml::name option, the field name without it
   */
  template<typename... C>
  std::string
  nameOf(const std::string& field, const C&... constraints) {
    std::string name = field;
    ([&name](const auto& constraint) {
      if constexpr (std::same_as<std::remove_cvref_t<decltype(constraint)>, anch::xml::NameOption>) {
	name = constraint.name;
      }
    }(constraints), ...);
    return name;
  }

  /*!
   * Namespace of a field
   *
   * \param constraints the constraints and options
   *
   * \return the namespace, \c std::nullopt without \ref anch::xml::ns option
   */
  template<typename... C>
  std::optional<std::string>
  namespaceOf(const C&... constraints) {
    std::optional<std::string> uri;
    ([&uri](const auto& constraint) {
      if constexpr (std::same_as<std::remove_cvref_t<decltype(constraint)>, anch::xml::NamespaceOption>) {
	uri = constraint.uri;
      }
    }(constraints), ...);
    return uri;
  }

  /*!
   * Check the constraints of a value
   *
   * \param value the value
   * \param context the reader context or the output
   * \param constraints the constraints and options
   */
  template<typename P, typename X, typename... C>
  void
  check(const P& value, X& context, const C&... constraints) {
    if constexpr (anch::val::hasValueConstraints<std::remove_cvref_t<C>...>()) {
      anch::val::detail::checkConstraints(value, context, constraints...);
    } else {
      static_cast<void>(value);
      static_cast<void>(context);
      ((void)constraints, ...);
    }
  }

  /*!
   * Check if a value is absent: null, or empty collection
   *
   * \param value the value
   *
   * \return \c true for an absent value
   */
  template<typename P>
  bool
  absent(const P& value) {
    if constexpr (anch::val::isNullable<P>()) {
      return !value;
    } else if constexpr (anch::val::Collection<P> || anch::val::MapLike<P>) {
      return std::ranges::empty(value);
    } else {
      static_cast<void>(value);
      return false;
    }
  }

}  // anch::xml::detail

namespace anch::xml {

  // Constructors +
  template<typename T>
  ObjectMapper<T>::ObjectMapper(): _attributes(), _elements(), _text() {
    static_assert(anch::Described<T>, "T has to be described by an anch::Mapping<T> specialization (mapping.hpp),"
		  " declared in the header of T");
    anch::describe<T>(*this);
    if(_text && !_elements.empty()) {
      throw std::logic_error("XML text field with element fields");
    }
    _attributes.shrink_to_fit();
    _elements.shrink_to_fit();
  }
  // Constructors -

  // Methods +
  template<typename T>
  const ObjectMapper<T>&
  ObjectMapper<T>::instance() {
    static const ObjectMapper<T> mapper;
    return mapper;
  }

  template<typename T>
  void
  ObjectMapper<T>::missing(const anch::xml::ReaderContext& reader, const std::string& name) {
    anch::xml::MappingError error(anch::xml::ErrorCode::MISSING_FIELD, "required field is missing", reader.line(),
				  std::max<std::size_t>(reader.column(), 1));
    error.prependField(name);
    throw error;
  }

  template<typename T>
  template<typename P, typename G, typename S, typename... C>
  void
  ObjectMapper<T>::add(const std::string& field, G get, S set, C&&... constraints) {
    static_assert(!std::is_reference_v<P>, "XML fields can not be references");
    using V = anch::xml::detail::ValueType<P>;
    constexpr bool required = anch::val::isRequired<std::remove_cvref_t<C>...>();
    constexpr bool attribute = anch::xml::detail::hasOption<anch::xml::AttributeOption, C...>();
    constexpr bool text = anch::xml::detail::hasOption<anch::xml::TextOption, C...>();
    constexpr bool collapse = anch::xml::detail::hasOption<anch::xml::CollapseOption, C...>();
    constexpr bool readable = !std::is_null_pointer_v<S>;
    constexpr bool writable = !std::is_null_pointer_v<G>;
    static_assert(!(attribute && text), "an XML field can not be an attribute and the text");
    static_assert(!anch::xml::detail::hasOption<anch::xml::WrappedOption, C...>() || anch::xml::detail::Repeated<P>,
		  "anch::xml::wrapped is an option of collections");
    static_assert(!collapse || std::same_as<V, std::string>, "anch::xml::collapse is an option of strings");
    static_assert(!(text && anch::xml::detail::hasOption<anch::xml::NameOption, C...>()),
		  "anch::xml::name is not an option of the text");
    const std::string name = anch::xml::detail::nameOf(field, constraints...);
    const std::string wrapper = anch::xml::detail::wrapperOf(constraints...);
    std::optional<std::string> uri = anch::xml::detail::namespaceOf(constraints...);

    if constexpr (attribute || text) {
      // Attribute or text: scalar, or std::optional of a scalar +
      static_assert(anch::xml::Scalar<P> || (anch::val::isNullable<P>()
					     && std::same_as<P, std::optional<anch::val::detail::Unwrap<P>>>
					     && anch::xml::Scalar<V>),
		    "XML attributes and texts are scalars (anch::xml::Scalar) or std::optional of scalars");
      TextField field{attribute ? name : std::string(), uri.value_or(std::string()), required, {}, {}};
      if constexpr (readable) {
	field.read = [set, ...cts = constraints](T& obj, std::string_view value, anch::xml::ReaderContext& reader) {
	  V item{};
	  anch::xml::detail::parseOrFail(value, item, reader, collapse);
	  anch::xml::detail::check(item, reader, cts...);
	  set(obj, P(std::move(item)));
	};
      }
      if constexpr (writable) {
	field.write = [get, ...cts = constraints](const T& obj, anch::xml::detail::Output& output)
	  -> std::optional<std::string> {
	  decltype(auto) value = std::invoke(get, obj);
	  if constexpr (required) {
	    if(output.options().serialize_check_constraints && anch::xml::detail::absent(value)) {
	      throw anch::xml::MappingError(anch::xml::ErrorCode::MISSING_FIELD, "required field is missing");
	    }
	  }
	  anch::xml::detail::check(value, output, cts...);
	  if constexpr (anch::val::isNullable<P>()) {
	    if(!value) {
	      return std::nullopt;
	    }
	    return anch::xml::detail::formatOrFail(*value);
	  } else {
	    return anch::xml::detail::formatOrFail(value);
	  }
	};
      }
      if constexpr (attribute) {
	_attributes.push_back(std::move(field));
      } else {
	if(_text) {
	  throw std::logic_error("XML type with two text fields");
	}
	_text = std::move(field);
      }
      // Attribute or text: scalar, or std::optional of a scalar -

    } else if constexpr (anch::xml::detail::Repeated<P>) {
      // Collection: repeated elements, or items in a wrapper +
      using I = std::ranges::range_value_t<P>;
      static_assert(!anch::xml::detail::Repeated<anch::xml::detail::ValueType<I>>,
		    "XML collections can not be nested");
      ElementField field{wrapper.empty() ? name : wrapper, uri, required, wrapper.empty(), {}, {}, {}};
      if constexpr (readable) {
	field.read = [name, wrapped = !wrapper.empty()](T&, anch::xml::ReaderContext& reader, State& state) {
	  if(!state) {
	    state = std::make_shared<P>();
	  }
	  P& collection = *static_cast<P*>(state.get());
	  if(!wrapped) {
	    I item{};
	    anch::xml::detail::readValue(item, reader);
	    anch::xml::detail::insertItem(collection, std::move(item));
	    return;
	  }
	  anch::xml::detail::checkNoAttribute(reader);
	  const std::string itemUri(reader.name().uri);
	  std::size_t index = 0;
	  while(true) {
	    const anch::xml::EventType event = reader.next();
	    if(event == anch::xml::EventType::END_ELEMENT) {
	      return;
	    }
	    if(event == anch::xml::EventType::TEXT) {
	      if(!reader.whitespace()) {
		reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "unexpected text in '" + std::string(reader.name().local)
			    + "'");
	      }
	      continue;
	    }
	    if(event != anch::xml::EventType::START_ELEMENT) {
	      continue;
	    }
	    if(reader.name().local != name || reader.name().uri != itemUri) {
	      anch::xml::detail::unknownElement(reader);
	      continue;
	    }
	    ++index;
	    I item{};
	    try {
	      anch::xml::detail::readValue(item, reader);
	    } catch(anch::xml::MappingError& error) {
	      error.prependIndex(index);
	      error.prependField(name);
	      throw;
	    }
	    anch::xml::detail::insertItem(collection, std::move(item));
	  }
	};
	field.finish = [set, ...cts = constraints](T& obj, anch::xml::ReaderContext& reader, State& state) {
	  P& collection = *static_cast<P*>(state.get());
	  anch::xml::detail::check(collection, reader, cts...);
	  set(obj, std::move(collection));
	};
      }
      if constexpr (writable) {
	field.write = [name, wrapper, get, ...cts = constraints](const T& obj, anch::xml::detail::Output& output,
								 std::string_view itemUri) {
	  decltype(auto) collection = std::invoke(get, obj);
	  if constexpr (required) {
	    if(output.options().serialize_check_constraints && anch::xml::detail::absent(collection)) {
	      throw anch::xml::MappingError(anch::xml::ErrorCode::MISSING_FIELD, "required field is missing");
	    }
	  }
	  anch::xml::detail::check(collection, output, cts...);
	  if(!wrapper.empty()) {
	    output.startElement(wrapper, itemUri);
	  }
	  std::size_t index = 0;
	  for(const auto& item : collection) {
	    ++index;
	    try {
	      anch::xml::detail::writeValue(item, output, name, itemUri);
	    } catch(anch::xml::MappingError& error) {
	      error.prependIndex(index);
	      if(!wrapper.empty()) {
		error.prependField(name);
	      }
	      throw;
	    }
	  }
	  if(!wrapper.empty()) {
	    output.endElement();
	  }
	};
      }
      _elements.push_back(std::move(field));
      // Collection: repeated elements, or items in a wrapper -

    } else {
      // Element: scalar, described object, map, std::optional or pointer +
      ElementField field{name, uri, required, false, {}, {}, {}};
      if constexpr (readable) {
	field.read = [set, ...cts = constraints](T& obj, anch::xml::ReaderContext& reader, State&) {
	  P value{};
	  if constexpr (anch::xml::Scalar<P> && collapse) {
	    const std::string content = anch::xml::detail::readText(reader);
	    anch::xml::detail::parseOrFail(content, value, reader, true);
	  } else {
	    anch::xml::detail::readValue(value, reader);
	  }
	  anch::xml::detail::check(value, reader, cts...);
	  set(obj, std::move(value));
	};
      }
      if constexpr (writable) {
	field.write = [name, get, ...cts = constraints](const T& obj, anch::xml::detail::Output& output,
							std::string_view elementUri) {
	  decltype(auto) value = std::invoke(get, obj);
	  if constexpr (required) {
	    if(output.options().serialize_check_constraints && anch::xml::detail::absent(value)) {
	      throw anch::xml::MappingError(anch::xml::ErrorCode::MISSING_FIELD, "required field is missing");
	    }
	  }
	  anch::xml::detail::check(value, output, cts...);
	  anch::xml::detail::writeValue(value, output, name, elementUri);
	};
      }
      _elements.push_back(std::move(field));
      // Element: scalar, described object, map, std::optional or pointer -
    }
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  ObjectMapper<T>&
  ObjectMapper<T>::registerField(const std::string& name, P T::* member, C&&... constraints) {
    add<P>(name,
	   [member](const T& obj) -> const P& { return obj.*member; },
	   [member](T& obj, P&& value) { obj.*member = std::move(value); },
	   std::forward<C>(constraints)...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  ObjectMapper<T>&
  ObjectMapper<T>::registerField(const std::string& name, std::function<P(const T&)> getter, C&&... constraints) {
    add<P>(name, std::move(getter), nullptr, std::forward<C>(constraints)...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  ObjectMapper<T>&
  ObjectMapper<T>::registerField(const std::string& name, std::function<void(T&, const P&)> setter,
				 C&&... constraints) {
    add<P>(name, nullptr, [setter](T& obj, P&& value) { setter(obj, value); }, std::forward<C>(constraints)...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  ObjectMapper<T>&
  ObjectMapper<T>::registerField(const std::string& name, std::function<P(const T&)> getter,
				 std::function<void(T&, const P&)> setter, C&&... constraints) {
    add<P>(name, std::move(getter), [setter](T& obj, P&& value) { setter(obj, value); },
	   std::forward<C>(constraints)...);
    return *this;
  }

  template<typename T>
  void
  ObjectMapper<T>::read(T& value, anch::xml::ReaderContext& reader) const {
    const anch::xml::MappingOptions& options = reader.options();
    const bool check = options.deserialize_check_constraints;
    const std::string uri(reader.name().uri);
    anch::xml::detail::checkXsi(reader);
    // Attributes +
    std::vector<bool> attributes(_attributes.size(), false);
    for(const anch::xml::Attribute& attribute : reader.attributes()) {
      if(attribute.name.uri == anch::xml::detail::XSI_URI || attribute.name.uri == anch::xml::detail::XML_URI) {
	continue;
      }
      std::size_t index = 0;
      while(index < _attributes.size()
	    && (!_attributes[index].read || _attributes[index].name != attribute.name.local
		|| _attributes[index].uri != attribute.name.uri)) {
	++index;
      }
      if(index == _attributes.size()) {
	if(!options.deserialize_ignore_unknown_field) {
	  reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD,
		      "unknown attribute '" + std::string(attribute.name.local) + "'");
	}
	continue;
      }
      try {
	_attributes[index].read(value, attribute.value, reader);
      } catch(anch::xml::MappingError& error) {
	error.prependField("@" + _attributes[index].name);
	throw;
      }
      attributes[index] = true;
    }
    if(check) {
      for(std::size_t index = 0 ; index < _attributes.size() ; ++index) {
	if(_attributes[index].required && _attributes[index].read && !attributes[index]) {
	  missing(reader, "@" + _attributes[index].name);
	}
      }
    }
    // Attributes -
    // Content +
    std::vector<State> states(_elements.size());
    std::vector<std::size_t> counts(_elements.size(), 0);
    std::size_t cursor = 0;
    std::string text;
    const auto matches = [this, &reader, &uri](std::size_t index) -> bool {
      const ElementField& field = _elements[index];
      return field.read && reader.name().local == field.element
	&& reader.name().uri == (field.uri ? std::string_view(*field.uri) : std::string_view(uri));
    };
    while(true) {
      const anch::xml::EventType event = reader.next();
      if(event == anch::xml::EventType::END_ELEMENT) {
	break;
      }
      if(event == anch::xml::EventType::TEXT) {
	if(_text) {
	  text += reader.text();
	} else if(!reader.whitespace()) {
	  reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "unexpected text");
	}
	continue;
      }
      if(event != anch::xml::EventType::START_ELEMENT) {
	continue;
      }
      std::size_t index = cursor;
      while(index < _elements.size() && !matches(index)) {
	++index;
      }
      if(index == _elements.size()) {
	for(std::size_t previous = 0 ; previous < cursor ; ++previous) {
	  if(matches(previous)) {
	    reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD,
			"element '" + std::string(reader.name().local) + "' is out of order or repeated");
	  }
	}
	anch::xml::detail::unknownElement(reader);
	continue;
      }
      if(check) {
	for(std::size_t skipped = cursor ; skipped < index ; ++skipped) {
	  if(_elements[skipped].required && counts[skipped] == 0) {
	    missing(reader, _elements[skipped].element);
	  }
	}
      }
      const ElementField& field = _elements[index];
      try {
	field.read(value, reader, states[index]);
      } catch(anch::xml::MappingError& error) {
	if(field.repeated) {
	  error.prependIndex(counts[index] + 1);
	}
	error.prependField(field.element);
	throw;
      }
      ++counts[index];
      cursor = field.repeated ? index : index + 1;
    }
    // Content -
    if(_text && _text->read) {
      try {
	_text->read(value, text, reader);
      } catch(anch::xml::MappingError& error) {
	error.prependField("text()");
	throw;
      }
    }
    if(check) {
      for(std::size_t index = cursor ; index < _elements.size() ; ++index) {
	if(_elements[index].required && _elements[index].read && counts[index] == 0) {
	  missing(reader, _elements[index].element);
	}
      }
    }
    for(std::size_t index = 0 ; index < _elements.size() ; ++index) {
      if(states[index]) {
	try {
	  _elements[index].finish(value, reader, states[index]);
	} catch(anch::xml::MappingError& error) {
	  error.prependField(_elements[index].element);
	  throw;
	}
      }
    }
  }

  template<typename T>
  void
  ObjectMapper<T>::write(const T& value, anch::xml::detail::Output& output, std::string_view uri) const {
    for(const TextField& field : _attributes) {
      if(!field.write) {
	continue;
      }
      try {
	const std::optional<std::string> text = field.write(value, output);
	if(text) {
	  output.attribute(field.name, field.uri, *text);
	}
      } catch(anch::xml::MappingError& error) {
	error.prependField("@" + field.name);
	throw;
      }
    }
    for(const ElementField& field : _elements) {
      if(!field.write) {
	continue;
      }
      try {
	field.write(value, output, field.uri ? std::string_view(*field.uri) : uri);
      } catch(anch::xml::MappingError& error) {
	error.prependField(field.element);
	throw;
      }
    }
    if(_text && _text->write) {
      try {
	const std::optional<std::string> text = _text->write(value, output);
	if(text) {
	  output.text(*text);
	}
      } catch(anch::xml::MappingError& error) {
	error.prependField("text()");
	throw;
      }
    }
  }
  // Methods -

}  // anch::xml
