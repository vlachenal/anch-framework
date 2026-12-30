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
#include "rest/oauth2/metadata.hpp"

#include <algorithm>
#include <stdexcept>
#include <string_view>

#include <arpa/inet.h>
#include <netinet/in.h>

#include "rest/headers.hpp"
#include "rest/oauth2/error.hpp"
#include "rest/response.hpp"
#include "rest/status.hpp"

#include "rest/oauth2/detail.hpp"

using anch::rest::Client;
using anch::rest::Response;
using anch::rest::oauth2::ClientFactory;
using anch::rest::oauth2::OAuth2Error;
using anch::rest::oauth2::ProviderMetadata;
using anch::rest::oauth2::UrlPolicy;

namespace {

  /*!
   * Check that a host is the loopback interface
   *
   * \param authority the host and its optional port
   *
   * \return \c true for \c localhost , \c 127.0.0.0/8 and \c [::1]
   */
  bool
  isLoopback(std::string_view authority) {
    if(authority.starts_with('[')) {
      const std::size_t end = authority.find(']');
      return end != std::string_view::npos && authority.substr(0, end + 1) == "[::1]"
	&& (end + 1 == authority.size() || authority[end + 1] == ':');
    }
    const std::string host(authority.substr(0, authority.find(':')));
    in_addr address;
    if(::inet_pton(AF_INET, host.data(), &address) == 1) {
      return (ntohl(address.s_addr) >> 24) == 127;
    }
    return host == "localhost";
  }

  /*!
   * Check an endpoint read from the metadata
   *
   * \param name the endpoint name
   * \param url the URL
   * \param policy the rules
   */
  void
  checkEndpoint(std::string_view name, const std::string& url, const UrlPolicy& policy) {
    try {
      static_cast<void>(anch::rest::oauth2::splitUrl(url, policy));
    } catch(const std::invalid_argument& error) {
      throw OAuth2Error("", "invalid provider metadata: " + std::string(name) + ": " + error.what());
    }
  }

}

std::pair<std::string, std::string>
anch::rest::oauth2::splitUrl(const std::string& url, const UrlPolicy& policy) {
  const bool https = url.starts_with("https://");
  if(!https && !url.starts_with("http://")) {
    throw std::invalid_argument("Invalid URL '" + url + "': https is expected");
  }
  // Braces are placeholders of the client paths
  if(std::any_of(url.begin(), url.end(), [](char c) {
    return c <= 0x20 || c >= 0x7f || c == '\\' || c == '#' || c == '{' || c == '}';
  })) {
    throw std::invalid_argument("Invalid URL: unexpected character or fragment");
  }
  const std::size_t start = https ? 8 : 7;
  const std::size_t end = std::min(url.find_first_of("/?", start), url.size());
  const std::string_view authority = std::string_view(url).substr(start, end - start);
  if(authority.empty() || authority.front() == ':' || authority.find('@') != std::string_view::npos) {
    throw std::invalid_argument("Invalid URL: host without user is expected");
  }
  if(!https && !policy.allowHttp && !isLoopback(authority)) {
    throw std::invalid_argument("URL '" + url + "' refused: https is expected");
  }
  std::string path = url.substr(end);
  if(path.empty() || path.front() != '/') {
    path.insert(0, 1, '/');
  }
  return {url.substr(0, end), path};
}

ProviderMetadata
anch::rest::oauth2::discover(const ClientFactory& factory, const std::string& issuer, const UrlPolicy& policy) {
  if(!factory) {
    throw std::invalid_argument("OpenID Connect discovery without clients factory");
  }
  auto [base, path] = splitUrl(issuer, policy);
  if(path.find('?') != std::string::npos) {
    throw std::invalid_argument("Invalid issuer: unexpected query");
  }
  if(path.back() == '/') {
    path.pop_back();
  }
  const std::shared_ptr<Client> client = factory(base);
  if(!client) {
    throw std::invalid_argument("OpenID Connect discovery without client");
  }
  const Response response = client->get(path + "/.well-known/openid-configuration")
    .header(anch::rest::header::ACCEPT, "application/json").send();
  if(response.getStatus() != anch::rest::Status::OK) {
    throw OAuth2Error("", "provider metadata can not be read: HTTP status "
		      + std::to_string(anch::rest::code(response.getStatus())));
  }
  std::optional<ProviderMetadata> metadata = detail::readJson<ProviderMetadata>(response);
  if(!metadata) {
    throw OAuth2Error("", "invalid provider metadata");
  }
  if(metadata->issuer != issuer) { // OpenID Connect Discovery section 4.3
    throw OAuth2Error("", "invalid provider metadata: issuer is '" + metadata->issuer + "', '" + issuer + "' is expected");
  }
  checkEndpoint("token_endpoint", metadata->tokenEndpoint, policy);
  for(const auto& [name, url] : {std::pair<std::string_view, const std::optional<std::string>&>
      {"authorization_endpoint", metadata->authorizationEndpoint}, {"jwks_uri", metadata->jwksUri},
      {"userinfo_endpoint", metadata->userinfoEndpoint}, {"end_session_endpoint", metadata->endSessionEndpoint}}) {
    if(url) {
      checkEndpoint(name, *url, policy);
    }
  }
  return *std::move(metadata);
}
