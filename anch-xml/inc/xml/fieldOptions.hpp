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
#include <string>
#include <string_view>

namespace anch::xml {

  /*!
   * \brief Root element of a described type: name and namespace
   *
   * Specialize it next to \c anch::Mapping<T> , in the header of \c T , for the types written or read as the root
   * element of a document (and the items of collections, maps and fluxes of objects):
   * \snippet{trimleft} anch-xml/examples/mapping.cpp element
   * \c ns is optional (no namespace). Nested objects take the name of their field.
   *
   * \tparam T the described type
   *
   * \since 0.4
   */
  template<typename T>
  struct Element {
    /*! Not specialized: \c T can not be a root element */
    using Undeclared = void;
  };

  /*!
   * \brief Type with a root element ( \ref anch::xml::Element specialized)
   *
   * \since 0.4
   */
  template<typename T>
  concept RootElement = !requires { typename anch::xml::Element<T>::Undeclared; }
    && requires { { anch::xml::Element<T>::name } -> std::convertible_to<std::string_view>; };

  /*!
   * Namespace of the root element of a type
   *
   * \tparam T the type
   *
   * \return \c Element<T>::ns , empty without namespace
   */
  template<anch::xml::RootElement T>
  constexpr std::string_view
  elementNamespace() noexcept {
    if constexpr (requires { { anch::xml::Element<T>::ns } -> std::convertible_to<std::string_view>; }) {
      return anch::xml::Element<T>::ns;
    } else {
      return std::string_view();
    }
  }

  /*!
   * \brief Field option: the field is an attribute (scalars and \c std::optional of scalars)
   *
   * \since 0.4
   */
  struct AttributeOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
  };

  /*! The field is an attribute of the element of its object */
  inline constexpr anch::xml::AttributeOption attribute{};

  /*!
   * \brief Field option: the field is the text content of the element of its object (one field per type, with
   * attributes only)
   *
   * \since 0.4
   */
  struct TextOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
  };

  /*! The field is the text content of the element of its object */
  inline constexpr anch::xml::TextOption text{};

  /*!
   * \brief Field option: white spaces of a string are collapsed when it is read (leading and trailing white spaces
   * removed, other sequences replaced by one space: \c whiteSpace \c collapse of XSD)
   *
   * \since 0.4
   */
  struct CollapseOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
  };

  /*! White spaces of the string are collapsed when it is read */
  inline constexpr anch::xml::CollapseOption collapse{};

  /*!
   * \brief Field option: the items of a collection are in a wrapper element (repeated elements without wrapper
   * otherwise)
   *
   * \since 0.4
   */
  struct WrappedOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
    /*! Name of the wrapper element */
    std::string name;
  };

  /*!
   * Wrap the items of a collection field (named as the field, or by \ref anch::xml::name ) in an element
   *
   * \param name the name of the wrapper element
   *
   * \return the option
   */
  inline anch::xml::WrappedOption
  wrapped(std::string_view name) {
    return anch::xml::WrappedOption{std::string(name)};
  }

  /*!
   * \brief Field option: namespace of the field (by default, elements are in the namespace of the element of their
   * object, attributes have no namespace)
   *
   * \since 0.4
   */
  struct NamespaceOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
    /*! Namespace URI */
    std::string uri;
  };

  /*!
   * Namespace of a field
   *
   * \param uri the namespace URI
   *
   * \return the option
   */
  inline anch::xml::NamespaceOption
  ns(std::string_view uri) {
    return anch::xml::NamespaceOption{std::string(uri)};
  }

  /*!
   * \brief Field option: name of the element or of the attribute of the field in XML documents (the name of the field
   * by default, which is kept by the other formats); with \ref anch::xml::wrapped , name of the items
   *
   * \since 0.4
   */
  struct NameOption {
    /*! Field option of a format ( \c anch::FieldOption ) */
    using FieldOption = void;
    /*! Element or attribute name */
    std::string name;
  };

  /*!
   * Name of a field in XML documents
   *
   * \param name the element or attribute name
   *
   * \return the option
   */
  inline anch::xml::NameOption
  name(std::string_view name) {
    return anch::xml::NameOption{std::string(name)};
  }

}  // anch::xml
