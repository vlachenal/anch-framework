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

#include "anch-rest-common-export.hpp"

#include <any>
#include <functional>
#include <set>
#include <string>
#include <string_view>

namespace anch::rest {

  /*!
   * \brief Authenticated caller
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_REST_COMMON_EXPORT Principal {
    /*! Name: user of Basic authentication, subject of a JWT, ... */
    std::string name = {};

    /*! Authentication scheme ( \c Basic , \c Bearer , ...) */
    std::string scheme = {};

    /*! Roles (or scopes) */
    std::set<std::string, std::less<>> roles = {};

    /*! Bearer token of the request (set by \c anch::rest::BearerAuthenticator , propagated to other services by
     *  \c anch::rest::propagateAuth ), empty for other schemes
     *
     * \since 0.5 */
    std::string token = {};

    /*! Data of the authentication scheme (verified JWT, user of the application, ...), read with
     *  \ref SecurityContext::details */
    std::any details = {};

    /*!
     * Check if principal has a role
     *
     * \param role the role
     *
     * \return \c true when principal has role
     */
    bool hasRole(std::string_view role) const;
  };

  /*!
   * \brief Principal of the current request
   *
   * \c anch::rest::Api::handle sets the principal of the request in a \c thread_local context for the whole call (filters,
   * endpoint) and clears it at the end: a thread never sees the principal of a previous request. Threads started by
   * an endpoint and bodies written after the end of \ref Api::handle ( \ref Response::stream ) do not see it: give
   * them the principal and open a \ref SecurityContext::Scope . Client calls see it ( \c anch::rest::propagateAuth ).
   * \snippet{trimleft} anch-rest/examples/security.cpp context
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_REST_COMMON_EXPORT SecurityContext {
  public:
    /*!
     * \brief Principal of the current thread while this scope exists: previous principal is restored at its end
     *
     * \author Vincent Lachenal
     *
     * \since 0.5
     */
    class ANCH_REST_COMMON_EXPORT Scope {
      // Attributes +
    private:
      /*! Previous principal */
      const anch::rest::Principal* _previous;
      // Attributes -

      // Constructors +
    public:
      /*!
       * \ref Scope constructor
       *
       * \param principal the principal ( \c nullptr : anonymous ; it has to live as long as this scope)
       */
      explicit Scope(const anch::rest::Principal* principal) noexcept;

      /*!
       * Forbidden \ref Scope copy constructor
       */
      Scope(const Scope&) = delete;
      // Constructors -

      // Destructor +
    public:
      /*!
       * \ref Scope destructor: restore previous principal
       */
      ~Scope() noexcept;
      // Destructor -

      // Methods +
    public:
      /*!
       * Forbidden copy assignment
       */
      Scope& operator=(const Scope&) = delete;
      // Methods -
    };

    // Constructors +
  public:
    /*!
     * \ref SecurityContext private constructor: static functions only
     */
    SecurityContext() = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Get the principal of the current thread
     *
     * \return the principal, \c nullptr for anonymous callers
     */
    static const anch::rest::Principal* current() noexcept;

    /*!
     * Get the principal of the current thread
     *
     * \return the principal
     *
     * \throw anch::rest::HttpException \c 401 for anonymous callers
     */
    static const anch::rest::Principal& principal();

    /*!
     * Get the details of the principal of the current thread
     *
     * \tparam T the details type
     *
     * \return the details, \c nullptr for anonymous callers or when details are not a \c T
     */
    template<typename T>
    static const T* details() noexcept;
    // Methods -
  };

}  // anch::rest

#include "rest/impl/securityContext.hpp"
