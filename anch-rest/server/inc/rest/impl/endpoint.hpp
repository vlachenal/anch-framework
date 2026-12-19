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

#include <algorithm>
#include <exception>
#include <memory>
#include <stdexcept>

#include "rest/httpException.hpp"

namespace anch::rest::detail {

  /*!
   * Convert path parameter
   *
   * \tparam T the parameter type
   *
   * \param value the parameter value
   *
   * \return the converted value
   *
   * \throw anch::rest::HttpException \c 400 when value is invalid
   */
  template<typename T>
  T
  convertPathParameter(std::string_view value) {
    std::optional<T> res = anch::rest::ParamConverter<T>::convert(value);
    if(!res) {
      throw anch::rest::HttpException(anch::rest::Status::BAD_REQUEST, "Invalid path parameter '" + std::string(value) + "'");
    }
    return std::move(*res);
  }

}

namespace anch::rest {

  template<typename F>
  template<std::size_t... I>
  consteval bool
  Endpoint<F>::pathParametersSupported(std::index_sequence<I...>) {
    return (anch::rest::PathParameter<typename Sig::template PathArg<I>> && ...);
  }

  template<typename F>
  Endpoint<F>::Endpoint(anch::rest::Method method,
			std::string pattern,
			std::vector<std::string> parameterNames,
			F function):
    anch::rest::Route(method, std::move(pattern), std::move(parameterNames)),
    _function(std::move(function)),
    _produced(),
    _serializers(),
    _consumed(),
    _deserializers(),
    _status() {
    // Nothing to do
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::status(anch::rest::Status status) {
    static_assert(Sig::SERIALIZED || std::is_void_v<typename Sig::Result>,
		  "status() needs an endpoint which returns a value or void (anch::rest::Response sets its status)");
    _status = status;
    return *this;
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::anonymous() {
    _access = anch::rest::Access::ANONYMOUS;
    _requirements.clear();
    _schemes.clear();
    return *this;
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::authenticated() {
    _access = anch::rest::Access::AUTHENTICATED;
    _requirements.clear();
    return *this;
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::roles(std::set<std::string, std::less<>> roles) {
    if(roles.empty()) {
      throw std::invalid_argument("Route " + _pattern + ": at least one role is required");
    }
    _access = anch::rest::Access::AUTHENTICATED;
    _requirements.clear();
    for(const std::string& role : roles) {
      _requirements.push_back({role});
    }
    return *this;
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::requirements(std::vector<std::set<std::string, std::less<>>> requirements) {
    if(requirements.empty() || std::ranges::any_of(requirements, [](const auto& roles) { return roles.empty(); })) {
      throw std::invalid_argument("Route " + _pattern + ": empty role requirement");
    }
    _access = anch::rest::Access::AUTHENTICATED;
    _requirements = std::move(requirements);
    return *this;
  }

  template<typename F>
  Endpoint<F>&
  Endpoint<F>::schemes(std::set<std::string, std::less<>> schemes) {
    if(schemes.empty()) {
      throw std::invalid_argument("Route " + _pattern + ": at least one scheme is required");
    }
    _access = anch::rest::Access::AUTHENTICATED;
    _schemes = std::move(schemes);
    return *this;
  }

  template<typename F>
  template<typename C>
  Endpoint<F>&
  Endpoint<F>::produces() {
    static_assert(Sig::SERIALIZED, "produces() needs an endpoint which returns a value (not void nor anch::rest::Response)");
    static_assert(anch::codec::Serializer<C, Value>, "Codec can not serialize endpoint result");
    _produced.push_back(anch::codec::detail::codecMediaType(C::mediaType()));
    Writer writer{
      .mediaType = nullptr,
      .contentType = std::string(),
      .contentTypeOf = [](const Value& value) {
	return anch::codec::contentTypeOf<C>(value);
      },
      .write = [](const Value& value, std::ostream& out, const anch::codec::MediaType& contentType) {
	anch::codec::serialize<C>(value, out, contentType, anch::codec::Side::SERVER);
      }
    };
    if constexpr (!anch::codec::ValueContentType<C, Value>) {
      // Same content type for every result: formatted once
      writer.mediaType = &anch::codec::detail::codecMediaType<C>();
      writer.contentType = writer.mediaType->toString();
    }
    _serializers.push_back(std::move(writer));
    return *this;
  }

  template<typename F>
  template<typename C>
  Endpoint<F>&
  Endpoint<F>::consumes() {
    static_assert(Sig::HAS_BODY, "consumes() needs an endpoint with an anch::rest::Body<T> argument");
    static_assert(anch::codec::Deserializer<C, BodyType>, "Codec can not deserialize endpoint body");
    _consumed.push_back(anch::codec::detail::codecMediaType(C::mediaType()));
    _deserializers.emplace_back([](BodyType& value, std::istream& input, const anch::codec::MediaType& contentType) {
      anch::codec::deserialize<C>(value, input, contentType, anch::codec::Side::SERVER);
    });
    return *this;
  }

  template<typename F>
  anch::rest::Response
  Endpoint<F>::handle(anch::rest::Request& request) {
    // Negotiate response media type before endpoint execution
    std::size_t produced = 0;
    if constexpr (Sig::SERIALIZED) {
      std::optional<std::size_t> selected = anch::codec::negotiate(request.getAccept(), _produced);
      if(!selected) {
	throw anch::rest::HttpException(anch::rest::Status::NOT_ACCEPTABLE);
      }
      produced = *selected;
    }
    auto sequence = std::make_index_sequence<Sig::PATH_COUNT>();
    if constexpr (std::is_void_v<typename Sig::Result>) {
      invoke(request, sequence);
      return anch::rest::Response(_status.value_or(anch::rest::Status::NO_CONTENT));
    } else if constexpr (!Sig::SERIALIZED) {
      return invoke(request, sequence);
    } else if constexpr (Sig::OPTIONAL) {
      typename Sig::Result result = invoke(request, sequence);
      if(!result) {
	return anch::rest::Response(anch::rest::Status::NOT_FOUND);
      }
      return serialize(std::move(*result), produced);
    } else {
      return serialize(invoke(request, sequence), produced);
    }
  }

  template<typename F>
  template<std::size_t... I>
  typename Endpoint<F>::Sig::Result
  Endpoint<F>::invoke(anch::rest::Request& request, std::index_sequence<I...>) {
    [[maybe_unused]] const std::vector<std::pair<std::string, std::string>>& parameters = request.getPathParameters();
    if constexpr (Sig::PATH_COUNT > 0) {
      if(parameters.size() != Sig::PATH_COUNT) {
	throw std::logic_error("Route " + _pattern + ": request path parameters are not set");
      }
    }
    // Braced initialization: path parameters are converted in order
    std::tuple<typename Sig::template PathArg<I>...> values{
      anch::rest::detail::convertPathParameter<typename Sig::template PathArg<I>>(parameters[I].second)...
    };
    auto prefix = [&request]() {
      static_cast<void>(request); // used by some instantiations only
      if constexpr (Sig::HAS_REQUEST) {
	return std::forward_as_tuple(request);
      } else {
	return std::tuple<>();
      }
    }();
    if constexpr (Sig::HAS_BODY) {
      return std::apply(_function, std::tuple_cat(prefix, std::move(values), std::make_tuple(readBody(request))));
    } else if constexpr (Sig::RAW_BODY) {
      std::istringstream empty;
      std::istream& body = request.hasBody() ? request.getBody() : empty;
      return std::apply(_function, std::tuple_cat(prefix, std::move(values), std::forward_as_tuple(body)));
    } else {
      return std::apply(_function, std::tuple_cat(prefix, std::move(values)));
    }
  }

  template<typename F>
  anch::rest::Body<typename Endpoint<F>::BodyType>
  Endpoint<F>::readBody(anch::rest::Request& request) {
    std::optional<anch::codec::MediaType> contentType = request.getContentType();
    if(!contentType) {
      throw anch::rest::HttpException(anch::rest::Status::UNSUPPORTED_MEDIA_TYPE);
    }
    for(std::size_t i = 0 ; i < _consumed.size() ; ++i) {
      if(_consumed[i].getType() != contentType->getType() || _consumed[i].getSubtype() != contentType->getSubtype()) {
	continue;
      }
      if(!request.hasBody()) {
	throw anch::rest::HttpException(anch::rest::Status::BAD_REQUEST, "Missing request body");
      }
      BodyType value{};
      try {
	_deserializers[i](value, request.getBody(), *contentType);
      } catch(const anch::codec::ContentTooLarge& e) {
	throw anch::rest::HttpException(anch::rest::Status::CONTENT_TOO_LARGE, e.what());
      } catch(const std::exception& e) {
	throw anch::rest::HttpException(anch::rest::Status::BAD_REQUEST, e.what());
      }
      return anch::rest::Body<BodyType>(std::move(value));
    }
    throw anch::rest::HttpException(anch::rest::Status::UNSUPPORTED_MEDIA_TYPE);
  }

  template<typename F>
  anch::rest::Response
  Endpoint<F>::serialize(Value value, std::size_t index) const {
    const Writer& writer = _serializers[index];
    anch::rest::Response response(_status.value_or(anch::rest::Status::OK));
    // Content type is computed before writing (headers are sent before the body is streamed): the same for every result
    // of most codecs (formatted once)
    std::shared_ptr<const anch::codec::MediaType> valueType;
    if(writer.mediaType != nullptr) {
      response.contentType(writer.contentType);
    } else {
      valueType = std::make_shared<const anch::codec::MediaType>(writer.contentTypeOf(value));
      response.contentType(valueType->toString());
    }
    const anch::codec::MediaType* contentType = valueType ? valueType.get() : writer.mediaType;
    // Body writer has to be copyable: it owns the value when the value can be copied, shares it otherwise (valueType
    // owns the content type when it depends on the value)
    if constexpr (std::is_copy_constructible_v<Value>) {
      response.stream([value = std::move(value), valueType, contentType, write = writer.write](std::ostream& out) {
	write(value, out, *contentType);
      });
    } else {
      auto shared = std::make_shared<const Value>(std::move(value));
      response.stream([shared, valueType, contentType, write = writer.write](std::ostream& out) {
	write(*shared, out, *contentType);
      });
    }
    return response;
  }

  template<typename F>
  std::size_t
  Endpoint<F>::getPathParameterCount() const noexcept {
    return Sig::PATH_COUNT;
  }

  template<typename F>
  std::optional<std::string>
  Endpoint<F>::check() const {
    if(Sig::SERIALIZED && _produced.empty()) {
      return std::string("no produced media type (produces<Codec>())");
    }
    if(Sig::HAS_BODY && _consumed.empty()) {
      return std::string("no consumed media type (consumes<Codec>())");
    }
    return std::nullopt;
  }

}
