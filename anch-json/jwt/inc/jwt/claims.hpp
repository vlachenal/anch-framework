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

#include "anch-json-jwt-export.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "mapping.hpp"
#include "json/json.hpp"


namespace anch::jwt {

  /*!
   * \brief JOSE header of a JWS (RFC 7515 section 4.1)
   *
   * Other header parameters are ignored, except critical ones: a token with \c crit is refused (no extension is
   * supported).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Header {
    /*! Algorithm ( \c alg ) */
    std::string algorithm = {};
    /*! Media type of the token ( \c typ , \c JWT by default when signing) */
    std::optional<std::string> type = std::nullopt;
    /*! Key identifier ( \c kid ) */
    std::optional<std::string> keyId = std::nullopt;
    /*! Content type ( \c cty ) */
    std::optional<std::string> contentType = std::nullopt;
    /*! Critical header parameters ( \c crit ) */
    std::vector<std::string> critical = {};
  };

}  // anch::jwt

/*! \ref anch::jwt::Header description */
template<>
struct anch::Mapping<anch::jwt::Header> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::jwt::Header> auto& mapper) {
    mapper
      .registerField("alg", &anch::jwt::Header::algorithm)
      .registerField("typ", &anch::jwt::Header::type)
      .registerField("kid", &anch::jwt::Header::keyId)
      .registerField("cty", &anch::jwt::Header::contentType)
      .registerField("crit", &anch::jwt::Header::critical);
  }
};

namespace anch::jwt {

  /*!
   * \brief Audience of a token ( \c aud claim): a string or an array of strings in JSON
   *
   * A single value is written as a string, several values as an array.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Audience {
    /*! Audience values */
    std::vector<std::string> values = {};
  };

}  // anch::jwt

namespace anch::jwt::detail {

  /*!
   * Options of anch-json which read and write the claims: compact, empty values are not written, unknown fields
   * (registered claims, other claims) are ignored, spaces between values are accepted
   *
   * \return the options
   */
  ANCH_JSON_JWT_EXPORT const anch::json::MappingOptions& claimsOptions() noexcept;

  /*!
   * \brief JSON mapper of \ref anch::jwt::Audience (string or array of strings)
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_JWT_EXPORT AudienceMapper: public anch::json::GenericMapper<AudienceMapper, anch::jwt::Audience> {

    // Constructors +
  public:
    /*! \ref AudienceMapper constructor */
    AudienceMapper();
    // Constructors -

    // Destructor +
  public:
    /*! \ref AudienceMapper destructor */
    ~AudienceMapper() override;
    // Destructor -

    // Methods +
  public:
    /*!
     * Write an audience: a string for one value, an array otherwise
     *
     * \param value the audience
     * \param context the writer context
     */
    void serializeValue(const anch::jwt::Audience& value, anch::json::WriterContext& context) const;

    /*!
     * Read an audience: a string or an array of strings
     *
     * \param value the audience
     * \param context the reader context
     *
     * \return \c false when the value is \c null
     *
     * \throw anch::json::MappingError invalid value
     */
    bool deserializeValue(anch::jwt::Audience& value, anch::json::ReaderContext& context) const;
    // Methods -

  };

}  // anch::jwt::detail

namespace anch::json {

  /*! JSON mapper of \ref anch::jwt::Audience */
  template<>
  class ANCH_JSON_JWT_EXPORT Factory<anch::jwt::Audience> {
  public:
    /*!
     * Mapper getter
     *
     * \return the mapper
     */
    static const auto& getInstance() {
      static anch::jwt::detail::AudienceMapper instance;
      return instance;
    }
  };

}  // anch::json

namespace anch::jwt {

  /*!
   * \brief Registered claims of a token (RFC 7519 section 4.1)
   *
   * Dates ( \c exp , \c nbf , \c iat ) are numbers of seconds since 1970-01-01T00:00:00Z (integers). Other claims of
   * the token are read in the custom claims of \ref Jwt .
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Claims {
    /*! Issuer ( \c iss ) */
    std::optional<std::string> issuer = std::nullopt;
    /*! Subject ( \c sub ) */
    std::optional<std::string> subject = std::nullopt;
    /*! Audience ( \c aud ) */
    std::optional<anch::jwt::Audience> audience = std::nullopt;
    /*! Expiration time ( \c exp ) */
    std::optional<std::int64_t> expiration = std::nullopt;
    /*! Not before time ( \c nbf ) */
    std::optional<std::int64_t> notBefore = std::nullopt;
    /*! Issued at time ( \c iat ) */
    std::optional<std::int64_t> issuedAt = std::nullopt;
    /*! Token identifier ( \c jti ) */
    std::optional<std::string> id = std::nullopt;
  };

}  // anch::jwt

/*! \ref anch::jwt::Claims description */
template<>
struct anch::Mapping<anch::jwt::Claims> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::jwt::Claims> auto& mapper) {
    mapper
      .registerField("iss", &anch::jwt::Claims::issuer)
      .registerField("sub", &anch::jwt::Claims::subject)
      .registerField("aud", &anch::jwt::Claims::audience)
      .registerField("exp", &anch::jwt::Claims::expiration)
      .registerField("nbf", &anch::jwt::Claims::notBefore)
      .registerField("iat", &anch::jwt::Claims::issuedAt)
      .registerField("jti", &anch::jwt::Claims::id);
  }
};

namespace anch::jwt {

  /*!
   * \brief No custom claim
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct Empty {
  };

}  // anch::jwt

/*! \ref anch::jwt::Empty description: no field */
template<>
struct anch::Mapping<anch::jwt::Empty> {
  /*!
   * Register fields
   *
   * \param mapper the mapper
   */
  static void
  registerObject(anch::ObjectMapper<anch::jwt::Empty> auto& mapper) {
    static_cast<void>(mapper);
  }
};

namespace anch::jwt {

  /*!
   * \brief Verified token: header, registered claims and custom claims
   *
   * \tparam T the custom claims, described by an \c anch::Mapping specialization ( \ref Empty by default): read from
   *         the same JSON object as the registered claims, unknown fields are ignored. Its field names must not be
   *         the names of the registered claims.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  template<typename T = anch::jwt::Empty>
  struct Jwt {
    /*! Header */
    anch::jwt::Header header = {};
    /*! Registered claims */
    anch::jwt::Claims claims = {};
    /*! Custom claims */
    T custom = {};
  };

}  // anch::jwt
