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
#include "oas/detail/generator.hpp"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <set>
#include <optional>
#include <utility>

using anch::oas::GeneratorError;
using anch::oas::Operation;
using anch::oas::Parameter;
using anch::oas::PathItem;
using anch::oas::RequestBody;
using anch::oas::ResponseObject;
using anch::oas::Schema;
using anch::oas::SecurityScheme;
using anch::oas::detail::Container;
using anch::oas::detail::Field;
using anch::oas::detail::FORM_CODEC;
using anch::oas::detail::FormMapping;
using anch::oas::detail::MULTIPART_CODEC;
using anch::oas::detail::Model;
using anch::oas::detail::Generator;
using anch::oas::detail::Op;
using anch::oas::detail::OpParameter;
using anch::oas::detail::ResultKind;
using anch::oas::detail::Type;
using anch::oas::detail::Unsupported;


namespace {

  /*! Types passed by value */
  const std::set<std::string> VALUE_TYPES = {"int32_t", "int64_t", "float", "double", "bool"};

}

std::string
Generator::apiName() const {
  if(!_options.api.empty()) {
    return _options.api;
  }
  std::string name = pascal(_api.info.title);
  return (name.empty() || name == "_") ? std::string("Api") : name;
}

std::string
Generator::argumentType(const Type& type, bool optional) const {
  std::string cpp = cppType(type, false, false);
  if(optional) {
    return "const std::optional<" + cpp + ">&";
  }
  if(type.container == Container::NONE && VALUE_TYPES.contains(type.cpp)) {
    return cpp;
  }
  return "const " + cpp + "&";
}

std::string
Generator::signature(const Op& op, bool defaults, bool client) const {
  std::vector<std::string> args;
  for(const OpParameter& param : op.pathParameters) {
    args.push_back(argumentType(param.type, false) + " " + param.arg);
  }
  if(op.body.has_value()) {
    args.push_back(argumentType(op.body.value(), false) + " " + op.bodyArg);
  } else if(op.raw && client) {
    args.push_back("anch::rest::RawBody " + op.bodyArg);
  } else if(op.raw) {
    args.push_back("std::istream& " + op.bodyArg);
    args.push_back("std::string_view contentType");
  }
  for(const OpParameter& param : op.queryParameters) {
    args.push_back(argumentType(param.type, !param.required) + " " + param.arg + ((defaults && !param.required) ? " = std::nullopt" : ""));
  }
  return op.name + "(" + join(args, ", ") + ")";
}

std::string
Generator::resultType(const Op& op) const {
  switch(op.result) {
  case ResultKind::VOID:
    return "void";
  case ResultKind::VALUE:
    return cppType(op.resultType, false, false);
  case ResultKind::OPTIONAL:
    return "std::optional<" + cppType(op.resultType, false, false) + ">";
  case ResultKind::RESPONSE:
    break;
  }
  return "anch::rest::Response";
}

bool
Generator::hasRawBody() const {
  return std::any_of(_operations.begin(), _operations.end(), [](const Op& op) { return op.raw; });
}

void
Generator::writeOperationDoc(std::ostream& out, const Op& op, const std::string& indent, bool client) const {
  std::string doc = document(op.description, op.method == "del" ? "DELETE " + op.path : [&op]() {
    std::string method = op.method;
    std::transform(method.begin(), method.end(), method.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return method + " " + op.path;
  }());
  if(op.deprecated) {
    doc += "\n\n\\deprecated";
  }
  if(op.security.has_value()) {
    doc += "\n\n" + op.security->description;
  }
  std::vector<std::string> params;
  for(const OpParameter& param : op.pathParameters) {
    params.push_back("\\param " + param.arg + " " + (param.description.empty() ? "path parameter " + param.name : param.description));
  }
  if(op.body.has_value()) {
    params.push_back("\\param " + op.bodyArg + " " + (op.bodyDescription.empty() ? std::string("the request body") : op.bodyDescription));
  } else if(op.raw && client) {
    params.push_back("\\param " + op.bodyArg + " " + (op.bodyDescription.empty() ? std::string("the request body") : op.bodyDescription)
		     + " (stream sent as is, content type " + commentSafe(op.rawContentType) + " by default)");
  } else if(op.raw) {
    params.push_back("\\param " + op.bodyArg + " " + (op.bodyDescription.empty() ? std::string("the request body") : op.bodyDescription)
		     + " (stream)");
    params.push_back("\\param contentType the request body content type (empty when absent)");
  }
  for(const OpParameter& param : op.queryParameters) {
    params.push_back("\\param " + param.arg + " " + (param.description.empty() ? "query parameter " + param.name : param.description)
		     + (param.required ? "" : " (optional)"));
  }
  if(!params.empty()) {
    doc += "\n\n" + join(params, "\n");
  }
  switch(op.result) {
  case ResultKind::VALUE:
    doc += "\n\n\\return the result";
    break;
  case ResultKind::OPTIONAL:
    doc += "\n\n\\return the result, empty for \\c 404";
    break;
  case ResultKind::RESPONSE:
    doc += "\n\n\\return the response";
    break;
  case ResultKind::VOID:
    break;
  }
  writeDoc(out, indent, doc);
}

std::string
Generator::formCodecInclude(bool multipart) const {
  if(multipart) {
    return _formCodecs.contains(MULTIPART_CODEC) ? "#include \"rest/multipartCodec.hpp\"\n" : "";
  }
  return _formCodecs.contains(FORM_CODEC) ? "#include \"rest/formCodec.hpp\"\n" : "";
}

void
Generator::writeFormsHeader(std::ostream& out) const {
  writeBanner(out);
  out << "#pragma once\n\n"
      << "#include \"" << _options.name << ".hpp\"\n\n"
      << "#include \"codec/codec.hpp\"\n\n"
      << "#include \"rest/form.hpp\"\n"
      << "#include \"rest/formMapper.hpp\"\n";
  if(_forms.empty()) {
    out << "\n// No form body model\n";
    return;
  }
  out << "\nnamespace anch::rest {\n";
  for(const auto& [name, mapping] : _forms) {
    if(!_models.contains(name)) {
      continue;
    }
    const std::string type = "::" + _options.ns + "::" + name;
    out << '\n';
    writeDoc(out, "  ", "\\c " + type + " form mapping (" + (mapping.multipart ? "multipart/form-data" : "application/x-www-form-urlencoded")
	     + " body)");
    out << "  template<>\n"
	<< "  struct FormMapper<" << type << "> {\n"
	<< "    /*!\n"
	<< "     * Write value in form\n"
	<< "     *\n"
	<< "     * \\param value the value\n"
	<< "     * \\param form the form\n"
	<< "     * \\param side the side which writes form\n"
	<< "     */\n"
	<< "    static void toForm(const " << type << "& value, anch::rest::Form& form, anch::codec::Side side);\n\n"
	<< "    /*!\n"
	<< "     * Read value from form\n"
	<< "     *\n"
	<< "     * \\param value the value to fill\n"
	<< "     * \\param form the form\n"
	<< "     * \\param side the side which reads form\n"
	<< "     *\n"
	<< "     * \\throw anch::rest::HttpException \\c 400 when a required field is missing or a value is invalid\n"
	<< "     */\n"
	<< "    static void fromForm(" << type << "& value, const anch::rest::Form& form, anch::codec::Side side);\n"
	<< "  };\n";
  }
  out << "\n}  // anch::rest\n";
}

void
Generator::writeFormsSource(std::ostream& out) const {
  writeBanner(out);
  out << "#include \"" << _options.name << "-forms.hpp\"\n";
  if(_forms.empty()) {
    out << "\n// No form body model\n";
    return;
  }
  out << "\n#include <string>\n"
      << "#include <vector>\n\n"
      << "#include \"codec/json.hpp\"\n\n"
      << "#include \"rest/httpException.hpp\"\n"
      << "#include \"rest/paramConverter.hpp\"\n\n"
      << "namespace anch::rest {\n";
  auto writeBody = [&out](const std::vector<std::string>& statements) {
    for(const std::string& statement : statements) {
      std::istringstream lines(statement);
      std::string line;
      while(std::getline(lines, line)) {
	out << "    " << line << '\n';
      }
    }
  };
  auto usesSide = [](const std::vector<std::string>& statements) {
    return std::any_of(statements.begin(), statements.end(), [](const std::string& statement) {
      return statement.find("side)") != std::string::npos;
    });
  };
  for(const auto& [name, mapping] : _forms) {
    if(!_models.contains(name)) {
      continue;
    }
    const std::string type = "::" + _options.ns + "::" + name;
    const std::string unusedWrite = mapping.write.empty() ? "[[maybe_unused]] " : "";
    const std::string unusedRead = mapping.read.empty() ? "[[maybe_unused]] " : "";
    out << "\n  // " << name << " +\n"
	<< "  void\n"
	<< "  FormMapper<" << type << ">::toForm(" << unusedWrite << "const " << type << "& value, " << unusedWrite
	<< "anch::rest::Form& form, " << (usesSide(mapping.write) ? "" : "[[maybe_unused]] ") << "anch::codec::Side side) {\n";
    writeBody(mapping.write);
    out << "  }\n\n"
	<< "  void\n"
	<< "  FormMapper<" << type << ">::fromForm(" << unusedRead << type << "& value, " << unusedRead
	<< "const anch::rest::Form& form, " << (usesSide(mapping.read) ? "" : "[[maybe_unused]] ") << "anch::codec::Side side) {\n";
    writeBody(mapping.read);
    out << "  }\n"
	<< "  // " << name << " -\n";
  }
  out << "\n}  // anch::rest\n";
}

std::vector<std::pair<std::string, std::string>>
Generator::apiKeyFilters() const {
  std::vector<std::pair<std::string, std::string>> filters;
  std::set<std::string> names = _operationNames;
  for(const auto& [name, scheme] : _api.components.securitySchemes) {
    const std::string in = scheme.in.value_or("");
    if(scheme.type != "apiKey" || !scheme.name.has_value() || (in != "header" && in != "query" && in != "cookie")) {
      continue;
    }
    std::string method = memberName(name) + "Auth";
    while(names.contains(method)) {
      method += '_';
    }
    names.insert(method);
    filters.emplace_back(name, method);
  }
  return filters;
}

std::string
Generator::clientSecurityDoc() const {
  if(_api.components.securitySchemes.empty()) {
    return {};
  }
  std::string doc = "\n\nSecurity schemes (authentication filters of the anch-rest client):";
  for(const auto& [name, scheme] : _api.components.securitySchemes) {
    std::string filter;
    std::string httpScheme = scheme.scheme.value_or("");
    std::transform(httpScheme.begin(), httpScheme.end(), httpScheme.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if(scheme.type == "http" && httpScheme == "basic") {
      filter = "anch::rest::basicAuth";
    } else if((scheme.type == "http" && httpScheme == "bearer") || scheme.type == "oauth2" || scheme.type == "openIdConnect") {
      filter = "anch::rest::bearerAuth, anch::rest::propagateAuth";
    } else if(scheme.type == "apiKey") {
      for(const auto& [apiKey, method] : apiKeyFilters()) {
	if(apiKey == name) {
	  filter = method;
	}
      }
    }
    doc += "\n- " + commentSafe(name) + ": " + commentSafe(scheme.type) + (httpScheme.empty() ? "" : " " + commentSafe(httpScheme))
      + (filter.empty() ? " (not supported)" : " ( " + filter + " )");
  }
  return doc;
}

void
Generator::writeServerHeader(std::ostream& out) const {
  std::string service = apiName() + "Service";
  writeBanner(out);
  out << "#pragma once\n\n"
      << "#include <cstdint>\n"
      << (hasRawBody() ? "#include <istream>\n" : "")
      << "#include <map>\n"
      << "#include <optional>\n"
      << "#include <string>\n"
      << (hasRawBody() ? "#include <string_view>\n" : "")
      << "#include <vector>\n\n"
      << "#include \"" << _options.name << ".hpp\"\n"
      << "#include \"" << _options.name << "-forms.hpp\"\n\n"
      << "#include \"rest/api.hpp\"\n"
      << "#include \"rest/response.hpp\"\n\n"
      << "namespace " << _options.ns << " {\n\n";
  writeDoc(out, "  ", commentSafe(_api.info.title) + " service: endpoints are registered in anch-rest API by \\ref registerEndpoints");
  out << "  class " << service << " {\n"
      << "  public:\n"
      << "    /*! \\ref " << service << " destructor */\n"
      << "    virtual ~" << service << "() = default;\n";
  for(const Op& op : _operations) {
    out << '\n';
    writeOperationDoc(out, op, "    ", false);
    out << "    virtual " << resultType(op) << ' ' << signature(op, false, false) << " = 0;\n";
  }
  out << "  };\n\n";
  writeDoc(out, "  ", "Register " + service + " endpoints\n\n\\param api the anch-rest API\n\\param service the service (it has to "
	   "outlive the API)");
  out << "  void registerEndpoints(anch::rest::Api& api, " << service << "& service);\n\n"
      << "}  // " << _options.ns << "\n";
}

void
Generator::writeServerSource(std::ostream& out) const {
  std::string service = apiName() + "Service";
  writeBanner(out);
  out << "#include \"" << _options.name << "-server.hpp\"\n\n"
      << "#include \"codec/codec.hpp\"\n"
      << "#include \"codec/json.hpp\"\n"
      << "#include \"codec/text.hpp\"\n"
      << (_xmlCodecs.empty() ? "" : "#include \"codec/xml.hpp\"\n")
      << "\n#include \"rest/body.hpp\"\n"
      << formCodecInclude(false)
      << (hasRawBody() ? "#include \"rest/headers.hpp\"\n" : "")
      << formCodecInclude(true)
      << "#include \"rest/paramConverter.hpp\"\n"
      << "#include \"rest/request.hpp\"\n"
      << "#include \"rest/status.hpp\"\n\n"
      << "namespace " << _options.ns << " {\n\n"
      << "  void\n"
      << "  registerEndpoints(" << (_operations.empty() ? "[[maybe_unused]] " : "") << "anch::rest::Api& api, "
      << (_operations.empty() ? "[[maybe_unused]] " : "") << service << "& service) {\n";
  for(const Op& op : _operations) {
    std::vector<std::string> params;
    std::vector<std::string> args;
    if(!op.queryParameters.empty() || op.raw) {
      params.push_back("const anch::rest::Request& request");
    }
    for(const OpParameter& param : op.pathParameters) {
      params.push_back(cppType(param.type, false, false) + " " + param.arg);
      args.push_back(param.arg);
    }
    if(op.body.has_value()) {
      params.push_back("anch::rest::Body<" + cppType(op.body.value(), false, false) + "> " + op.bodyArg);
      args.push_back("*" + op.bodyArg);
    } else if(op.raw) {
      params.push_back("std::istream& " + op.bodyArg);
      args.push_back(op.bodyArg);
      args.push_back("request.getHeaders().get(anch::rest::header::CONTENT_TYPE).value_or(std::string_view())");
    }
    for(const OpParameter& param : op.queryParameters) {
      args.push_back(std::string("anch::rest::") + (param.required ? "requiredQueryParameter" : "queryParameter") + "<"
		     + cppType(param.type, false, false) + ">(request, " + literal(param.name) + ")");
    }
    out << "    // " << op.name << " +\n"
	<< "    api." << op.method << '(' << literal(op.path) << ", [&service](" << join(params, ", ") << ") -> " << resultType(op) << " {\n"
	<< "      " << (op.result == ResultKind::VOID ? "" : "return ") << "service." << op.name << '(' << join(args, ", ") << ");\n"
	<< "    })";
    for(const std::string& codec : op.consumes) {
      out << ".consumes<" << codec << ">()";
    }
    for(const std::string& codec : op.produces) {
      out << ".produces<" << codec << ">()";
    }
    if(!op.status.empty()) {
      out << ".status(anch::rest::Status::" << op.status << ")";
    }
    if(op.security.has_value()) {
      if(op.security->anonymous) {
	out << ".anonymous()";
      } else {
	std::vector<std::string> schemes;
	for(const std::string& scheme : op.security->schemes) {
	  schemes.push_back(literal(scheme));
	}
	out << ".schemes({" << join(schemes, ", ") << "})";
	if(!op.security->requirements.empty()) {
	  std::vector<std::string> requirements;
	  for(const std::set<std::string>& roles : op.security->requirements) {
	    std::vector<std::string> literals;
	    for(const std::string& role : roles) {
	      literals.push_back(literal(role));
	    }
	    requirements.push_back("{" + join(literals, ", ") + "}");
	  }
	  out << ".requirements({" << join(requirements, ", ") << "})";
	}
      }
    }
    out << ";\n"
	<< "    // " << op.name << " -\n";
  }
  out << "  }\n\n"
      << "}  // " << _options.ns << "\n";
}

void
Generator::writeClientHeader(std::ostream& out) const {
  std::string client = apiName() + "Client";
  writeBanner(out);
  out << "#pragma once\n\n"
      << "#include <cstdint>\n"
      << "#include <map>\n"
      << "#include <optional>\n"
      << "#include <string>\n"
      << "#include <vector>\n\n"
      << "#include \"" << _options.name << ".hpp\"\n"
      << "#include \"" << _options.name << "-forms.hpp\"\n\n"
      << "#include \"rest/client.hpp\"\n"
      << (apiKeyFilters().empty() ? "" : "#include \"rest/filter.hpp\"\n")
      << "#include \"rest/response.hpp\"\n\n"
      << "namespace " << _options.ns << " {\n\n";
  writeDoc(out, "  ", commentSafe(_api.info.title) + " client: anch-rest client (transport, base URL, filters) is configured by "
	   "the caller.\nResponses with status greater or equal to 400 raise anch::rest::HttpError (except 404 for optional "
	   "results)." + clientSecurityDoc());
  out << "  class " << client << " {\n"
      << "  private:\n"
      << "    /*! anch-rest client */\n"
      << "    anch::rest::Client& _client;\n\n"
      << "  public:\n"
      << "    /*!\n"
      << "     * \\ref " << client << " constructor\n"
      << "     *\n"
      << "     * \\param client the anch-rest client (it has to outlive this client)\n"
      << "     */\n"
      << "    explicit " << client << "(anch::rest::Client& client);\n";
  for(const auto& [name, method] : apiKeyFilters()) {
    const SecurityScheme& scheme = _api.components.securitySchemes.at(name);
    out << '\n';
    writeDoc(out, "    ", "Authentication filter of the " + commentSafe(name) + " API key security scheme: sets "
	     + *scheme.in + " " + commentSafe(*scheme.name) + " (add it to the anch-rest client)"
	     + (scheme.description.has_value() ? "\n\n" + commentSafe(*scheme.description) : std::string())
	     + "\n\n\\param key the API key\n\n\\return the filter");
    out << "    static anch::rest::Filter " << method << "(std::string key);\n";
  }
  for(const Op& op : _operations) {
    out << '\n';
    writeOperationDoc(out, op, "    ", true);
    out << "    " << resultType(op) << ' ' << signature(op, true, true) << ";\n";
  }
  out << "  };\n\n"
      << "}  // " << _options.ns << "\n";
}

void
Generator::writeClientSource(std::ostream& out) const {
  std::string client = apiName() + "Client";
  writeBanner(out);
  out << "#include \"" << _options.name << "-client.hpp\"\n\n"
      << "#include <utility>\n\n"
      << "#include \"codec/codec.hpp\"\n"
      << "#include \"codec/json.hpp\"\n"
      << "#include \"codec/text.hpp\"\n"
      << (_xmlCodecs.empty() ? "" : "#include \"codec/xml.hpp\"\n")
      << "\n" << formCodecInclude(false)
      << (apiKeyFilters().empty() ? "" : "#include \"rest/headers.hpp\"\n")
      << "#include \"rest/httpError.hpp\"\n"
      << formCodecInclude(true)
      << "#include \"rest/status.hpp\"\n\n"
      << "namespace " << _options.ns << " {\n\n"
      << "  " << client << "::" << client << "(anch::rest::Client& client): _client(client) {\n"
      << "    // Nothing to do\n"
      << "  }\n";
  for(const auto& [name, method] : apiKeyFilters()) {
    const SecurityScheme& scheme = _api.components.securitySchemes.at(name);
    out << "\n  anch::rest::Filter\n"
	<< "  " << client << "::" << method << "(std::string key) {\n"
	<< "    return [key = std::move(key)](anch::rest::Request& request, const anch::rest::Next& next) {\n";
    if(*scheme.in == "header") {
      out << "      request.getHeaders().set(" << literal(*scheme.name) << ", key);\n";
    } else if(*scheme.in == "query") {
      out << "      request.addQueryParameter(" << literal(*scheme.name) << ", key);\n";
    } else {
      out << "      const std::optional<std::string_view> cookie = request.getHeaders().get(anch::rest::header::COOKIE);\n"
	  << "      request.getHeaders().set(anch::rest::header::COOKIE, (cookie ? std::string(*cookie) + \"; \" : std::string()) + "
	  << literal(*scheme.name + "=") << " + key);\n";
    }
    out << "      return next(request);\n"
	<< "    };\n"
	<< "  }\n";
  }
  for(const Op& op : _operations) {
    std::vector<std::string> pathArgs = {literal(op.path)};
    for(const OpParameter& param : op.pathParameters) {
      pathArgs.push_back(param.arg);
    }
    out << "\n  " << resultType(op) << "\n"
	<< "  " << client << "::" << signature(op, false, true) << " {\n"
	<< "    anch::rest::Call<> call = _client." << op.method << '(' << join(pathArgs, ", ") << ");\n";
    for(const OpParameter& param : op.queryParameters) {
      if(param.required) {
	out << "    call.query(" << literal(param.name) << ", " << param.arg << ");\n";
      } else {
	out << "    if(" << param.arg << ") {\n"
	    << "      call.query(" << literal(param.name) << ", *" << param.arg << ");\n"
	    << "    }\n";
      }
    }
    if(op.body.has_value()) {
      out << "    call.body<" << op.consumes.front() << ">(" << op.bodyArg << ");\n";
    } else if(op.raw) {
      out << "    if(" << op.bodyArg << ".contentType.empty()) {\n"
	  << "      " << op.bodyArg << ".contentType = " << literal(op.rawContentType) << ";\n"
	  << "    }\n"
	  << "    call.body(std::move(" << op.bodyArg << "));\n";
    }
    std::string accept;
    for(const std::string& codec : op.produces) {
      accept += ".accept<" + codec + ">()";
    }
    switch(op.result) {
    case ResultKind::VOID:
      out << "    std::move(call).execute();\n";
      break;
    case ResultKind::VALUE:
      out << "    return std::move(call)" << accept << ".as<" << cppType(op.resultType, false, false) << ">();\n";
      break;
    case ResultKind::OPTIONAL:
      out << "    try {\n"
	  << "      return std::move(call)" << accept << ".as<" << cppType(op.resultType, false, false) << ">();\n"
	  << "    } catch(const anch::rest::HttpError& error) {\n"
	  << "      if(error.getStatus() == anch::rest::Status::NOT_FOUND) {\n"
	  << "        return std::nullopt;\n"
	  << "      }\n"
	  << "      throw;\n"
	  << "    }\n";
      break;
    case ResultKind::RESPONSE:
      out << "    return std::move(call).send();\n";
      break;
    }
    out << "  }\n";
  }
  out << "\n}  // " << _options.ns << "\n";
}
