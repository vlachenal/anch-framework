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

// Comparison of a response with the description of its endpoint (internal to anch-oas)

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "json/value.hpp"
#include "oas/validator.hpp"

#include "oas/detail/validation/document.hpp"
#include "oas/detail/validation/work.hpp"

namespace anch::oas::detail::validation {

  /*!
   * \brief Comparison of a response with the description of its endpoint
   *
   * References are followed everywhere, and the fields beside them are read first. A part of the description which is in
   * another document, which does not exist or which is malformed is ignored: it gives no difference.
   */
  class ResponseCheck {

    // Attributes +
  private:
    /*! Document */
    Document& _document;

    /*! Response */
    const anch::oas::HttpResponse& _response;

    /*! Work done */
    Work _work;

    /*! Differences already found */
    anch::oas::ResponseValidation _result;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ResponseCheck constructor
     *
     * \param document the document
     * \param response the response
     */
    ResponseCheck(Document& document, const anch::oas::HttpResponse& response);

    ResponseCheck(const ResponseCheck& other) = delete;
    ResponseCheck(ResponseCheck&& other) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Compare the response, once
     *
     * \param method the method of the request
     * \param path the path of the endpoint in the document
     *
     * \return the differences
     */
    anch::oas::ResponseValidation check(std::string_view method, std::string_view path);

  private:
    // Document +
    /*! Find a field of a part of the document, or of its references: \c nullptr when there is none, no value when the part is
     * ignored */
    std::optional<const anch::json::Value*> field(const anch::json::Value* part, std::string_view name);

    /*! Get a part of the document as an object, after its references: \c nullptr when it is ignored */
    const anch::json::Object* object(const anch::json::Value* part);

    /*! Find the operation of an endpoint, \c nullptr when there is none */
    const anch::json::Value* operation(std::string_view method, std::string_view path);

    /*! Find the description of the response by its status, \c nullptr when there is none */
    const anch::json::Value* description(const anch::json::Value& operation);
    // Document -

    // Headers +
    /*! Find a header of the response, \c nullptr when it is missing */
    const std::string_view* header(std::string_view name);

    /*! Check the required headers */
    void headers(const anch::json::Value& description);
    // Headers -

    // Body +
    /*! Check the body: media type and schema */
    void body(const anch::json::Value& operation, const anch::json::Value& description);

    /*! Find the schema of a body in OpenAPI 3.x ( \c content ), \c nullptr when there is none */
    const anch::json::Value* content(const anch::json::Value& description, std::string_view received);

    /*! Find the schema of a body in Swagger 2.0 ( \c schema and \c produces ), \c nullptr when there is none */
    const anch::json::Value* produced(const anch::json::Value& operation, const anch::json::Value& description,
				      std::string_view received);

    /*! Find the most precise media type which accepts the one of the response, no value when there is none */
    std::optional<std::size_t> mediaType(const std::vector<std::string_view>& described, std::string_view received);

    /*! Check a JSON body with its schema */
    void json(const anch::json::Value& schema);
    // Body -
    // Methods -

  };

}  // anch::oas::detail::validation
