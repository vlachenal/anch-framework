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
/*
 * Consumer of an installed AnCH Framework: headers and libraries are found with find_package(Anch).
 */
#include "date/dateFormatter.hpp"
#include "json/json.hpp"
#include "json/value.hpp"
#include "log/loggerFactory.hpp"
#include "network/tlsSocket.hpp"
#include "uuid.hpp"
#include "val/regex.hpp"
#ifdef ANCH_TEST_CRYPTO
#include "crypto/digest.hpp"
#endif
#ifdef ANCH_TEST_CRYPTO_EXPERIMENTAL
#include "crypto/experimental.hpp"
#include "crypto/experimental/hash/sha256.hpp"
#endif
#ifdef ANCH_TEST_CACHE
#include "cache/localCache.hpp"
#include "cache/memoryStore.hpp"
#include "cache/remoteCache.hpp"
#include "codec/text.hpp"
#endif
#ifdef ANCH_TEST_XML
#include "xml/dom.hpp"
#include "xml/xml.hpp"
#include "xml/readerContext.hpp"
#include "xml/writerContext.hpp"
#endif
#ifdef ANCH_TEST_YAML
#include "conf/parsers.hpp"
#include "events/observer.hpp"
#include "yaml/json.hpp"
#include "yaml/reader.hpp"
#endif
#ifdef ANCH_TEST_OAS
#include "oas/validator.hpp"
#endif
#ifdef ANCH_TEST_JWT
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"
#endif
#ifdef ANCH_TEST_XSD
#include "xsd/generator.hpp"
#include "xsd/validator.hpp"
#endif
#ifdef ANCH_TEST_MSG
#include "msg/connection.hpp"
#include "msg/memoryBroker.hpp"
#include "codec/text.hpp"

#include <chrono>
#endif
#ifdef ANCH_TEST_CODEC_XML
#include "codec/xml.hpp"
#endif
#ifdef ANCH_TEST_REST
#include "codec/json.hpp"

#include "rest/api.hpp"
#endif
#ifdef ANCH_TEST_REST_OAUTH2
#include "rest/oauth2/metadata.hpp"
#include "rest/oauth2/pkce.hpp"
#include "rest/oauth2/tokenProvider.hpp"
#endif
#ifdef ANCH_TEST_REST_OIDC
#include "rest/oidc/login.hpp"
#endif
#ifdef ANCH_TEST_REST_JWT
#include "crypto/secretKey.hpp"
#include "jwt/signer.hpp"
#include "rest/jwtAuthenticator.hpp"

#include <memory>
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

struct Pet {
  anch::UUID id;
  std::string name;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id)
      .registerField("name", &Pet::name, anch::val::required)
      ;
  }
};

#ifdef ANCH_TEST_XML
template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
};
#endif

namespace {

  int failures = 0;

  void
  check(bool condition, const std::string& message) {
    std::cout << (condition ? "OK   " : "FAIL ") << message << std::endl;
    if(!condition) {
      ++failures;
    }
  }

#ifdef ANCH_TEST_YAML
  // Names of the fields notified by the YAML SAX reader
  class YAMLFields: public anch::events::Observer<anch::yaml::YAMLItem> {
  public:
    std::string names;

    void
    handle(const anch::events::Event<anch::yaml::YAMLItem>& event) noexcept override {
      if(event.body.getType() == anch::yaml::EventType::FIELD) {
	names.append(event.body.getText()).append(" ");
      }
    }
  };
#endif

}

int
main() {
  // anch-json and anch-uuid
  const Pet pet{anch::UUID("4a1b5c2d-3e4f-4a5b-8c6d-7e8f9a0b1c2d"), "Rex"};
  const std::string json = anch::json::serialize(pet, anch::json::DEFAULT_MAPPING_OPTIONS);
  check(json == R"({"id":"4a1b5c2d-3e4f-4a5b-8c6d-7e8f9a0b1c2d","name":"Rex"})", "anch-json and anch-uuid: " + json);
  std::istringstream in(json);
  Pet copy = anch::json::deserialize<Pet>(in, anch::json::DEFAULT_MAPPING_OPTIONS);
  check(copy.id == pet.id && copy.name == pet.name, "anch-json deserialization");
  anch::json::Value value = anch::json::parse(json);
  value.object()->set("age", anch::json::Number("3.0"));
  check(value.resolve("/age")->number()->to<int>() == 3 && *value.find("name") == "Rex",
	"anch-json value: " + anch::json::serialize(value));
  // anch-val
  const anch::val::Regex regex("^é(?!b)[a-c]{2}$");
  check(regex.search("éac") && !regex.search("ébc"), "anch-val regular expressions");
  // anch-date
  anch::date::DateFormatter formatter("%Y-%m-%d");
  std::string date;
  formatter.format(formatter.parse("2026-11-16"), date);
  check(date == "2026-11-16", "anch-date: " + date);
  // anch-log (and anch-conf: default configuration when no file)
  anch::log::LoggerFactory::getLogger("install-test").info("anch-log is working");
  check(true, "anch-log");

  // anch-network TLS (TLS API of anch-crypto, OpenSSL provider)
  const auto tls = anch::crypto::TlsContext::client(anch::crypto::TlsOptions{.verify = false});
  const anch::network::TlsSocket closed;
  check(tls && !tls->isServer() && tls->provider() == "OpenSSL" && !closed.isOpen(), "anch-network TLS context");
#ifdef ANCH_TEST_CRYPTO
  // anch-crypto API (OpenSSL backend)
  const auto opensslDigest = anch::crypto::Digest<anch::crypto::Sha256>::of("abc");
  check(opensslDigest[0] == std::byte{0xba} && opensslDigest[31] == std::byte{0xad}, "anch-crypto OpenSSL SHA-256");
#endif
#ifdef ANCH_TEST_OAS
  // anch-oas
  {
    const anch::oas::Validator validator(anch::json::parse(R"({"Pet":{"properties":{"name":{"pattern":"^[A-Z]","maxLength":2}}}})"));
    const anch::oas::Validation result = validator.validate(*validator.document().find("Pet"), anch::json::parse(json));
    check(result.complete && result.violations.size() == 1 && result.violations[0].path.pointer() == "/name"
	  && result.violations[0].keyword == "maxLength", "anch-oas validator");
    const anch::oas::ResponseValidation response = validator.validateResponse("GET", "/pets", {.status = 200});
    check(response.differences.size() == 1 && response.differences[0].kind == anch::oas::Difference::Kind::ENDPOINT, "anch-oas response");
  }
#endif
#ifdef ANCH_TEST_YAML
  // anch-yaml
  {
    const std::string yaml = "# pet\nid: " + pet.id.toString() + "\nname: Rex\n";
    const std::string converted = anch::yaml::toJson(yaml);
    check(converted == json, "anch-yaml: '" + converted + "'");
    std::istringstream input(yaml);
    anch::yaml::Reader reader(input);
    YAMLFields fields;
    reader.itemObs().addObserver(fields);
    reader.parse();
    check(fields.names == "id name ", "anch-yaml SAX reader: " + fields.names);
    // YAML files of anch-conf
    const std::filesystem::path path = std::filesystem::temp_directory_path()
      / ("anch-install-test-" + pet.id.toString() + ".yaml");
    std::ofstream(path) << "server:\n  ports: [8080, 8081]\n";
    anch::conf::Section section;
    anch::conf::Parsers::getInstance().getParser("yaml")(path, section);
    std::filesystem::remove(path);
    const std::string ports = section.getValue<std::string>("server.ports").value_or("<none>");
    check(ports == "8080,8081", "anch-conf YAML file: " + ports);
  }
#endif
#ifdef ANCH_TEST_JWT
  // anch-json-jwt (Ed25519 signature of anch-crypto)
  {
    const auto jwtKey = anch::jwt::SigningKey::asymmetric(
      anch::jwt::Algorithm::EDDSA, anch::crypto::PrivateKey<>::generate(anch::crypto::KeyType::ED25519));
    anch::jwt::Claims claims;
    claims.subject = "install";
    anch::jwt::VerifierOptions options;
    options.requireExpiration = false;
    const anch::jwt::Jwt<> jwt = anch::jwt::Verifier({jwtKey.verificationKey()}, options)
      .verify(anch::jwt::Signer(jwtKey).sign(claims));
    check(jwt.claims.subject == "install", "anch-json-jwt");
  }
#endif
#ifdef ANCH_TEST_CRYPTO_EXPERIMENTAL
  // anch-crypto-experimental
  const auto experimentalDigest = anch::crypto::Digest<anch::crypto::Sha256, anch::crypto::Experimental>::of("abc");
  check(experimentalDigest == opensslDigest, "anch-crypto experimental SHA-256");
  // Historical implementations
  const anch::crypto::experimental::SHA256 sha(std::string("abc"));
  check(sha.digest()[0] == 0xba && sha.digest()[31] == 0xad, "anch-crypto historical SHA-256");
#endif
#ifdef ANCH_TEST_REST
  // anch-rest-server
  anch::rest::Api api;
  api.get("/pets/{id}", [&pet](const anch::UUID&) { return pet; }).produces<anch::codec::Json>();
  anch::rest::Request request(anch::rest::Method::GET, "/pets/4a1b5c2d-3e4f-4a5b-8c6d-7e8f9a0b1c2d");
  const anch::rest::Response response = api.handle(request);
  check(anch::rest::code(response.getStatus()) == 200 && response.content() == json, "anch-rest-server: " + response.content());
#endif
#ifdef ANCH_TEST_REST_OAUTH2
  // anch-rest-oauth2
  check(anch::rest::oauth2::splitUrl("https://idp.example.com/token").second == "/token"
	&& anch::rest::oauth2::codeChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")
	== "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", "anch-rest-oauth2");
#endif
#ifdef ANCH_TEST_REST_OIDC
  // anch-rest-oidc
  {
    const anch::rest::oidc::SealedStateStore store(anch::crypto::SecretKey::generate(32));
    const std::optional<anch::rest::oidc::LoginState> login = store.take(store.save({.state = "s", .returnTo = "/"}));
    check(login && login->state == "s" && !store.take("modified"), "anch-rest-oidc");
  }
#endif
#ifdef ANCH_TEST_REST_JWT
  // anch-rest-jwt (anch-rest-server security, anch-json-jwt)
  {
    auto secret = std::make_shared<const anch::crypto::SecretKey>(std::size_t{32});
    anch::jwt::VerifierOptions options;
    options.requireExpiration = false;
    anch::rest::Api secured;
    secured.security({.authenticators = {std::make_shared<const anch::rest::JwtAuthenticator>(
	  anch::jwt::Verifier({anch::jwt::VerificationKey::hmac(anch::jwt::Algorithm::HS256, secret)}, options))}});
    secured.get("/me", []() { return anch::rest::Response().body(anch::rest::SecurityContext::principal().name); });
    anch::jwt::Claims claims;
    claims.subject = "install";
    anch::rest::Request anonymous(anch::rest::Method::GET, "/me");
    anch::rest::Request authenticated(anch::rest::Method::GET, "/me");
    authenticated.getHeaders().set("Authorization", "Bearer "
				   + anch::jwt::Signer(anch::jwt::SigningKey::hmac(anch::jwt::Algorithm::HS256, secret)).sign(claims));
    check(anch::rest::code(secured.handle(anonymous).getStatus()) == 401
	  && secured.handle(authenticated).content() == "install", "anch-rest-jwt");
  }
#endif
#ifdef ANCH_TEST_CODEC_XML
  // anch-codec-xml (options of each side unique in the program)
  {
    std::ostringstream xmlBody;
    anch::codec::Xml::serialize(pet, xmlBody, anch::codec::Side::SERVER);
    std::istringstream xmlInput(xmlBody.str());
    Pet xmlPet;
    anch::codec::XmlText::deserialize(xmlPet, xmlInput, anch::codec::Side::SERVER);
    check(xmlPet.name == "Rex" && anch::codec::Xml::options(anch::codec::Side::SERVER).max_payload == 2 * 1024 * 1024,
	  "anch-codec-xml: " + xmlBody.str());
  }
#endif
#ifdef ANCH_TEST_MSG
  // anch-msg (memory provider)
  {
    anch::msg::MemoryBroker broker;
    std::unique_ptr<anch::msg::Session> session = broker.connect()->session();
    session->send<anch::codec::Text>(anch::msg::Queue{"install"}, std::string("message"));
    std::unique_ptr<anch::msg::Receiver> receiver = session->receiver(anch::msg::Queue{"install"});
    std::optional<anch::msg::Delivery> delivery = receiver->receive(std::chrono::seconds(1));
    std::string text;
    if(delivery) {
      delivery->message().body<anch::codec::Text>(text);
    }
    check(text == "message", "anch-msg: '" + text + "'");
  }
#endif
#ifdef ANCH_TEST_CACHE
  // anch-cache (local cache, header only)
  {
    anch::cache::LocalCache<int, std::string> cache;
    const std::string value = cache.getOrLoad(1, []() { return std::string("cached"); });
    check(value == "cached" && cache.get(1) == "cached", "anch-cache: '" + value + "'");
    anch::cache::RemoteCache<int, std::string, anch::codec::Text> remote(std::make_shared<anch::cache::MemoryStore>(),
									 "install");
    remote.put(1, "remote");
    check(remote.get(1) == "remote", "anch-cache remote: '" + remote.get(1).value_or("<none>") + "'");
  }
#endif
#ifdef ANCH_TEST_XML
  // anch-xml
  {
    std::ostringstream out;
    anch::xml::WriterContext writer(out);
    writer.startElement("pet");
    writer.attribute("name", "Rex");
    writer.end();
    std::istringstream input(out.str());
    anch::xml::ReaderContext reader(input);
    reader.next();
    check(reader.attribute("name") == "Rex", "anch-xml: '" + out.str() + "'");
    const anch::xml::dom::Document document = anch::xml::dom::parse(out.str());
    check(document.root().attribute("name") == "Rex", "anch-xml DOM: '" + anch::xml::dom::serialize(document) + "'");
    const std::string xml = anch::xml::serialize(pet);
    std::istringstream xmlInput(xml);
    check(anch::xml::deserialize<Pet>(xmlInput).name == "Rex", "anch-xml mapping: '" + xml + "'");
#ifdef ANCH_TEST_XSD
    // anch-xsd
    try {
      anch::xsd::Validator(anch::xsd::generate<Pet>().schemas).validate(xml);
      check(true, "anch-xsd: document valid for the generated schema");
    } catch(const anch::xml::MappingError& error) {
      check(false, std::string("anch-xsd: ") + error.what());
    }
#endif
  }
#endif
  std::cout << failures << " failure(s)" << std::endl;
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
