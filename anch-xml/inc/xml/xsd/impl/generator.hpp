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
#include <cmath>
#include <format>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <type_traits>

namespace anch::xml::xsd::detail {

  /*! Pattern of the UUID values */
  inline constexpr std::string_view UUID_PATTERN
  = "[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}";

  /*! Pattern of the RFC 3339 times (partial-time) */
  inline constexpr std::string_view TIME_PATTERN = "\\d{2}:\\d{2}:\\d{2}(\\.\\d+)?";

  /*! Pattern of the RFC 3339 offsets */
  inline constexpr std::string_view OFFSET_PATTERN = "(Z|[+\\-]\\d{2}:\\d{2})";

  /*! Pattern of the RFC 3339 dates (full-date) */
  inline constexpr std::string_view DATE_PATTERN = "\\d{4}-\\d{2}-\\d{2}";

  // Constraints types +
  template<typename X>
  struct IsMinimum: std::false_type {};

  template<typename N>
  struct IsMinimum<anch::val::Minimum<N>>: std::true_type {};

  template<typename X>
  struct IsMaximum: std::false_type {};

  template<typename N>
  struct IsMaximum<anch::val::Maximum<N>>: std::true_type {};

  template<typename X>
  struct IsMultipleOf: std::false_type {};

  template<typename N>
  struct IsMultipleOf<anch::val::MultipleOf<N>>: std::true_type {};

  template<typename X>
  struct IsAllowed: std::false_type {};

  template<typename A>
  struct IsAllowed<anch::val::Allowed<A>>: std::true_type {};

  template<typename X>
  struct IsItems: std::false_type {};

  template<typename... C>
  struct IsItems<anch::val::Items<C...>>: std::true_type {};

  template<typename X>
  struct IsCustom: std::false_type {};

  template<typename V>
  struct IsCustom<anch::val::Custom<V>>: std::true_type {};

  /*! Constraint which is neither \c required nor a field option */
  template<typename X>
  constexpr bool
  isConstraint() noexcept {
    using C = std::remove_cvref_t<X>;
    return !std::same_as<C, anch::val::Required> && !anch::FieldOption<C>;
  }
  // Constraints types -

  /*!
   * Description of a constraint (annotations and warnings)
   *
   * \param constraint the constraint
   *
   * \return the description
   */
  template<typename X>
  std::string
  describeConstraint(const X& constraint) {
    using C = std::remove_cvref_t<X>;
    if constexpr (std::same_as<C, anch::val::MinLength>) {
      return "minLength " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MaxLength>) {
      return "maxLength " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::Length>) {
      return "length " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MinItems>) {
      return "minItems " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MaxItems>) {
      return "maxItems " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MinProperties>) {
      return "minProperties " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MaxProperties>) {
      return "maxProperties " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::TotalDigits>) {
      return "totalDigits " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::FractionDigits>) {
      return "fractionDigits " + std::to_string(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::Pattern>) {
      return (constraint.syntax == anch::val::PatternSyntax::XSD ? "pattern '" : "pattern (ECMAScript) '")
	+ constraint.source + "'";
    } else if constexpr (anch::xml::xsd::detail::IsMinimum<C>::value) {
      return (constraint.exclusive ? "exclusiveMinimum " : "minimum ") + std::format("{}", constraint.value);
    } else if constexpr (anch::xml::xsd::detail::IsMaximum<C>::value) {
      return (constraint.exclusive ? "exclusiveMaximum " : "maximum ") + std::format("{}", constraint.value);
    } else if constexpr (anch::xml::xsd::detail::IsMultipleOf<C>::value) {
      return "multipleOf " + std::format("{}", constraint.value);
    } else if constexpr (anch::xml::xsd::detail::IsAllowed<C>::value) {
      return "allowed values";
    } else if constexpr (std::same_as<C, anch::val::Format>) {
      return "format '" + constraint.name + "'";
    } else if constexpr (std::same_as<C, anch::val::UniqueItems>) {
      return "uniqueItems";
    } else if constexpr (anch::xml::xsd::detail::IsCustom<C>::value) {
      return constraint.message.empty() ? std::string("custom constraint")
	: "custom constraint (" + constraint.message + ")";
    } else if constexpr (anch::xml::xsd::detail::IsItems<C>::value) {
      return "items constraints";
    } else {
      return "constraint";
    }
  }

  /*!
   * Lexical form of an allowed value
   *
   * \param value the value
   *
   * \return the lexical form, \c std::nullopt when the value is not a scalar
   */
  template<typename A>
  std::optional<std::string>
  lexical(const A& value) {
    if constexpr (anch::xml::Scalar<A>) {
      return anch::xml::detail::format(value);
    } else if constexpr (std::convertible_to<const A&, std::string_view>) {
      return std::string(std::string_view(value));
    } else {
      return std::nullopt;
    }
  }

  /*!
   * Built-in type of a scalar value type
   *
   * \param builder the simple type builder
   * \param collapse \ref anch::xml::collapse option
   */
  template<typename V>
  void
  builtinOf(anch::xml::xsd::detail::SimpleBuilder& builder, bool collapse) {
    using anch::xml::xsd::detail::Kind;
    if constexpr (std::same_as<V, std::string>) {
      builder.builtin = collapse ? "token" : "string";
    } else if constexpr (std::same_as<V, bool>) {
      builder.builtin = "boolean";
      builder.kind = Kind::BOOLEAN;
    } else if constexpr (std::integral<V>) {
      builder.kind = Kind::DECIMAL;
      if constexpr (std::is_signed_v<V>) {
	builder.builtin = (sizeof(V) == 1) ? "byte" : (sizeof(V) == 2) ? "short" : (sizeof(V) == 4) ? "int" : "long";
      } else {
	builder.builtin = (sizeof(V) == 1) ? "unsignedByte" : (sizeof(V) == 2) ? "unsignedShort"
	  : (sizeof(V) == 4) ? "unsignedInt" : "unsignedLong";
      }
    } else if constexpr (std::floating_point<V>) {
      builder.kind = Kind::FLOAT;
      builder.builtin = std::same_as<V, float> ? "float" : "double";
#ifdef ANCH_UUID
    } else if constexpr (std::same_as<V, anch::UUID>) {
      builder.builtin = "string";
      builder.pattern(std::string(UUID_PATTERN));
#endif
#ifdef ANCH_DATE
    } else if constexpr (std::same_as<V, anch::date::DateTime>) {
      builder.kind = Kind::DATE;
      builder.builtin = "dateTime";
      builder.pattern(std::string(DATE_PATTERN) + "T" + std::string(TIME_PATTERN) + std::string(OFFSET_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::Date>) {
      builder.kind = Kind::DATE;
      builder.builtin = "date";
      builder.pattern(std::string(DATE_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::Time>) {
      builder.kind = Kind::DATE;
      builder.builtin = "time";
      builder.pattern(std::string(TIME_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::OffsetTime>) {
      builder.kind = Kind::DATE;
      builder.builtin = "time";
      builder.pattern(std::string(TIME_PATTERN) + std::string(OFFSET_PATTERN));
#endif
    } else {
      // Mapped scalar: text (trimmed when it is read), enumerated values
      builder.builtin = "token";
      if constexpr (anch::EnumeratedScalar<V>) {
	for(const anch::ScalarValue<V>& value : anch::ScalarMapping<V>::values) {
	  builder.facets.enumeration.emplace_back(value.second);
	}
      }
    }
  }

  /*!
   * Facets of a bound
   *
   * \param builder the simple type builder
   * \param value the bound
   * \param exclusive exclusive bound
   * \param minimum minimum or maximum
   * \param description the constraint description
   */
  template<typename N>
  void
  bound(anch::xml::xsd::detail::SimpleBuilder& builder, N value, bool exclusive, bool minimum,
	const std::string& description) {
    using anch::xml::xsd::detail::Kind;
    std::optional<std::string> text;
    if(builder.kind == Kind::FLOAT) {
      text = anch::xml::detail::format(value);
    } else if(builder.kind == Kind::DECIMAL) {
      if constexpr (std::integral<N>) {
	text = std::to_string(value);
      } else {
	if(std::isfinite(value) && std::trunc(value) == value) {
	  text = std::format("{:.0f}", value);
	}
      }
    }
    if(!text) {
      builder.notes.push_back(description);
      return;
    }
    anch::xml::xsd::Facets& facets = builder.facets;
    if(minimum) {
      (exclusive ? facets.minExclusive : facets.minInclusive) = *text;
    } else {
      (exclusive ? facets.maxExclusive : facets.maxInclusive) = *text;
    }
  }

  /*!
   * Facet of a constraint (or note when the facet does not apply to the type)
   *
   * \param builder the simple type builder
   * \param constraint the constraint
   */
  template<typename X>
  void
  facetOf(anch::xml::xsd::detail::SimpleBuilder& builder, const X& constraint) {
    using C = std::remove_cvref_t<X>;
    using anch::xml::xsd::detail::Kind;
    if constexpr (!anch::xml::xsd::detail::isConstraint<C>()) {
      return;
    } else {
      const bool string = builder.kind == Kind::STRING;
      if constexpr (std::same_as<C, anch::val::MinLength>) {
	if(string) {
	  builder.facets.minLength = constraint.value;
	  return;
	}
      } else if constexpr (std::same_as<C, anch::val::MaxLength>) {
	if(string) {
	  builder.facets.maxLength = constraint.value;
	  return;
	}
      } else if constexpr (std::same_as<C, anch::val::Length>) {
	if(string) {
	  builder.facets.length = constraint.value;
	  return;
	}
      } else if constexpr (std::same_as<C, anch::val::Pattern>) {
	if(constraint.syntax == anch::val::PatternSyntax::XSD) {
	  builder.pattern(constraint.source);
	  return;
	}
      } else if constexpr (anch::xml::xsd::detail::IsMinimum<C>::value || anch::xml::xsd::detail::IsMaximum<C>::value) {
	anch::xml::xsd::detail::bound(builder, constraint.value, constraint.exclusive,
				      anch::xml::xsd::detail::IsMinimum<C>::value,
				      anch::xml::xsd::detail::describeConstraint(constraint));
	return;
      } else if constexpr (anch::xml::xsd::detail::IsAllowed<C>::value) {
	if(builder.kind != Kind::BOOLEAN) {
	  std::vector<std::string> values;
	  for(const auto& value : constraint.values) {
	    std::optional<std::string> text = anch::xml::xsd::detail::lexical(value);
	    if(!text) {
	      break;
	    }
	    values.push_back(std::move(*text));
	  }
	  if(values.size() == constraint.values.size()) {
	    builder.facets.enumeration = std::move(values);
	    return;
	  }
	}
      } else if constexpr (std::same_as<C, anch::val::TotalDigits>) {
	if(builder.kind == Kind::DECIMAL) {
	  builder.facets.totalDigits = constraint.value;
	  return;
	}
      } else if constexpr (std::same_as<C, anch::val::FractionDigits>) {
	if(builder.kind == Kind::DECIMAL) {
	  builder.facets.fractionDigits = constraint.value;
	  return;
	}
      } else if constexpr (std::same_as<C, anch::val::Format>) {
	if(string && constraint.name == "uuid") {
	  builder.pattern(std::string(UUID_PATTERN));
	  return;
	}
      }
      builder.notes.push_back(anch::xml::xsd::detail::describeConstraint(constraint));
    }
  }

  /*!
   * Name of a type from its path ( \c /pet/owner gives \c pet.owner )
   *
   * \param path the path
   *
   * \return the name
   */
  inline std::string
  typeName(std::string_view path) {
    std::string name;
    for(const char c : path) {
      if(c == '/') {
	if(!name.empty()) {
	  name += '.';
	}
      } else if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
		|| c == '.' || (static_cast<unsigned char>(c) & 0x80) != 0) {
	name += c;
      } else {
	name += '_';
      }
    }
    if(name.empty() || (name[0] >= '0' && name[0] <= '9') || name[0] == '-' || name[0] == '.') {
      name.insert(0, "_");
    }
    return name;
  }

  // Generator +
  template<anch::xml::Mapped T>
  void
  Generator::root() {
    const std::string uri(anch::xml::elementNamespace<T>());
    anch::xml::xsd::Element element;
    element.name = std::string(anch::xml::Element<T>::name);
    element.type = complexTypeOf<T>(uri, uri, "/" + element.name);
    addElement(uri, element);
  }

  template<typename V, typename... C>
  anch::xml::xsd::TypeRef
  Generator::typeOf(const std::string& uri, const std::string& schemaUri, const std::string& path, bool collapse,
		    std::vector<std::string>& notes, const C&... constraints) {
    if constexpr (anch::xml::Scalar<V>) {
      return simpleTypeOf<V>(collapse, notes, constraints...);

    } else if constexpr (anch::val::MapLike<V>) {
      static_assert(std::same_as<typename V::key_type, std::string>, "XML map keys are strings");
      using M = typename V::mapped_type;
      using MV = anch::xml::detail::ValueType<M>;
      anch::xml::xsd::Element entry;
      entry.name = "entry";
      entry.qualified = (uri == schemaUri);
      entry.minOccurs = 0;
      entry.maxOccurs = std::nullopt;
      anch::xml::xsd::Element value;
      value.name = "value";
      value.qualified = entry.qualified;
      value.nillable = anch::val::isNullable<M>();
      std::vector<std::string> valueNotes;
      bool items = false;
      ([&](const auto& constraint) {
	using X = std::remove_cvref_t<decltype(constraint)>;
	if constexpr (std::same_as<X, anch::val::MinProperties>) {
	  entry.minOccurs = constraint.value;
	} else if constexpr (std::same_as<X, anch::val::MaxProperties>) {
	  entry.maxOccurs = constraint.value;
	} else if constexpr (anch::xml::xsd::detail::IsItems<X>::value) {
	  items = true;
	  value.type = std::apply([&](const auto&... itemConstraints) {
	    return this->template typeOf<MV>(uri, schemaUri, path + "/entry/value", false, valueNotes,
					     itemConstraints...);
	  }, constraint.constraints);
	} else if constexpr (anch::xml::xsd::detail::isConstraint<X>()) {
	  notes.push_back(anch::xml::xsd::detail::describeConstraint(constraint));
	}
      }(constraints), ...);
      if(!items) {
	value.type = typeOf<MV>(uri, schemaUri, path + "/entry/value", false, valueNotes);
      }
      value.documentation = warn(path + "/entry/value", valueNotes);
      anch::xml::xsd::Element key;
      key.name = "key";
      key.qualified = entry.qualified;
      key.type.name = anch::xml::xsd::QName{std::string(anch::xml::xsd::XS_URI), "string"};
      auto entryType = std::make_shared<anch::xml::xsd::ComplexType>();
      entryType->sequence = {std::move(key), std::move(value)};
      entry.type.complex = std::move(entryType);
      auto mapType = std::make_shared<anch::xml::xsd::ComplexType>();
      mapType->sequence.push_back(std::move(entry));
      anch::xml::xsd::TypeRef res;
      res.complex = std::move(mapType);
      return res;

    } else {
      static_assert(anch::Described<V>, "XML values are scalars, maps or described types (anch::Mapping)");
      ([&notes](const auto& constraint) {
	if constexpr (anch::xml::xsd::detail::isConstraint<decltype(constraint)>()) {
	  notes.push_back(anch::xml::xsd::detail::describeConstraint(constraint));
	}
      }(constraints), ...);
      return complexTypeOf<V>(uri, schemaUri, path);
    }
  }

  template<typename V>
  anch::xml::xsd::TypeRef
  Generator::complexTypeOf(const std::string& uri, const std::string& schemaUri, const std::string& path) {
    if constexpr (anch::xml::RootElement<V>) {
      if(anch::xml::elementNamespace<V>() == uri) {
	// Named type in the namespace of its element +
	anch::xml::xsd::TypeRef res;
	res.name = anch::xml::xsd::QName{uri, std::string(anch::xml::Element<V>::name)};
	addImport(schemaUri, uri);
	const auto key = std::make_pair(uri, res.name.local);
	auto iter = _named.find(key);
	if(iter != _named.end()) {
	  if(iter->second != std::type_index(typeid(V))) {
	    throw std::logic_error("two XML types are named '" + res.name.local + "' in namespace '" + uri + "'");
	  }
	  return res;
	}
	_named.emplace(key, std::type_index(typeid(V)));
	anch::xml::xsd::ComplexType type;
	type.name = res.name.local;
	anch::xml::xsd::detail::TypeMapper<V> mapper(*this, type, uri, uri, "/" + type.name);
	anch::describe<V>(mapper);
	_generated.schemas.schema(uri).complexTypes.push_back(std::move(type));
	return res;
	// Named type in the namespace of its element -
      }
    }
    // Anonymous type +
    const auto key = std::make_pair(uri, std::type_index(typeid(V)));
    if(_building.contains(key)) {
      throw std::logic_error(path + ": recursive XML type without anch::xml::Element in namespace '" + uri + "'");
    }
    _building.insert(key);
    auto type = std::make_shared<anch::xml::xsd::ComplexType>();
    try {
      anch::xml::xsd::detail::TypeMapper<V> mapper(*this, *type, uri, schemaUri, path);
      anch::describe<V>(mapper);
    } catch(...) {
      _building.erase(key);
      throw;
    }
    _building.erase(key);
    anch::xml::xsd::TypeRef res;
    res.complex = std::move(type);
    return res;
    // Anonymous type -
  }

  template<typename V, typename... C>
  anch::xml::xsd::TypeRef
  Generator::simpleTypeOf(bool collapse, std::vector<std::string>& notes, const C&... constraints) {
    anch::xml::xsd::detail::SimpleBuilder builder;
    anch::xml::xsd::detail::builtinOf<V>(builder, collapse);
    (anch::xml::xsd::detail::facetOf(builder, constraints), ...);
    notes.insert(notes.end(), builder.notes.begin(), builder.notes.end());
    return builder.build();
  }
  // Generator -

  // TypeMapper +
  template<typename T>
  TypeMapper<T>::TypeMapper(anch::xml::xsd::detail::Generator& generator, anch::xml::xsd::ComplexType& type,
			    std::string uri, std::string schemaUri, std::string path):
    _generator(generator), _type(type), _uri(std::move(uri)), _schemaUri(std::move(schemaUri)),
    _path(std::move(path)) {
    // Nothing to do
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  TypeMapper<T>&
  TypeMapper<T>::registerField(const std::string& name, P T::*, C&&... constraints) {
    add<P>(name, true, constraints...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  TypeMapper<T>&
  TypeMapper<T>::registerField(const std::string& name, std::function<P(const T&)>, C&&... constraints) {
    add<std::remove_cvref_t<P>>(name, false, constraints...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  TypeMapper<T>&
  TypeMapper<T>::registerField(const std::string& name, std::function<void(T&, const P&)>, C&&... constraints) {
    add<P>(name, false, constraints...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  requires (anch::val::FieldConstraint<C, P> && ...)
  TypeMapper<T>&
  TypeMapper<T>::registerField(const std::string& name, std::function<P(const T&)>, std::function<void(T&, const P&)>,
			       C&&... constraints) {
    add<std::remove_cvref_t<P>>(name, true, constraints...);
    return *this;
  }

  template<typename T>
  template<typename P, typename... C>
  void
  TypeMapper<T>::add(const std::string& name, bool both, const C&... constraints) {
    using V = anch::xml::detail::ValueType<P>;
    constexpr bool required = anch::val::isRequired<std::remove_cvref_t<C>...>();
    constexpr bool attribute = anch::xml::detail::hasOption<anch::xml::AttributeOption, C...>();
    constexpr bool text = anch::xml::detail::hasOption<anch::xml::TextOption, C...>();
    constexpr bool collapse = anch::xml::detail::hasOption<anch::xml::CollapseOption, C...>();
    static_assert(!(attribute && text), "an XML field can not be an attribute and the text");
    static_assert(!anch::xml::detail::hasOption<anch::xml::WrappedOption, C...>() || anch::xml::detail::Repeated<P>,
		  "anch::xml::wrapped is an option of collections");
    static_assert(!collapse || std::same_as<V, std::string>, "anch::xml::collapse is an option of strings");
    const std::optional<std::string> ns = anch::xml::detail::namespaceOf(constraints...);
    std::vector<std::string> notes;

    if constexpr (attribute || text) {
      // Attribute or text +
      static_assert(anch::xml::Scalar<V>, "XML attributes and texts are scalars (anch::xml::Scalar)");
      const std::string path = _path + (attribute ? "/@" + name : std::string("/text()"));
      anch::xml::xsd::TypeRef type = _generator.template simpleTypeOf<V>(collapse, notes, constraints...);
      const std::string documentation = _generator.warn(path, notes);
      if constexpr (attribute) {
	const std::string uri = ns.value_or(std::string());
	anch::xml::xsd::Attribute declaration;
	declaration.required = required && both;
	if(uri.empty() || uri == _schemaUri) {
	  declaration.name = name;
	  declaration.qualified = !uri.empty();
	  declaration.type = std::move(type);
	  declaration.documentation = documentation;
	} else {
	  anch::xml::xsd::Attribute global;
	  global.name = name;
	  global.qualified = true;
	  global.type = std::move(type);
	  global.documentation = documentation;
	  _generator.addAttribute(uri, global);
	  _generator.addImport(_schemaUri, uri);
	  declaration.ref = anch::xml::xsd::QName{uri, name};
	}
	_type.attributes.push_back(std::move(declaration));
      } else {
	_type.simpleContent = true;
	_type.base = _generator.nameSimpleType(type, _schemaUri, anch::xml::xsd::detail::typeName(_path) + ".text");
	if(!documentation.empty()) {
	  _type.documentation += (_type.documentation.empty() ? "" : "\n") + documentation;
	}
      }
      if(_type.simpleContent && !_type.sequence.empty()) {
	throw std::logic_error(_path + ": XML type with a text field and element fields");
      }
      // Attribute or text -

    } else {
      const std::string uri = ns.value_or(_uri);
      const std::string schemaUri = (uri.empty() || uri == _schemaUri) ? _schemaUri : uri;
      if constexpr (anch::xml::detail::Repeated<P>) {
	// Collection: repeated elements, or items in a wrapper +
	using I = std::ranges::range_value_t<P>;
	using IV = anch::xml::detail::ValueType<I>;
	static_assert(!anch::xml::detail::Repeated<IV>, "XML collections can not be nested");
	const std::string wrapper = anch::xml::detail::wrapperOf(constraints...);
	const std::string path = _path + "/" + (wrapper.empty() ? name : wrapper);
	const std::string itemPath = wrapper.empty() ? path : path + "/" + name;
	std::size_t minItems = 0;
	std::optional<std::size_t> maxItems;
	std::vector<std::string> itemNotes;
	anch::xml::xsd::Element item;
	item.name = name;
	item.nillable = anch::val::isNullable<I>();
	bool items = false;
	([&](const auto& constraint) {
	  using X = std::remove_cvref_t<decltype(constraint)>;
	  if constexpr (std::same_as<X, anch::val::MinItems>) {
	    minItems = constraint.value;
	  } else if constexpr (std::same_as<X, anch::val::MaxItems>) {
	    maxItems = constraint.value;
	  } else if constexpr (std::same_as<X, anch::val::Length>) {
	    minItems = constraint.value;
	    maxItems = constraint.value;
	  } else if constexpr (anch::xml::xsd::detail::IsItems<X>::value) {
	    items = true;
	    item.type = std::apply([&](const auto&... itemConstraints) {
	      return _generator.template typeOf<IV>(uri, schemaUri, itemPath, false, itemNotes, itemConstraints...);
	    }, constraint.constraints);
	  } else if constexpr (anch::xml::xsd::detail::isConstraint<X>()) {
	    notes.push_back(anch::xml::xsd::detail::describeConstraint(constraint));
	  }
	}(constraints), ...);
	if(!items) {
	  item.type = _generator.template typeOf<IV>(uri, schemaUri, itemPath, false, itemNotes);
	}
	if(wrapper.empty()) {
	  item.minOccurs = std::max<std::size_t>((required && both) ? 1 : 0, minItems);
	  item.maxOccurs = maxItems;
	  notes.insert(notes.end(), itemNotes.begin(), itemNotes.end());
	  item.documentation = _generator.warn(path, notes);
	  place(std::move(item), uri);
	} else {
	  item.qualified = (uri == schemaUri);
	  item.minOccurs = minItems;
	  item.maxOccurs = maxItems;
	  item.documentation = _generator.warn(itemPath, itemNotes);
	  auto content = std::make_shared<anch::xml::xsd::ComplexType>();
	  content->sequence.push_back(std::move(item));
	  anch::xml::xsd::Element element;
	  element.name = wrapper;
	  element.minOccurs = (required && both) ? 1 : 0;
	  element.type.complex = std::move(content);
	  element.documentation = _generator.warn(path, notes);
	  place(std::move(element), uri);
	}
	// Collection: repeated elements, or items in a wrapper -

      } else {
	// Element: scalar, described object, map, std::optional or pointer +
	const std::string path = _path + "/" + name;
	anch::xml::xsd::Element element;
	element.name = name;
	element.minOccurs = (required && both) ? 1 : 0;
	element.nillable = anch::val::isNullable<P>();
	element.type = _generator.template typeOf<V>(uri, schemaUri, path, collapse, notes, constraints...);
	element.documentation = _generator.warn(path, notes);
	place(std::move(element), uri);
	// Element: scalar, described object, map, std::optional or pointer -
      }
      if(_type.simpleContent) {
	throw std::logic_error(_path + ": XML type with a text field and element fields");
      }
    }
  }

  template<typename T>
  void
  TypeMapper<T>::place(anch::xml::xsd::Element element, const std::string& uri) {
    if(uri == _schemaUri || uri.empty()) {
      element.qualified = (uri == _schemaUri);
      _type.sequence.push_back(std::move(element));
      return;
    }
    anch::xml::xsd::Element reference;
    reference.ref = anch::xml::xsd::QName{uri, element.name};
    reference.minOccurs = element.minOccurs;
    reference.maxOccurs = element.maxOccurs;
    element.qualified = true;
    element.minOccurs = 1;
    element.maxOccurs = 1;
    _generator.addElement(uri, element);
    _generator.addImport(_schemaUri, uri);
    _type.sequence.push_back(std::move(reference));
  }
  // TypeMapper -

}  // anch::xml::xsd::detail

namespace anch::xml::xsd {

  template<anch::xml::Mapped T, anch::xml::Mapped... U>
  anch::xml::xsd::Generated
  generate(const anch::xml::xsd::GenerationOptions& options) {
    anch::xml::xsd::detail::Generator generator;
    generator.root<T>();
    (generator.root<U>(), ...);
    generator.locate(options);
    return std::move(generator.generated());
  }

}  // anch::xml::xsd
