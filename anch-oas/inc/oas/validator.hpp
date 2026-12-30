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

#include "anch-oas-export.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json/value.hpp"
#include "val/context.hpp"
#include "val/strings.hpp"

namespace anch::oas::detail::validation {

  class Document;

}  // anch::oas::detail::validation

namespace anch::oas {

  /*!
   * \brief Direction in which a value is sent: some fields are only sent in the other one
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  enum class Direction : uint8_t {
    /*! Unknown: all the \c required fields are expected */
    UNKNOWN,

    /*! Request: a \c required field can be absent when it is \c readOnly */
    REQUEST,

    /*! Response: a \c required field can be absent when it is \c writeOnly */
    RESPONSE
  };

  /*!
   * \brief Limits and formats of a \ref anch::oas::Validator
   *
   * Descriptions and values can come from anywhere: when a limit is reached, the validation stops there and its result is
   * not complete ( \ref anch::oas::Validation::complete ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT ValidatorOptions {
    /*! Checks of the strings by the name of their \c format ; the other formats are not checked. By default
     * ( \c std::nullopt ): the formats of anch-val ( \c anch::val::registerFormat ). */
    std::optional<std::map<std::string, anch::val::FormatValidator, std::less<>>> formats = {};

    /*! Maximum number of violations (at least \c 1 ): the validation ends when it is reached, the result is complete. It is
     * also the maximum number of missing headers of a response. */
    std::size_t max_violations = 20;

    /*! Maximum number of schemas inside one another: a schema can refer to itself. Each one needs up to 1.5 KB of stack. It
     * is also the maximum number of arrays and objects inside one another in the body of a response. */
    std::size_t max_depth = 512;

    /*! Maximum number of schemas applied: choices ( \c anyOf , ...) which refer to themselves multiply them */
    std::size_t max_schemas = 5'000'000;

    /*! Maximum duration. The clock is read from time to time: a short validation ends even after it. */
    std::chrono::milliseconds max_duration = std::chrono::seconds(5);

    /*! Maximum memory used by the compiled patterns, in bytes: the least recently used ones are compiled again when they
     * are needed (each validation also keeps its 16 last ones) */
    std::size_t max_patterns_memory = 16 * 1024 * 1024;

    /*! Maximum size of the JSON body of a response, in bytes. A larger one is not read, and the result is not complete: a
     * hostile body needs up to 40 times its size in memory, and \ref max_duration does not stop its reading. */
    std::size_t max_body_size = 16 * 1024 * 1024;
  };

  /*!
   * \brief Part of a value which is refused by a schema
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT Violation {
    /*! Path of the refused value ( \c path.pointer() : JSON Pointer). For a missing field, path of its object. */
    anch::val::Path path;

    /*! Keyword of the schema which refuses the value: \c type , \c required , ... \c false for the schema \c false . */
    std::string keyword;

    /*! Explanation (1,000 characters at most) */
    std::string message;
  };

  /*!
   * \brief Result of a validation
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT Validation {
    /*! Violations, in the order of the value ; empty when it is accepted. All of them are certain, even if the result is not
     * complete. There are also no more of them after 1 MB of paths. */
    std::vector<anch::oas::Violation> violations = {};

    /*! \c false when a part of the value has not been checked: pattern which is not supported, or limit reached */
    bool complete = true;
  };

  /*!
   * \brief HTTP response to compare with its description
   *
   * Its texts are not copied: they have to exist until the end of the comparison.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT HttpResponse {
    /*! Status ; \c 0 when nothing has been received (connection refused, ...): only the endpoint is searched */
    int status = 0;

    /*! Names (whatever their case is) and values of the headers */
    std::vector<std::pair<std::string_view, std::string_view>> headers = {};

    /*! Body, once decompressed ( \c Content-Encoding ) ; empty when there is none */
    std::string_view body = {};
  };

  /*!
   * \brief Difference between a response and its description
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT Difference {

    /*!
     * Kinds of differences
     */
    enum class Kind : uint8_t {
      /*! The endpoint is not described */
      ENDPOINT,

      /*! The status is not described */
      STATUS,

      /*! A required header is missing */
      HEADER,

      /*! The media type is not described, or it is missing */
      MEDIA_TYPE,

      /*! The response has a body, and the description has none */
      BODY,

      /*! The body is not a JSON document */
      JSON,

      /*! A part of the body is refused by its schema */
      SCHEMA
    };

    /*! Kind */
    Kind kind;

    /*! Explanation (1,000 characters at most) */
    std::string message;

    /*! \c HEADER : name of the header. \c MEDIA_TYPE : media type of the response without its parameters, empty when it has
     * none ; U+FFFD replaces the bytes which are not ASCII. They are cut after 200 characters. */
    std::string name = {};

    /*! \c STATUS : statuses of the description ( \c 200 , \c 2XX , \c default ). \c MEDIA_TYPE : its media types. They are in
     * the order of the document, 100 at most ; the ones of more than 200 characters are cut. */
    std::vector<std::string> described = {};

    /*! \c SCHEMA : path of the refused value ( \ref anch::oas::Violation::path ) */
    anch::val::Path path = {};

    /*! \c SCHEMA : keyword of the schema which refuses it ( \ref anch::oas::Violation::keyword ) */
    std::string keyword = {};
  };

  /*!
   * \brief Result of the comparison of a response with its description
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  struct ANCH_OAS_EXPORT ResponseValidation {
    /*! Status of the description which has been used, as it is written: the one of the response ( \c 200 ), its range
     * ( \c 2XX ) or \c default ; no value when there is none */
    std::optional<std::string> status = {};

    /*! Differences: the headers, then the body ; empty when the response is the described one. All of them are certain, even
     * if the result is not complete. */
    std::vector<anch::oas::Difference> differences = {};

    /*! \c false when a part of the response has not been checked: see \ref anch::oas::Validation::complete */
    bool complete = true;
  };

  /*!
   * \brief Validator of JSON values and of HTTP responses against an API description: OpenAPI 3.0 and 3.1, Swagger 2.0
   *
   * The description is read at run time and no code is generated. The schemas are read directly in the document, whose
   * version is not used: the keywords of all the versions are applied, even beside \c $ref (see
   * \ref oas_validation_sec "the list of the keywords").
   *
   * \snippet{trimleft} anch-oas/examples/validator.cpp validate
   *
   * Descriptions are often imperfect: a malformed keyword, an unknown type or format, a reference to another document or
   * which does not exist are ignored. The validation raises no exception for them, nor when a limit is reached.\n
   * \n
   * A validator can be used by several threads. Copies share the same document and the same compiled patterns.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_OAS_EXPORT Validator {

    // Attributes +
  private:
    /*! Document, with its references and its compiled patterns */
    std::shared_ptr<anch::oas::detail::validation::Document> _document;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Validator constructor
     *
     * \param document the document which contains the schemas and the values of their references
     * \param options the limits and the formats
     */
    explicit Validator(anch::json::Value document, anch::oas::ValidatorOptions options = {});
    // Constructors -

    // Accessors +
  public:
    /*!
     * Document getter: \c document().resolve("/components/schemas/Pet") is a schema of OpenAPI 3.x
     *
     * \return the document (it is not moved as long as this validator or one of its copies exists)
     */
    const anch::json::Value& document() const noexcept;
    // Accessors -

    // Methods +
  public:
    /*!
     * Validate a value
     *
     * \param schema the schema: a part of the document, or another one whose references are searched in the document
     * \param value the value
     * \param direction the direction in which the value is sent
     *
     * \return the violations
     */
    anch::oas::Validation validate(const anch::json::Value& schema, const anch::json::Value& value,
				   anch::oas::Direction direction = anch::oas::Direction::UNKNOWN) const;

    /*!
     * A schema is not given by its name or by its reference, which would be read as a JSON string: see \ref document
     */
    anch::oas::Validation validate(std::string_view schema, const anch::json::Value& value,
				   anch::oas::Direction direction = anch::oas::Direction::UNKNOWN) const = delete;

    /*!
     * Compare a response with the description of its endpoint: status, required headers, media type, and schema of a JSON
     * body (see \ref oas_validation_response_sec "the rules")
     *
     * \snippet{trimleft} anch-oas/examples/validator.cpp response
     *
     * \param method the method of the request ( \c GET )
     * \param path the path of the endpoint, as it is written in the document ( \c /pets/{id} )
     * \param response the response
     *
     * \return the differences
     */
    anch::oas::ResponseValidation validateResponse(std::string_view method, std::string_view path,
						   const anch::oas::HttpResponse& response) const;
    // Methods -

  };

}  // anch::oas
