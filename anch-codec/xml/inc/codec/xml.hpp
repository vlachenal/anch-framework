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

#include "anch-codec-xml-export.hpp"

#include <exception>
#include <istream>
#include <ostream>
#include <string_view>

#include "xml/format.hpp"

#include "codec/codec.hpp"
#include "codec/formatCodec.hpp"

namespace anch::codec {

  /*!
   * \brief Policy of the XML codec (anch-codec-xml plugin, option \c ANCH_CODEC_XML )
   *
   * Options of each side are copied from \c anch::xml::DEFAULT_MAPPING_OPTIONS on first use, then:
   * - \c SERVER : \c deserialize_check_constraints is \c true , \c serialize_check_constraints is \c false , read
   *   values are limited to 2 MiB ( \c max_payload , when not set in \c anch::xml::DEFAULT_MAPPING_OPTIONS ):
   *   larger ones raise \ref ContentTooLarge ( \c 413 in anch-rest servers) ;
   * - \c CLIENT : \c serialize_check_constraints is \c true , \c deserialize_check_constraints is \c false . Read
   *   values are trusted and read with tolerance: unknown elements and attributes are ignored
   *   ( \c deserialize_ignore_unknown_field is \c true ).
   *
   * \since 0.4
   */
  template<>
  struct ANCH_CODEC_XML_EXPORT FormatPolicy<anch::xml::XmlFormat> {
    /*!
     * Configure the options of a side
     *
     * \param options the options
     * \param side the side
     */
    static void configure(anch::xml::MappingOptions& options, anch::codec::Side side);

    /*!
     * Translate \c PAYLOAD_TOO_LARGE mapping errors into \ref ContentTooLarge
     *
     * \param error the error
     */
    static void translate(const std::exception& error);
  };

  //! \cond
  // Options of each side are instantiated in anch-codec-xml (unique in the program), before XmlText uses them
  extern template struct ANCH_CODEC_XML_EXPORT FormatCodec<anch::xml::XmlFormat>;
  //! \endcond

  /*!
   * \c application/xml codec based on anch-xml (anch-codec-xml plugin, option \c ANCH_CODEC_XML ): values are
   * described objects ( \c anch::Mapping , anch-utils) with their root element ( \c anch::xml::Element ), and
   * collections and maps of them. Options of each side: see \ref FormatPolicy<anch::xml::XmlFormat> "FormatPolicy".
   *
   * \since 0.4
   */
  using Xml = anch::codec::FormatCodec<anch::xml::XmlFormat>;

  /*!
   * \brief \c text/xml codec: the \ref Xml codec (same values and options) with the \c text/xml media type
   *
   * \since 0.4
   */
  struct XmlText {
    /*!
     * Media type getter
     *
     * \return \c text/xml
     */
    static std::string_view mediaType() noexcept;

    /*!
     * Write a value with the options of a side
     *
     * \param value the value
     * \param out the output stream
     * \param side the side
     */
    template<anch::xml::Mappable T>
    static void serialize(const T& value, std::ostream& out, anch::codec::Side side);

    /*!
     * Read a value with the options of a side
     *
     * \param value the value
     * \param input the input stream
     * \param side the side
     *
     * \throw ContentTooLarge when the value is larger than \c max_payload
     */
    template<anch::xml::Mappable T>
    static void deserialize(T& value, std::istream& input, anch::codec::Side side);
  };

  inline std::string_view
  XmlText::mediaType() noexcept {
    return "text/xml";
  }

  template<anch::xml::Mappable T>
  void
  XmlText::serialize(const T& value, std::ostream& out, anch::codec::Side side) {
    anch::codec::Xml::serialize(value, out, side);
  }

  template<anch::xml::Mappable T>
  void
  XmlText::deserialize(T& value, std::istream& input, anch::codec::Side side) {
    anch::codec::Xml::deserialize(value, input, side);
  }

}
