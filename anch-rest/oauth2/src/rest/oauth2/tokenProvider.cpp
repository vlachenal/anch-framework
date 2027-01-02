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
#include "rest/oauth2/tokenProvider.hpp"

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

using anch::rest::RenewableToken;
using anch::rest::oauth2::TokenClient;
using anch::rest::oauth2::TokenProviderOptions;
using anch::rest::oauth2::TokenResponse;

namespace {

  /*!
   * \brief Token kept in memory
   */
  class CachedToken: public RenewableToken {

    // Attributes +
  private:
    /*! Token client: used by one thread at a time */
    TokenClient _client;

    /*! Options */
    TokenProviderOptions _options;

    /*! Protects the next attributes */
    std::mutex _mutex;

    /*! Notified at the end of a request */
    std::condition_variable _done;

    /*! Current token */
    std::string _token;

    /*! Request of the current token */
    std::chrono::steady_clock::time_point _requested;

    /*! Token expiration */
    std::chrono::steady_clock::time_point _expiration;

    /*! Token renewal */
    std::chrono::steady_clock::time_point _renewal;

    /*! A thread is requesting a token */
    bool _requesting;

    /*! Error of the last request, null when it succeeded */
    std::exception_ptr _error;

    /*! Next request after an error */
    std::chrono::steady_clock::time_point _retry;
    // Attributes -

    // Constructors +
  public:
    CachedToken(TokenClient client, TokenProviderOptions options):
      _client(std::move(client)),
      _options(std::move(options)),
      _mutex(),
      _done(),
      _token(),
      _requested(),
      _expiration(),
      _renewal(),
      _requesting(false),
      _error(),
      _retry() {
      const std::chrono::seconds zero(0);
      if(_options.margin < zero || _options.retryInterval < zero || _options.defaultLifetime <= zero) {
	throw std::invalid_argument("Invalid OAuth 2.0 token provider durations");
      }
    }
    // Constructors -

    // Methods +
  public:
    virtual std::string
    get() override {
      std::unique_lock lock(_mutex);
      while(true) {
	const auto time = now();
	const bool valid = !_token.empty() && time < _expiration;
	if(valid && (time < _renewal || _requesting || (_error && time < _retry))) {
	  return _token;
	}
	if(_requesting) {
	  _done.wait(lock);
	  continue;
	}
	if(_error && time < _retry) {
	  std::rethrow_exception(_error);
	}
	return request(lock);
      }
    }

    virtual void
    invalidate(std::string_view token) override {
      const std::lock_guard lock(_mutex);
      if(!token.empty() && token == _token && now() - _requested >= _options.retryInterval) {
	_token.clear();
      }
    }

  private:
    std::chrono::steady_clock::time_point
    now() const {
      return _options.clock ? _options.clock() : std::chrono::steady_clock::now();
    }

    /*!
     * Request a token, without the lock
     *
     * \param lock the lock
     *
     * \return the token: the current one when the request fails and it is still valid
     */
    std::string
    request(std::unique_lock<std::mutex>& lock) {
      _requesting = true;
      lock.unlock();
      TokenResponse response;
      std::exception_ptr error;
      std::chrono::steady_clock::time_point start; // lifetime is counted from the request: never too long
      try {
	start = now();
	response = _client.clientCredentials(_options.scopes, _options.parameters);
      } catch(...) {
	error = std::current_exception();
      }
      lock.lock();
      _requesting = false;
      _error = error;
      _done.notify_all();
      if(error) {
	_retry = start + _options.retryInterval;
	if(!_token.empty() && now() < _expiration) { // it can have been refused during the request
	  return _token;
	}
	std::rethrow_exception(error);
      }
      // Lifetime is bounded: no overflow of the clock
      const std::chrono::seconds lifetime(std::clamp<std::int64_t>(response.expiresIn.value_or(_options.defaultLifetime.count()),
								   0, std::numeric_limits<std::int32_t>::max()));
      _token = std::move(response.accessToken);
      _requested = start;
      _expiration = start + lifetime;
      _renewal = _expiration - std::min<std::chrono::steady_clock::duration>(_options.margin, std::chrono::milliseconds(lifetime) / 2);
      return _token;
    }
    // Methods -

  };

}

std::shared_ptr<RenewableToken>
anch::rest::oauth2::clientCredentialsProvider(TokenClient client, TokenProviderOptions options) {
  return std::make_shared<CachedToken>(std::move(client), std::move(options));
}
