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
#include "network/tlsParameters.hpp"

#include <stdexcept>
#include <string_view>

namespace {

  /*! Parameter value */
  std::optional<std::string_view>
  parameter(const std::map<std::string, std::string, std::less<>>& parameters, std::string_view key) {
    auto iter = parameters.find(key);
    if(iter == parameters.end()) {
      return std::nullopt;
    }
    return std::string_view(iter->second);
  }

}

std::optional<std::string>
anch::network::tlsParameter(const std::map<std::string, std::string, std::less<>>& parameters) {
  for(const auto& [key, value] : parameters) {
    if(key.starts_with("tls-")) {
      return key;
    }
  }
  return std::nullopt;
}

anch::crypto::TlsOptions
anch::network::tlsOptions(const std::map<std::string, std::string, std::less<>>& parameters) {
  anch::crypto::TlsOptions options;
  options.ca = parameter(parameters, "tls-ca").value_or("");
  options.certificate = parameter(parameters, "tls-cert").value_or("");
  options.key = parameter(parameters, "tls-key").value_or("");
  if(std::optional<std::string_view> password = parameter(parameters, "tls-key-password")) {
    options.keyPassword = std::string(*password);
  }
  const std::string_view verify = parameter(parameters, "tls-verify").value_or("true");
  if(verify != "true" && verify != "false") {
    throw std::invalid_argument("invalid tls-verify '" + std::string(verify) + "'");
  }
  options.verify = (verify == "true");
  if(options.certificate.empty() != options.key.empty()) {
    throw std::invalid_argument("tls-cert and tls-key go together");
  }
  if(options.keyPassword && options.key.empty()) {
    throw std::invalid_argument("tls-key-password needs tls-key");
  }
  return options;
}
