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
#include "rest/auth.hpp"

#include "codec/json.hpp"
#include "codec/text.hpp"

#include "rest/client.hpp"
#include "rest/formCodec.hpp"
#include "rest/multipartCodec.hpp"
#include "rest/securityContext.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <optional>
#include <initializer_list>
#include <utility>
#include <iostream>
#include <string>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::rest::Client;
using anch::rest::HttpError;
using anch::codec::Json;
using anch::rest::Method;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
using anch::codec::Text;

// Codec with media type parameters (as a multipart codec with its boundary) +
struct Bounded {
  static std::string_view
  mediaType() noexcept {
    return "multipart/x-test";
  }

  static anch::codec::MediaType
  contentType(const std::string& value) {
    anch::codec::MediaType type("multipart", "x-test");
    type.setParameter("boundary", "b" + std::to_string(value.size()));
    return type;
  }

  static void
  serialize(const std::string& value, std::ostream& out, const anch::codec::MediaType& contentType, anch::codec::Side side) {
    out << "--" << contentType.getParameter("boundary").value_or("") << ' ' << (side == anch::codec::Side::SERVER ? "server" : "client")
	<< ' ' << value;
  }

  static void
  deserialize(std::string& value, std::istream& input, const anch::codec::MediaType& contentType, anch::codec::Side side) {
    std::optional<std::string_view> boundary = contentType.getParameter("boundary");
    if(!boundary) {
      throw std::invalid_argument("missing boundary");
    }
    value = std::string(*boundary) + ' ' + (side == anch::codec::Side::SERVER ? "server" : "client") + ' '
      + std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  }
};
static_assert(!anch::codec::Serializer<Bounded, int> && !anch::codec::Deserializer<Bounded, int>);
// Codec with media type parameters -

// Fake transport +
namespace {

  /*! Transport which records requests and answers a prepared response */
  class FakeTransport: public anch::rest::Transport {
  public:
    std::string url;
    Method method = Method::GET;
    anch::rest::Headers headers;
    std::string body;
    Response response;
    /*! Token answered with 401 */
    std::string refused;
    /*! Authorization and body of each request */
    std::vector<std::pair<std::string, std::string>> sent;

    virtual Response send(const std::string& requestUrl, const Request& request) override {
      url = requestUrl;
      method = request.getMethod();
      headers = request.getHeaders();
      body = request.hasBody() ? std::string(std::istreambuf_iterator<char>(request.getBody()), std::istreambuf_iterator<char>()) : std::string();
      sent.emplace_back(headers.get("Authorization").value_or("<none>"), body);
      if(!refused.empty() && headers.get("Authorization") == "Bearer " + refused) {
	return Response(Status::UNAUTHORIZED).body("refused");
      }
      return response;
    }
  };

  /*! Token renewed when it is refused: token-1, token-2, ... */
  class CountedToken: public anch::rest::RenewableToken {
  public:
    int current = 1;
    bool renewable = true;
    bool available = true;
    std::vector<std::string> invalidated;

    virtual std::string get() override {
      if(!available) {
	throw std::runtime_error("No token");
      }
      return "token-" + std::to_string(current);
    }

    virtual void invalidate(std::string_view token) override {
      invalidated.emplace_back(token);
      if(renewable && token == "token-" + std::to_string(current)) {
	++current;
      }
    }
  };

  /*! Stream which can not seek (pipe, socket, ...) */
  class ForwardInput: private std::streambuf, public std::istream {
  private:
    std::string _content;

  public:
    explicit ForwardInput(std::string content): std::istream(static_cast<std::streambuf*>(this)), _content(std::move(content)) {
      setg(_content.data(), _content.data(), _content.data() + _content.size());
    }
  };

  /*! Client and its transport */
  struct Fixture {
    FakeTransport* transport;
    Client client;

    explicit Fixture(std::string_view baseUrl = "http://localhost:8080/api/"):
      transport(new FakeTransport()),
      client(std::unique_ptr<anch::rest::Transport>(transport), baseUrl) {
    }
  };

  template<typename E, typename F>
  bool
  throws(F function) {
    try {
      function();
    } catch(const E&) {
      return true;
    }
    return false;
  }

}
// Fake transport -

struct Pet {
  uint64_t id;
  std::string name;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id)
      .registerField("name", &Pet::name)
      ;
  }
};

struct Owner {
  std::string name;
  std::optional<std::string> email;
};

template<>
struct anch::Mapping<Owner> {
  static void
  registerObject(anch::ObjectMapper<Owner> auto& mapper) {
    mapper
      .registerField("name", &Owner::name, anch::val::required, anch::val::minLength(1), anch::val::maxLength(10))
      .registerField("email", &Owner::email, anch::val::format("email"))
      ;
  }
};

// Form mapping +
struct UploadPhoto {
  std::string description;
  std::optional<uint32_t> age;
  std::vector<std::string> tags;
  anch::rest::Part photo;
  std::optional<Pet> pet;
};

template<>
struct anch::rest::FormMapper<UploadPhoto> {
  static void
  toForm(const UploadPhoto& value, anch::rest::Form& form, anch::codec::Side side) {
    anch::rest::addFormField(form, "description", value.description);
    anch::rest::addFormField(form, "age", value.age);
    anch::rest::addFormField(form, "tags", value.tags);
    anch::rest::addFormFile(form, "photo", value.photo);
    if(value.pet) {
      anch::rest::addJsonFormField(form, "pet", *value.pet, side);
    }
  }

  static void
  fromForm(UploadPhoto& value, const anch::rest::Form& form, anch::codec::Side side) {
    value.description = anch::rest::requiredFormField<std::string>(form, "description");
    value.age = anch::rest::formField<uint32_t>(form, "age");
    value.tags = anch::rest::formFields<std::string>(form, "tags");
    value.photo = anch::rest::requiredFormFile(form, "photo");
    value.pet = anch::rest::jsonFormField<Pet>(form, "pet", side);
  }
};
// Form mapping -

void
testFormatPath() {
  anch::ut::assertThat(Client::formatPath("/owners/{owner}/pets/{id}", {"a b/c", "42"}) == "/owners/a%20b%2Fc/pets/42",
		       "Unexpected path '{}'", Client::formatPath("/owners/{owner}/pets/{id}", {"a b/c", "42"}));
  anch::ut::assertThat(throws<std::invalid_argument>([]() { Client::formatPath("/pets/{id}", {}); }), "Missing parameter has to be refused");
  anch::ut::assertThat(throws<std::invalid_argument>([]() { Client::formatPath("/pets", {"1"}); }), "Extra parameter has to be refused");
  anch::ut::assertThat(throws<std::invalid_argument>([]() { Client::formatPath("/pets/{id", {"1"}); }), "Unclosed placeholder has to be refused");
}

void
testUrl() {
  Fixture fixture;
  fixture.client.get("/pets/{id}", 42).query("name", "Rex & co").query("limit", 10).query("all", true).send();
  anch::ut::assertThat(fixture.transport->url == "http://localhost:8080/api/pets/42?name=Rex%20%26%20co&limit=10&all=true",
		       "Unexpected URL '{}'", fixture.transport->url);
  fixture.client.del("pets").send();
  anch::ut::assertThat(fixture.transport->url == "http://localhost:8080/api/pets" && fixture.transport->method == Method::DELETE,
		       "Unexpected URL '{}'", fixture.transport->url);
}

void
testHeaders() {
  Fixture fixture;
  fixture.client.header("X-Tenant", "anch");
  fixture.client.get("/pets").send();
  anch::ut::assertThat(fixture.transport->headers.get("User-Agent") == "anch-rest" && fixture.transport->headers.get("X-Tenant") == "anch",
		       "Default headers have to be sent");
  fixture.client.get("/pets").header("user-agent", "test").accept<Json>().accept<Text>().send();
  anch::ut::assertThat(fixture.transport->headers.get("User-Agent") == "test", "Request header has to override default header");
  anch::ut::assertThat(fixture.transport->headers.format("Accept") == "application/json, text/plain", "Unexpected Accept '{}'",
		       fixture.transport->headers.format("Accept").value_or(""));
}

void
testBody() {
  Fixture fixture;
  fixture.client.post("/pets").body<Json>(Pet{7, "Rex"}).send();
  anch::ut::assertThat(fixture.transport->body == "{\"id\":7,\"name\":\"Rex\"}" && fixture.transport->headers.get("Content-Type") == "application/json",
		       "Unexpected body '{}'", fixture.transport->body);
}

void
testCodecMediaType() {
  Fixture fixture;
  fixture.transport->response = Response().contentType("multipart/x-test; boundary=srv").body("data");
  std::string result = fixture.client.post("/echo").body<Bounded>(std::string("hi")).accept<Bounded>().as<std::string>();
  std::optional<anch::codec::MediaType> type = anch::codec::MediaType::parse(fixture.transport->headers.get("Content-Type").value_or(""));
  anch::ut::assertThat(type && type->essence() == "multipart/x-test" && type->getParameter("boundary") == "b2",
		       "Unexpected request content type '{}'", fixture.transport->headers.get("Content-Type").value_or(""));
  anch::ut::assertThat(fixture.transport->body == "--b2 client hi", "Unexpected request body '{}'", fixture.transport->body);
  anch::ut::assertThat(result == "srv client data", "Response has to be read with its content type parameters, found '{}'", result);
}

void
testForm() {
  Fixture fixture;
  fixture.client.post("/login").body<anch::rest::FormUrlEncoded>(anch::rest::Form().add("user", "rex").add("password", "s3cr&t")).send();
  anch::ut::assertThat(fixture.transport->headers.get("Content-Type") == "application/x-www-form-urlencoded"
		       && fixture.transport->body == "user=rex&password=s3cr%26t", "Unexpected request body '{}'", fixture.transport->body);
  fixture.transport->response = Response().contentType("application/x-www-form-urlencoded").body("token=abc+def");
  anch::rest::Form form = fixture.client.get("/token").accept<anch::rest::FormUrlEncoded>().as<anch::rest::Form>();
  anch::ut::assertThat(form.field("token") == "abc def", "Unexpected token '{}'", form.field("token").value_or(""));
}

void
testMultipart() {
  Fixture fixture;
  anch::rest::Form form;
  form.add("description", "Rex").addFile("photo", "rex.png", anch::codec::MediaType("image", "png"), "PNG...");
  fixture.client.post("/pets/{id}/photo", 1).body<anch::rest::Multipart>(form).send();
  std::optional<anch::codec::MediaType> type = anch::codec::MediaType::parse(fixture.transport->headers.get("Content-Type").value_or(""));
  anch::ut::assertThat(type && type->essence() == "multipart/form-data" && type->getParameter("boundary"), "Unexpected content type '{}'",
		       fixture.transport->headers.get("Content-Type").value_or(""));
  const std::string delimiter = "--" + std::string(*type->getParameter("boundary"));
  anch::ut::assertThat(fixture.transport->body == delimiter + "\r\nContent-Disposition: form-data; name=\"description\"\r\n\r\nRex\r\n"
		       + delimiter + "\r\nContent-Disposition: form-data; name=\"photo\"; filename=\"rex.png\"\r\nContent-Type: image/png\r\n\r\nPNG...\r\n"
		       + delimiter + "--\r\n", "Unexpected body '{}'", fixture.transport->body);
  fixture.transport->response = Response().contentType("multipart/form-data; boundary=srv")
    .body("--srv\r\nContent-Disposition: form-data; name=\"id\"\r\n\r\n42\r\n--srv--\r\n");
  anch::rest::Form result = fixture.client.get("/card").accept<anch::rest::Multipart>().as<anch::rest::Form>();
  anch::ut::assertThat(result.field("id") == "42", "Unexpected response form");
}

void
testMultipartStream() {
  // File parts are streamed by the transport with Content-Length
  const std::filesystem::path path = std::filesystem::current_path() / "client-stream.bin";
  {
    std::ofstream out(path, std::ios::binary);
    out << std::string(100000, 'z');
  }
  Fixture fixture;
  anch::rest::Form form;
  form.add("description", "Rex").add(anch::rest::Part::fromFile("photo", path, anch::codec::MediaType("image", "png")));
  fixture.client.post("/photo").body<anch::rest::Multipart>(form).send();
  std::filesystem::remove(path);
  anch::ut::assertThat(fixture.transport->headers.get("Content-Length") == std::to_string(fixture.transport->body.size()),
		       "Content-Length {} expected, found '{}'", fixture.transport->body.size(),
		       fixture.transport->headers.get("Content-Length").value_or(""));
  anch::ut::assertThat(fixture.transport->body.find(std::string(100000, 'z')) != std::string::npos
		       && fixture.transport->body.find("filename=\"client-stream.bin\"") != std::string::npos, "File has to be sent");
}

void
testRawBody() {
  Fixture fixture;
  fixture.client.put("/blobs/{id}", 7).body(std::make_unique<std::istringstream>(std::string(1000, 'b')), "image/png", 1000).send();
  anch::ut::assertThat(fixture.transport->method == Method::PUT && fixture.transport->body == std::string(1000, 'b')
		       && fixture.transport->headers.get("Content-Type") == "image/png" && fixture.transport->headers.get("Content-Length") == "1000",
		       "Unexpected raw body request");
  fixture.client.post("/blobs").body(std::make_unique<std::istringstream>("abc"), "application/octet-stream").send();
  anch::ut::assertThat(fixture.transport->body == "abc" && !fixture.transport->headers.has("Content-Length"),
		       "Body without size has no Content-Length");
}

void
testFormMapper() {
  Fixture fixture;
  UploadPhoto upload{"Rex", std::nullopt, {"a"}, anch::rest::Part("x", "rex.png", anch::codec::MediaType("image", "png"), "PNG"), std::nullopt};
  fixture.client.post("/pets/{id}/photo", 1).body<anch::rest::Multipart>(upload).send();
  std::optional<anch::codec::MediaType> type = anch::codec::MediaType::parse(fixture.transport->headers.get("Content-Type").value_or(""));
  anch::ut::assertThat(type && type->essence() == "multipart/form-data" && type->getParameter("boundary"), "Unexpected content type");
  std::istringstream input(fixture.transport->body);
  anch::rest::Form form;
  anch::rest::Multipart::deserialize(form, input, *type, anch::codec::Side::SERVER);
  anch::ut::assertThat(form.size() == 3 && form.field("description") == "Rex" && !form.has("age") && form.field("tags") == "a"
		       && form.part("photo")->getFilename() == "rex.png", "Unexpected sent form");
  bool refused = false;
  try {
    fixture.client.post("/pets/{id}/photo", 1).body<anch::rest::FormUrlEncoded>(upload).send();
  } catch(const std::invalid_argument&) {
    refused = true;
  }
  anch::ut::assertThat(refused, "File can not be URL-encoded");
}

void
testAs() {
  Fixture fixture;
  fixture.transport->response = Response().contentType("application/json; charset=utf-8").body("{\"id\":1,\"name\":\"Rex\"}");
  Pet pet = fixture.client.get("/pets/{id}", 1).accept<Text>().accept<Json>().as<Pet>();
  anch::ut::assertThat(pet.id == 1 && pet.name == "Rex", "Unexpected pet");
  fixture.transport->response = Response().contentType("text/plain").body("plop");
  anch::ut::assertThat(fixture.client.get("/pets/1").accept<Json>().accept<Text>().as<std::string>() == "plop", "text/plain has to be read with Text");
  anch::ut::assertThat(throws<std::runtime_error>([&]() { fixture.client.get("/pets/1").accept<Json>().as<Pet>(); }),
		       "Not accepted content type has to be refused");
}

void
testHttpError() {
  Fixture fixture;
  fixture.transport->response = Response(Status::NOT_FOUND).contentType("text/plain").body("no pet");
  try {
    fixture.client.get("/pets/{id}", 2).accept<Json>().as<Pet>();
  } catch(const HttpError& e) {
    anch::ut::assertThat(e.getStatus() == Status::NOT_FOUND && e.getResponse().content() == "no pet", "Error response has to be kept");
    anch::ut::assertThat(std::string(e.what()) == "HTTP 404 Not Found", "Unexpected message '{}'", e.what());
    anch::ut::assertThat(fixture.client.get("/pets/2").send().getStatus() == Status::NOT_FOUND, "send() must not throw");
    anch::ut::assertThat(throws<HttpError>([&]() { fixture.client.del("/pets/2").execute(); }), "execute() has to throw");
    return;
  }
  anch::ut::assertThat(false, "HttpError expected");
}

void
testFilters() {
  Fixture fixture;
  std::vector<std::string> calls;
  fixture.client.filter([&calls](Request& request, const anch::rest::Next& next) {
    calls.push_back("first");
    Response response = next(request);
    response.header("X-Filtered", "1");
    return response;
  });
  fixture.client.filter(anch::rest::bearerAuth("token"));
  fixture.client.filter([&calls](Request& request, const anch::rest::Next& next) {
    calls.push_back("last " + std::string(request.getHeaders().get("Authorization").value_or("")));
    return next(request);
  });
  Response response = fixture.client.get("/pets").send();
  anch::ut::assertThat(calls == std::vector<std::string>({"first", "last Bearer token"}), "Filters have to be executed in order");
  anch::ut::assertThat(response.getHeaders().has("X-Filtered"), "Filter has to change response");
}

void
testPropagateAuth() {
  auto authorization = [](Fixture& fixture) {
    return std::string(fixture.transport->headers.get("Authorization").value_or("<none>"));
  };
  // Token of the request being served
  Fixture fixture;
  fixture.client.filter(anch::rest::propagateAuth([]() { return std::string("service-token"); }));
  anch::rest::Principal caller{.name = "alice", .scheme = "Bearer", .token = "alice-token"};
  {
    anch::rest::SecurityContext::Scope scope(&caller);
    fixture.client.get("/").send();
    anch::ut::assertThat(authorization(fixture) == "Bearer alice-token", "Caller token expected: '{}'", authorization(fixture));
    // Overridden by the call
    fixture.client.get("/").header("Authorization", "Bearer other").send();
    anch::ut::assertThat(authorization(fixture) == "Bearer other", "Call header expected: '{}'", authorization(fixture));
  }
  // Fallback without principal or without token (Basic)
  fixture.client.get("/").send();
  anch::ut::assertThat(authorization(fixture) == "Bearer service-token", "Fallback token expected: '{}'", authorization(fixture));
  anch::rest::Principal basic{.name = "bob", .scheme = "Basic"};
  {
    anch::rest::SecurityContext::Scope scope(&basic);
    fixture.client.get("/").send();
    anch::ut::assertThat(authorization(fixture) == "Bearer service-token", "Basic credentials must not be propagated: '{}'", authorization(fixture));
  }
  // Without fallback: anonymous call
  Fixture anonymous;
  anonymous.client.filter(anch::rest::propagateAuth());
  anonymous.client.get("/").send();
  anch::ut::assertThat(authorization(anonymous) == "<none>", "No authorization expected: '{}'", authorization(anonymous));
  // Overridden by a filter declared after
  Fixture overridden;
  overridden.client.filter(anch::rest::propagateAuth()).filter(anch::rest::bearerAuth("forced"));
  {
    anch::rest::SecurityContext::Scope scope(&caller);
    overridden.client.get("/").send();
  }
  anch::ut::assertThat(authorization(overridden) == "Bearer forced", "Later filter has to override: '{}'", authorization(overridden));
}

void
testBasicAuth() {
  Fixture fixture;
  fixture.client.filter(anch::rest::basicAuth("Aladdin", "open sesame"));
  fixture.client.get("/").send();
  anch::ut::assertThat(fixture.transport->headers.get("Authorization") == "Basic QWxhZGRpbjpvcGVuIHNlc2FtZQ==", "Unexpected Basic authorization");
}

void
testAuthFilters() {
  // Token provider called for each request
  Fixture fixture;
  int calls = 0;
  fixture.client.filter(anch::rest::bearerAuth([&calls]() { return "token-" + std::to_string(++calls); }));
  fixture.client.get("/").send();
  fixture.client.get("/").send();
  anch::ut::assertThat(fixture.transport->headers.get("Authorization") == "Bearer token-2" && calls == 2,
		       "Unexpected authorization '{}'", fixture.transport->headers.get("Authorization").value_or(""));
  // Invalid token of the provider: request is not sent
  Fixture invalid;
  invalid.client.filter(anch::rest::bearerAuth([]() { return std::string("bad token\r\nX-Injected: 1"); }));
  anch::ut::assertThat(throws<std::invalid_argument>([&invalid]() { invalid.client.get("/").send(); }), "Invalid token has to be refused");
  anch::ut::assertThat(!invalid.transport->headers.has("Authorization"), "Request must not be sent");
  // Invalid credentials
  anch::ut::assertThat(throws<std::invalid_argument>([]() { anch::rest::bearerAuth(anch::rest::TokenProvider()); }), "Empty provider has to be refused");
  for(std::string_view token : {"", "a b", "=abc", "a\nb", "a\"b"}) {
    anch::ut::assertThat(throws<std::invalid_argument>([token]() { anch::rest::bearerAuth(token); }), "Token '{}' has to be refused", token);
  }
  anch::ut::assertThat(throws<std::invalid_argument>([]() { anch::rest::basicAuth("a:b", "pwd"); }), "User with ':' has to be refused");
  anch::ut::assertThat(throws<std::invalid_argument>([]() { anch::rest::basicAuth("a", "p\r\nwd"); }), "Control characters have to be refused");
  anch::rest::basicAuth("Aladdin", "open:sesame");
  anch::rest::bearerAuth("abc-._~+/xyz==");
}

void
testRenewableToken() {
  using Sent = std::vector<std::pair<std::string, std::string>>;
  const auto check = [](const Fixture& fixture, const Response& response, Status status, const Sent& sent, std::string_view what) {
    anch::ut::assertThat(response.getStatus() == status, "{}: status {}", what, anch::rest::code(response.getStatus()));
    anch::ut::assertThat(fixture.transport->sent == sent, "{}: {} requests, last one '{}' '{}'", what, fixture.transport->sent.size(),
			 fixture.transport->sent.back().first, fixture.transport->sent.back().second);
    fixture.transport->sent.clear();
  };
  const auto token = std::make_shared<CountedToken>();
  Fixture fixture;
  fixture.client.filter(anch::rest::bearerAuth(token));
  int filtered = 0;
  fixture.client.filter([&filtered](Request& request, const anch::rest::Next& next) {
    ++filtered;
    return next(request);
  });
  check(fixture, fixture.client.get("/").send(), Status::OK, {{"Bearer token-1", ""}}, "Accepted token");
  // Refused token: renewed, request is sent again with its body
  fixture.transport->refused = "token-1";
  filtered = 0;
  check(fixture, fixture.client.post("/").body("content", "text/plain").send(), Status::OK,
	{{"Bearer token-1", "content"}, {"Bearer token-2", "content"}}, "Body in memory");
  anch::ut::assertThat(filtered == 2, "Next filters are executed each time: {}", filtered);
  check(fixture, fixture.client.get("/").send(), Status::OK, {{"Bearer token-2", ""}}, "Renewed token is kept");
  // Body which does not start at the beginning of its stream
  fixture.transport->refused = "token-2";
  auto input = std::make_unique<std::istringstream>("skipped content");
  input->ignore(8);
  check(fixture, fixture.client.post("/").body(std::move(input), "text/plain").send(), Status::OK,
	{{"Bearer token-2", "content"}, {"Bearer token-3", "content"}}, "Body inside a stream");
  // Empty body
  fixture.transport->refused = "token-3";
  check(fixture, fixture.client.post("/").body("", "text/plain").send(), Status::OK,
	{{"Bearer token-3", ""}, {"Bearer token-4", ""}}, "Empty body");
  // Multipart body with a file
  const std::filesystem::path path = std::filesystem::current_path() / "client-replay.bin";
  std::ofstream(path, std::ios::binary) << std::string(100000, 'z');
  anch::rest::Form form;
  form.add("description", "Rex").add(anch::rest::Part::fromFile("photo", path, anch::codec::MediaType("image", "png")));
  fixture.transport->refused = "token-4";
  const Response photo = fixture.client.post("/photo").body<anch::rest::Multipart>(form).send();
  std::filesystem::remove(path);
  const Sent parts = fixture.transport->sent;
  anch::ut::assertThat(photo.getStatus() == Status::OK && parts.size() == 2 && parts[0].second == parts[1].second
		       && parts[0].second.find(std::string(100000, 'z')) != std::string::npos, "Multipart body: {} requests", parts.size());
  fixture.transport->sent.clear();
  // Body which can not be read again: 401 is returned, next request uses another token
  fixture.transport->refused = "token-5";
  Response response = fixture.client.post("/").body(std::make_unique<ForwardInput>("content"), "text/plain").send();
  anch::ut::assertThat(response.content() == "refused", "Response of the server expected: '{}'", response.content());
  check(fixture, response, Status::UNAUTHORIZED, {{"Bearer token-5", "content"}}, "Forward only stream");
  check(fixture, fixture.client.get("/").send(), Status::OK, {{"Bearer token-6", ""}}, "Next request");
  // Every token is refused: request is sent twice only
  fixture.transport->refused.clear();
  fixture.transport->response = Response(Status::UNAUTHORIZED);
  check(fixture, fixture.client.get("/").send(), Status::UNAUTHORIZED, {{"Bearer token-6", ""}, {"Bearer token-7", ""}}, "Refused tokens");
  // No other token: 401 is returned at once
  token->renewable = false;
  check(fixture, fixture.client.get("/").send(), Status::UNAUTHORIZED, {{"Bearer token-7", ""}}, "Same token");
  // Renewal error: 401 is returned, the next request raises the error
  fixture.client.filter([&token](Request& request, const anch::rest::Next& next) {
    token->available = false;
    return next(request);
  });
  check(fixture, fixture.client.get("/").send(), Status::UNAUTHORIZED, {{"Bearer token-7", ""}}, "Renewal error");
  anch::ut::assertThat(throws<std::runtime_error>([&fixture]() { fixture.client.get("/").send(); }) && fixture.transport->sent.empty(),
		       "Error of the token expected");
  // Body replaced by a next filter: not transformed twice
  const auto other = std::make_shared<CountedToken>();
  Fixture transformed;
  transformed.client.filter(anch::rest::bearerAuth(other)).filter([](Request& request, const anch::rest::Next& next) {
    std::string content(std::istreambuf_iterator<char>(request.getBody()), std::istreambuf_iterator<char>());
    request.setBody('<' + content + '>');
    return next(request);
  });
  transformed.transport->refused = "token-1";
  check(transformed, transformed.client.post("/").body("content", "text/plain").send(), Status::UNAUTHORIZED,
	{{"Bearer token-1", "<content>"}}, "Transformed body");
  // Other errors are not authentication errors
  transformed.transport->response = Response(Status::FORBIDDEN);
  check(transformed, transformed.client.post("/").body("content", "text/plain").send(), Status::FORBIDDEN,
	{{"Bearer token-2", "<content>"}}, "Forbidden");
  // Propagation: token of the service is renewed, token of the caller is not
  const auto service = std::make_shared<CountedToken>();
  Fixture propagated;
  propagated.client.filter(anch::rest::propagateAuth(service));
  propagated.transport->refused = "token-1";
  check(propagated, propagated.client.get("/").send(), Status::OK, {{"Bearer token-1", ""}, {"Bearer token-2", ""}}, "Service token");
  propagated.transport->refused = "alice-token";
  anch::rest::Principal caller{.name = "alice", .scheme = "Bearer", .token = "alice-token"};
  {
    anch::rest::SecurityContext::Scope scope(&caller);
    check(propagated, propagated.client.get("/").send(), Status::UNAUTHORIZED, {{"Bearer alice-token", ""}}, "Caller token");
  }
  anch::ut::assertThat(service->invalidated == std::vector<std::string>{"token-1"}, "Caller token must not be invalidated");
  // Invalid arguments
  const std::shared_ptr<anch::rest::RenewableToken> none;
  anch::ut::assertThat(throws<std::invalid_argument>([&none]() { anch::rest::bearerAuth(none); }), "Null token has to be refused");
  anch::ut::assertThat(throws<std::invalid_argument>([&none]() { anch::rest::propagateAuth(none); }), "Null fallback has to be refused");
}

void
testConstraints() {
  Fixture fixture;
  // Invalid request is not sent
  try {
    fixture.client.post("/owners").body<Json>(Owner{"", std::nullopt}).send();
    anch::ut::fail("Invalid request should not be sent");
  } catch(const anch::json::MappingError& e) {
    std::cout << e.what() << std::endl;
    anch::ut::assertThat(e.getPath() == "/name", "Expected path '/name' ; found '{}'", e.getPath());
  }
  anch::ut::assertThat(fixture.transport->url.empty(), "Transport should not be called");
  fixture.client.post("/owners").body<Json>(Owner{"Vincent", "vincent@anch.org"}).send();
  anch::ut::assertThat(fixture.transport->body == R"({"name":"Vincent","email":"vincent@anch.org"})", "Unexpected body '{}'", fixture.transport->body);
  // Responses are trusted: constraints are not checked
  fixture.transport->response = Response().contentType("application/json").body(R"({"email":"x"})");
  Owner owner = fixture.client.get("/owners/1").accept<Json>().as<Owner>();
  anch::ut::assertThat(owner.name.empty() && owner.email == "x", "Response should be trusted");
  // Responses are read with tolerance: unknown fields and whitespaces
  fixture.transport->response = Response().contentType("application/json").body("{\n  \"name\": \"Rex\",\n  \"age\": 3,\n  \"tags\": [ \"a\", { \"b\": 1 } ]\n}");
  owner = fixture.client.get("/owners/1").accept<Json>().as<Owner>();
  anch::ut::assertThat(owner.name == "Rex", "Unexpected name '{}'", owner.name);
  // Client options can be changed
  Json::options(anch::codec::Side::CLIENT).serialize_check_constraints = false;
  fixture.client.post("/owners").body<Json>(Owner{"", std::nullopt}).send();
  anch::ut::assertThat(fixture.transport->body == R"({"name":""})", "Unexpected body '{}'", fixture.transport->body);
  Json::options(anch::codec::Side::CLIENT).serialize_check_constraints = true;
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST client unit tests")
    .description("Test client requests building with a fake transport")
    .add("format-path", testFormatPath)
    .add("url", testUrl)
    .add("headers", testHeaders)
    .add("body", testBody)
    .add("as", testAs)
    .add("codec-media-type", testCodecMediaType)
    .add("form", testForm)
    .add("multipart", testMultipart)
    .add("form-mapper", testFormMapper)
    .add("multipart-stream", testMultipartStream)
    .add("raw-body", testRawBody)
    .add("constraints", testConstraints)
    .add("http-error", testHttpError)
    .add("filters", testFilters)
    .add("auth-filters", testAuthFilters)
    .add("renewable-token", testRenewableToken)
    .add("propagate-auth", testPropagateAuth)
    .add("basic-auth", testBasicAuth)
    ;
}
