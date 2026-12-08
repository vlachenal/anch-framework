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

#include <concepts>
#include <istream>
#include <map>
#include <ostream>
#include <ranges>
#include <string>
#include <string_view>

#include "xml/xml.hpp"

namespace anch::xml {

  /*!
   * \brief Value written and read by \ref anch::xml::XmlFormat : object with its root element, collection or map of
   * them
   *
   * \since 0.4
   */
  template<typename T>
  concept Mappable = anch::xml::Mapped<T>
    || (anch::val::MapLike<T> && requires { typename T::mapped_type; }
	&& std::same_as<T, std::map<std::string, typename T::mapped_type>> && anch::xml::Mapped<typename T::mapped_type>)
    || (anch::val::Collection<T> && anch::xml::Mapped<std::ranges::range_value_t<T>>);

  /*!
   * \brief XML data format: objects mapping as a format of anch-codec ( \c anch::codec::DataFormat )
   *
   * \since 0.4
   */
  struct XmlFormat {

    /*! Format options */
    using Options = anch::xml::MappingOptions;

    /*! Media type */
    static constexpr std::string_view MEDIA_TYPE = "application/xml";

    /*!
     * Default options
     *
     * \return \ref anch::xml::DEFAULT_MAPPING_OPTIONS
     */
    static const Options& defaultOptions() noexcept;

    /*!
     * Write a value
     *
     * \param value the value
     * \param out the output stream
     * \param options the options
     */
    template<anch::xml::Mappable T>
    static void serialize(const T& value, std::ostream& out, const Options& options);

    /*!
     * Read a value
     *
     * \param value the value
     * \param input the input stream
     * \param options the options
     */
    template<anch::xml::Mappable T>
    static void deserialize(T& value, std::istream& input, const Options& options);

  };

  inline const XmlFormat::Options&
  XmlFormat::defaultOptions() noexcept {
    return anch::xml::DEFAULT_MAPPING_OPTIONS;
  }

  template<anch::xml::Mappable T>
  void
  XmlFormat::serialize(const T& value, std::ostream& out, const Options& options) {
    anch::xml::serialize(value, out, options);
  }

  template<anch::xml::Mappable T>
  void
  XmlFormat::deserialize(T& value, std::istream& input, const Options& options) {
    anch::xml::deserialize(value, input, options);
  }

}  // anch::xml
