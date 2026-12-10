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
#include "xsd/modelGenerator.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iomanip>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "xsd/generator.hpp"

using anch::xsd::GeneratorError;
using anch::xsd::QName;
using anch::xsd::SchemaSet;
using anch::xsd::TypeRef;
using anch::xsd::WhiteSpace;

anch::xsd::GeneratorError::GeneratorError(const std::string& message): std::runtime_error(message) {
  // Nothing to do
}

namespace {

  // C++ names +
  /*! C++ keywords */
  const std::set<std::string> KEYWORDS = {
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
  const std::set<std::string> MACROS = {
    "NULL", "EOF", "TRUE", "FALSE", "EDOM", "ERANGE", "EILSEQ", "errno", "stdin", "stdout", "stderr", "linux", "unix",
    "major", "minor"
  };

  bool
  isAlnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
  }

  bool
  isDigit(char c) {
    return c >= '0' && c <= '9';
  }

  bool
  isUpper(char c) {
    return c >= 'A' && c <= 'Z';
  }

  bool
  isLower(char c) {
    return c >= 'a' && c <= 'z';
  }

  char
  toUpper(char c) {
    return isLower(c) ? static_cast<char>(c - 'a' + 'A') : c;
  }

  /*! Type name: words capitalized ( \c pet-store -> \c PetStore ) */
  std::string
  pascal(const std::string& name) {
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

  /*! Member name: invalid characters replaced by \c _ , keywords and macros get a \c _ suffix */
  std::string
  memberName(const std::string& name) {
    std::string res;
    for(const char c : name) {
      res += (isAlnum(c) || c == '_') ? c : '_';
    }
    if(res.empty() || isDigit(res[0])) {
      res = "_" + res;
    } else if(res.size() > 1 && res[0] == '_' && (res[1] == '_' || isUpper(res[1]))) { // reserved identifiers
      res = "m" + res;
    }
    if(KEYWORDS.contains(res) || MACROS.contains(res)) {
      res += '_';
    }
    return res;
  }

  /*! Enumeration value name: upper case words separated by \c _ */
  std::string
  enumValueName(const std::string& value) {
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
    if(MACROS.contains(res)) {
      res += '_';
    }
    return res;
  }

  /*! C++ string literal */
  std::string
  literal(const std::string& value) {
    std::ostringstream oss;
    oss << '"';
    char previous = '\0';
    for(const char c : value) {
      switch(c) {
      case '"':
	oss << "\\\"";
	break;
      case '\\':
	oss << "\\\\";
	break;
      case '\n':
	oss << "\\n";
	break;
      case '\r':
	oss << "\\r";
	break;
      case '\t':
	oss << "\\t";
	break;
      case '?': // ?? could start a trigraph (-Wtrigraphs)
	oss << (previous == '?' ? "\\?" : "?");
	break;
      default:
	if(static_cast<unsigned char>(c) < 0x20) {
	  oss << '\\' << std::oct << std::setw(3) << std::setfill('0') << static_cast<int>(c) << std::dec;
	} else {
	  oss << c;
	}
      }
      previous = c;
    }
    oss << '"';
    return oss.str();
  }

  /*! Text which can be written in a comment (no comment end nor trigraph) */
  std::string
  commentSafe(std::string text) {
    std::size_t pos = 0;
    while((pos = text.find("*/", pos)) != std::string::npos) {
      text.replace(pos, 2, "* /");
    }
    pos = 0;
    while((pos = text.find("??", pos)) != std::string::npos) {
      text.replace(pos, 2, "? ?");
    }
    return text;
  }

  /*! Write a Doxygen comment (nothing when the text is empty) */
  void
  writeDoc(std::ostream& out, const std::string& indent, const std::string& text) {
    if(text.empty()) {
      return;
    }
    out << indent << "/*!\n";
    std::istringstream lines(commentSafe(text));
    std::string line;
    while(std::getline(lines, line)) {
      while(!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
	line.pop_back();
      }
      const std::size_t start = std::min(line.find_first_not_of(" \t"), line.size());
      line.erase(0, start);
      out << indent << " *" << (line.empty() ? "" : " ") << line << '\n';
    }
    out << indent << " */\n";
  }

  std::string
  join(const std::vector<std::string>& values, std::string_view separator) {
    std::string res;
    for(const std::string& value : values) {
      if(!res.empty()) {
	res += separator;
      }
      res += value;
    }
    return res;
  }

  /*! XML Schema value without white spaces around */
  std::string
  trim(const std::string& value) {
    const std::size_t start = value.find_first_not_of(" \t\r\n");
    if(start == std::string::npos) {
      return {};
    }
    return value.substr(start, value.find_last_not_of(" \t\r\n") + 1 - start);
  }
  // C++ names -

  // Model +
  /*! Scalar category */
  enum class Category {
    STRING,  // strings: lengths, patterns, enumerations
    TEXT,    // other strings (durations, binaries, ...): no length nor pattern
    BOOLEAN,
    INTEGER,
    FLOAT,
    DATE,    // anch::date types
    UUID
  };

  /*! Scalar type */
  struct Scalar {
    std::string cpp;
    Category category = Category::STRING;
    bool collapse = false;
    std::string enumeration; // name of the enum class
    std::vector<std::string> constraints;
    std::vector<std::string> lost; // what is not generated exactly (warnings)
  };

  /*! Field shape */
  enum class Shape {
    VALUE,
    OPTIONAL,
    POINTER,
    VECTOR,
    MAP
  };

  /*! Field kind */
  enum class Kind {
    ELEMENT,
    ATTRIBUTE,
    TEXT
  };

  /*! Field */
  struct Field {
    std::string xml;
    std::string member;
    std::string description;
    Kind kind = Kind::ELEMENT;
    std::string uri;
    std::string cpp;
    std::string model; // generated structure of the value
    Shape shape = Shape::VALUE;
    bool itemOptional = false;
    bool required = false;
    bool collapse = false;
    std::string wrapper;
    std::vector<std::string> constraints;
    std::vector<std::string> itemConstraints;
    std::string initializer;
    std::optional<Scalar> scalar; // scalar value type
  };

  /*! Structure */
  struct Model {
    std::string name;
    std::string description;
    std::string target; // namespace of its qualified elements
    std::vector<Field> fields;
    std::vector<std::string> skipped;
    std::set<std::string> contexts; // namespaces of the elements of this type
    std::optional<std::pair<std::string, std::string>> element; // root element: name and namespace
    bool building = false;
  };

  /*! Enumeration */
  struct Enumeration {
    std::string name;
    std::string description;
    std::vector<std::pair<std::string, std::string>> values; // value, identifier
  };

  /*! Unsupported construct: field not generated */
  struct Unsupported {
    std::string reason;
  };

  /*! Built-in type */
  struct Builtin {
    std::string_view name;
    std::string_view cpp;
    Category category;
    bool collapse;
    std::string_view min = {};
    std::string_view max = {};
  };

  const Builtin BUILTINS[] = {
    {"anySimpleType", "std::string", Category::STRING, false},
    {"string", "std::string", Category::STRING, false},
    {"normalizedString", "std::string", Category::STRING, false},
    {"token", "std::string", Category::STRING, true},
    {"language", "std::string", Category::STRING, true},
    {"NMTOKEN", "std::string", Category::STRING, true},
    {"Name", "std::string", Category::STRING, true},
    {"NCName", "std::string", Category::STRING, true},
    {"ID", "std::string", Category::STRING, true},
    {"IDREF", "std::string", Category::STRING, true},
    {"ENTITY", "std::string", Category::STRING, true},
    {"anyURI", "std::string", Category::STRING, true},
    {"QName", "std::string", Category::TEXT, true},
    {"NOTATION", "std::string", Category::TEXT, true},
    {"duration", "std::string", Category::TEXT, true},
    {"gYearMonth", "std::string", Category::TEXT, true},
    {"gYear", "std::string", Category::TEXT, true},
    {"gMonthDay", "std::string", Category::TEXT, true},
    {"gDay", "std::string", Category::TEXT, true},
    {"gMonth", "std::string", Category::TEXT, true},
    {"hexBinary", "std::string", Category::TEXT, true},
    {"base64Binary", "std::string", Category::TEXT, true},
    {"boolean", "bool", Category::BOOLEAN, true},
    {"float", "float", Category::FLOAT, true},
    {"double", "double", Category::FLOAT, true},
    {"decimal", "double", Category::FLOAT, true},
    {"integer", "int64_t", Category::INTEGER, true},
    {"long", "int64_t", Category::INTEGER, true},
    {"int", "int32_t", Category::INTEGER, true},
    {"short", "int16_t", Category::INTEGER, true},
    {"byte", "int8_t", Category::INTEGER, true},
    {"nonPositiveInteger", "int64_t", Category::INTEGER, true, {}, "0"},
    {"negativeInteger", "int64_t", Category::INTEGER, true, {}, "-1"},
    {"nonNegativeInteger", "uint64_t", Category::INTEGER, true},
    {"positiveInteger", "uint64_t", Category::INTEGER, true, "1", {}},
    {"unsignedLong", "uint64_t", Category::INTEGER, true},
    {"unsignedInt", "uint32_t", Category::INTEGER, true},
    {"unsignedShort", "uint16_t", Category::INTEGER, true},
    {"unsignedByte", "uint8_t", Category::INTEGER, true},
    {"dateTime", "anch::date::DateTime", Category::DATE, true},
    {"date", "anch::date::Date", Category::DATE, true},
    {"time", "anch::date::OffsetTime", Category::DATE, true}
  };

  const Builtin*
  builtin(std::string_view name) {
    for(const Builtin& type : BUILTINS) {
      if(type.name == name) {
	return &type;
      }
    }
    return nullptr;
  }

  /*! Integer literal of a C++ integer type (std::nullopt when the value is not an integer of the type) */
  std::optional<std::string>
  integerLiteral(const std::string& text, const std::string& cpp) {
    std::string value = trim(text);
    if(!value.empty() && value.front() == '+') {
      value.erase(0, 1);
    }
    const bool negative = !value.empty() && value.front() == '-';
    std::string digits = negative ? value.substr(1) : value;
    if(const std::size_t dot = digits.find('.') ; dot != std::string::npos) { // decimal value of an integer: 1.0
      if(digits.find_first_not_of('0', dot + 1) != std::string::npos) {
	return std::nullopt;
      }
      digits.erase(dot);
    }
    digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size() - (digits.empty() ? 0 : 1)));
    if(digits.empty() || !std::all_of(digits.begin(), digits.end(), isDigit)) {
      return std::nullopt;
    }
    const std::string number = (negative && digits != "0") ? "-" + digits : digits;
    const char* end = number.data() + number.size();
    if(cpp.starts_with("uint")) {
      uint64_t parsed = 0;
      if(negative && digits != "0") {
	return std::nullopt;
      }
      if(std::from_chars(number.data(), end, parsed).ec != std::errc()) {
	return std::nullopt;
      }
      const uint64_t max = (cpp == "uint8_t") ? UINT8_MAX : (cpp == "uint16_t") ? UINT16_MAX
	: (cpp == "uint32_t") ? UINT32_MAX : UINT64_MAX;
      if(parsed > max) {
	return std::nullopt;
      }
      return number + (parsed > static_cast<uint64_t>(INT64_MAX) ? "u" : "");
    }
    int64_t parsed = 0;
    if(std::from_chars(number.data(), end, parsed).ec != std::errc()) {
      return std::nullopt;
    }
    const int64_t min = (cpp == "int8_t") ? INT8_MIN : (cpp == "int16_t") ? INT16_MIN
      : (cpp == "int32_t") ? INT32_MIN : INT64_MIN;
    const int64_t max = (cpp == "int8_t") ? INT8_MAX : (cpp == "int16_t") ? INT16_MAX
      : (cpp == "int32_t") ? INT32_MAX : INT64_MAX;
    if(parsed < min || parsed > max) {
      return std::nullopt;
    }
    if(parsed == INT64_MIN) {
      return "(-9223372036854775807 - 1)";
    }
    return number;
  }

  /*! Floating point literal (std::nullopt for infinites, NaN and invalid values) */
  std::optional<std::string>
  floatLiteral(const std::string& text) {
    std::string value = trim(text);
    if(!value.empty() && value.front() == '+') {
      value.erase(0, 1);
    }
    const bool negative = !value.empty() && value.front() == '-';
    if(negative) {
      value.erase(0, 1);
    }
    if(!value.empty() && value.front() == '.') {
      value.insert(0, "0");
    }
    if(value.empty() || !isDigit(value.front())) {
      return std::nullopt;
    }
    double parsed = 0;
    const char* end = value.data() + value.size();
    const std::from_chars_result res = std::from_chars(value.data(), end, parsed);
    if(res.ec != std::errc() || res.ptr != end || !std::isfinite(parsed)) {
      return std::nullopt;
    }
    return std::format("{}", negative ? -parsed : parsed);
  }
  // Model -

  // Generator +
  class Generator {
  private:
    const SchemaSet& _schemas;
    const anch::xsd::ModelOptions& _options;
    std::vector<std::string> _warnings;
    std::map<std::string, Model> _models;
    std::vector<std::string> _modelOrder; // creation order
    std::vector<Enumeration> _enums;
    std::set<std::string> _names; // types names
    std::map<QName, std::string> _namedModels;
    std::map<QName, std::string> _globalModels;
    std::map<QName, std::string> _namedEnums;
    std::map<const anch::xsd::SimpleType*, std::string> _anonymousEnums;
    std::map<QName, std::string> _reserved; // names of the named complex types
    std::vector<QName> _simpleGlobals; // global elements of simple types
    std::set<QName> _references; // referenced global elements
    bool _date = false;
    bool _time = false;
    bool _offsetTime = false;
    bool _day = false;
    bool _uuid = false;

  public:
    Generator(const SchemaSet& schemas, const anch::xsd::ModelOptions& options): _schemas(schemas), _options(options) {
      // Nothing to do
    }

    anch::xsd::GeneratedModels
    generate() {
      for(const auto& [uri, schema] : _schemas.schemas()) { // named types keep their name
	for(const anch::xsd::ComplexType& type : schema.complexTypes) {
	  _reserved.emplace(QName{uri, type.name}, uniqueName(pascal(type.name)));
	}
      }
      for(const auto& [uri, schema] : _schemas.schemas()) {
	for(const anch::xsd::Element& element : schema.elements) {
	  global(QName{uri, element.name});
	}
	for(const anch::xsd::ComplexType& type : schema.complexTypes) {
	  named(QName{uri, type.name});
	}
	for(const anch::xsd::SimpleType& type : schema.simpleTypes) {
	  try {
	    resolveSimple(TypeRef{QName{uri, type.name}, {}, {}}, pascal(type.name));
	  } catch(const Unsupported& unsupported) {
	    unsupportedWarning("simpleType " + type.name, unsupported.reason);
	  }
	}
      }
      for(auto& [name, model] : _models) {
	if(!model.element) { // named type without global element: anch::xsd::generate names it by its element
	  for(const auto& [qname, modelName] : _namedModels) {
	    if(modelName == name) {
	      model.element = std::make_pair(qname.local, qname.uri);
	      model.contexts.insert(qname.uri);
	    }
	  }
	}
      }
      for(const QName& name : _simpleGlobals) {
	if(!_references.contains(name)) {
	  warn("element " + name.local, "global element of a simple type: not generated (root elements are objects)");
	}
      }
      const std::vector<std::string> order = sort();
      for(auto& [name, model] : _models) { // members named as types
	for(Field& field : model.fields) {
	  while(_names.contains(field.member)) {
	    field.member += '_';
	  }
	}
      }
      anch::xsd::GeneratedModels res;
      std::ostringstream header;
      writeHeader(header, order);
      res.header = header.str();
      std::ostringstream source;
      writeBanner(source);
      source << "#include \"" << _options.name << ".hpp\"\n";
      res.source = source.str();
      res.warnings = std::move(_warnings);
      return res;
    }

  private:
    // Errors +
    void
    unsupportedWarning(const std::string& path, const std::string& reason) {
      if(_options.strict) {
	throw GeneratorError(path + ": " + reason);
      }
      _warnings.push_back(path + ": " + reason);
    }

    void
    warn(const std::string& path, const std::string& reason) {
      _warnings.push_back(path + ": " + reason);
    }
    // Errors -

    std::string
    uniqueName(const std::string& base) {
      std::string name = base;
      for(std::size_t index = 2 ; _names.contains(name) || KEYWORDS.contains(name) || MACROS.contains(name) ; ++index) {
	name = base + std::to_string(index);
      }
      _names.insert(name);
      return name;
    }

    // Simple types +
    /*! Simple type and its restrictions, from the most derived */
    struct Chain {
      std::vector<std::pair<QName, const anch::xsd::SimpleType*>> steps;
      const Builtin* builtin = nullptr;
      bool list = false;
    };

    Chain
    chainOf(const TypeRef& ref) {
      Chain chain;
      TypeRef current = ref;
      for(std::size_t depth = 0 ; ; ++depth) {
	if(depth > 64) {
	  throw GeneratorError("simple type " + ref.name.local + " derives from itself");
	}
	if(current.simple) {
	  chain.steps.emplace_back(QName{}, current.simple.get());
	  chain.list = chain.list || current.simple->list;
	  TypeRef base = current.simple->base;
	  current = base;
	  continue;
	}
	if(current.complex) {
	  throw Unsupported{"complex type used as a simple type"};
	}
	if(current.name.empty()) {
	  chain.builtin = builtin("anySimpleType");
	  return chain;
	}
	if(current.name.uri == anch::xsd::XS_URI) {
	  if(current.name.local == "anyType") {
	    throw Unsupported{"xs:anyType is not supported"};
	  }
	  chain.builtin = builtin(current.name.local);
	  if(chain.builtin == nullptr) {
	    if(current.name.local == "NMTOKENS" || current.name.local == "IDREFS" || current.name.local == "ENTITIES") {
	      chain.list = true;
	      chain.builtin = builtin("token");
	      return chain;
	    }
	    throw Unsupported{"built-in type xs:" + current.name.local + " is not supported"};
	  }
	  return chain;
	}
	const anch::xsd::SimpleType* type = _schemas.simpleType(current.name);
	if(type == nullptr) {
	  throw GeneratorError("simple type {" + current.name.uri + "}" + current.name.local + " is not found");
	}
	chain.steps.emplace_back(current.name, type);
	chain.list = chain.list || type->list;
	TypeRef base = type->base;
	current = base;
      }
    }

    /*!
     * Resolve a simple type
     *
     * \param ref the type
     * \param hint the name of its enumeration when it is anonymous
     */
    Scalar
    resolveSimple(const TypeRef& ref, const std::string& hint) {
      const Chain chain = chainOf(ref);
      const Builtin& base = *chain.builtin;
      Scalar res;
      res.cpp = std::string(base.cpp);
      res.category = base.category;
      res.collapse = base.collapse;
      if(chain.list) {
	if(_options.strict) {
	  throw Unsupported{"list type (anch-xml has no list values)"};
	}
	res.cpp = "std::string";
	res.category = Category::TEXT;
	res.lost.push_back("list type is a std::string: its items are not checked");
	return res;
      }
      if(base.name == "decimal") {
	if(_options.strict) {
	  throw Unsupported{"xs:decimal is not represented exactly (double)"};
	}
	res.lost.push_back("xs:decimal is a double: its precision is not kept");
      }
      // White spaces: most derived facet
      for(const auto& [name, step] : chain.steps) {
	if(step->facets.whiteSpace) {
	  res.collapse = *step->facets.whiteSpace == WhiteSpace::COLLAPSE;
	  break;
	}
      }
      // Patterns: dates and UUID patterns of anch::xsd::generate
      std::set<std::string> known;
      if(base.category == Category::DATE) {
	const std::string date(anch::xsd::detail::DATE_PATTERN);
	const std::string time(anch::xsd::detail::TIME_PATTERN);
	const std::string offset(anch::xsd::detail::OFFSET_PATTERN);
	known = {date + "T" + time + offset, date, time + offset};
	if(base.name == "time" && hasPattern(chain, time)) {
	  res.cpp = "anch::date::Time";
	  known.insert(time);
	}
	if(!_options.date) {
	  res.cpp = "std::string";
	  res.category = Category::TEXT;
	} else {
	  _date = _date || res.cpp == "anch::date::DateTime";
	  _day = _day || res.cpp == "anch::date::Date";
	  _time = _time || res.cpp == "anch::date::Time";
	  _offsetTime = _offsetTime || res.cpp == "anch::date::OffsetTime";
	}
      } else if(base.category == Category::STRING && _options.uuid
		&& hasPattern(chain, std::string(anch::xsd::detail::UUID_PATTERN))) {
	res.cpp = "anch::UUID";
	res.category = Category::UUID;
	res.collapse = false;
	known.insert(std::string(anch::xsd::detail::UUID_PATTERN));
	_uuid = true;
      }
      // Enumeration: most derived one
      if(res.category == Category::STRING) {
	for(const auto& [name, step] : chain.steps) {
	  if(!step->facets.enumeration.empty()) {
	    res.enumeration = enumeration(name, *step, name.empty() ? hint : pascal(name.local));
	    res.cpp = res.enumeration;
	    res.collapse = false;
	    break;
	  }
	}
      }
      // Built-in bounds
      if(_options.constraints && !base.min.empty()) {
	res.constraints.push_back("anch::val::minimum<" + res.cpp + ">(" + std::string(base.min) + ")");
      }
      if(_options.constraints && !base.max.empty()) {
	res.constraints.push_back("anch::val::maximum<" + res.cpp + ">(" + std::string(base.max) + ")");
      }
      // Facets, from the base type
      for(auto iter = chain.steps.rbegin() ; iter != chain.steps.rend() ; ++iter) {
	facets(res, iter->second->facets, known);
      }
      if(!_options.constraints) {
	res.constraints.clear();
	res.lost.clear();
      }
      return res;
    }

    static bool
    hasPattern(const Chain& chain, const std::string& pattern) {
      return std::any_of(chain.steps.begin(), chain.steps.end(), [&pattern](const auto& step) {
	return step.second->facets.patterns.size() == 1 && step.second->facets.patterns.front() == pattern;
      });
    }

    std::string
    enumeration(const QName& name, const anch::xsd::SimpleType& type, const std::string& hint) {
      if(!name.empty()) {
	auto iter = _namedEnums.find(name);
	if(iter != _namedEnums.end()) {
	  return iter->second;
	}
      } else if(auto iter = _anonymousEnums.find(&type) ; iter != _anonymousEnums.end()) {
	return iter->second;
      }
      Enumeration res;
      res.name = uniqueName(hint);
      res.description = type.documentation;
      std::set<std::string> identifiers;
      std::set<std::string> values;
      for(const std::string& value : type.facets.enumeration) {
	if(!values.insert(value).second) {
	  continue;
	}
	std::string identifier = enumValueName(value);
	const std::string base = identifier;
	for(std::size_t index = 2 ; identifiers.contains(identifier) ; ++index) {
	  identifier = base + "_" + std::to_string(index);
	}
	identifiers.insert(identifier);
	res.values.emplace_back(value, identifier);
      }
      if(!name.empty()) {
	_namedEnums.emplace(name, res.name);
      } else {
	_anonymousEnums.emplace(&type, res.name);
      }
      _enums.push_back(std::move(res));
      return _enums.back().name;
    }

    void
    facets(Scalar& res, const anch::xsd::Facets& facets, const std::set<std::string>& known) {
      const bool string = res.category == Category::STRING && res.enumeration.empty();
      const bool number = res.category == Category::INTEGER || res.category == Category::FLOAT;
      // Lengths
      const auto length = [&res, string](const std::optional<std::size_t>& value, std::string_view name) {
	if(!value) {
	  return;
	}
	if(string) {
	  res.constraints.push_back("anch::val::" + std::string(name) + "(" + std::to_string(*value) + ")");
	} else if(res.enumeration.empty()) {
	  res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated");
	}
      };
      length(facets.length, "length");
      length(facets.minLength, "minLength");
      length(facets.maxLength, "maxLength");
      // Patterns (OR of a step)
      std::vector<std::string> patterns;
      for(const std::string& pattern : facets.patterns) {
	if(!known.contains(pattern)) {
	  patterns.push_back(pattern);
	}
      }
      if(!patterns.empty()) {
	if(string) {
	  std::string pattern = patterns.front();
	  if(patterns.size() > 1) {
	    pattern.clear();
	    for(const std::string& item : patterns) {
	      pattern += (pattern.empty() ? "(" : "|(") + item + ")";
	    }
	  }
	  res.constraints.push_back("anch::val::xsdPattern(" + literal(pattern) + ")");
	} else if(res.enumeration.empty()) {
	  res.lost.push_back("pattern '" + join(patterns, "' or '") + "' is not generated");
	}
      }
      // Enumeration of numbers (strings are enum classes)
      if(!facets.enumeration.empty() && res.enumeration.empty()) {
	std::vector<std::string> values;
	bool valid = number;
	for(const std::string& value : facets.enumeration) {
	  const std::optional<std::string> text = (res.category == Category::INTEGER) ? integerLiteral(value, res.cpp)
	    : (res.category == Category::FLOAT ? floatLiteral(value) : std::nullopt);
	  valid = valid && text.has_value();
	  values.push_back(text.value_or(""));
	}
	if(valid) {
	  res.constraints.push_back("anch::val::allowed<" + res.cpp + ">({" + join(values, ", ") + "})");
	} else {
	  res.lost.push_back("enumeration is not generated");
	}
      }
      // Bounds
      const auto bound = [&res, number](const std::optional<std::string>& value, std::string_view facet,
					std::string_view constraint) {
	if(!value) {
	  return;
	}
	std::optional<std::string> text;
	if(res.category == Category::INTEGER) {
	  text = integerLiteral(*value, res.cpp);
	} else if(res.category == Category::FLOAT) {
	  text = floatLiteral(*value);
	}
	if(!number || !text) {
	  res.lost.push_back(std::string(facet) + " " + *value + " is not generated");
	  return;
	}
	const std::string type = (res.category == Category::FLOAT) ? "double" : res.cpp;
	res.constraints.push_back("anch::val::" + std::string(constraint) + "<" + type + ">(" + *text + ")");
      };
      bound(facets.minInclusive, "minInclusive", "minimum");
      bound(facets.minExclusive, "minExclusive", "exclusiveMinimum");
      bound(facets.maxInclusive, "maxInclusive", "maximum");
      bound(facets.maxExclusive, "maxExclusive", "exclusiveMaximum");
      // Digits: not on floating point numbers (xs:double has no digits facets, anch::xsd::generate would write them
      // as annotations and the models of its schemas would not have them)
      const auto digits = [&res](const std::optional<std::size_t>& value, std::string_view name) {
	if(!value) {
	  return;
	}
	if(res.category == Category::INTEGER) {
	  res.constraints.push_back("anch::val::" + std::string(name) + "(" + std::to_string(*value) + ")");
	} else if(res.category == Category::FLOAT) {
	  res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated (floating point number)");
	} else {
	  res.lost.push_back(std::string(name) + " " + std::to_string(*value) + " is not generated");
	}
      };
      digits(facets.totalDigits, "totalDigits");
      digits(facets.fractionDigits, "fractionDigits");
    }

    /*! Initializer of a scalar member from a default value (std::nullopt when it can not be written) */
    std::optional<std::string>
    initializer(const Scalar& scalar, const std::string& value) {
      switch(scalar.category) {
      case Category::STRING:
	if(!scalar.enumeration.empty()) {
	  const std::string text = trim(value);
	  for(const Enumeration& enumeration : _enums) {
	    if(enumeration.name != scalar.enumeration) {
	      continue;
	    }
	    for(const auto& [allowed, identifier] : enumeration.values) {
	      if(allowed == text) {
		return " = " + scalar.enumeration + "::" + identifier;
	      }
	    }
	  }
	  return std::nullopt;
	}
	return " = " + literal(scalar.collapse ? trim(value) : value);
      case Category::TEXT:
	return " = " + literal(trim(value));
      case Category::BOOLEAN: {
	const std::string text = trim(value);
	if(text == "true" || text == "1") {
	  return std::string(" = true");
	}
	if(text == "false" || text == "0") {
	  return std::string(" = false");
	}
	return std::nullopt;
      }
      case Category::INTEGER: {
	const std::optional<std::string> text = integerLiteral(value, scalar.cpp);
	return text ? std::optional<std::string>(" = " + *text) : std::nullopt;
      }
      case Category::FLOAT: {
	std::optional<std::string> text = floatLiteral(value);
	if(text && text->find_first_of(".e") == std::string::npos) {
	  *text += ".0";
	}
	if(text && scalar.cpp == "float") {
	  *text += "f";
	}
	return text ? std::optional<std::string>(" = " + *text) : std::nullopt;
      }
      default:
	return std::nullopt;
      }
    }
    // Simple types -

    // Complex types +
    /*! Structure of a global element */
    void
    global(const QName& name) {
      const anch::xsd::Element& element = *_schemas.element(name);
      const std::string path = "element " + name.local;
      try {
	const std::optional<std::string> model = modelOf(element.type, name.uri, pascal(name.local), path, &name);
	if(!model) {
	  resolveSimple(element.type, pascal(name.local)); // checked, enumerations of its references
	  _simpleGlobals.push_back(name);
	  return;
	}
	Model& res = _models.at(*model);
	res.contexts.insert(name.uri);
	if(!res.element) {
	  res.element = std::make_pair(name.local, name.uri);
	} else {
	  warn(path, "type of the global element '" + res.element->first + "': anch::xml::Element<" + res.name
	       + "> is not generated for this one");
	}
      } catch(const Unsupported& unsupported) {
	unsupportedWarning(path, unsupported.reason);
      }
    }

    /*! Structure of a named complex type */
    std::string
    named(const QName& name) {
      auto iter = _namedModels.find(name);
      if(iter != _namedModels.end()) {
	return iter->second;
      }
      const anch::xsd::ComplexType* type = _schemas.complexType(name);
      if(type == nullptr) {
	throw GeneratorError("complex type {" + name.uri + "}" + name.local + " is not found");
      }
      const std::string model = _reserved.at(name);
      _namedModels.emplace(name, model);
      build(model, *type, name.uri, "complexType " + name.local);
      return model;
    }

    /*!
     * Structure of a type when it is a complex type
     *
     * \param ref the type
     * \param uri the namespace of the schema where it is used
     * \param hint the name of an anonymous type
     * \param path the path
     * \param global the global element (its anonymous type is shared by its references)
     *
     * \return the structure name, \c std::nullopt for a simple type
     */
    std::optional<std::string>
    modelOf(const TypeRef& ref, const std::string& uri, const std::string& hint, const std::string& path,
	    const QName* global = nullptr) {
      if(ref.complex) {
	if(global != nullptr) {
	  auto iter = _globalModels.find(*global);
	  if(iter != _globalModels.end()) {
	    return iter->second;
	  }
	}
	const std::string model = uniqueName(hint);
	if(global != nullptr) {
	  _globalModels.emplace(*global, model);
	}
	build(model, *ref.complex, uri, path);
	return model;
      }
      if(ref.simple) {
	return std::nullopt;
      }
      if(ref.name.empty() || (ref.name.uri == anch::xsd::XS_URI && ref.name.local == "anyType")) {
	throw Unsupported{"element without type (xs:anyType) is not supported"};
      }
      if(_schemas.complexType(ref.name) != nullptr) {
	return named(ref.name);
      }
      return std::nullopt;
    }

    void
    build(const std::string& name, const anch::xsd::ComplexType& type, const std::string& uri,
	  const std::string& path) {
      Model& model = _models[name];
      model.name = name;
      model.description = type.documentation;
      model.target = uri;
      model.building = true;
      _modelOrder.push_back(name);
      std::vector<Field> fields;
      std::vector<std::string> skipped;
      std::set<std::string> members;
      const auto add = [&fields, &members](Field field) {
	const std::string base = field.member;
	for(std::size_t index = 2 ; members.contains(field.member) ; ++index) {
	  field.member = base + std::to_string(index);
	}
	members.insert(field.member);
	fields.push_back(std::move(field));
      };
      if(type.simpleContent) {
	// Simple content: base attributes and text +
	const anch::xsd::ComplexType* base = _schemas.complexType(type.base);
	if(base != nullptr) {
	  if(!base->simpleContent) {
	    throw GeneratorError(path + ": simple content extension of a type without simple content");
	  }
	  const std::string baseModel = named(type.base);
	  if(_models.at(baseModel).building) {
	    throw GeneratorError(path + ": complex type derives from itself");
	  }
	  for(const Field& field : _models.at(baseModel).fields) {
	    add(field);
	  }
	} else {
	  try {
	    const Scalar scalar = resolveSimple(TypeRef{type.base, {}, {}}, name + "Value");
	    Field text;
	    text.xml = "value";
	    text.member = "value";
	    text.kind = Kind::TEXT;
	    scalarField(text, scalar, path + "/text()");
	    add(std::move(text));
	  } catch(const Unsupported& unsupported) {
	    unsupportedWarning(path + "/text()", unsupported.reason);
	    skipped.push_back("text(): " + unsupported.reason);
	  }
	}
	// Simple content: base attributes and text -
      } else if(!type.base.empty() && !(type.base.uri == anch::xsd::XS_URI && type.base.local == "anyType")) {
	// Extension: base fields copied +
	const std::string baseModel = named(type.base);
	if(_models.at(baseModel).building) {
	  throw GeneratorError(path + ": complex type derives from itself");
	}
	if(_schemas.complexType(type.base)->simpleContent) {
	  throw GeneratorError(path + ": complex content extension of a simple content type");
	}
	for(const Field& field : _models.at(baseModel).fields) {
	  add(field);
	}
	// Extension: base fields copied -
      }
      for(const anch::xsd::Element& element : type.sequence) {
	const std::string local = element.ref.empty() ? element.name : element.ref.local;
	try {
	  add(this->element(element, uri, name, path + "/" + local));
	} catch(const Unsupported& unsupported) {
	  unsupportedWarning(path + "/" + local, unsupported.reason);
	  skipped.push_back(local + ": " + unsupported.reason);
	}
      }
      for(const anch::xsd::Attribute& attribute : type.attributes) {
	const std::string local = attribute.ref.empty() ? attribute.name : attribute.ref.local;
	try {
	  add(this->attribute(attribute, uri, name, path + "/@" + local));
	} catch(const Unsupported& unsupported) {
	  unsupportedWarning(path + "/@" + local, unsupported.reason);
	  skipped.push_back("@" + local + ": " + unsupported.reason);
	}
      }
      Model& res = _models.at(name);
      res.fields = std::move(fields);
      res.skipped = std::move(skipped);
      res.building = false;
    }

    /*! Scalar value of a field */
    void
    scalarField(Field& field, const Scalar& scalar, const std::string& path) {
      field.cpp = scalar.cpp;
      field.scalar = scalar;
      field.collapse = scalar.collapse && scalar.cpp == "std::string";
      field.itemConstraints = scalar.constraints;
      for(const std::string& lost : scalar.lost) {
	warn(path, lost);
      }
      if(scalar.category == Category::BOOLEAN || scalar.category == Category::INTEGER
	 || scalar.category == Category::FLOAT || !scalar.enumeration.empty()) {
	field.initializer = "{}";
      }
    }

    Field
    attribute(const anch::xsd::Attribute& attribute, const std::string& uri, const std::string& owner,
	      const std::string& path) {
      Field field;
      field.kind = Kind::ATTRIBUTE;
      const anch::xsd::Attribute* declaration = &attribute;
      std::string typeUri = uri;
      if(!attribute.ref.empty()) {
	declaration = _schemas.attribute(attribute.ref);
	if(declaration == nullptr) {
	  throw GeneratorError(path + ": attribute {" + attribute.ref.uri + "}" + attribute.ref.local + " is not found");
	}
	field.xml = attribute.ref.local;
	field.uri = attribute.ref.uri;
	typeUri = attribute.ref.uri;
      } else {
	field.xml = attribute.name;
	field.uri = attribute.qualified ? uri : std::string();
      }
      field.member = memberName(field.xml);
      field.description = declaration->documentation.empty() ? attribute.documentation : declaration->documentation;
      const Scalar scalar = resolveSimple(declaration->type, owner + pascal(field.xml));
      scalarField(field, scalar, path);
      field.required = attribute.required;
      const std::optional<std::string> defaultValue = attribute.defaultValue ? attribute.defaultValue
	: declaration->defaultValue;
      if(!field.required && !defaultValue) {
	field.shape = Shape::OPTIONAL;
	field.initializer.clear();
      } else if(defaultValue) {
	const std::optional<std::string> init = initializer(scalar, *defaultValue);
	if(init) {
	  field.initializer = *init;
	} else {
	  warn(path, "default value '" + *defaultValue + "' is not generated");
	}
      }
      if(attribute.fixed || declaration->fixed) {
	warn(path, "fixed value is not checked");
      }
      return field;
    }

    /*! Map: entry elements (minOccurs 0) with a key ( xs:string ) and a value, in the namespace of the map */
    const anch::xsd::Element*
    mapValue(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri) {
      if(!element.type.complex || element.maxOccurs != 1 || element.nillable) {
	return nullptr;
      }
      const anch::xsd::ComplexType& map = *element.type.complex;
      if(map.simpleContent || !map.base.empty() || !map.attributes.empty() || map.sequence.size() != 1) {
	return nullptr;
      }
      const anch::xsd::Element& entry = map.sequence.front();
      const std::string entryUri = entry.qualified ? uri : std::string();
      if(!entry.ref.empty() || entry.name != "entry" || entryUri != elementUri || entry.maxOccurs == 1
	 || entry.nillable || !entry.type.complex) {
	return nullptr;
      }
      const anch::xsd::ComplexType& content = *entry.type.complex;
      if(content.simpleContent || !content.base.empty() || !content.attributes.empty() || content.sequence.size() != 2) {
	return nullptr;
      }
      const anch::xsd::Element& key = content.sequence[0];
      const anch::xsd::Element& value = content.sequence[1];
      const QName string{std::string(anch::xsd::XS_URI), "string"};
      for(const anch::xsd::Element* item : {&key, &value}) {
	if(!item->ref.empty() || (item->qualified ? uri : std::string()) != elementUri || item->minOccurs != 1
	   || item->maxOccurs != 1) {
	  return nullptr;
	}
      }
      if(key.name != "key" || value.name != "value" || key.nillable || !(key.type.name == string)) {
	return nullptr;
      }
      return &value;
    }

    /*! Wrapped collection: one repeated element, in the namespace of the wrapper */
    const anch::xsd::Element*
    wrappedItem(const anch::xsd::Element& element, const std::string& uri, const std::string& elementUri) {
      if(!element.type.complex || element.maxOccurs != 1 || element.nillable) {
	return nullptr;
      }
      const anch::xsd::ComplexType& wrapper = *element.type.complex;
      if(wrapper.simpleContent || !wrapper.base.empty() || !wrapper.attributes.empty() || wrapper.sequence.size() != 1) {
	return nullptr;
      }
      const anch::xsd::Element& item = wrapper.sequence.front();
      if(!item.ref.empty() || (item.qualified ? uri : std::string()) != elementUri || item.maxOccurs == 1) {
	return nullptr;
      }
      return &item;
    }

    /*! Value of an element: structure or scalar */
    void
    value(Field& field, const anch::xsd::Element& declaration, const std::string& uri, const std::string& hint,
	  const std::string& path, const QName* global) {
      const std::optional<std::string> model = modelOf(declaration.type, uri, hint, path, global);
      if(model) {
	field.cpp = *model;
	field.model = *model;
	_models.at(*model).contexts.insert(field.uri);
	return;
      }
      scalarField(field, resolveSimple(declaration.type, hint), path);
    }

    Field
    element(const anch::xsd::Element& particle, const std::string& uri, const std::string& owner,
	    const std::string& path) {
      Field field;
      const anch::xsd::Element* declaration = &particle;
      std::string declarationUri = uri;
      std::optional<QName> global;
      if(!particle.ref.empty()) {
	declaration = _schemas.element(particle.ref);
	if(declaration == nullptr) {
	  throw GeneratorError(path + ": element {" + particle.ref.uri + "}" + particle.ref.local + " is not found");
	}
	field.xml = particle.ref.local;
	field.uri = particle.ref.uri;
	declarationUri = particle.ref.uri;
	global = particle.ref;
	_references.insert(particle.ref);
      } else {
	field.xml = particle.name;
	field.uri = particle.qualified ? uri : std::string();
      }
      field.member = memberName(field.xml);
      field.description = declaration->documentation.empty() ? particle.documentation : declaration->documentation;
      const std::size_t minOccurs = particle.minOccurs;
      const std::optional<std::size_t> maxOccurs = particle.maxOccurs;
      const std::string hint = global ? pascal(global->local) : owner + pascal(field.xml);
      if(maxOccurs != 1) {
	// Repeated element +
	field.shape = Shape::VECTOR;
	field.itemOptional = declaration->nillable;
	value(field, *declaration, declarationUri, hint, path, global ? &*global : nullptr);
	field.initializer.clear();
	field.collapse = false; // as anch::xsd::generate: collections items are strings
	field.required = minOccurs > 0;
	if(_options.constraints && minOccurs > 1) {
	  field.constraints.push_back("anch::val::minItems(" + std::to_string(minOccurs) + ")");
	}
	if(_options.constraints && maxOccurs) {
	  field.constraints.push_back("anch::val::maxItems(" + std::to_string(*maxOccurs) + ")");
	}
	if(declaration->defaultValue || declaration->fixed) {
	  warn(path, "default and fixed values of repeated elements are not generated");
	}
	return field;
	// Repeated element -
      }
      field.required = minOccurs > 0;
      if(!global) {
	if(const anch::xsd::Element* mapped = mapValue(*declaration, uri, field.uri) ; mapped != nullptr) {
	  // Map +
	  const anch::xsd::Element& entry = declaration->type.complex->sequence.front();
	  field.shape = Shape::MAP;
	  field.itemOptional = mapped->nillable;
	  value(field, *mapped, uri, hint + "Value", path + "/entry/value", nullptr);
	  field.initializer.clear();
	  field.collapse = false;
	  if(_options.constraints && entry.minOccurs > 0) {
	    field.constraints.push_back("anch::val::minProperties(" + std::to_string(entry.minOccurs) + ")");
	  }
	  if(_options.constraints && entry.maxOccurs) {
	    field.constraints.push_back("anch::val::maxProperties(" + std::to_string(*entry.maxOccurs) + ")");
	  }
	  return field;
	  // Map -
	}
	if(const anch::xsd::Element* item = wrappedItem(*declaration, uri, field.uri) ; item != nullptr) {
	  // Wrapped collection +
	  field.wrapper = field.xml;
	  field.xml = item->name;
	  field.shape = Shape::VECTOR;
	  field.itemOptional = item->nillable;
	  value(field, *item, uri, owner + pascal(item->name), path + "/" + item->name, nullptr);
	  field.initializer.clear();
	  field.collapse = false;
	  if(_options.constraints && item->minOccurs > 0) {
	    field.constraints.push_back("anch::val::minItems(" + std::to_string(item->minOccurs) + ")");
	  }
	  if(_options.constraints && item->maxOccurs) {
	    field.constraints.push_back("anch::val::maxItems(" + std::to_string(*item->maxOccurs) + ")");
	  }
	  return field;
	  // Wrapped collection -
	}
      }
      // Single element +
      value(field, *declaration, declarationUri, hint, path, global ? &*global : nullptr);
      if(declaration->nillable || minOccurs == 0) {
	field.shape = Shape::OPTIONAL;
	field.initializer.clear();
      }
      const std::optional<std::string>& defaultValue = declaration->defaultValue;
      if(defaultValue) {
	std::optional<std::string> init;
	if(field.shape == Shape::VALUE && field.scalar) {
	  init = initializer(*field.scalar, *defaultValue);
	}
	if(init) {
	  field.initializer = *init;
	} else {
	  warn(path, "default value '" + *defaultValue + "' is not generated");
	}
      }
      if(declaration->fixed) {
	warn(path, "fixed value is not checked");
      }
      return field;
      // Single element -
    }
    // Complex types -

    // Order +
    /*!
     * Structures order: members by value (and std::optional) are complete; a structure which contains itself by value
     * (cycle) gets a std::shared_ptr
     */
    std::vector<std::string>
    sort() {
      std::vector<std::string> order;
      std::set<std::string> done;
      std::set<std::string> stack;
      std::function<void(const std::string&)> visit = [&](const std::string& name) {
	if(done.contains(name)) {
	  return;
	}
	stack.insert(name);
	for(Field& field : _models.at(name).fields) {
	  if(field.model.empty()) {
	    continue;
	  }
	  if(stack.contains(field.model)) {
	    if(field.shape == Shape::VALUE || field.shape == Shape::OPTIONAL) {
	      field.shape = Shape::POINTER; // recursion: std::vector and std::map members accept incomplete types
	    }
	    continue;
	  }
	  visit(field.model);
	}
	stack.erase(name);
	done.insert(name);
	order.push_back(name);
      };
      for(const std::string& name : _modelOrder) {
	visit(name);
      }
      return order;
    }
    // Order -

    // Writing +
    void
    writeBanner(std::ostream& out) const {
      std::vector<std::string> sources;
      for(const auto& [uri, schema] : _schemas.schemas()) {
	sources.push_back(schema.location.empty() ? (uri.empty() ? std::string("schema") : uri)
			  : std::filesystem::path(schema.location).filename().string());
      }
      out << "/*\n"
	  << "  Generated by anch-xsd-gen from " << commentSafe(join(sources, ", ")) << ": do not edit.\n"
	  << "*/\n";
    }

    static std::string
    memberType(const Field& field) {
      const std::string item = field.itemOptional ? "std::optional<" + field.cpp + ">" : field.cpp;
      switch(field.shape) {
      case Shape::OPTIONAL:
	return "std::optional<" + field.cpp + ">";
      case Shape::POINTER:
	return "std::shared_ptr<" + field.cpp + ">";
      case Shape::VECTOR:
	return "std::vector<" + item + ">";
      case Shape::MAP:
	return "std::map<std::string, " + item + ">";
      default:
	return field.cpp;
      }
    }

    std::string
    qualified(const std::string& type) const {
      if(type.find("::") != std::string::npos || type == "bool" || type == "float" || type == "double"
	 || type.ends_with("_t")) {
	return type;
      }
      return "::" + _options.ns + "::" + type;
    }

    void
    writeHeader(std::ostream& out, const std::vector<std::string>& order) const {
      writeBanner(out);
      out << "#pragma once\n\n";
      if(!_enums.empty()) {
	out << "#include <array>\n";
      }
      out << "#include <cstdint>\n"
	  << "#include <map>\n"
	  << "#include <memory>\n"
	  << "#include <optional>\n"
	  << "#include <string>\n"
	  << "#include <string_view>\n"
	  << "#include <vector>\n\n"
	  << "#include \"mapping.hpp\"\n"
	  << "#include \"val/constraints.hpp\"\n"
	  << "#include \"xml/fieldOptions.hpp\"\n";
      if(_day) {
	out << "#include \"date/date.hpp\"\n";
      }
      if(_date) {
	out << "#include \"date/dateTime.hpp\"\n";
      }
      if(_offsetTime) {
	out << "#include \"date/offsetTime.hpp\"\n";
      }
      if(_time) {
	out << "#include \"date/time.hpp\"\n";
      }
      if(_uuid) {
	out << "#include \"uuid.hpp\"\n";
      }
      out << "\nnamespace " << _options.ns << " {\n\n";
      // Enumerations +
      if(!_enums.empty()) {
	out << "  // Enumerations +\n";
	for(const Enumeration& enumeration : _enums) {
	  writeDoc(out, "  ", enumeration.description);
	  out << "  enum class " << enumeration.name << " {\n";
	  for(std::size_t i = 0 ; i < enumeration.values.size() ; ++i) {
	    const auto& [value, identifier] = enumeration.values[i];
	    out << "    " << identifier << (i + 1 < enumeration.values.size() ? "," : "")
		<< " /*!< \\c " << commentSafe(literal(value)) << " */\n";
	  }
	  out << "  };\n\n";
	}
	out << "  // Enumerations -\n\n";
      }
      // Enumerations -
      // Models +
      if(!order.empty()) {
	out << "  // Models +\n";
	for(const std::string& name : order) {
	  out << "  struct " << name << ";\n";
	}
	out << '\n';
	for(const std::string& name : order) {
	  const Model& model = _models.at(name);
	  writeDoc(out, "  ", model.description);
	  out << "  struct " << name << " {\n";
	  for(const Field& field : model.fields) {
	    writeDoc(out, "    ", field.description);
	    out << "    " << memberType(field) << ' ' << field.member << field.initializer << ";\n\n";
	  }
	  out << "    /*! Equality operator: every member is compared */\n"
	      << "    bool operator==(const " << name << "&) const = default;\n";
	  for(const std::string& skipped : model.skipped) {
	    out << "    // Not generated: " << commentSafe(skipped) << '\n';
	  }
	  out << "  };\n\n";
	}
	out << "  // Models -\n\n";
      }
      // Models -
      out << "}  // " << _options.ns << "\n";
      // Enumerations texts +
      if(!_enums.empty()) {
	out << "\n// Enumerations texts +\n";
	for(const Enumeration& enumeration : _enums) {
	  const std::string type = qualified(enumeration.name);
	  out << "template<>\n"
	      << "struct anch::ScalarMapping<" << type << "> {\n"
	      << "  static constexpr std::array values{\n";
	  for(std::size_t i = 0 ; i < enumeration.values.size() ; ++i) {
	    const auto& [value, identifier] = enumeration.values[i];
	    out << "    anch::ScalarValue<" << type << ">{" << type << "::" << identifier << ", " << literal(value) << '}'
		<< (i + 1 < enumeration.values.size() ? "," : "") << '\n';
	  }
	  out << "  };\n"
	      << "};\n\n";
	}
	out << "// Enumerations texts -\n";
      }
      // Enumerations texts -
      // Descriptions +
      if(!order.empty()) {
	out << "\n// Descriptions +\n";
	for(const std::string& name : order) {
	  writeDescription(out, _models.at(name));
	}
	out << "// Descriptions -\n";
	// Root elements +
	out << "\n// Root elements +\n";
	for(const std::string& name : order) {
	  const Model& model = _models.at(name);
	  if(!model.element) {
	    continue;
	  }
	  out << "template<>\n"
	      << "struct anch::xml::Element<" << qualified(name) << "> {\n"
	      << "  static constexpr std::string_view name = " << literal(model.element->first) << ";\n";
	  if(!model.element->second.empty()) {
	    out << "  static constexpr std::string_view ns = " << literal(model.element->second) << ";\n";
	  }
	  out << "};\n\n";
	}
	out << "// Root elements -\n";
	// Root elements -
      }
      // Descriptions -
    }

    void
    writeDescription(std::ostream& out, const Model& model) const {
      const std::string type = qualified(model.name);
      // Namespace inherited by the elements: the one of the elements of this type, when there is one
      std::optional<std::string> context;
      if(model.contexts.size() == 1) {
	context = *model.contexts.begin();
      } else if(model.contexts.empty()) {
	context = model.target;
      }
      out << "template<>\n"
	  << "struct anch::Mapping<" << type << "> {\n"
	  << "  static void\n"
	  << "  registerObject(" << (model.fields.empty() ? "[[maybe_unused]] " : "")
	  << "anch::ObjectMapper<" << type << "> auto& mapper) {\n";
      if(model.fields.empty()) {
	out << "    // No field\n";
      } else {
	out << "    mapper\n";
	for(const Field& field : model.fields) {
	  std::vector<std::string> args;
	  args.push_back(literal(field.xml));
	  args.push_back("&" + type + "::" + field.member);
	  if(field.kind == Kind::ATTRIBUTE) {
	    args.push_back("anch::xml::attribute");
	  } else if(field.kind == Kind::TEXT) {
	    args.push_back("anch::xml::text");
	  }
	  if(!field.wrapper.empty()) {
	    args.push_back("anch::xml::wrapped(" + literal(field.wrapper) + ")");
	  }
	  if((field.kind == Kind::ATTRIBUTE && !field.uri.empty())
	     || (field.kind == Kind::ELEMENT && (!context || *context != field.uri))) {
	    args.push_back("anch::xml::ns(" + literal(field.uri) + ")");
	  }
	  if(field.collapse && (field.shape == Shape::VALUE || field.shape == Shape::OPTIONAL)) {
	    args.push_back("anch::xml::collapse");
	  }
	  if(field.required) {
	    args.push_back("anch::val::required");
	  }
	  args.insert(args.end(), field.constraints.begin(), field.constraints.end());
	  if(!field.itemConstraints.empty()) {
	    if(field.shape == Shape::VECTOR || field.shape == Shape::MAP) {
	      args.push_back("anch::val::items(" + join(field.itemConstraints, ", ") + ")");
	    } else {
	      args.insert(args.end(), field.itemConstraints.begin(), field.itemConstraints.end());
	    }
	  }
	  out << "      .registerField(" << join(args, ", ") << ")\n";
	}
	out << "      ;\n";
      }
      out << "  }\n"
	  << "};\n\n";
    }
    // Writing -
  };
  // Generator -

}

anch::xsd::GeneratedModels
anch::xsd::generateModels(const SchemaSet& schemas, const anch::xsd::ModelOptions& options) {
  return Generator(schemas, options).generate();
}
