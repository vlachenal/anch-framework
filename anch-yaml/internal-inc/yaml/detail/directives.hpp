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

// Directives of a YAML document, and tags of its nodes (internal to anch-yaml)

#include <cstddef>
#include <cstdint>
#include <map>
#include <string_view>

#include "yaml/detail/scanner.hpp"
#include "yaml/mappingOptions.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Tag of a node
   */
  enum class Tag : uint8_t {
    /*! No tag */
    NONE,
    /*! \c ! : a scalar is a string */
    NON_SPECIFIC,
    /*! \c !!str */
    STR,
    /*! \c !!null */
    NUL,
    /*! \c !!bool */
    BOOL,
    /*! \c !!int */
    INT,
    /*! \c !!float */
    FLOAT,
    /*! \c !!map */
    MAP,
    /*! \c !!seq */
    SEQ,
    /*! Tag which is not in the core schema: a scalar is a string */
    OTHER
  };

  /*!
   * \brief Directives of a document: \c \%YAML and \c \%TAG , which gives the prefixes of the tags of the nodes
   */
  class Directives {

    // Attributes +
  private:
    /*! Text */
    anch::yaml::detail::Scanner& _scanner;
    /*! Options */
    const anch::yaml::MappingOptions& _options;
    /*! Prefixes of the tags by handle (views on the text) */
    std::map<std::string_view, std::string_view> _prefixes;
    /*! The document has a \c \%YAML directive */
    bool _version;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Directives constructor
     *
     * \param scanner the text
     * \param options the options
     */
    Directives(anch::yaml::detail::Scanner& scanner, const anch::yaml::MappingOptions& options);

    Directives(const Directives&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Read the directive at the current position. Unknown directives are ignored.
     *
     * \throw anch::yaml::MappingError on invalid directive, or on unsupported version
     */
    void read();

    /*!
     * Read the tag at the current position
     *
     * \return the tag
     *
     * \throw anch::yaml::MappingError on invalid tag
     */
    anch::yaml::detail::Tag tag();

    /*!
     * Forget the directives (end of the document)
     */
    void clear() noexcept;

  private:
    /*!
     * Read a word of a directive
     *
     * \return the word, empty at the end of the directive
     */
    std::string_view word() noexcept;

    /*!
     * Check a \c \%YAML directive
     *
     * \param version the version
     * \param offset the offset of the directive
     */
    void readVersion(std::string_view version, std::size_t offset);

    /*!
     * Add the prefix of a \c \%TAG directive
     *
     * \param handle the handle
     * \param prefix the prefix
     * \param offset the offset of the directive
     */
    void readPrefix(std::string_view handle, std::string_view prefix, std::size_t offset);

    /*!
     * Get the prefix of a handle
     *
     * \param handle the handle
     * \param offset the offset of the tag
     *
     * \return the prefix
     */
    std::string_view prefix(std::string_view handle, std::size_t offset) const;

    /*!
     * Resolve a tag
     *
     * \param prefix the prefix of its handle, empty for a verbatim tag
     * \param suffix the tag without its handle
     * \param offset the offset of the tag
     *
     * \return the tag
     */
    anch::yaml::detail::Tag resolve(std::string_view prefix, std::string_view suffix, std::size_t offset) const;
    // Methods -

  };

}  // anch::yaml::detail
