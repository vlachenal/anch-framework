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

#include "anch-msg-export.hpp"

#include "msg/destination.hpp"
#include "msg/msgException.hpp"
#include "codec/codec.hpp"
#include "codec/codecs.hpp"
#include "codec/mediaType.hpp"
#include "date/dateTime.hpp"
#include "uuid.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace anch::msg {

  /*!
   * \brief Message: headers, properties and body
   *
   * A message is a value: it has no delivery state (see \ref Delivery ). Its body is stored as bytes with its content
   * type ; it is written and read with an anch-codec codec:
   * - \ref Message::of serializes a value (\c anch::codec::Side::CLIENT ) ;
   * - \ref Message::body deserializes it (\c anch::codec::Side::SERVER : the body size is checked against
   *   \c anch::codec::maxBodySize ).
   *
   * Identifier (UUID v7) and timestamp are set by \ref Session::send when they are not set.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_EXPORT Message {

    // Attributes +
  private:
    /*! Identifier (nil until sent) */
    anch::UUID _id;

    /*! Sending instant */
    anch::date::DateTime _timestamp;

    /*! Correlation identifier (identifier of the request of a reply, ...) */
    std::optional<std::string> _correlationId;

    /*! Destination of replies */
    std::optional<anch::msg::Destination> _replyTo;

    /*! Ordering key: messages with the same key are kept in order (Kafka key, ActiveMQ group, ...) */
    std::optional<std::string> _groupKey;

    /*! Body content type */
    anch::codec::MediaType _contentType;

    /*! Properties */
    std::map<std::string, std::string, std::less<>> _properties;

    /*! Body bytes */
    std::string _body;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Message default constructor: empty body, \c application/octet-stream content type
     */
    Message();

    /*!
     * \ref Message constructor
     *
     * \param body the body bytes
     * \param contentType the body content type
     */
    Message(std::string body, anch::codec::MediaType contentType);
    // Constructors -

    // Methods +
  public:
    /*!
     * Build a message from a value serialized by a codec
     *
     * \tparam C the codec
     * \tparam T the value type
     *
     * \param value the value
     *
     * \return the message, with the content type of the codec
     */
    template<typename C, typename T>
    requires anch::codec::Serializer<C, T>
    static Message of(const T& value);

    /*!
     * Read the body with a codec
     *
     * \tparam C the codec
     * \tparam T the value type
     *
     * \param value the value to fill
     *
     * \throw anch::msg::InvalidBody when the content type is not the one of the codec, or when the body is invalid or
     *        too large
     */
    template<typename C, typename T>
    requires anch::codec::Deserializer<C, T>
    void body(T& value) const;

    /*!
     * Read the body with the codec of its content type
     *
     * \tparam T the value type
     * \tparam Cs the codecs
     *
     * \param value the value to fill
     * \param codecs the codecs list
     *
     * \throw anch::msg::InvalidBody when no codec handles the content type, or when the body is invalid or too large
     */
    template<typename T, typename... Cs>
    void body(T& value, anch::codec::Codecs<Cs...> codecs) const;
    // Methods -

    // Accessors +
  public:
    /*!
     * Identifier getter
     *
     * \return the identifier (nil until sent)
     */
    const anch::UUID& getId() const noexcept;

    /*!
     * Identifier setter
     *
     * \param id the identifier
     */
    void setId(const anch::UUID& id) noexcept;

    /*!
     * Timestamp getter
     *
     * \return the sending instant
     */
    const anch::date::DateTime& getTimestamp() const noexcept;

    /*!
     * Timestamp setter
     *
     * \param timestamp the sending instant
     */
    void setTimestamp(const anch::date::DateTime& timestamp) noexcept;

    /*!
     * Correlation identifier getter
     *
     * \return the correlation identifier
     */
    const std::optional<std::string>& getCorrelationId() const noexcept;

    /*!
     * Correlation identifier setter
     *
     * \param correlationId the correlation identifier
     */
    void setCorrelationId(std::optional<std::string> correlationId);

    /*!
     * Reply destination getter
     *
     * \return the destination of replies
     */
    const std::optional<anch::msg::Destination>& getReplyTo() const noexcept;

    /*!
     * Reply destination setter
     *
     * \param replyTo the destination of replies
     */
    void setReplyTo(std::optional<anch::msg::Destination> replyTo);

    /*!
     * Ordering key getter
     *
     * \return the ordering key
     */
    const std::optional<std::string>& getGroupKey() const noexcept;

    /*!
     * Ordering key setter
     *
     * \param groupKey the ordering key
     */
    void setGroupKey(std::optional<std::string> groupKey);

    /*!
     * Content type getter
     *
     * \return the body content type
     */
    const anch::codec::MediaType& getContentType() const noexcept;

    /*!
     * Properties getter
     *
     * \return the properties
     */
    const std::map<std::string, std::string, std::less<>>& getProperties() const noexcept;

    /*!
     * Property getter
     *
     * \param name the property name
     *
     * \return the property value, if any
     */
    std::optional<std::string_view> getProperty(std::string_view name) const;

    /*!
     * Property setter
     *
     * \param name the property name
     * \param value the property value
     */
    void setProperty(std::string_view name, std::string_view value);

    /*!
     * Body getter
     *
     * \return the body bytes
     */
    const std::string& getBody() const noexcept;

    /*!
     * Body setter
     *
     * \param body the body bytes
     * \param contentType the body content type
     */
    void setBody(std::string body, anch::codec::MediaType contentType);
    // Accessors -

  };

}

#include "msg/impl/message.hpp"
