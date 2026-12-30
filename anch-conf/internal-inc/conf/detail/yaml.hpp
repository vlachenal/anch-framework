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

// YAML configuration files (internal to anch-conf, when it is built with anch-yaml)

#include <filesystem>

#include "conf/section.hpp"

namespace anch::conf::detail {

  /*!
   * Read a YAML file and add its values to a section, as an INI file: an object is a section, a value is the text of
   * the file, and the values of an array are separated by commas
   *
   * \param path the path of the file
   * \param section the section to fill
   *
   * \throw anch::conf::ConfError when the file can not be read ( \c NOT_READABLE ) or is invalid ( \c PARSING_ERROR ,
   *        with the line and the column)
   */
  void mergeYaml(const std::filesystem::path& path, anch::conf::Section& section);

}  // anch::conf::detail
