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

#include "cache/store.hpp"

#include <memory>

namespace anch::cache::memcached {

  /*!
   * Create a memcached store (driver \c memcached , meta protocol of memcached >= 1.6, over anch-network)
   *
   * Parameters of the configuration:
   * - \c servers : \c host:port list separated by commas (IPv6 addresses between brackets), \c localhost:11211 by
   *   default ; keys are spread on servers by consistent hashing (ketama, compatible with libmemcached) ;
   * - \c tls : \c true for TLS connections (memcached \c -Z , anch-network \ref anch::network::TlsSocket "TlsSocket",
   *   TLS provider of anch-crypto), \c false by default: the server certificate and host name are verified ;
   * - \c tls-ca , \c tls-cert , \c tls-key , \c tls-key-password , \c tls-verify : as the anch-msg drivers ;
   * - \c user and \c password : authentication (memcached \c -Y option) ;
   * - \c pool : connections by server, 8 by default ;
   * - \c timeout : waiting time of a reply and of a free connection in milliseconds, 1000 by default ;
   * - \c retry-delay : delay in milliseconds during which a server which has failed is not used, 5000 by default ;
   * - \c ttl : default time to live in milliseconds (rounded up to the second), none by default ;
   * - \c failures : \c miss (default: memcached is a volatile cache) or \c throw .
   *
   * Keys longer than 250 bytes or with spaces or control characters are replaced by \c \<prefix\>#\<base64 of their
   * SHA-256\> , where the prefix is the key up to its first \c : . Values of an unavailable server are missing values
   * (\c failures=miss ).
   *
   * \param configuration the store configuration
   *
   * \return the store
   *
   * \throw anch::cache::CacheException when the configuration is invalid
   */
  ANCH_CACHE_MEMCACHED_EXPORT std::shared_ptr<anch::cache::Store>
  connect(const anch::cache::StoreConfiguration& configuration);

}  // anch::cache::memcached
