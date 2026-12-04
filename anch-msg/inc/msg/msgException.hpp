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

#include "anch-msg-export.hpp"

#include <stdexcept>
#include <string>

namespace anch::msg {

  /*!
   * \brief Messaging error
   *
   * Raised by connections, sessions and receivers. A fatal error (connection lost, protocol error, ...) invalidates
   * the connection and its sessions: they have to be created again. Other errors (unsupported capability, receiver
   * already closed, ...) leave them usable.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT MsgException: public std::runtime_error {

    // Attributes +
  private:
    /*! \c true when the connection is no longer usable */
    bool _fatal;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref MsgException constructor
     *
     * \param msg the error message
     * \param fatal \c true when the error invalidates the connection
     */
    explicit MsgException(const std::string& msg, bool fatal = false);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref MsgException destructor
     */
    virtual ~MsgException() noexcept;
    // Destructor -

    // Accessors +
  public:
    /*!
     * Fatal error status getter
     *
     * \return \c true when the connection is no longer usable
     */
    bool isFatal() const noexcept;
    // Accessors -

  };

  /*!
   * \brief Invalid message body
   *
   * Raised by \ref Message::body when the body cannot be read: content type not handled by the codec, invalid or too
   * large content. A message with an invalid body is rejected by listeners without being delivered again.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT InvalidBody: public std::invalid_argument {

    // Constructors +
  public:
    /*!
     * \ref InvalidBody constructor
     *
     * \param msg the error message
     */
    explicit InvalidBody(const std::string& msg);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref InvalidBody destructor
     */
    virtual ~InvalidBody() noexcept;
    // Destructor -

  };

}
