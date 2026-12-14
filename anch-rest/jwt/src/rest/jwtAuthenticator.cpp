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
#include "rest/jwtAuthenticator.hpp"

#include <memory>
#include <span>
#include <spanstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "json/lexer.hpp"
#include "json/mappingError.hpp"
#include "json/readerContext.hpp"
#include "jwt/claims.hpp"
#include "jwt/error.hpp"

using anch::rest::BearerCheck;
using anch::rest::JwtAuthenticator;
using anch::rest::JwtAuthenticatorOptions;
using anch::rest::Principal;

namespace {

  /*! Roles */
  using Roles = std::set<std::string, std::less<>>;

  /*!
   * Split roles claim path
   *
   * \param claim the roles claim
   *
   * \return the members
   *
   * \throw std::invalid_argument empty member
   */
  std::vector<std::string>
  splitPath(std::string_view claim) {
    std::vector<std::string> path;
    if(claim.empty()) {
      return path;
    }
    std::size_t start = 0;
    while(true) {
      const std::size_t dot = claim.find('.', start);
      const std::string_view member = claim.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
      if(member.empty()) {
	throw std::invalid_argument("Invalid roles claim '" + std::string(claim) + "'");
      }
      path.emplace_back(member);
      if(dot == std::string_view::npos) {
	return path;
      }
      start = dot + 1;
    }
  }

  /*!
   * Read roles: array of strings, string of roles separated by spaces or null
   *
   * \param context the JSON reader context
   * \param roles the roles
   */
  void
  readRoles(anch::json::ReaderContext& context, Roles& roles) {
    const char current = context.discard();
    context.back();
    if(current == anch::json::ARRAY_BEGIN) {
      anch::json::lexArray([&roles](anch::json::ReaderContext& ctx) {
	std::string role;
	if(!anch::json::lexString(role, ctx)) {
	  throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, ctx, "Null role");
	}
	roles.insert(std::move(role));
	return true;
      }, context);
      return;
    }
    std::string value;
    if(!anch::json::lexString(value, context)) {
      return; // null
    }
    std::size_t start = 0;
    while(start < value.size()) {
      const std::size_t end = std::min(value.find(' ', start), value.size());
      if(end > start) {
	roles.emplace(value.substr(start, end - start));
      }
      start = end + 1;
    }
  }

  /*!
   * Read the member of a claims object
   *
   * \param context the JSON reader context
   * \param path the roles claim members
   * \param depth the member index
   * \param roles the roles
   */
  void
  readMember(anch::json::ReaderContext& context, std::span<const std::string> path, std::size_t depth, Roles& roles) {
    anch::json::lexMap([&](const std::string& field, anch::json::ReaderContext& ctx) {
      if(field != path[depth]) {
	anch::json::lexUnknown(ctx);
      } else if(depth + 1 < path.size()) {
	readMember(ctx, path, depth + 1, roles);
      } else {
	readRoles(ctx, roles);
      }
    }, context);
  }

  /*!
   * Build the token check
   *
   * \param verifier the verifier
   * \param path the roles claim members
   *
   * \return the token check
   */
  BearerCheck
  tokenCheck(anch::jwt::Verifier verifier, std::vector<std::string> path) {
    return [verifier = std::make_shared<const anch::jwt::Verifier>(std::move(verifier)),
	    path = std::move(path)](std::string_view token) -> std::optional<Principal> {
      try {
	anch::jwt::Verified verified = verifier->check(token);
	Principal principal;
	principal.name = verified.claims.subject.value_or("");
	if(!path.empty()) {
	  std::ispanstream input(std::span<const char>(verified.payload.data(), verified.payload.size()));
	  anch::json::ReaderContext context(input, anch::jwt::detail::claimsOptions());
	  readMember(context, path, 0, principal.roles);
	}
	principal.details = std::move(verified);
	return principal;
      } catch(const anch::jwt::JwtError&) {
	return std::nullopt;
      } catch(const anch::json::MappingError&) {
	return std::nullopt;
      }
    };
  }

}

JwtAuthenticator::JwtAuthenticator(anch::jwt::Verifier verifier, const JwtAuthenticatorOptions& options):
  BearerAuthenticator(options.realm, tokenCheck(std::move(verifier), splitPath(options.rolesClaim))) {
  // Nothing to do
}
