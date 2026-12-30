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

#include "anch-cache-memcached-export.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Protocol of the memcached driver (internal: not installed), exported for its tests

namespace anch::cache::memcached {

  /*!
   * \brief memcached reply (meta protocol, and replies of the text protocol used by the driver)
   *
   * \since 0.3
   */
  struct ANCH_CACHE_MEMCACHED_EXPORT Response {

    /*!
     * Reply type
     */
    enum class Type {
      /*! \c VA : value */
      VALUE,
      /*! \c HD : success */
      HEAD,
      /*! \c NS : not stored */
      NOT_STORED,
      /*! \c EN : missing value */
      MISS,
      /*! \c NF : not found */
      NOT_FOUND,
      /*! \c EX : exists (CAS) */
      EXISTS,
      /*! \c MN : end of a pipeline */
      NOOP,
      /*! \c STORED : text protocol success (authentication) */
      STORED,
      /*! \c ERROR : unknown command */
      ERROR,
      /*! \c CLIENT_ERROR : invalid command */
      CLIENT_ERROR,
      /*! \c SERVER_ERROR : server error */
      SERVER_ERROR
    };

    /*! Reply type */
    Type type = Type::ERROR;
    /*! Flags returned by meta commands */
    std::vector<std::string> flags{};
    /*! Value (\c VA ) or error message */
    std::string data{};
  };

  /*!
   * \brief Incremental parser of memcached replies
   *
   * Bytes are added by \ref feed as they are received ; \ref next returns the replies when they are complete.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_MEMCACHED_EXPORT ResponseParser {

    // Attributes +
  private:
    /*! Received bytes */
    std::string _buffer;
    /*! Start of the bytes which are not parsed */
    std::size_t _start;
    /*! Maximum size of a value */
    std::size_t _maxValueSize;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ResponseParser constructor
     *
     * \param maxValueSize maximum size of a value (128 MiB by default)
     */
    explicit ResponseParser(std::size_t maxValueSize = 128 * 1024 * 1024);
    // Constructors -

    // Methods +
  public:
    /*!
     * Add received bytes
     *
     * \param bytes the bytes
     */
    void feed(std::string_view bytes);

    /*!
     * Next complete reply
     *
     * \return the reply, \c std::nullopt when more bytes are needed
     *
     * \throw anch::cache::CacheException when the reply is invalid (the connection has to be closed)
     */
    std::optional<anch::cache::memcached::Response> next();

    /*!
     * Forget received bytes
     */
    void reset();
    // Methods -

  };

  /*!
   * \brief Consistent hashing of keys on servers (ketama)
   *
   * 160 points by server, MD5 of \c \<host\>-\<i\> ( \c \<host\>:\<port\>-\<i\> when the port is not 11211), as the
   * ketama distribution of libmemcached with equal weights: clients of other languages find the same server for a
   * key. Removing a server only moves its keys.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_MEMCACHED_EXPORT Ring {

    // Attributes +
  private:
    /*! Points: hash and server index, sorted by hash */
    std::vector<std::pair<uint32_t, std::size_t>> _points;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Ring constructor
     *
     * \param servers the servers: host and port
     *
     * \throw anch::cache::CacheException when there is no server
     */
    explicit Ring(const std::vector<std::pair<std::string, uint16_t>>& servers);
    // Constructors -

    // Methods +
  public:
    /*!
     * Server of a key
     *
     * \param key the key
     *
     * \return the server index
     */
    std::size_t server(std::string_view key) const;

    /*!
     * Hash of a key: first 4 bytes of its MD5 (little endian)
     *
     * \param key the key
     *
     * \return the hash
     */
    static uint32_t hash(std::string_view key);
    // Methods -

  };

  /*!
   * memcached key: kept when it is valid (250 bytes at most, without space nor control character), otherwise
   * \c \<prefix\>#\<base64 of its SHA-256\> where the prefix is the key up to its first \c : (cache name)
   *
   * \param key the key
   *
   * \return the memcached key
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::string keyOf(std::string_view key);

  /*!
   * memcached expiration time (\c T flag): seconds (rounded up), Unix time beyond 30 days
   *
   * \param ttl the time to live (\c 0 : without limit)
   * \param now the current time
   *
   * \return the expiration time, \c 0 without limit
   */
  ANCH_CACHE_MEMCACHED_EXPORT int64_t expirationOf(std::chrono::milliseconds ttl,
						   std::chrono::system_clock::time_point now);

  /*!
   * \c mg command (value)
   *
   * \param key the memcached key
   *
   * \return the command
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::string getCommand(std::string_view key);

  /*!
   * \c ms command
   *
   * \param key the memcached key
   * \param value the value
   * \param expiration the expiration time (\ref expirationOf )
   * \param add \c true to store only when there is no value (mode \c E )
   *
   * \return the command
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::string setCommand(std::string_view key, std::string_view value, int64_t expiration,
						     bool add);

  /*!
   * \c md command
   *
   * \param key the memcached key
   *
   * \return the command
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::string deleteCommand(std::string_view key);

  /*!
   * Authentication command (\c set of the text protocol, memcached \c -Y option)
   *
   * \param user the user
   * \param password the password
   *
   * \return the command
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::string authCommand(std::string_view user, std::string_view password);

}  // anch::cache::memcached
