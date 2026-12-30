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

#include "rest/multipart/detail.hpp"

using anch::codec::MediaType;
using anch::codec::Side;
using anch::rest::Form;
using anch::rest::FormLimits;
using anch::rest::Multipart;
using anch::rest::Part;

namespace anch::rest::detail::multipart {

  /*! Check boundary (RFC 2046: 1 to 70 characters, not ending with space) */
  std::string_view
  checkBoundary(const MediaType& contentType) {
    std::optional<std::string_view> boundary = contentType.getParameter("boundary");
    if(!boundary || boundary->empty()) {
      throw std::invalid_argument("Missing multipart boundary");
    }
    if(boundary->size() > 70 || boundary->back() == ' ' || boundary->find_first_of("\r\n") != std::string_view::npos) {
      throw std::invalid_argument("Invalid multipart boundary");
    }
    return *boundary;
  }

}

using anch::rest::detail::multipart::BodyBuffer;
using anch::rest::detail::multipart::BodyInput;
using anch::rest::detail::multipart::CRLF;
using anch::rest::detail::multipart::OWS;
using anch::rest::detail::multipart::PartContent;
using anch::rest::detail::multipart::PartHeaders;
using anch::rest::detail::multipart::Reader;
using anch::rest::detail::multipart::checkBoundary;
using anch::rest::detail::multipart::checkParts;
using anch::rest::detail::multipart::contains;
using anch::rest::detail::multipart::parsePartHeaders;
using anch::rest::detail::multipart::partHeaders;

std::string
Multipart::randomBoundary() {
  static constexpr std::string_view CHARS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  thread_local std::mt19937_64 generator(std::random_device{}());
  std::uniform_int_distribution<std::size_t> distribution(0, CHARS.size() - 1);
  std::string res = "anch-";
  for(int i = 0 ; i < 32 ; ++i) {
    res += CHARS[distribution(generator)];
  }
  return res;
}

std::string_view
Multipart::mediaType() noexcept {
  return anch::codec::media::MULTIPART_FORM_DATA;
}

FormLimits&
Multipart::limits(Side side) {
  static FormLimits server{16 * 1024 * 1024, 1000, 16 * 1024 * 1024, 16 * 1024, 1024 * 1024, {}};
  static FormLimits client{16 * 1024 * 1024, 1000, 16 * 1024 * 1024, 16 * 1024, 1024 * 1024, {}};
  return (side == Side::SERVER) ? server : client;
}

MediaType
Multipart::contentType(const Form& form) {
  std::string boundary = randomBoundary();
  while(contains(form, boundary)) {
    boundary = randomBoundary();
  }
  MediaType res("multipart", "form-data");
  res.setParameter("boundary", boundary);
  return res;
}

void
Multipart::serialize(const Form& form, std::ostream& out, const MediaType& contentType, Side) {
  const std::string delimiter = "--" + std::string(checkBoundary(contentType));
  checkParts(form, std::string(CRLF) + delimiter);
  for(const Part& part : form) {
    out << partHeaders(part, delimiter);
    if(part.isInMemory()) {
      out << part.content();
    } else if(part.size() != 0) {
      std::unique_ptr<std::istream> input = part.open();
      out << input->rdbuf();
    }
    out << CRLF;
  }
  out << delimiter << "--" << CRLF;
}

anch::rest::BodyStream
Multipart::stream(const Form& form, const MediaType& contentType, Side) {
  const std::string delimiter = "--" + std::string(checkBoundary(contentType));
  checkParts(form, std::string(CRLF) + delimiter);
  auto body = std::make_unique<BodyBuffer>(form, delimiter);
  const std::uint64_t size = body->size();
  return anch::rest::BodyStream{std::make_unique<BodyInput>(std::move(body)), size};
}

void
Multipart::deserialize(Form& form, std::istream& input, const MediaType& contentType, Side side) {
  const FormLimits& limits = Multipart::limits(side);
  const std::string delimiter = "--" + std::string(checkBoundary(contentType));
  const std::string inner = std::string(CRLF) + delimiter;
  Reader reader(input, limits.maxSize);

  // First delimiter: at body start or after preamble (ignored)
  reader.fill(delimiter.size());
  if(!reader.view().starts_with(delimiter)) {
    while(true) {
      const std::size_t found = reader.view().find(inner);
      if(found != std::string_view::npos) {
	reader.consume(found + CRLF.size());
	break;
      }
      if(reader.view().size() >= inner.size()) {
	reader.consume(reader.view().size() - inner.size() + 1);
      }
      if(!reader.more()) {
	throw std::invalid_argument("Missing multipart delimiter");
      }
    }
  }
  while(true) {
    reader.consume(delimiter.size());
    reader.fill(2);
    if(reader.view().starts_with("--")) {
      return; // close delimiter, epilogue is ignored
    }
    while(reader.fill(1) && OWS.find(reader.view().front()) != std::string_view::npos) {
      reader.consume(1); // transport padding
    }
    if(!reader.fill(1)) {
      throw std::invalid_argument("Missing multipart close delimiter");
    }
    reader.fill(CRLF.size());
    if(!reader.view().starts_with(CRLF)) {
      throw std::invalid_argument("Invalid multipart delimiter line");
    }
    reader.consume(CRLF.size());
    if(form.size() == limits.maxParts) {
      throw anch::codec::ContentTooLarge("Multipart body has more than " + std::to_string(limits.maxParts) + " parts");
    }

    // Headers: lines until an empty line
    std::string headers;
    reader.fill(CRLF.size());
    if(reader.view().starts_with(CRLF)) {
      reader.consume(CRLF.size());
    } else {
      while(true) {
	const std::size_t found = reader.view().find("\r\n\r\n");
	const std::size_t size = (found == std::string_view::npos) ? reader.view().size() : found + CRLF.size();
	if(size > limits.maxHeadersSize) {
	  throw anch::codec::ContentTooLarge("Multipart part headers are larger than " + std::to_string(limits.maxHeadersSize) + " bytes");
	}
	if(found != std::string_view::npos) {
	  headers = reader.view().substr(0, size);
	  reader.consume(found + 2 * CRLF.size());
	  break;
	}
	if(!reader.more()) {
	  throw std::invalid_argument("Unterminated multipart part headers");
	}
      }
    }
    PartHeaders parsed = parsePartHeaders(headers);

    // Content: until next delimiter (the end of the available data can be the start of a delimiter)
    PartContent content(limits);
    while(true) {
      const std::size_t found = reader.view().find(inner);
      if(found != std::string_view::npos) {
	content.write(reader.view().substr(0, found));
	reader.consume(found + CRLF.size());
	break;
      }
      if(reader.view().size() >= inner.size()) {
	const std::size_t size = reader.view().size() - inner.size() + 1;
	content.write(reader.view().substr(0, size));
	reader.consume(size);
      }
      if(!reader.more()) {
	content.write(reader.view()); // size limit before missing delimiter error
	throw std::invalid_argument("Missing multipart close delimiter");
      }
    }
    form.add(content.toPart(std::move(parsed)));
  }
}
