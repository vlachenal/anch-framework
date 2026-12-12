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

#include "detail.hpp"

namespace anch::rest::detail::multipart {

  std::string_view
  trim(std::string_view value) noexcept {
    const std::size_t first = value.find_first_not_of(OWS);
    if(first == std::string_view::npos) {
      return std::string_view();
    }
    return value.substr(first, value.find_last_not_of(OWS) - first + 1);
  }

  bool
  equalsIgnoreCase(std::string_view left, std::string_view right) noexcept {
    const anch::rest::CaseInsensitiveLess less;
    return !less(left, right) && !less(right, left);
  }

  std::string
  toLower(std::string_view value) {
    std::string res(value);
    for(char& c : res) {
      if(c >= 'A' && c <= 'Z') {
	c = static_cast<char>(c - 'A' + 'a');
      }
    }
    return res;
  }

  /*! Content-Disposition header: type and parameters (lower case names) */
  struct Disposition {
    std::string type;
    std::map<std::string, std::string, std::less<>> parameters;
  };

  /*! Parse Content-Disposition header value: type *( ";" name "=" ( token / quoted-string ) ) */
  std::optional<Disposition>
  parseDisposition(std::string_view value) {
    Disposition res;
    std::size_t pos = value.find(';');
    res.type = trim(value.substr(0, pos));
    if(res.type.empty()) {
      return std::nullopt;
    }
    while(pos != std::string_view::npos) {
      ++pos; // ';'
      while(pos < value.size() && OWS.find(value[pos]) != std::string_view::npos) {
	++pos;
      }
      if(pos == value.size()) {
	break;
      }
      const std::size_t equal = value.find('=', pos);
      if(equal == std::string_view::npos) {
	return std::nullopt;
      }
      std::string name = toLower(trim(value.substr(pos, equal - pos)));
      if(name.empty() || name.find_first_of(" \t\";") != std::string::npos) {
	return std::nullopt;
      }
      pos = equal + 1;
      while(pos < value.size() && OWS.find(value[pos]) != std::string_view::npos) {
	++pos;
      }
      std::string parameter;
      if(pos < value.size() && value[pos] == '"') {
	// Quoted string
	++pos;
	bool closed = false;
	while(pos < value.size()) {
	  char c = value[pos++];
	  if(c == '"') {
	    closed = true;
	    break;
	  }
	  // Only \" and \\ are escapes: browsers do not escape backslashes (C:\dir\file.txt is sent as is)
	  if(c == '\\' && pos < value.size() && (value[pos] == '"' || value[pos] == '\\')) {
	    c = value[pos++];
	  }
	  parameter += c;
	}
	if(!closed) {
	  return std::nullopt;
	}
	while(pos < value.size() && OWS.find(value[pos]) != std::string_view::npos) {
	  ++pos;
	}
	if(pos < value.size() && value[pos] != ';') {
	  return std::nullopt;
	}
	if(pos == value.size()) {
	  pos = std::string_view::npos;
	}
      } else {
	const std::size_t semicolon = value.find(';', pos);
	parameter = trim(value.substr(pos, semicolon == std::string_view::npos ? std::string_view::npos : semicolon - pos));
	pos = semicolon;
      }
      res.parameters.insert_or_assign(std::move(name), std::move(parameter));
    }
    return res;
  }

  /*!
   * Decode name or file name as written by browsers and by \ref escape : %22, %0D and %0A are '"', CR and LF (HTML
   * multipart/form-data encoding algorithm), other characters are kept as is
   */
  std::string
  unescape(std::string_view value) {
    std::string res;
    res.reserve(value.size());
    for(std::size_t i = 0 ; i < value.size() ; ++i) {
      if(value[i] == '%' && i + 2 < value.size()) {
	const std::string code = toLower(value.substr(i + 1, 2));
	if(code == "22" || code == "0d" || code == "0a") {
	  res += (code == "22") ? '"' : (code == "0d" ? '\r' : '\n');
	  i += 2;
	  continue;
	}
      }
      res += value[i];
    }
    return res;
  }

  /*! Decode RFC 5987 extended value (UTF-8 only) */
  std::optional<std::string>
  decodeExtended(std::string_view value) {
    const std::size_t quote = value.find('\'');
    if(quote == std::string_view::npos || !equalsIgnoreCase(value.substr(0, quote), "utf-8")) {
      return std::nullopt;
    }
    const std::size_t language = value.find('\'', quote + 1);
    if(language == std::string_view::npos) {
      return std::nullopt;
    }
    return anch::percentDecode(value.substr(language + 1));
  }

  PartHeaders
  parsePartHeaders(std::string_view headers) {
    std::optional<Disposition> disposition;
    PartHeaders res;
    while(!headers.empty()) {
      const std::size_t eol = headers.find(CRLF);
      std::string_view line = headers.substr(0, eol);
      headers = (eol == std::string_view::npos) ? std::string_view() : headers.substr(eol + CRLF.size());
      const std::size_t colon = line.find(':');
      if(colon == std::string_view::npos || colon == 0 || line.substr(0, colon).find_first_of(" \t") != std::string_view::npos) {
	throw std::invalid_argument("Invalid multipart part header '" + std::string(line) + "'");
      }
      const std::string_view name = line.substr(0, colon);
      const std::string_view value = trim(line.substr(colon + 1));
      if(equalsIgnoreCase(name, anch::rest::header::CONTENT_DISPOSITION)) {
	if(disposition) {
	  throw std::invalid_argument("Duplicate multipart Content-Disposition header");
	}
	disposition = parseDisposition(value);
	if(!disposition || !equalsIgnoreCase(disposition->type, "form-data")) {
	  throw std::invalid_argument("Invalid multipart Content-Disposition '" + std::string(value) + "'");
	}
      } else if(equalsIgnoreCase(name, anch::rest::header::CONTENT_TYPE)) {
	if(res.mediaType) {
	  throw std::invalid_argument("Duplicate multipart part Content-Type header");
	}
	res.mediaType = MediaType::parse(value);
	if(!res.mediaType) {
	  throw std::invalid_argument("Invalid multipart part Content-Type '" + std::string(value) + "'");
	}
      } else {
	res.others.add(name, value);
      }
    }
    if(!disposition) {
      throw std::invalid_argument("Missing multipart Content-Disposition header");
    }
    auto name = disposition->parameters.find("name");
    if(name == disposition->parameters.end()) {
      throw std::invalid_argument("Missing multipart part name");
    }
    res.name = unescape(name->second);
    if(auto extended = disposition->parameters.find("filename*"); extended != disposition->parameters.end()) {
      res.filename = decodeExtended(extended->second);
    }
    if(auto plain = disposition->parameters.find("filename"); !res.filename && plain != disposition->parameters.end()) {
      res.filename = unescape(plain->second);
    }
    return res;
  }

  /*! Escape name or file name as browsers do (HTML multipart/form-data encoding algorithm) */
  std::string
  escape(std::string_view value) {
    std::string res;
    res.reserve(value.size());
    for(char c : value) {
      switch(c) {
      case '"': res += "%22"; break;
      case '\r': res += "%0D"; break;
      case '\n': res += "%0A"; break;
      default: res += c;
      }
    }
    return res;
  }

  void
  checkHeader(std::string_view value) {
    if(value.find_first_of("\r\n") != std::string_view::npos) {
      throw std::invalid_argument("Multipart part header can not contain CR or LF");
    }
  }

  bool
  contains(const Form& form, std::string_view value) {
    for(const Part& part : form) {
      if(part.isInMemory() && part.content().find(value) != std::string_view::npos) {
	return true;
      }
    }
    return false;
  }

  std::string
  partHeaders(const Part& part, std::string_view delimiter) {
    static const MediaType TEXT("text", "plain");
    std::string res(delimiter);
    res += CRLF;
    res += "Content-Disposition: form-data; name=\"" + escape(part.getName()) + '"';
    if(part.isFile()) {
      res += "; filename=\"" + escape(*part.getFilename()) + '"';
    }
    res += CRLF;
    if(part.isFile() || !(part.getMediaType() == TEXT)) {
      res += "Content-Type: " + part.getMediaType().toString();
      res += CRLF;
    }
    for(const auto& [name, values] : part.getHeaders()) {
      checkHeader(name);
      for(const std::string& value : values) {
	checkHeader(value);
	res += name + ": " + value;
	res += CRLF;
      }
    }
    res += CRLF;
    return res;
  }

  void
  checkParts(const Form& form, std::string_view inner) {
    for(const Part& part : form) {
      if(part.isInMemory() && part.content().find(inner) != std::string_view::npos) {
	throw std::invalid_argument("Multipart boundary appears in part '" + part.getName() + "'");
      }
    }
  }

}
