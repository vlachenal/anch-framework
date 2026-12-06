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

#include <concepts>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace anch {

  /*!
   * \brief Description of an object for every format (anch-json, ...)
   *
   * A type is described by specializing this class template with a \c registerObject function which registers its
   * fields on the mapper of a format ( \ref anch::ObjectMapper ). The function is a template (the mapper type is the
   * one of each format).\n
   * \n
   * The specialization has to be declared in the header of the type, just after it: every translation unit which
   * uses the type sees its description. A description which is not visible changes the behaviour of formats and
   * validation (the type is not described there) and violates the one definition rule: formats refuse undescribed
   * objects at compile time, and anch-val refuses classes which are neither described nor scalars.
   * \snippet{trimleft} anch-utils/examples/mapping.cpp mapping
   *
   * Fields are registered with their name and their member pointer, or a getter and / or a setter
   * ( \c std::function ), and constraints (anch-val: \c anch::val::required , \c anch::val::minLength(1) , ...).
   * The primary template marks types which are not described ( \ref anch::Described ).
   *
   * \tparam T the described type
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  template<typename T>
  struct Mapping {
    /*! Marker of the primary template: \c T is not described */
    using Undescribed = void;
  };

  /*!
   * \brief Type described by an \ref anch::Mapping specialization
   *
   * \tparam T the type
   *
   * \since 0.3
   */
  template<typename T>
  concept Described = !requires { typename anch::Mapping<T>::Undescribed; };

  /*!
   * \brief Mapper of a format on which \ref anch::Mapping registers the fields of \c T
   *
   * A mapper registers fields with their name and:
   * - a member pointer: <tt>registerField(name, &T::member, constraints...)</tt> ;
   * - a getter: <tt>registerField(name, std::function<P(const T&)>, constraints...)</tt> (written only) ;
   * - a setter: <tt>registerField(name, std::function<void(T&, const P&)>, constraints...)</tt> (read only) ;
   * - a getter and a setter.
   *
   * Each function returns the mapper (fluent registration). Descriptions only use these forms, common to formats: a
   * format deduces how it maps a field from its type (anch-json maps fields of \c std::optional , pointers,
   * collections and maps with the mapper of their value type). Constraints are anch-val ones ; a format which does
   * not support one of them refuses it at compile time.
   *
   * \tparam M the mapper type
   * \tparam T the object type
   *
   * \since 0.3
   */
  template<typename M, typename T>
  concept ObjectMapper = std::is_class_v<T>
    && requires(M& mapper, const std::string& name, int T::* member, std::function<int(const T&)> getter,
		std::function<void(T&, const int&)> setter) {
    { mapper.registerField(name, member) } -> std::same_as<M&>;
    { mapper.registerField(name, getter) } -> std::same_as<M&>;
    { mapper.registerField(name, setter) } -> std::same_as<M&>;
    { mapper.registerField(name, getter, setter) } -> std::same_as<M&>;
  };

  /*!
   * Register the fields of a described type on a mapper (used by formats)
   *
   * \tparam T the described type
   * \tparam M the mapper type
   *
   * \param mapper the mapper
   *
   * \since 0.3
   */
  template<anch::Described T, anch::ObjectMapper<T> M>
  void describe(M& mapper);

  /*!
   * \brief Field option of a format, given to \c registerField with the constraints
   *
   * An option changes how a format maps a field (an XML attribute, ...): it is a type which declares
   * <tt>using FieldOption = void;</tt> . Formats, and anch-val, ignore the options they do not know: a description
   * stays common to every format.
   *
   * \tparam O the option type
   *
   * \since 0.4
   */
  template<typename O>
  concept FieldOption = requires { typename std::remove_cvref_t<O>::FieldOption; };

  /*!
   * \brief Text form of a value type (enumerations, identifiers, ...) for every format
   *
   * A value type is mapped by specializing this class template, in the header of the type, just after it, with:
   * - enumerated values: <tt>static constexpr std::array values</tt> of <tt>anch::ScalarValue<T></tt> (value and
   *   text), which formats and schemas generators can list ;
   * - or conversion functions: <tt>static std::string toString(const T&)</tt> and
   *   <tt>static T fromString(std::string_view)</tt> (which throws \c std::invalid_argument on invalid text).
   *
   * \snippet{trimleft} anch-utils/examples/mapping.cpp scalar
   *
   * Formats write mapped values as strings (JSON strings, CSV fields, ...). anch-val considers them as scalars.
   *
   * \tparam T the value type
   *
   * \since 0.4
   */
  template<typename T>
  struct ScalarMapping {
    /*! Marker of the primary template: \c T is not mapped */
    using Unmapped = void;
  };

  /*!
   * \brief Enumerated value of an \ref anch::ScalarMapping : value and text
   *
   * \tparam T the value type
   *
   * \since 0.4
   */
  template<typename T>
  using ScalarValue = std::pair<T, std::string_view>;

  /*!
   * \brief Value type mapped by an \ref anch::ScalarMapping specialization
   *
   * \tparam T the type
   *
   * \since 0.4
   */
  template<typename T>
  concept MappedScalar = !requires { typename anch::ScalarMapping<T>::Unmapped; };

  /*!
   * \brief Value type mapped by enumerated values ( \c values of its \ref anch::ScalarMapping )
   *
   * \tparam T the type
   *
   * \since 0.4
   */
  template<typename T>
  concept EnumeratedScalar = anch::MappedScalar<T> && requires {
    { std::span(anch::ScalarMapping<T>::values) } -> std::convertible_to<std::span<const anch::ScalarValue<T>>>;
  };

  /*!
   * Text of a mapped value
   *
   * \tparam T the value type
   *
   * \param value the value
   *
   * \return the text
   *
   * \throw std::invalid_argument when an enumerated value has no text
   *
   * \since 0.4
   */
  template<anch::MappedScalar T>
  std::string scalarToString(const T& value);

  /*!
   * Value of a text
   *
   * \tparam T the value type
   *
   * \param text the text
   *
   * \return the value
   *
   * \throw std::invalid_argument when the text is not a value of \c T
   *
   * \since 0.4
   */
  template<anch::MappedScalar T>
  T scalarFromString(std::string_view text);

}

#include "impl/mapping.hpp"
