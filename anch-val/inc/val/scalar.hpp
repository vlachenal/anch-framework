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

#include "mapping.hpp"

#include <chrono>
#include <concepts>
#include <ranges>
#include <string_view>
#include <type_traits>


namespace anch::val {

  /*!
   * Number type which can be used in numeric constraints: integers (without \c bool and characters types) and
   * floating point numbers
   *
   * \tparam N the type
   *
   * \since 0.2
   */
  template<typename N>
  concept Number = std::floating_point<N>
    || (std::integral<N> && !std::same_as<N, bool> && !std::same_as<N, char> && !std::same_as<N, wchar_t>
	&& !std::same_as<N, char8_t> && !std::same_as<N, char16_t> && !std::same_as<N, char32_t>);

  /*!
   * Character string type ( \c std::string , \c std::string_view , ...)
   *
   * \tparam V the type
   *
   * \since 0.2
   */
  template<typename V>
  concept StringLike = std::convertible_to<const V&, std::string_view>;

  /*!
   * Map type (with \c key_type and \c mapped_type )
   *
   * \tparam V the type
   *
   * \since 0.2
   */
  template<typename V>
  concept MapLike = std::ranges::sized_range<const V> && requires {
    typename V::key_type;
    typename V::mapped_type;
  };

  /*!
   * Collection type which is neither a string nor a map ( \c std::vector , \c std::list , \c std::set , ...)
   *
   * \tparam V the type
   *
   * \since 0.2
   */
  template<typename V>
  concept Collection = std::ranges::sized_range<const V> && !StringLike<V> && !MapLike<V>;

}  // anch::val

namespace anch {

  class UUID;

}  // anch

namespace anch::date {

  class Date;
  class DateTime;
  class Time;
  class OffsetTime;

}  // anch::date

namespace anch::val {

  /*!
   * \brief Scalar type: value type checked as a whole, without fields (it is not described by \c anch::Mapping )
   *
   * Numbers, enumerations, strings, \c anch::UUID , \c anch::date::DateTime , \c anch::date::Date , \c anch::date::Time ,
   * \c anch::date::OffsetTime and \c std::chrono
   * time points and durations are scalars. Specialize it for other value types (a class mapped as a string by a format, ...): a
   * validation refuses at compile time classes which are neither scalars nor described, as a description which is
   * not visible would be silently skipped.
   *
   * \tparam T the type
   *
   * \since 0.3
   */
  template<typename T>
  struct IsScalar: std::bool_constant<std::is_arithmetic_v<T> || std::is_enum_v<T> || anch::val::StringLike<T>
				      || anch::MappedScalar<T>> {};

  /*! \c anch::UUID is a scalar */
  template<>
  struct IsScalar<anch::UUID>: std::true_type {};

  /*! \c anch::date::DateTime is a scalar */
  template<>
  struct IsScalar<anch::date::DateTime>: std::true_type {};

  /*! \c anch::date::Date is a scalar */
  template<>
  struct IsScalar<anch::date::Date>: std::true_type {};

  /*! \c anch::date::Time is a scalar */
  template<>
  struct IsScalar<anch::date::Time>: std::true_type {};

  /*! \c anch::date::OffsetTime is a scalar */
  template<>
  struct IsScalar<anch::date::OffsetTime>: std::true_type {};

  /*! \c std::chrono::time_point is a scalar */
  template<typename C, typename D>
  struct IsScalar<std::chrono::time_point<C, D>>: std::true_type {};

  /*! \c std::chrono::duration is a scalar */
  template<typename R, typename P>
  struct IsScalar<std::chrono::duration<R, P>>: std::true_type {};

  /*!
   * \brief Scalar type (see \ref anch::val::IsScalar )
   *
   * \tparam T the type
   *
   * \since 0.3
   */
  template<typename T>
  concept Scalar = anch::val::IsScalar<std::remove_cvref_t<T>>::value;

}  // anch::val
