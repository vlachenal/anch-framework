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

// Names of the fields of the open objects (internal to anch-yaml)

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace anch::yaml::detail {

  /*!
   * \brief Names of the fields of the open objects, to find the ones which are duplicated
   *
   * The names of the small objects are compared one by one. The ones of the other objects are sorted at their end:
   * there is no hash table, whose collisions could be chosen by the author of a document.
   */
  class FieldNames {
  public:
    /*!
     * \brief Name of a field
     */
    struct Name {
      /*! Text (valid until the end of the document) */
      std::string_view text;
      /*! Offset of the field in the document */
      std::size_t offset;
    };

    // Attributes +
  private:
    /*! Maximum number of names compared one by one */
    static constexpr std::size_t MAX_SMALL = 16;
    /*! Names of the open objects: the ones of the last object are at the end */
    std::vector<Name> _names;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref FieldNames constructor
     */
    FieldNames();

    FieldNames(const FieldNames&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Begin an object
     *
     * \return the index of its first name
     */
    std::size_t begin() const noexcept { return _names.size(); }

    /*!
     * Add a name to the last object
     *
     * \param first the index of the first name of the object
     * \param text the text of the name (valid until the end of the document)
     * \param offset the offset of the field in the document
     *
     * \return \c false when the name is duplicated (small objects only, see \ref end )
     */
    bool add(std::size_t first, std::string_view text, std::size_t offset);

    /*!
     * End the last object: its names are removed
     *
     * \param first the index of the first name of the object
     *
     * \return the first name which is duplicated and which has not been refused by \ref add
     */
    std::optional<Name> end(std::size_t first);
    // Methods -

  };

}  // anch::yaml::detail
