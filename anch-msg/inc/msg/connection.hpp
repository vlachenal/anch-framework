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

#include "msg/capabilities.hpp"
#include "msg/session.hpp"

#include <atomic>
#include <memory>

namespace anch::msg {

  /*!
   * \brief Connection to a messaging provider
   *
   * A connection is shared by threads: each thread creates its own sessions.
   *
   * Public methods are not virtual: they check capabilities and call the protected methods implemented by providers.
   * A provider closes its connection in its destructor (\ref close is not called by this destructor).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Connection {

    // Attributes +
  private:
    /*! Provider capabilities */
    anch::msg::Capabilities _capabilities;

    /*! \c true once closed */
    std::atomic<bool> _closed;
    // Attributes -

    // Constructors +
  protected:
    /*!
     * \ref Connection constructor
     *
     * \param capabilities the provider capabilities
     */
    explicit Connection(const anch::msg::Capabilities& capabilities);

  public:
    /*!
     * Prohibits \ref Connection copy constructor
     */
    Connection(const Connection&) = delete;

    /*!
     * Prohibits \ref Connection move constructor
     */
    Connection(Connection&&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Connection destructor
     */
    virtual ~Connection() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Create a session
     *
     * \param acknowledge the acknowledgement mode (\c CLIENT needs capability \c ACKNOWLEDGE )
     *
     * \return the session, to use in one thread
     *
     * \throw anch::msg::MsgException on error, when the connection is closed or when the mode is not supported
     */
    std::unique_ptr<anch::msg::Session> session(anch::msg::Acknowledge acknowledge = anch::msg::Acknowledge::AUTO);

    /*!
     * Create a transacted session (capability \c TRANSACTIONS ): sendings and receptions are validated by
     * \ref Session::commit
     *
     * \return the session, to use in one thread
     *
     * \throw anch::msg::MsgException on error, when the connection is closed or when transactions are not supported
     */
    std::unique_ptr<anch::msg::Session> transactedSession();

    /*!
     * Check connection
     *
     * \return \c true when the connection is open and usable
     */
    bool valid() const noexcept;

    /*!
     * Close the connection. Its sessions have to be closed before.
     */
    void close();
    // Methods -

    // Accessors +
  public:
    /*!
     * Capabilities getter
     *
     * \return the provider capabilities
     */
    const anch::msg::Capabilities& capabilities() const noexcept;
    // Accessors -

    // Provider methods +
  protected:
    /*!
     * Create a session (mode is supported)
     *
     * \param acknowledge the acknowledgement mode
     * \param transacted \c true for a transacted session
     *
     * \return the session
     */
    virtual std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool transacted) = 0;

    /*!
     * Check connection
     *
     * \return \c true when the connection is usable
     */
    virtual bool checkConnection() const noexcept = 0;

    /*!
     * Close the connection
     */
    virtual void doClose() = 0;
    // Provider methods -

  };

}
