/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "codegen/naming.hpp"

#include <set>

namespace {

  /*! C++ keywords */
  const std::set<std::string, std::less<>> KEYWORDS = {
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char",
    "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval", "constexpr", "constinit",
    "const_cast", "continue", "co_await", "co_return", "co_yield", "decltype", "default", "delete", "do", "double",
    "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto", "if",
    "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator", "or",
    "or_eq", "private", "protected", "public", "register", "reinterpret_cast", "requires", "return", "short", "signed",
    "sizeof", "static", "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local", "throw",
    "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile",
    "wchar_t", "while", "xor", "xor_eq"
  };

  /*! Object-like macros which can not be used as identifiers */
  const std::set<std::string, std::less<>> MACROS = {
    "NULL", "EOF", "TRUE", "FALSE", "EDOM", "ERANGE", "EILSEQ", "errno", "stdin", "stdout", "stderr", "linux", "unix",
    "major", "minor"
  };

}

bool
anch::codegen::isAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool
anch::codegen::isDigit(char c) {
  return c >= '0' && c <= '9';
}

bool
anch::codegen::isUpper(char c) {
  return c >= 'A' && c <= 'Z';
}

bool
anch::codegen::isLower(char c) {
  return c >= 'a' && c <= 'z';
}

char
anch::codegen::toUpper(char c) {
  return isLower(c) ? static_cast<char>(c - 'a' + 'A') : c;
}

bool
anch::codegen::isKeyword(const std::string& name) {
  return KEYWORDS.contains(name);
}

bool
anch::codegen::isMacro(const std::string& name) {
  return MACROS.contains(name);
}

std::string
anch::codegen::pascal(const std::string& name) {
  std::string res;
  bool upper = true;
  for(const char c : name) {
    if(!isAlnum(c)) {
      upper = true;
      continue;
    }
    res += upper ? toUpper(c) : c;
    upper = false;
  }
  if(res.empty()) {
    res = "Model";
  } else if(isDigit(res[0])) {
    res = "M" + res;
  }
  return res;
}

std::string
anch::codegen::memberName(const std::string& name) {
  std::string res;
  for(const char c : name) {
    res += (isAlnum(c) || c == '_') ? c : '_';
  }
  if(res.empty() || isDigit(res[0])) {
    res = "_" + res;
  } else if(res.size() > 1 && res[0] == '_' && (res[1] == '_' || isUpper(res[1]))) { // reserved identifiers
    res = "m" + res;
  }
  if(isKeyword(res) || isMacro(res)) {
    res += '_';
  }
  return res;
}

std::string
anch::codegen::enumValueName(const std::string& value) {
  std::string res;
  char previous = '\0';
  for(const char c : value) {
    if(isAlnum(c)) {
      if(isUpper(c) && (isLower(previous) || isDigit(previous))) {
	res += '_';
      }
      res += toUpper(c);
      previous = c;
    } else {
      if(!res.empty() && res.back() != '_') {
	res += '_';
      }
      previous = '\0';
    }
  }
  while(!res.empty() && res.back() == '_') {
    res.pop_back();
  }
  if(res.empty()) {
    res = "EMPTY";
  } else if(isDigit(res[0])) {
    res = "_" + res;
  }
  if(isMacro(res)) {
    res += '_';
  }
  return res;
}

bool
anch::codegen::isIdentifier(const std::string& identifier) {
  if(identifier.empty() || isDigit(identifier[0]) || isKeyword(identifier)) {
    return false;
  }
  for(const char c : identifier) {
    if(!isAlnum(c) && c != '_') {
      return false;
    }
  }
  return true;
}
