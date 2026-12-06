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

#include "anch-cache-export.hpp"

#include <stdexcept>
#include <string>

namespace anch::cache {

  /*!
   * \brief Cache error: configuration, connection, server or protocol error
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_EXPORT CacheException: public std::runtime_error {

    // Constructors +
  public:
    /*!
     * \ref CacheException constructor
     *
     * \param msg the error message
     */
    explicit CacheException(const std::string& msg);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref CacheException destructor
     */
    virtual ~CacheException() noexcept;
    // Destructor -

  };

}  // anch::cache
