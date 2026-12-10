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

#include <cmath>
#include <format>
#include <tuple>
#include <type_traits>
#include <typeinfo>

namespace anch::xsd::detail {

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
    } else if constexpr (anch::xsd::detail::IsMinimum<C>::value) {
      return (constraint.exclusive ? "exclusiveMinimum " : "minimum ") + std::format("{}", constraint.value);
    } else if constexpr (anch::xsd::detail::IsMaximum<C>::value) {
      return (constraint.exclusive ? "exclusiveMaximum " : "maximum ") + std::format("{}", constraint.value);
    } else if constexpr (anch::xsd::detail::IsMultipleOf<C>::value) {
      return "multipleOf " + std::format("{}", constraint.value);
    } else if constexpr (anch::xsd::detail::IsAllowed<C>::value) {
      return "allowed values";
    } else if constexpr (std::same_as<C, anch::val::Format>) {
      return "format '" + constraint.name + "'";
    } else if constexpr (std::same_as<C, anch::val::UniqueItems>) {
      return "uniqueItems";
    } else if constexpr (anch::xsd::detail::IsCustom<C>::value) {
      return constraint.message.empty() ? std::string("custom constraint")
	: "custom constraint (" + constraint.message + ")";
    } else if constexpr (anch::xsd::detail::IsItems<C>::value) {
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
   * \param simple the simple type description
   * \param collapse \ref anch::xml::collapse option
   */
  template<typename V>
  void
  builtinOf(anch::xsd::SimpleDescription& simple, bool collapse) {
    using anch::xsd::SimpleKind;
    if constexpr (std::same_as<V, std::string>) {
      simple.builtin = collapse ? "token" : "string";
    } else if constexpr (std::same_as<V, bool>) {
      simple.builtin = "boolean";
      simple.kind = SimpleKind::BOOLEAN;
    } else if constexpr (std::integral<V>) {
      simple.kind = SimpleKind::DECIMAL;
      if constexpr (std::is_signed_v<V>) {
	simple.builtin = (sizeof(V) == 1) ? "byte" : (sizeof(V) == 2) ? "short" : (sizeof(V) == 4) ? "int" : "long";
      } else {
	simple.builtin = (sizeof(V) == 1) ? "unsignedByte" : (sizeof(V) == 2) ? "unsignedShort"
	  : (sizeof(V) == 4) ? "unsignedInt" : "unsignedLong";
      }
    } else if constexpr (std::floating_point<V>) {
      simple.kind = SimpleKind::FLOAT;
      simple.builtin = std::same_as<V, float> ? "float" : "double";
#ifdef ANCH_UUID
    } else if constexpr (std::same_as<V, anch::UUID>) {
      simple.builtin = "string";
      simple.addPattern(std::string(UUID_PATTERN));
#endif
#ifdef ANCH_DATE
    } else if constexpr (std::same_as<V, anch::date::DateTime>) {
      simple.kind = SimpleKind::DATE;
      simple.builtin = "dateTime";
      simple.addPattern(std::string(DATE_PATTERN) + "T" + std::string(TIME_PATTERN) + std::string(OFFSET_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::Date>) {
      simple.kind = SimpleKind::DATE;
      simple.builtin = "date";
      simple.addPattern(std::string(DATE_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::Time>) {
      simple.kind = SimpleKind::DATE;
      simple.builtin = "time";
      simple.addPattern(std::string(TIME_PATTERN));
    } else if constexpr (std::same_as<V, anch::date::OffsetTime>) {
      simple.kind = SimpleKind::DATE;
      simple.builtin = "time";
      simple.addPattern(std::string(TIME_PATTERN) + std::string(OFFSET_PATTERN));
#endif
    } else {
      // Mapped scalar: text (trimmed when it is read), enumerated values
      simple.builtin = "token";
      if constexpr (anch::EnumeratedScalar<V>) {
	for(const anch::ScalarValue<V>& value : anch::ScalarMapping<V>::values) {
	  simple.facets.enumeration.emplace_back(value.second);
	}
      }
    }
  }

  /*!
   * Facet of a constraint (or note when the facet does not apply to the type)
   *
   * \param simple the simple type description
   * \param constraint the constraint
   */
  template<typename X>
  void
  facetOf(anch::xsd::SimpleDescription& simple, const X& constraint) {
    using C = std::remove_cvref_t<X>;
    if constexpr (!anch::xsd::detail::isConstraint<C>()) {
      return;
    } else if constexpr (std::same_as<C, anch::val::MinLength>) {
      simple.minLength(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::MaxLength>) {
      simple.maxLength(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::Length>) {
      simple.length(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::Pattern>) {
      simple.pattern(constraint.source, constraint.syntax == anch::val::PatternSyntax::XSD);
    } else if constexpr (anch::xsd::detail::IsMinimum<C>::value) {
      simple.minimum(constraint.value, constraint.exclusive);
    } else if constexpr (anch::xsd::detail::IsMaximum<C>::value) {
      simple.maximum(constraint.value, constraint.exclusive);
    } else if constexpr (anch::xsd::detail::IsAllowed<C>::value) {
      std::vector<std::string> values;
      for(const auto& value : constraint.values) {
	std::optional<std::string> text = anch::xsd::detail::lexical(value);
	if(!text) {
	  simple.note(anch::xsd::detail::describeConstraint(constraint));
	  return;
	}
	values.push_back(std::move(*text));
      }
      simple.allowed(std::move(values));
    } else if constexpr (std::same_as<C, anch::val::TotalDigits>) {
      simple.totalDigits(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::FractionDigits>) {
      simple.fractionDigits(constraint.value);
    } else if constexpr (std::same_as<C, anch::val::Format>) {
      simple.format(constraint.name);
    } else {
      simple.note(anch::xsd::detail::describeConstraint(constraint));
    }
  }

  /*!
   * \brief Descriptions builder from \c anch::Mapping
   * \since 0.4
   */
  class Describer {

    // Attributes +
  private:
    /*! Descriptions */
    anch::xsd::Descriptions& _descriptions;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Describer constructor
     * \param descriptions the descriptions to fill
     */
    explicit Describer(anch::xsd::Descriptions& descriptions): _descriptions(descriptions) {
      // Nothing to do
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Describe a root type
     * \tparam T the root type
     */
    template<anch::xml::Mapped T>
    void root() {
      _descriptions.roots.push_back(object<T>());
    }

    /*!
     * Describe an object (once)
     * \tparam V the described type
     * \return its key
     */
    template<typename V>
    std::string object();

    /*!
     * Describe a value
     * \tparam V the value type
     * \tparam C the constraints types
     * \param collapse \ref anch::xml::collapse option
     * \param constraints the constraints
     * \return the description
     */
    template<typename V, typename... C>
    anch::xsd::ValueDescription valueOf(bool collapse, const C&... constraints);

    /*!
     * Describe a scalar value
     * \tparam V the value type
     * \tparam C the constraints types
     * \param collapse \ref anch::xml::collapse option
     * \param constraints the constraints
     * \return the description
     */
    template<typename V, typename... C>
    anch::xsd::SimpleDescription simpleOf(bool collapse, const C&... constraints) {
      anch::xsd::SimpleDescription simple;
      anch::xsd::detail::builtinOf<V>(simple, collapse);
      (anch::xsd::detail::facetOf(simple, constraints), ...);
      return simple;
    }
    // Methods -

  };

  /*!
   * \brief Object mapper which describes the fields of a described type
   * \tparam T the described type
   * \since 0.4
   */
  template<typename T>
  class DescriptionMapper {

    // Attributes +
  private:
    /*! Describer */
    anch::xsd::detail::Describer& _describer;

    /*! Fields of the type */
    std::vector<anch::xsd::FieldDescription>& _fields;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref DescriptionMapper constructor
     * \param describer the describer
     * \param fields the fields to fill
     */
    DescriptionMapper(anch::xsd::detail::Describer& describer, std::vector<anch::xsd::FieldDescription>& fields):
      _describer(describer), _fields(fields) {
      // Nothing to do
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Register a member field
     * \param name the field name
     * \param constraints the constraints and options
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    DescriptionMapper& registerField(const std::string& name, P T::*, C&&... constraints) {
      add<P>(name, true, constraints...);
      return *this;
    }

    /*!
     * Register a field written only
     * \param name the field name
     * \param constraints the constraints and options
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    DescriptionMapper& registerField(const std::string& name, std::function<P(const T&)>, C&&... constraints) {
      add<std::remove_cvref_t<P>>(name, false, constraints...);
      return *this;
    }

    /*!
     * Register a field read only
     * \param name the field name
     * \param constraints the constraints and options
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    DescriptionMapper& registerField(const std::string& name, std::function<void(T&, const P&)>,
				     C&&... constraints) {
      add<P>(name, false, constraints...);
      return *this;
    }

    /*!
     * Register a field with a getter and a setter
     * \param name the field name
     * \param constraints the constraints and options
     * \return \c this
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    DescriptionMapper& registerField(const std::string& name, std::function<P(const T&)>,
				     std::function<void(T&, const P&)>, C&&... constraints) {
      add<std::remove_cvref_t<P>>(name, true, constraints...);
      return *this;
    }

  private:
    /*!
     * Describe a field
     * \param field the field name (its XML name is given by \ref anch::xml::name when present)
     * \param both the field is read and written
     * \param constraints the constraints and options
     */
    template<typename P, typename... C>
    void add(const std::string& field, bool both, const C&... constraints);
    // Methods -

  };

  // Describer +
  template<typename V>
  std::string
  Describer::object() {
    std::string key(typeid(V).name());
    auto [iter, inserted] = _descriptions.objects.try_emplace(key);
    if(!inserted) {
      return key;
    }
    if constexpr (anch::xml::RootElement<V>) {
      iter->second.element = anch::xsd::ElementDescription{std::string(anch::xml::Element<V>::name),
							   std::string(anch::xml::elementNamespace<V>())};
    }
    anch::xsd::detail::DescriptionMapper<V> mapper(*this, iter->second.fields);
    anch::describe<V>(mapper);
    return key;
  }

  template<typename V, typename... C>
  anch::xsd::ValueDescription
  Describer::valueOf(bool collapse, const C&... constraints) {
    anch::xsd::ValueDescription value;
    if constexpr (anch::xml::Scalar<V>) {
      value.simple = simpleOf<V>(collapse, constraints...);

    } else if constexpr (anch::val::MapLike<V>) {
      static_assert(std::same_as<typename V::key_type, std::string>, "XML map keys are strings");
      using M = typename V::mapped_type;
      using MV = anch::xml::detail::ValueType<M>;
      value.kind = anch::xsd::ValueKind::MAP;
      auto entries = std::make_shared<anch::xsd::ValueDescription>();
      bool items = false;
      ([&](const auto& constraint) {
	using X = std::remove_cvref_t<decltype(constraint)>;
	if constexpr (std::same_as<X, anch::val::MinProperties>) {
	  value.minEntries = constraint.value;
	} else if constexpr (std::same_as<X, anch::val::MaxProperties>) {
	  value.maxEntries = constraint.value;
	} else if constexpr (anch::xsd::detail::IsItems<X>::value) {
	  items = true;
	  *entries = std::apply([this](const auto&... itemConstraints) {
	    return this->template valueOf<MV>(false, itemConstraints...);
	  }, constraint.constraints);
	} else if constexpr (anch::xsd::detail::isConstraint<X>()) {
	  value.notes.push_back(anch::xsd::detail::describeConstraint(constraint));
	}
      }(constraints), ...);
      if(!items) {
	*entries = valueOf<MV>(false);
      }
      entries->nillable = anch::val::isNullable<M>();
      value.entries = std::move(entries);

    } else {
      static_assert(anch::Described<V>, "XML values are scalars, maps or described types (anch::Mapping)");
      value.kind = anch::xsd::ValueKind::OBJECT;
      ([&value](const auto& constraint) {
	if constexpr (anch::xsd::detail::isConstraint<decltype(constraint)>()) {
	  value.notes.push_back(anch::xsd::detail::describeConstraint(constraint));
	}
      }(constraints), ...);
      value.object = object<V>();
    }
    return value;
  }
  // Describer -

  // DescriptionMapper +
  template<typename T>
  template<typename P, typename... C>
  void
  DescriptionMapper<T>::add(const std::string& field, bool both, const C&... constraints) {
    using V = anch::xml::detail::ValueType<P>;
    constexpr bool required = anch::val::isRequired<std::remove_cvref_t<C>...>();
    constexpr bool attribute = anch::xml::detail::hasOption<anch::xml::AttributeOption, C...>();
    constexpr bool text = anch::xml::detail::hasOption<anch::xml::TextOption, C...>();
    constexpr bool collapse = anch::xml::detail::hasOption<anch::xml::CollapseOption, C...>();
    static_assert(!(attribute && text), "an XML field can not be an attribute and the text");
    static_assert(!anch::xml::detail::hasOption<anch::xml::WrappedOption, C...>() || anch::xml::detail::Repeated<P>,
		  "anch::xml::wrapped is an option of collections");
    static_assert(!collapse || std::same_as<V, std::string>, "anch::xml::collapse is an option of strings");
    static_assert(!(text && anch::xml::detail::hasOption<anch::xml::NameOption, C...>()),
		  "anch::xml::name is not an option of the text");
    anch::xsd::FieldDescription description;
    description.name = anch::xml::detail::nameOf(field, constraints...);
    description.ns = anch::xml::detail::namespaceOf(constraints...);
    description.required = required && both;

    if constexpr (attribute || text) {
      static_assert(anch::xml::Scalar<V>, "XML attributes and texts are scalars (anch::xml::Scalar)");
      description.kind = attribute ? anch::xsd::FieldKind::ATTRIBUTE : anch::xsd::FieldKind::TEXT;
      description.value.simple = _describer.template simpleOf<V>(collapse, constraints...);

    } else if constexpr (anch::xml::detail::Repeated<P>) {
      using I = std::ranges::range_value_t<P>;
      using IV = anch::xml::detail::ValueType<I>;
      static_assert(!anch::xml::detail::Repeated<IV>, "XML collections can not be nested");
      description.collection = true;
      description.wrapper = anch::xml::detail::wrapperOf(constraints...);
      bool items = false;
      ([&](const auto& constraint) {
	using X = std::remove_cvref_t<decltype(constraint)>;
	if constexpr (std::same_as<X, anch::val::MinItems>) {
	  description.minItems = constraint.value;
	} else if constexpr (std::same_as<X, anch::val::MaxItems>) {
	  description.maxItems = constraint.value;
	} else if constexpr (std::same_as<X, anch::val::Length>) {
	  description.minItems = constraint.value;
	  description.maxItems = constraint.value;
	} else if constexpr (anch::xsd::detail::IsItems<X>::value) {
	  items = true;
	  description.value = std::apply([this](const auto&... itemConstraints) {
	    return _describer.template valueOf<IV>(false, itemConstraints...);
	  }, constraint.constraints);
	} else if constexpr (anch::xsd::detail::isConstraint<X>()) {
	  description.notes.push_back(anch::xsd::detail::describeConstraint(constraint));
	}
      }(constraints), ...);
      if(!items) {
	description.value = _describer.template valueOf<IV>(false);
      }
      description.value.nillable = anch::val::isNullable<I>();

    } else {
      description.value = _describer.template valueOf<V>(collapse, constraints...);
      description.value.nillable = anch::val::isNullable<P>();
    }
    _fields.push_back(std::move(description));
  }
  // DescriptionMapper -

}  // anch::xsd::detail

namespace anch::xsd {

  // SimpleDescription +
  template<typename N>
  requires std::integral<N> || std::floating_point<N>
  void
  SimpleDescription::minimum(N value, bool exclusive) {
    bound(value, exclusive, true);
  }

  template<typename N>
  requires std::integral<N> || std::floating_point<N>
  void
  SimpleDescription::maximum(N value, bool exclusive) {
    bound(value, exclusive, false);
  }

  template<typename N>
  void
  SimpleDescription::bound(N value, bool exclusive, bool minimum) {
    std::optional<std::string> text;
    if(kind == anch::xsd::SimpleKind::FLOAT) {
      text = anch::xml::detail::format(value);
    } else if(kind == anch::xsd::SimpleKind::DECIMAL) {
      if constexpr (std::integral<N>) {
	text = std::to_string(value);
      } else {
	if(std::isfinite(value) && std::trunc(value) == value) {
	  text = std::format("{:.0f}", value);
	}
      }
    }
    bound(text, exclusive, minimum, (minimum ? (exclusive ? "exclusiveMinimum " : "minimum ")
				     : (exclusive ? "exclusiveMaximum " : "maximum ")) + std::format("{}", value));
  }
  // SimpleDescription -

  template<anch::xml::Mapped T, anch::xml::Mapped... U>
  anch::xsd::Descriptions
  describe() {
    anch::xsd::Descriptions descriptions;
    anch::xsd::detail::Describer describer(descriptions);
    describer.root<T>();
    (describer.root<U>(), ...);
    return descriptions;
  }

}  // anch::xsd
