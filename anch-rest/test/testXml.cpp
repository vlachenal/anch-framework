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
#include "rest/api.hpp"

#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "codec/json.hpp"
#include "codec/xml.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::codec::Json;
using anch::codec::Xml;
using anch::codec::XmlText;
using anch::rest::Api;
using anch::rest::Body;
using anch::rest::Method;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;

// Model: one description for JSON and XML +
struct Pet {
  uint64_t id = 0;
  std::string name;
  std::vector<std::string> tags;
};

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id, anch::xml::attribute, anch::val::required)
      .registerField("name", &Pet::name, anch::val::required, anch::val::minLength(1))
      .registerField("tag", &Pet::tags)
      ;
  }
};

template<>
struct anch::xml::Element<Pet> {
  static constexpr std::string_view name = "pet";
};
// Model -

namespace {

  std::string
  bodyOf(const Response& response) {
    std::ostringstream out;
    response.writeBody(out);
    return out.str();
  }

  Response
  call(Api& api, Method method, std::string_view target, std::string_view accept, std::string_view contentType = "",
       std::optional<std::string> body = std::nullopt) {
    Request request(method, target);
    request.getHeaders().set("Accept", accept);
    if(!contentType.empty()) {
      request.getHeaders().set("Content-Type", contentType);
    }
    if(body) {
      request.setBody(*body);
    }
    return api.handle(request);
  }

  void
  expectStatus(const Response& response, Status expected) {
    anch::ut::assertThat(response.getStatus() == expected, "Expected status {}, found {}: {}",
			 anch::rest::code(expected), anch::rest::code(response.getStatus()), bodyOf(response));
  }

  Api
  petsApi() {
    Api api;
    api.get("/pets/{id}", [](uint64_t id) { return Pet{id, "Rex", {"dog"}}; }).produces<Json>().produces<Xml>();
    api.get("/pets", []() { return std::vector<Pet>{{1, "Rex", {}}, {2, "Médor", {}}}; })
      .produces<Xml>().produces<XmlText>();
    api.post("/pets", [](Body<Pet> pet) {
      return Response(Status::CREATED).body(pet->name + " " + std::to_string(pet->tags.size()));
    }).consumes<Json>().consumes<Xml>().consumes<XmlText>();
    return api;
  }

}

void
testProduces() {
  Api api = petsApi();
  Response xml = call(api, Method::GET, "/pets/1", "application/xml");
  expectStatus(xml, Status::OK);
  anch::ut::assertThat(xml.getHeaders().get("Content-Type") == "application/xml"
		       && bodyOf(xml) == "<?xml version=\"1.0\" encoding=\"UTF-8\"?><pet id=\"1\"><name>Rex</name>"
		       "<tag>dog</tag></pet>", "XML expected: '{}'", bodyOf(xml));
  Response json = call(api, Method::GET, "/pets/1", "application/json;q=0.9, application/xml;q=0.5");
  anch::ut::assertThat(json.getHeaders().get("Content-Type") == "application/json", "JSON expected: '{}'", bodyOf(json));
  Response list = call(api, Method::GET, "/pets", "text/xml");
  anch::ut::assertThat(list.getHeaders().get("Content-Type") == "text/xml"
		       && bodyOf(list).find("<items><pet id=\"1\"><name>Rex</name></pet><pet id=\"2\">") != std::string::npos,
		       "text/xml list expected: '{}'", bodyOf(list));
}

void
testConsumes() {
  Api api = petsApi();
  Response created = call(api, Method::POST, "/pets", "*/*", "application/xml; charset=utf-8",
			  "<pet id=\"7\"><name>Médor</name><tag>a</tag><tag>b</tag></pet>");
  expectStatus(created, Status::CREATED);
  anch::ut::assertThat(bodyOf(created) == "Médor 2", "Unexpected created pet '{}'", bodyOf(created));
  expectStatus(call(api, Method::POST, "/pets", "*/*", "text/xml", "<pet id=\"8\"><name>Félix</name></pet>"),
	       Status::CREATED);
  expectStatus(call(api, Method::POST, "/pets", "*/*", "application/json", "{\"id\":9,\"name\":\"Rex\"}"),
	       Status::CREATED);
  // Invalid bodies: the error gives the path of the invalid value
  Response invalid = call(api, Method::POST, "/pets", "*/*", "application/xml", "<pet id=\"7\"><name></name></pet>");
  expectStatus(invalid, Status::BAD_REQUEST);
  anch::ut::assertThat(bodyOf(invalid).find("/pet/name") != std::string::npos, "Path expected: '{}'", bodyOf(invalid));
  expectStatus(call(api, Method::POST, "/pets", "*/*", "application/xml", "<pet><name>Rex</name></pet>"),
	       Status::BAD_REQUEST);
  expectStatus(call(api, Method::POST, "/pets", "*/*", "application/xml", "<dog id=\"1\"/>"), Status::BAD_REQUEST);
  expectStatus(call(api, Method::POST, "/pets", "*/*", "application/xml",
		    "<!DOCTYPE pet [<!ENTITY a \"b\">]><pet id=\"1\"><name>&a;</name></pet>"), Status::BAD_REQUEST);
  // Bodies are limited to 2 MiB
  const std::string name(2 * 1024 * 1024, 'a');
  expectStatus(call(api, Method::POST, "/pets", "*/*", "application/xml", "<pet id=\"1\"><name>" + name + "</name></pet>"),
	       Status::CONTENT_TOO_LARGE);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH REST XML unit tests")
    .description("Test AnCH REST API with XML bodies (anch-codec-xml)")
    .add("produces", testProduces)
    .add("consumes", testConsumes)
    ;
}
