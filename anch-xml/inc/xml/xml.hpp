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

#include "anch-xml-export.hpp"

#include <istream>
#include <map>
#include <ostream>
#include <string>

#include "flux.hpp"
#include "mapping.hpp"
#include "xml/fieldOptions.hpp"
#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"
#include "xml/objectMapper.hpp"

namespace anch::xml {

  /*!
   * \brief Type written and read as the root element of a document: described by \c anch::Mapping<T> , with its
   * \ref anch::xml::Element
   *
   * \since 0.4
   */
  template<typename T>
  concept Mapped = anch::Described<T> && anch::xml::RootElement<T>;

  /*!
   * Write an object as a document
   *
   * \param value the object
   * \param out the output stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<anch::xml::Mapped T>
  void serialize(const T& value, std::ostream& out,
		 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a collection of objects as a document: items in a root element named
   * \ref MappingOptions::collection_name
   *
   * \param values the objects
   * \param out the output stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<template<typename> typename C, anch::xml::Mapped T>
  void serialize(const C<T>& values, std::ostream& out,
		 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write the objects of a flux as a document: items in a root element named \ref MappingOptions::collection_name
   * (the call returns when the flux is finalized)
   *
   * \param values the flux
   * \param out the output stream
   * \param options the options
   */
  template<anch::xml::Mapped T>
  void serialize(anch::Flux<T>& values, std::ostream& out,
		 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a map of objects as a document: \c entry elements ( \c key and \c value ) in a root element named
   * \ref MappingOptions::collection_name
   *
   * \param values the objects
   * \param out the output stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<anch::xml::Mapped T>
  void serialize(const std::map<std::string, T>& values, std::ostream& out,
		 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write an object as a document
   *
   * \param value the object
   * \param options the options
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<anch::xml::Mapped T>
  std::string serialize(const T& value, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a collection of objects as a document
   *
   * \param values the objects
   * \param options the options
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<template<typename> typename C, anch::xml::Mapped T>
  std::string serialize(const C<T>& values,
			const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a map of objects as a document
   *
   * \param values the objects
   * \param options the options
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid value, constraint violation
   */
  template<anch::xml::Mapped T>
  std::string serialize(const std::map<std::string, T>& values,
			const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read an object from a document
   *
   * \param value the object
   * \param input the input stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid document, unexpected root element, unknown or missing field, constraint
   *        violation, limit
   */
  template<anch::xml::Mapped T>
  void deserialize(T& value, std::istream& input,
		   const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read an object from a document
   *
   * \param input the input stream
   * \param options the options
   *
   * \return the object
   *
   * \throw anch::xml::MappingError invalid document, unexpected root element, unknown or missing field, constraint
   *        violation, limit
   */
  template<anch::xml::Mapped T>
  T deserialize(std::istream& input, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read a collection of objects from a document (items in a root element named
   * \ref MappingOptions::collection_name )
   *
   * \param values the collection
   * \param input the input stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid document, unexpected root element, unknown or missing field, constraint
   *        violation, limit
   */
  template<template<typename> typename C, anch::xml::Mapped T>
  void deserialize(C<T>& values, std::istream& input,
		   const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read the objects of a document one by one and push them in a flux (large documents: the items are not kept)
   *
   * \param values the flux
   * \param input the input stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid document, unexpected root element, unknown or missing field, constraint
   *        violation, limit
   */
  template<anch::xml::Mapped T>
  void deserialize(anch::Flux<T>& values, std::istream& input,
		   const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read a map of objects from a document ( \c entry elements in a root element named
   * \ref MappingOptions::collection_name )
   *
   * \param values the map
   * \param input the input stream
   * \param options the options
   *
   * \throw anch::xml::MappingError invalid document, unexpected root element, unknown or missing field, constraint
   *        violation, limit
   */
  template<anch::xml::Mapped T>
  void deserialize(std::map<std::string, T>& values, std::istream& input,
		   const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * \brief XML mapper with fixed options
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class XMLMapper {

    // Attributes +
  private:
    /*! Options */
    anch::xml::MappingOptions _options;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref XMLMapper constructor
     *
     * \param options the options
     */
    explicit XMLMapper(const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);
    // Constructors -

    // Methods +
  public:
    /*!
     * Options getter
     *
     * \return the options
     */
    const anch::xml::MappingOptions& options() const noexcept;

    /*!
     * Write an object, a collection or a map of objects as a document
     *
     * \param value the value
     * \param out the output stream
     */
    template<typename T>
    void serialize(const T& value, std::ostream& out) const;

    /*!
     * Write the objects of a flux as a document
     *
     * \param values the flux
     * \param out the output stream
     */
    template<typename T>
    void serialize(anch::Flux<T>& values, std::ostream& out) const;

    /*!
     * Write an object, a collection or a map of objects as a document
     *
     * \param value the value
     *
     * \return the document
     */
    template<typename T>
    std::string serialize(const T& value) const;

    /*!
     * Read an object, a collection or a map of objects from a document
     *
     * \param value the value
     * \param input the input stream
     */
    template<typename T>
    void deserialize(T& value, std::istream& input) const;

    /*!
     * Read an object from a document
     *
     * \param input the input stream
     *
     * \return the object
     */
    template<anch::xml::Mapped T>
    T deserialize(std::istream& input) const;
    // Methods -

  };

}  // anch::xml

#include "xml/impl/xml.hpp"
