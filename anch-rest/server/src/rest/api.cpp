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
#include "rest/api.hpp"
#include "stringUtils.hpp"

#include "codec/text.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <ostream>
#include <set>
#include <stdexcept>

#include "rest/httpException.hpp"

using anch::rest::Api;
using anch::rest::CorsOptions;
using anch::rest::Access;
using anch::rest::Filter;
using anch::rest::Headers;
using anch::rest::HttpException;
using anch::rest::Method;
using anch::rest::Principal;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Route;
using anch::rest::SecurityContext;
using anch::rest::SecurityOptions;
using anch::rest::Status;
using anch::rest::equalsIgnoreCase;

namespace {

  /*! Stream buffer which only counts written bytes (length of a HEAD response body) */
  class CountingBuffer: public std::streambuf {
  public:
    std::size_t count = 0;

  protected:
    std::streamsize
    xsputn(const char*, std::streamsize n) override {
      count += static_cast<std::size_t>(n);
      return n;
    }

    int_type
    overflow(int_type c) override {
      if(!traits_type::eq_int_type(c, traits_type::eof())) {
	++count;
      }
      return traits_type::not_eof(c);
    }
  };

  /*! Call function with each path segment ('/' separated), empty segments are ignored */
  template<typename F>
  void
  forEachSegment(std::string_view path, F&& function) {
    while(!path.empty()) {
      const std::size_t slash = path.find('/');
      if(slash != 0) {
	function(path.substr(0, slash));
      }
      path = (slash == std::string_view::npos) ? std::string_view() : path.substr(slash + 1);
    }
  }

  /*! Split path on '/', empty segments are ignored */
  std::vector<std::string_view>
  splitPath(std::string_view path) {
    std::vector<std::string_view> segments;
    forEachSegment(path, [&segments](std::string_view segment) { segments.push_back(segment); });
    return segments;
  }

  /*!
   * Request path segments (empty segments are ignored): views on the path, or on their decoded copies when the path
   * is percent-encoded. The first segments are kept on the stack.
   */
  class Path {
  private:
    /*! First segments */
    std::array<std::string_view, 16> _first;
    /*! Other segments */
    std::vector<std::string_view> _others;
    /*! Decoded segments (percent-encoded path) */
    std::vector<std::string> _decoded;
    /*! Number of segments */
    std::size_t _size;

  public:
    /*!
     * Split path
     *
     * \param path the percent-encoded path
     *
     * \throw HttpException \c 400 when path encoding is invalid
     */
    explicit Path(std::string_view path): _first(), _others(), _decoded(), _size(0) {
      if(path.find('%') == std::string_view::npos) {
	forEachSegment(path, [this](std::string_view segment) { push(segment); });
	return;
      }
      forEachSegment(path, [this](std::string_view segment) {
	std::optional<std::string> decoded = anch::percentDecode(segment);
	if(!decoded) {
	  throw HttpException(Status::BAD_REQUEST, "Invalid path encoding");
	}
	_decoded.push_back(std::move(*decoded));
      });
      for(const std::string& segment : _decoded) { // once every segment is decoded: vector growth moves them
	push(segment);
      }
    }

    /*! Segments are views on its own strings */
    Path(const Path&) = delete;

    std::size_t
    size() const noexcept {
      return _size;
    }

    std::string_view
    operator[](std::size_t index) const noexcept {
      return index < _first.size() ? _first[index] : _others[index - _first.size()];
    }

  private:
    void
    push(std::string_view segment) {
      if(_size < _first.size()) {
	_first[_size] = segment;
      } else {
	_others.push_back(segment);
      }
      ++_size;
    }
  };

  /*! Path parameter value captured while searching a route: values are linked on the stack, from the last one */
  struct Captured {
    /*! Value */
    std::string_view value;
    /*! Previous value, \c nullptr for the first one */
    const Captured* previous;
  };

  bool
  isParameter(std::string_view segment) noexcept {
    return segment.size() >= 2 && segment.front() == '{' && segment.back() == '}';
  }

  /*! Join methods with ", " */
  std::string
  formatMethods(const std::set<Method>& methods) {
    std::string res;
    for(Method method : methods) {
      if(!res.empty()) {
	res += ", ";
      }
      res += anch::rest::toString(method);
    }
    return res;
  }

  /*! Join values with ", " */
  std::string
  join(const std::vector<std::string>& values) {
    std::string res;
    for(const std::string& value : values) {
      if(!res.empty()) {
	res += ", ";
      }
      res += value;
    }
    return res;
  }

  /*! Check if list contains "*" */
  bool
  hasWildcard(const std::vector<std::string>& values) noexcept {
    return std::find(values.begin(), values.end(), "*") != values.end();
  }

  /*! Check if origin is allowed */
  bool
  isAllowedOrigin(const CorsOptions& options, std::string_view origin) noexcept {
    return hasWildcard(options.origins)
      || std::find(options.origins.begin(), options.origins.end(), origin) != options.origins.end();
  }

  /*! Split comma separated header names, whitespaces are trimmed and empty names are ignored */
  std::vector<std::string_view>
  splitNames(std::string_view value) {
    std::vector<std::string_view> names;
    while(!value.empty()) {
      const std::size_t comma = value.find(',');
      std::string_view name = value.substr(0, comma);
      value = (comma == std::string_view::npos) ? std::string_view() : value.substr(comma + 1);
      const std::size_t first = name.find_first_not_of(" \t");
      if(first == std::string_view::npos) {
	continue;
      }
      name = name.substr(first, name.find_last_not_of(" \t") - first + 1);
      names.push_back(name);
    }
    return names;
  }

}

// Routing tree node +
struct Api::Node {
  /*! Literal segment children */
  std::map<std::string, std::unique_ptr<Node>, std::less<>> literals;

  /*! Parameter segment child */
  std::unique_ptr<Node> parameter;

  /*! Routes ending on this node by method */
  std::map<Method, std::unique_ptr<Route>> routes;

  /*!
   * Find the route of a method: route of the first node which matches the path, literal segments before parameters
   * (depth first). The path parameters of the route are set in the request.
   *
   * \param path the path segments
   * \param depth the number of segments matched by this node
   * \param method the method
   * \param captured the path parameter values matched by this node
   * \param request the request
   *
   * \return the route, \c nullptr when no node has a route for the method
   */
  Route* find(const Path& path, std::size_t depth, Method method, const Captured* captured, Request& request) const;

  /*!
   * Get methods allowed on the nodes which match the path ( \c HEAD with \c GET , and \c OPTIONS )
   *
   * \param path the path segments
   *
   * \return the allowed methods, empty when no node matches the path
   */
  std::set<Method> allowedMethods(const Path& path) const;

  /*!
   * Add methods of the nodes which match the path ( \c HEAD with \c GET )
   *
   * \param path the path segments
   * \param depth the number of segments matched by this node
   * \param methods the methods
   */
  void collectMethods(const Path& path, std::size_t depth, std::set<Method>& methods) const;
};

Route*
Api::Node::find(const Path& path, std::size_t depth, Method method, const Captured* captured, Request& request) const {
  if(depth == path.size()) {
    auto route = routes.find(method);
    if(route == routes.end()) {
      return nullptr;
    }
    // One captured value by parameter of the pattern
    const std::vector<std::string>& names = route->second->getParameterNames();
    std::vector<std::pair<std::string, std::string>> parameters(names.size());
    for(std::size_t i = names.size() ; i > 0 ; --i, captured = captured->previous) {
      parameters[i - 1].first = names[i - 1];
      parameters[i - 1].second = captured->value;
    }
    request.setPathParameters(std::move(parameters));
    return route->second.get();
  }
  auto literal = literals.find(path[depth]);
  if(literal != literals.end()) {
    if(Route* route = literal->second->find(path, depth + 1, method, captured, request)) {
      return route;
    }
  }
  if(parameter) {
    const Captured value{path[depth], captured};
    return parameter->find(path, depth + 1, method, &value, request);
  }
  return nullptr;
}

std::set<Method>
Api::Node::allowedMethods(const Path& path) const {
  std::set<Method> methods;
  collectMethods(path, 0, methods);
  if(!methods.empty()) {
    methods.insert(Method::OPTIONS);
  }
  return methods;
}

void
Api::Node::collectMethods(const Path& path, std::size_t depth, std::set<Method>& methods) const {
  if(depth == path.size()) {
    for(const auto& [method, route] : routes) {
      methods.insert(method);
      if(method == Method::GET) {
	methods.insert(Method::HEAD);
      }
    }
    return;
  }
  auto literal = literals.find(path[depth]);
  if(literal != literals.end()) {
    literal->second->collectMethods(path, depth + 1, methods);
  }
  if(parameter) {
    parameter->collectMethods(path, depth + 1, methods);
  }
}
// Routing tree node -

// Constructors +
Api::Api(): _root(std::make_unique<Node>()), _filters(), _cors(), _security() {
  // Nothing to do
}

Api::Api(Api&& other) noexcept: _root(std::move(other._root)), _filters(std::move(other._filters)),
				 _cors(std::move(other._cors)), _security(std::move(other._security)) {
  // Nothing to do
}
// Constructors -

// Destructor +
Api::~Api() {
  // Nothing to do
}
// Destructor -

// Methods +
Api&
Api::operator=(Api&& other) noexcept {
  _root = std::move(other._root);
  _filters = std::move(other._filters);
  _cors = std::move(other._cors);
  _security = std::move(other._security);
  return *this;
}

std::vector<std::string>
Api::parsePattern(std::string_view pattern) {
  if(pattern.empty() || pattern.front() != '/') {
    throw std::invalid_argument("Invalid path pattern '" + std::string(pattern) + "': it has to start with '/'");
  }
  std::vector<std::string> names;
  for(std::string_view segment : splitPath(pattern)) {
    if(isParameter(segment)) {
      std::string name(segment.substr(1, segment.size() - 2));
      if(name.empty() || name.find_first_of("{}") != std::string::npos) {
	throw std::invalid_argument("Invalid path pattern '" + std::string(pattern) + "': invalid parameter name");
      }
      if(std::find(names.begin(), names.end(), name) != names.end()) {
	throw std::invalid_argument("Invalid path pattern '" + std::string(pattern) + "': duplicate parameter '" + name + "'");
      }
      names.push_back(std::move(name));
    } else if(segment.find_first_of("{}") != std::string_view::npos) {
      throw std::invalid_argument("Invalid path pattern '" + std::string(pattern) + "': a parameter has to be a whole segment");
    }
  }
  return names;
}

void
Api::addRoute(std::unique_ptr<Route> route) {
  const std::string description = std::string(anch::rest::toString(route->getMethod())) + ' ' + route->getPattern();
  if(route->getPathParameterCount() != route->getParameterNames().size()) {
    throw std::invalid_argument(description + ": pattern has " + std::to_string(route->getParameterNames().size())
				+ " path parameter(s), endpoint function has " + std::to_string(route->getPathParameterCount()));
  }
  Node* node = _root.get();
  for(std::string_view segment : splitPath(route->getPattern())) {
    std::unique_ptr<Node>* child = nullptr;
    if(isParameter(segment)) {
      child = &node->parameter;
    } else {
      auto iter = node->literals.find(segment);
      if(iter == node->literals.end()) {
	iter = node->literals.emplace(std::string(segment), nullptr).first;
      }
      child = &iter->second;
    }
    if(!*child) {
      *child = std::make_unique<Node>();
    }
    node = child->get();
  }
  if(node->routes.contains(route->getMethod())) {
    throw std::invalid_argument(description + ": route already exists");
  }
  node->routes.emplace(route->getMethod(), std::move(route));
}

Api&
Api::filter(Filter filter) {
  _filters.push_back(std::move(filter));
  return *this;
}

Api&
Api::cors(CorsOptions options) {
  if(options.origins.empty()) {
    throw std::invalid_argument("CORS: at least one origin is required");
  }
  if(options.credentials && hasWildcard(options.origins)) {
    throw std::invalid_argument("CORS: credentials can not be allowed for every origin ('*')");
  }
  _cors = std::move(options);
  return *this;
}

Api&
Api::security(SecurityOptions options) {
  if(options.authenticators.empty()) {
    throw std::invalid_argument("Security: at least one authenticator is required");
  }
  for(std::size_t i = 0 ; i < options.authenticators.size() ; ++i) {
    if(!options.authenticators[i]) {
      throw std::invalid_argument("Security: null authenticator");
    }
    for(std::size_t j = 0 ; j < i ; ++j) {
      if(equalsIgnoreCase(options.authenticators[i]->scheme(), options.authenticators[j]->scheme())) {
	throw std::invalid_argument("Security: two authenticators for scheme " + std::string(options.authenticators[i]->scheme()));
      }
    }
  }
  _security = std::move(options);
  return *this;
}

void
Api::validate() const {
  std::string errors;
  std::vector<const Node*> nodes{_root.get()};
  while(!nodes.empty()) {
    const Node* node = nodes.back();
    nodes.pop_back();
    for(const auto& [method, route] : node->routes) {
      std::optional<std::string> error = route->check();
      if(!error && !_security && route->getAccess() == Access::AUTHENTICATED) {
	error = "authentication is required but security is not configured (Api::security)";
      }
      for(const std::string& scheme : route->getSchemes()) {
	if(!error && _security && std::none_of(_security->authenticators.begin(), _security->authenticators.end(),
					      [&scheme](const auto& authenticator) {
						return equalsIgnoreCase(scheme, authenticator->scheme());
					      })) {
	  error = "no authenticator for scheme " + scheme;
	}
      }
      if(error) {
	errors += std::string(anch::rest::toString(method)) + ' ' + route->getPattern() + ": " + *error + '\n';
      }
    }
    for(const auto& [segment, child] : node->literals) {
      nodes.push_back(child.get());
    }
    if(node->parameter) {
      nodes.push_back(node->parameter.get());
    }
  }
  if(!errors.empty()) {
    throw std::logic_error("Invalid endpoints:\n" + errors);
  }
}

Response
Api::handle(Request& request) noexcept {
  try {
    if(_cors && request.getMethod() == Method::OPTIONS
       && request.getHeaders().has(anch::rest::header::ORIGIN)
       && request.getHeaders().has(anch::rest::header::ACCESS_CONTROL_REQUEST_METHOD)) {
      return preflight(request);
    }
    // Principal of the request for the whole call (current principal is kept without security)
    const std::optional<Principal> principal = authenticate(request);
    SecurityContext::Scope scope(_security ? (principal ? &*principal : nullptr) : SecurityContext::current());
    Response response = next(request, 0);
    addCorsHeaders(request, response);
    return response;
  } catch(const HttpException& e) {
    return error(request, e.getStatus(), e.what(), e.getHeaders());
  } catch(...) {
    return error(request, Status::INTERNAL_SERVER_ERROR, "", Headers());
  }
}

std::optional<Principal>
Api::authenticate(const Request& request) const {
  if(!_security) {
    return std::nullopt;
  }
  // First authenticator which finds credentials in the request
  for(const std::shared_ptr<const anch::rest::Authenticator>& authenticator : _security->authenticators) {
    const std::optional<std::string> credentials = authenticator->credentials(request);
    if(!credentials) {
      continue;
    }
    std::optional<Principal> principal = authenticator->authenticate(*credentials);
    if(!principal) {
      throw HttpException(Status::UNAUTHORIZED).header(anch::rest::header::WWW_AUTHENTICATE, authenticator->rejection());
    }
    return principal;
  }
  return std::nullopt; // No credentials or unknown scheme: anonymous
}

void
Api::authorize(const Route& route) const {
  const Access access = route.getAccess().value_or(_security ? _security->defaultAccess : Access::ANONYMOUS);
  if(access == Access::ANONYMOUS) {
    return;
  }
  const Principal* principal = _security ? SecurityContext::current() : nullptr;
  // Accepted schemes: challenges of these schemes only
  const std::set<std::string, std::less<>>& schemes = route.getSchemes();
  if(!schemes.empty() && _security
     && (principal == nullptr || std::none_of(schemes.begin(), schemes.end(), [principal](const std::string& scheme) {
       return equalsIgnoreCase(scheme, principal->scheme);
     }))) {
    HttpException error(Status::UNAUTHORIZED);
    for(const std::shared_ptr<const anch::rest::Authenticator>& authenticator : _security->authenticators) {
      if(std::any_of(schemes.begin(), schemes.end(), [&authenticator](const std::string& scheme) {
	return equalsIgnoreCase(scheme, authenticator->scheme());
      })) {
	error.header(anch::rest::header::WWW_AUTHENTICATE, authenticator->challenge());
      }
    }
    throw error;
  }
  if(principal == nullptr) {
    throw HttpException(Status::UNAUTHORIZED);
  }
  // Every role of one of the requirements
  const std::vector<std::set<std::string, std::less<>>>& requirements = route.getRequirements();
  if(!requirements.empty() && std::none_of(requirements.begin(), requirements.end(), [principal](const auto& roles) {
    return std::all_of(roles.begin(), roles.end(), [principal](const std::string& role) { return principal->hasRole(role); });
  })) {
    throw HttpException(Status::FORBIDDEN);
  }
}

Response
Api::error(const Request& request, Status status, const char* message, const Headers& headers) const noexcept {
  try {
    Response response(status);
    if(*message != '\0') {
      response.contentType(anch::codec::Text::mediaType()).body(message);
    }
    for(const auto& [name, value] : headers) {
      response.getHeaders().add(name, value);
    }
    if(status == Status::UNAUTHORIZED && _security && !response.getHeaders().has(anch::rest::header::WWW_AUTHENTICATE)) {
      for(const std::shared_ptr<const anch::rest::Authenticator>& authenticator : _security->authenticators) {
	response.getHeaders().add(anch::rest::header::WWW_AUTHENTICATE, authenticator->challenge());
      }
    }
    addCorsHeaders(request, response);
    return response;
  } catch(...) {
    return Response(status);
  }
}

void
Api::addCorsHeaders(const Request& request, Response& response) const {
  if(!_cors) {
    return;
  }
  if(!hasWildcard(_cors->origins)) {
    // Response depends on origin
    response.getHeaders().add(anch::rest::header::VARY, anch::rest::header::ORIGIN);
  }
  std::optional<std::string_view> origin = request.getHeaders().get(anch::rest::header::ORIGIN);
  if(!origin || !isAllowedOrigin(*_cors, *origin)) {
    return;
  }
  response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_ORIGIN, hasWildcard(_cors->origins) ? std::string_view("*") : *origin);
  if(_cors->credentials) {
    response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_CREDENTIALS, "true");
  }
  if(!_cors->exposedHeaders.empty()) {
    response.header(anch::rest::header::ACCESS_CONTROL_EXPOSE_HEADERS, join(_cors->exposedHeaders));
  }
}

Response
Api::preflight(const Request& request) const {
  Response response(Status::NO_CONTENT);
  response.header(anch::rest::header::VARY, "Origin, Access-Control-Request-Method, Access-Control-Request-Headers");
  const Response forbidden = Response(Status::FORBIDDEN).header(anch::rest::header::VARY, "Origin, Access-Control-Request-Method, Access-Control-Request-Headers");

  // Origin
  const std::string_view origin = *request.getHeaders().get(anch::rest::header::ORIGIN);
  if(!isAllowedOrigin(*_cors, origin)) {
    return forbidden;
  }

  // Method
  const std::set<Method> allowed = _root->allowedMethods(Path(request.getPath()));
  if(allowed.empty()) {
    return error(request, Status::NOT_FOUND, "", Headers());
  }
  std::optional<Method> method = anch::rest::parseMethod(*request.getHeaders().get(anch::rest::header::ACCESS_CONTROL_REQUEST_METHOD));
  if(!method || !allowed.contains(*method)) {
    return forbidden;
  }

  // Headers
  const std::string requested = request.getHeaders().format(anch::rest::header::ACCESS_CONTROL_REQUEST_HEADERS).value_or("");
  const std::vector<std::string_view> names = splitNames(requested);
  if(!hasWildcard(_cors->headers)) {
    for(std::string_view name : names) {
      auto found = std::find_if(_cors->headers.begin(), _cors->headers.end(), [name](const std::string& header) {
	return equalsIgnoreCase(header, name);
      });
      if(found == _cors->headers.end()) {
	return forbidden;
      }
    }
  }

  response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_ORIGIN, hasWildcard(_cors->origins) ? std::string_view("*") : origin);
  response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_METHODS, formatMethods(allowed));
  if(!names.empty()) {
    std::string headers;
    for(std::string_view name : names) {
      if(!headers.empty()) {
	headers += ", ";
      }
      headers += name;
    }
    response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_HEADERS, headers);
  }
  if(_cors->credentials) {
    response.header(anch::rest::header::ACCESS_CONTROL_ALLOW_CREDENTIALS, "true");
  }
  if(_cors->maxAge) {
    response.header(anch::rest::header::ACCESS_CONTROL_MAX_AGE, std::to_string(_cors->maxAge->count()));
  }
  return response;
}

Response
Api::next(Request& request, std::size_t index) {
  if(index == _filters.size()) {
    return dispatch(request);
  }
  return _filters[index](request, [this, index](Request& req) {
    return next(req, index + 1);
  });
}

Response
Api::dispatch(Request& request) {
  const Method method = request.getMethod();
  if(method == Method::OPTIONS && request.getPath() == "*") {
    return Response(Status::NO_CONTENT);
  }
  const Path path(request.getPath());
  Route* route = _root->find(path, 0, method, nullptr, request);
  const bool fallback = route == nullptr && method == Method::HEAD; // HEAD falls back to GET
  if(fallback) {
    route = _root->find(path, 0, Method::GET, nullptr, request);
  }

  // No route for method: path exists for other methods (OPTIONS without endpoint is answered with Allow) or not
  if(route == nullptr) {
    const std::set<Method> allowed = _root->allowedMethods(path);
    if(allowed.empty()) {
      return Response(Status::NOT_FOUND);
    }
    const std::string allow = formatMethods(allowed);
    if(method == Method::OPTIONS) {
      return Response(Status::NO_CONTENT).header(anch::rest::header::ALLOW, allow);
    }
    return Response(Status::METHOD_NOT_ALLOWED).header(anch::rest::header::ALLOW, allow);
  }

  authorize(*route);
  Response response = route->handle(request);
  if(fallback && response.hasBody()) {
    // HEAD has the headers of GET: body is written without being kept to give its length (as servlets do)
    if(!response.getHeaders().has(anch::rest::header::CONTENT_LENGTH)) {
      CountingBuffer counter;
      std::ostream out(&counter);
      response.writeBody(out);
      response.header(anch::rest::header::CONTENT_LENGTH, std::to_string(counter.count));
    }
    response.clearBody();
  }
  return response;
}
// Methods -
