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

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "mapping.hpp"
#include "val/constraints.hpp"
#include "xml/fieldOptions.hpp"
#include "xml/mappingError.hpp"
#include "xml/output.hpp"
#include "xml/readerContext.hpp"
#include "xml/scalars.hpp"

namespace anch::val {

  /*!
   * \brief Constraints checked while objects are read: violations raise \ref anch::xml::MappingError
   *
   * \since 0.4
   */
  template<>
  struct CheckContext<anch::xml::ReaderContext> {

    /*!
     * Check if constraints are checked
     *
     * \param context the reader context
     *
     * \return the \c deserialize_check_constraints option
     */
    static bool enabled(const anch::xml::ReaderContext& context) noexcept;

    /*!
     * Raise a violation
     *
     * \param context the reader context
     * \param message the violation message
     */
    [[noreturn]] static void violation(const anch::xml::ReaderContext& context, const std::string& message);

    /*!
     * Check a map value
     *
     * \param context the reader context
     * \param key the key
     * \param check the check
     */
    template<typename F>
    static void item(anch::xml::ReaderContext& context, std::string_view key, F&& check);

    /*!
     * Check a collection item
     *
     * \param context the reader context
     * \param index the index (from 0)
     * \param check the check
     */
    template<typename F>
    static void item(anch::xml::ReaderContext& context, std::size_t index, F&& check);
  };

  /*!
   * \brief Constraints checked while objects are written: violations raise \ref anch::xml::MappingError
   *
   * \since 0.4
   */
  template<>
  struct CheckContext<anch::xml::detail::Output> {

    /*!
     * Check if constraints are checked
     *
     * \param context the output
     *
     * \return the \c serialize_check_constraints option
     */
    static bool enabled(const anch::xml::detail::Output& context) noexcept;

    /*!
     * Raise a violation
     *
     * \param context the output
     * \param message the violation message
     */
    [[noreturn]] static void violation(const anch::xml::detail::Output& context, const std::string& message);

    /*!
     * Check a map value
     *
     * \param context the output
     * \param key the key
     * \param check the check
     */
    template<typename F>
    static void item(anch::xml::detail::Output& context, std::string_view key, F&& check);

    /*!
     * Check a collection item
     *
     * \param context the output
     * \param index the index (from 0)
     * \param check the check
     */
    template<typename F>
    static void item(anch::xml::detail::Output& context, std::size_t index, F&& check);
  };

}  // anch::val

namespace anch::xml::detail {

  /*! Namespace of the XML Schema instance attributes ( \c xsi:nil , \c xsi:type , ...) */
  inline constexpr std::string_view XSI_URI = "http://www.w3.org/2001/XMLSchema-instance";

  /*! Namespace of the xml prefix ( \c xml:lang , \c xml:space ) */
  inline constexpr std::string_view XML_URI = "http://www.w3.org/XML/1998/namespace";

  /*!
   * Read the value of an element (the reader is on its start, it is on its end after the call): scalar, nullable,
   * map or described object
   *
   * \param value the value
   * \param reader the reader context
   */
  template<typename V>
  void readValue(V& value, anch::xml::ReaderContext& reader);

  /*!
   * Write a value as an element (nothing for an absent nullable value)
   *
   * \param value the value
   * \param output the output
   * \param local the element name
   * \param uri the element namespace
   */
  template<typename V>
  void writeValue(const V& value, anch::xml::detail::Output& output, std::string_view local, std::string_view uri);

}  // anch::xml::detail

namespace anch::xml {

  /*!
   * \brief XML mapper of a type described by \c anch::Mapping<T>
   *
   * Fields are child elements named as the field, in the registration order ( \c xs:sequence ), unless their options
   * ( \ref anch::xml::attribute , \ref anch::xml::text , \ref anch::xml::wrapped , \ref anch::xml::ns ,
   * \ref anch::xml::collapse ) say otherwise. Collections are repeated elements. Elements are read in the
   * registration order: an element out of order is refused.
   *
   * \tparam T the described type
   *
   * \since 0.4
   */
  template<typename T>
  class ObjectMapper {

  public:
    /*! Field state while an object is read (items of a collection) */
    using State = std::shared_ptr<void>;

    /*!
     * \brief Attribute or text field
     */
    struct TextField {
      /*! Attribute name (empty for the text) */
      std::string name;
      /*! Attribute namespace */
      std::string uri;
      /*! Required field */
      bool required;
      /*! Read the field from its text (empty when the field is not read) */
      std::function<void(T&, std::string_view, anch::xml::ReaderContext&)> read;
      /*! Text of the field (empty when the field is not written), \c std::nullopt for an absent value */
      std::function<std::optional<std::string>(const T&, anch::xml::detail::Output&)> write;
    };

    /*!
     * \brief Element field
     */
    struct ElementField {
      /*! Element name: field name, or wrapper name */
      std::string element;
      /*! Namespace (the namespace of the object element when it is not given) */
      std::optional<std::string> uri;
      /*! Required field */
      bool required;
      /*! Repeated elements (collection without wrapper) */
      bool repeated;
      /*! Read an element of the field (empty when the field is not read) */
      std::function<void(T&, anch::xml::ReaderContext&, State&)> read;
      /*! Set the read collection (empty for other fields) */
      std::function<void(T&, anch::xml::ReaderContext&, State&)> finish;
      /*! Write the elements of the field (empty when the field is not written) */
      std::function<void(const T&, anch::xml::detail::Output&, std::string_view)> write;
    };

    // Attributes +
  private:
    /*! Attribute fields */
    std::vector<TextField> _attributes;
    /*! Element fields, in registration order */
    std::vector<ElementField> _elements;
    /*! Text field */
    std::optional<TextField> _text;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref ObjectMapper constructor: fields registration by \c anch::Mapping<T>
     *
     * \throw std::logic_error text field with element fields, or two text fields
     */
    ObjectMapper();
    // Constructors -

    // Methods +
  public:
    /*!
     * Mapper of \c T
     *
     * \return the mapper
     */
    static const ObjectMapper<T>& instance();

    /*!
     * Register a field
     *
     * \param name the field name
     * \param member the member
     * \param constraints the constraints and field options
     *
     * \return this mapper
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    ObjectMapper<T>& registerField(const std::string& name, P T::* member, C&&... constraints);

    /*!
     * Register a field which is only written
     *
     * \param name the field name
     * \param getter the getter
     * \param constraints the constraints and field options
     *
     * \return this mapper
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    ObjectMapper<T>& registerField(const std::string& name, std::function<P(const T&)> getter, C&&... constraints);

    /*!
     * Register a field which is only read
     *
     * \param name the field name
     * \param setter the setter
     * \param constraints the constraints and field options
     *
     * \return this mapper
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    ObjectMapper<T>& registerField(const std::string& name, std::function<void(T&, const P&)> setter,
				   C&&... constraints);

    /*!
     * Register a field
     *
     * \param name the field name
     * \param getter the getter
     * \param setter the setter
     * \param constraints the constraints and field options
     *
     * \return this mapper
     */
    template<typename P, typename... C>
    requires (anch::val::FieldConstraint<C, P> && ...)
    ObjectMapper<T>& registerField(const std::string& name, std::function<P(const T&)> getter,
				   std::function<void(T&, const P&)> setter, C&&... constraints);

    /*!
     * Read an object: attributes and content of its element (the reader is on its start, it is on its end after the
     * call)
     *
     * \param value the object
     * \param reader the reader context
     *
     * \throw anch::xml::MappingError invalid document, unknown or missing field, constraint violation
     */
    void read(T& value, anch::xml::ReaderContext& reader) const;

    /*!
     * Write an object: attributes and content of its element (the element is started and ended by the caller)
     *
     * \param value the object
     * \param output the output
     * \param uri the namespace of the object element
     *
     * \throw anch::xml::MappingError invalid value, constraint violation
     */
    void write(const T& value, anch::xml::detail::Output& output, std::string_view uri) const;

  private:
    /*!
     * Register a field
     *
     * \param field the field name (its XML name is given by \ref anch::xml::name when present)
     * \param get the getter ( \c nullptr when the field is not written)
     * \param set the setter ( \c nullptr when the field is not read)
     * \param constraints the constraints and field options
     */
    template<typename P, typename G, typename S, typename... C>
    void add(const std::string& field, G get, S set, C&&... constraints);

    /*!
     * Raise the error of a missing required field
     *
     * \param reader the reader context
     * \param name the field name ( <tt>\@name</tt> for an attribute)
     */
    [[noreturn]] static void missing(const anch::xml::ReaderContext& reader, const std::string& name);
    // Methods -

  };

}  // anch::xml

#include "xml/impl/objectReader.hpp"
#include "xml/impl/objectWriter.hpp"
#include "xml/impl/objectMapper.hpp"
