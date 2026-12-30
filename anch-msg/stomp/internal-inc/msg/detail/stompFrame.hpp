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

#include "anch-msg-stomp-export.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Frames of the STOMP driver (internal: not installed), exported for their tests

namespace anch::msg::stomp {

  /*!
   * \brief STOMP 1.2 frame
   *
   * Headers keep their order: when a header is repeated, its first value is used (STOMP 1.2).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ANCH_MSG_STOMP_EXPORT Frame {

    /*! Command (\c SEND , \c MESSAGE , ...) */
    std::string command{};

    /*! Headers, in order */
    std::vector<std::pair<std::string, std::string>> headers{};

    /*! Body */
    std::string body{};

    /*!
     * Header value
     *
     * \param name the header name
     *
     * \return the first value of the header, if any
     */
    std::optional<std::string_view> header(std::string_view name) const;

    /*!
     * Add a header
     *
     * \param name the header name
     * \param value the header value
     *
     * \return this frame
     */
    Frame& add(std::string_view name, std::string_view value);

    /*!
     * Replace the value of a header, or add it
     *
     * \param name the header name
     * \param value the header value
     */
    void set(std::string_view name, std::string_view value);

    /*!
     * Frame encoding: headers escaped (except in \c CONNECT and \c CONNECTED frames), \c content-length set when
     * there is a body
     *
     * \return the encoded frame
     */
    std::string encode() const;

  };

  /*!
   * \brief Incremental STOMP 1.2 frames parser
   *
   * Bytes received from the network are given to \ref feed ; complete frames are read with \ref next . End of lines
   * between frames (heart-beats) are skipped. A body is delimited by \c content-length , or by a \c NUL byte without
   * it.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_MSG_STOMP_EXPORT FrameParser {

    // Attributes +
  public:
    /*! Default maximum frame size */
    static constexpr std::size_t DEFAULT_MAX_FRAME_SIZE = 64 * 1024 * 1024;

  private:
    /*! Received bytes which are not parsed yet */
    std::string _buffer;

    /*! Maximum frame size */
    std::size_t _maxFrameSize;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref FrameParser constructor
     *
     * \param maxFrameSize the maximum frame size (headers and body)
     */
    explicit FrameParser(std::size_t maxFrameSize = DEFAULT_MAX_FRAME_SIZE);
    // Constructors -

    // Methods +
  public:
    /*!
     * Add received bytes
     *
     * \param data the bytes
     */
    void feed(std::string_view data);

    /*!
     * Next complete frame
     *
     * \return the frame, or nothing when more bytes are needed
     *
     * \throw std::invalid_argument when the frame is invalid or too large
     */
    std::optional<anch::msg::stomp::Frame> next();
    // Methods -

  };

}
