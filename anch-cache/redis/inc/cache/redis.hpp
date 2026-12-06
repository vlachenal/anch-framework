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

#include "anch-cache-redis-export.hpp"

#include "cache/store.hpp"

#include <memory>

namespace anch::cache::redis {

  /*!
   * Create a Redis store (driver \c redis : Redis >= 6.2 and Valkey, anch-network connections, commands and replies of
   * hiredis)
   *
   * Parameters of the configuration:
   * - \c url : \c redis://[user:password\@]host:6379[/database] (\c redis://localhost:6379/0 by default) ;
   *   \c rediss:// for TLS (anch-network \ref anch::network::TlsSocket "TlsSocket", TLS provider of anch-crypto): the
   *   server certificate and host name are verified ;
   * - \c tls-ca , \c tls-cert , \c tls-key , \c tls-key-password , \c tls-verify : as the anch-msg drivers ;
   * - \c key-prefix : prefix of the keys, none by default ;
   * - \c pool : connections, 8 by default ;
   * - \c timeout : waiting time of a reply and of a free connection in milliseconds, 1000 by default ;
   * - \c ttl : default time to live in milliseconds, none by default (durable cache: values are kept by the
   *   persistence of the server) ;
   * - \c failures : \c throw (default: a durable cache does not lose writes silently) or \c miss .
   *
   * Values are read by \c GET and \c MGET , written by \c SET ( \c PX for times to live, \c NX for \c add ) and
   * removed by \c UNLINK .
   *
   * \param configuration the store configuration
   *
   * \return the store
   *
   * \throw anch::cache::CacheException when the configuration is invalid
   */
  ANCH_CACHE_REDIS_EXPORT std::shared_ptr<anch::cache::Store>
  connect(const anch::cache::StoreConfiguration& configuration);

}  // anch::cache::redis
