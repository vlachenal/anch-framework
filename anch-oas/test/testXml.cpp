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
// Models and endpoints generated from library.json (xml objects, application/xml and text/xml bodies)
#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "library-client.hpp"
#include "library-server.hpp"

#include "json/json.hpp"
#include "rest/api.hpp"
#include "rest/client.hpp"
#include "rest/request.hpp"
#include "rest/response.hpp"
#include "rest/transport.hpp"
#include "xml/xml.hpp"
#ifdef ANCH_OAS_TEST_XSD
#include "schemas.hpp"

#include "oas/modelGenerator.hpp"
#include "oas/spec.hpp"
#include "xsd/generator.hpp"
#include "xsd/validator.hpp"
#endif

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::rest::Method;
using anch::rest::Request;
using anch::rest::Response;
using anch::rest::Status;
using library::model::Book;
using library::model::BookFormat;
using library::model::Publisher;

namespace {

  Book
  dune() {
    Book book;
    book.isbn = "978-0-441-01359-3";
    book.format = BookFormat::EBOOK;
    book.title = "Dune";
    book.authors = {"Frank Herbert"};
    book.tags = {"sf", "classic"};
    book.published = anch::date::Date(1965, 8, 1);
    book.publisher = Publisher{"Chilton", "US"};
    book.note = "first volume";
    return book;
  }

  /*! Document written by the generated models: XML names, attributes, wrapped arrays, namespaces */
  const std::string DUNE = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    "<book xmlns=\"urn:example:library\" isbn=\"978-0-441-01359-3\" format=\"ebook\"><title>Dune</title>"
    "<authors><author>Frank Herbert</author></authors><tag>sf</tag><tag>classic</tag><published>1965-08-01</published>"
    "<publisher country=\"US\"><label>Chilton</label></publisher>"
    "<note xmlns=\"urn:example:notes\">first volume</note></book>";

  /*! Library service implementation (in memory) */
  class Library: public library::model::LibraryService {
  public:
    std::vector<Book> books = {dune()};

    virtual std::vector<Book> listBooks() override {
      return books;
    }

    virtual Book addBook(const Book& body) override {
      books.push_back(body);
      return body;
    }

    virtual std::optional<Book> getBook(const std::string& isbn) override {
      for(const Book& book : books) {
	if(book.isbn == isbn) {
	  return book;
	}
      }
      return std::nullopt;
    }

    virtual void replaceBook(const std::string& isbn, const Book& body) override {
      for(Book& book : books) {
	if(book.isbn == isbn) {
	  book = body;
	}
      }
    }

    virtual void setCover([[maybe_unused]] const std::string& isbn, [[maybe_unused]] std::istream& body,
			  [[maybe_unused]] std::string_view contentType) override {
      // Raw body: not read
    }
  };

  /*! Transport which calls the API directly (no network) */
  class ApiTransport: public anch::rest::Transport {
  private:
    anch::rest::Api& _api;
    std::string _base;

  public:
    ApiTransport(anch::rest::Api& api, std::string base): _api(api), _base(std::move(base)) {
    }

    virtual Response send(const std::string& url, const Request& request) override {
      Request copy(request.getMethod(), std::string_view(url).substr(_base.size()));
      copy.getHeaders() = request.getHeaders();
      if(request.hasBody()) {
	copy.setBody(std::string(std::istreambuf_iterator<char>(request.getBody()), std::istreambuf_iterator<char>()));
      }
      return _api.handle(copy);
    }
  };

  Response
  call(anch::rest::Api& api, Method method, std::string_view target, std::string_view contentType,
       std::optional<std::string> body, std::string_view accept) {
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

}

void
testModels() {
  const std::string written = anch::xml::serialize(dune());
  anch::ut::assertThat(written == DUNE, "Written: {}", written);
  std::istringstream input(DUNE);
  anch::ut::assertThat(anch::xml::deserialize<Book>(input) == dune(), "Book is not read");
  // Constraints of the document
  std::istringstream invalid(R"(<book xmlns="urn:example:library" isbn="1"><title>Dune</title>)"
			     R"(<authors><author>a</author><author>b</author><author>c</author><author>d</author></authors></book>)");
  try {
    anch::xml::deserialize<Book>(invalid);
    anch::ut::fail("maxItems should be checked");
  } catch(const anch::xml::MappingError& error) {
    anch::ut::assertThat(error.getPath() == "/book/authors", "Unexpected path {}", error.getPath());
  }
}

void
testJsonNames() {
  // XML names do not change JSON
  const std::string json = anch::json::serialize(dune());
  for(std::string_view part : {R"("authors":["Frank Herbert"])", R"("tags":["sf","classic"])",
			       R"("publisher":{"name":"Chilton","country":"US"})"}) {
    anch::ut::assertThat(json.find(part) != std::string::npos, "'{}' not found in {}", part, json);
  }
}

void
testSchema() {
#ifdef ANCH_OAS_TEST_XSD
  // Schemas of the generated models validate their documents
  const anch::xsd::Validator validator(anch::xsd::generate<Book>().schemas);
  validator.validate(DUNE);
  Book minimal;
  minimal.isbn = "1";
  minimal.title = "T";
  validator.validate(anch::xml::serialize(minimal));
#endif
}

#ifdef ANCH_OAS_TEST_XSD
namespace {

  /*!
   * Check that the schemas of an OpenAPI document (files written by anch-oas-gen --xsd, and generation in this test) are
   * the ones that anch::xsd::generate gives for the compiled models (every model is a root, in the declaration order)
   *
   * \tparam T the models, in the declaration order
   *
   * \param name the name of the document and of the generated files
   * \param count the expected number of schemas
   *
   * \return the schemas
   */
  template<typename... T>
  anch::xsd::Generated
  checkSchemas(const std::string& name, std::size_t count) {
    anch::xsd::GenerationOptions options;
    options.location = [&name](std::string_view uri) {
      return uri.empty() ? name + ".xsd" : anch::xsd::defaultLocation(uri);
    };
    anch::xsd::Generated generated = anch::xsd::generate<T...>(options);
    std::ifstream document(std::string(ANCH_OAS_TEST_SPECS_DIR) + "/" + name + ".json");
    anch::oas::ModelOptions generation;
    generation.name = name;
    generation.xsd = true;
    const anch::oas::GeneratedModels models = anch::oas::generateModels(anch::oas::parse(document), generation);
    const auto& schemas = generated.schemas.schemas();
    anch::ut::assertThat(schemas.size() == count && models.schemas.size() == count, "{} schemas expected: {} and {}", count,
			 schemas.size(), models.schemas.size());
    anch::xml::MappingOptions writing;
    writing.prettify_nbs = 2;
    std::size_t index = 0;
    for(const auto& [uri, schema] : schemas) {
      std::ifstream input(std::string(ANCH_OAS_TEST_MODELS_DIR) + "/" + schema.location);
      anch::ut::assertThat(input.good(), "{} not generated", schema.location);
      const std::string written((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
      const std::string expected = anch::xsd::write(schema, writing);
      anch::ut::assertThat(written == expected, "{} differs:\n{}\nexpected:\n{}", schema.location, written, expected);
      const anch::oas::GeneratedSchema& model = models.schemas[index++];
      anch::ut::assertThat(model.ns == uri && model.location == schema.location && model.content == expected,
			   "{} ({}) differs:\n{}\nexpected:\n{}", model.location, model.ns, model.content, expected);
    }
    // What the schemas do not express is reported in the same way
    for(const std::string& warning : generated.warnings) {
      anch::ut::assertThat(std::find(models.warnings.begin(), models.warnings.end(), warning) != models.warnings.end(),
			   "Warning '{}' expected", warning);
    }
    return generated;
  }

}
#endif

void
testSchemasTypes() {
#ifdef ANCH_OAS_TEST_XSD
  using namespace schemas::model;
  const anch::xsd::Validator validator(checkSchemas<Scalars, Collections, Derived, Tree>("schemas", 3).schemas);
  Scalars scalars;
  scalars.text = "a";
  scalars.small = std::numeric_limits<int32_t>::min();
  scalars.large = std::numeric_limits<int64_t>::max();
  scalars.floats = 16777216.F; // 16777217 is not a float
  scalars.doubles = 1e300;
  scalars.longs = std::numeric_limits<int64_t>::min();
  scalars.only = false;
  scalars.day = anch::date::Date(2026, 11, 30);
  scalars.color = Color::DARK_BLUE;
  validator.validate(anch::xml::serialize(scalars));
  Collections collections;
  collections.integers = {1, 2};
  collections.days = {anch::date::Date(2026, 11, 30), anch::date::Date(2026, 12, 1)};
  collections.colors = {Color::RED, Color::GREEN};
  collections.byName = {{"first", scalars}};
  collections.counts = {{"a", 0.5}};
  validator.validate(anch::xml::serialize(collections));
  // Values refused by the constraints of the document
  scalars.floats = 2.F;
  for(const std::string& document : {anch::xml::serialize(scalars), std::string("<Collections/>")}) {
    try {
      validator.validate(document);
      anch::ut::fail("Invalid document accepted: " + document);
    } catch(const anch::xml::MappingError&) {
      // Expected
    }
  }
#endif
}

void
testGeneratedSchemas() {
#ifdef ANCH_OAS_TEST_XSD
  const anch::xsd::Generated generated = checkSchemas<Publisher, Book, library::model::Stock>("library", 4);
  // The schemas validate the documents of the models
  const anch::xsd::Validator validator(generated.schemas);
  library::model::Stock stock;
  stock.quantity = 10;
  stock.locations = {"A1"};
  stock.counts = {{"a", 2}};
  stock.books = {dune()};
  validator.validate(anch::xml::serialize(stock));
#endif
}

void
testServer() {
  Library library;
  anch::rest::Api api;
  library::model::registerEndpoints(api, library);
  api.validate();
  Response response = call(api, Method::GET, "/books/978-0-441-01359-3", "", std::nullopt, "application/xml");
  anch::ut::assertThat(response.getStatus() == Status::OK && response.content() == DUNE, "Unexpected book: {}",
		       response.content());
  // Same body in JSON, application/xml and text/xml
  const std::string body = R"(<book xmlns="urn:example:library" isbn="2"><title>Two</title></book>)";
  for(std::string_view type : {"application/xml", "text/xml"}) {
    response = call(api, Method::POST, "/books", type, body, "application/xml");
    anch::ut::assertThat(response.getStatus() == Status::CREATED
			 && response.content().find("<title>Two</title>") != std::string::npos,
			 "{}: unexpected response {}", type, response.content());
  }
  response = call(api, Method::POST, "/books", "application/json", R"({"isbn":"3","title":"Three"})",
		  "application/json");
  anch::ut::assertThat(response.getStatus() == Status::CREATED && response.content().find(R"("title":"Three")")
		       != std::string::npos, "Unexpected JSON response {}", response.content());
  anch::ut::assertThat(library.books.size() == 4, "Books should be added");
  // Constraints and XML errors
  response = call(api, Method::POST, "/books", "application/xml", R"(<book xmlns="urn:example:library"><title>X</title></book>)",
		  "application/xml");
  anch::ut::assertThat(response.getStatus() == Status::BAD_REQUEST, "Missing isbn should be refused: {}",
		       anch::rest::code(response.getStatus()));
}

void
testClient() {
  Library library;
  anch::rest::Api api;
  library::model::registerEndpoints(api, library);
  anch::rest::Client rest(std::make_unique<ApiTransport>(api, "http://localhost/api"), "http://localhost/api");
  library::model::LibraryClient client(rest);
  anch::ut::assertThat(client.listBooks() == std::vector<Book>{dune()}, "Unexpected books");
  anch::ut::assertThat(client.getBook("978-0-441-01359-3") == dune(), "Unexpected book");
  anch::ut::assertThat(!client.getBook("0").has_value(), "Unknown book");
  Book book = dune();
  book.title = "Dune Messiah";
  client.replaceBook(book.isbn, book);
  anch::ut::assertThat(library.books.front().title == "Dune Messiah", "Book should be replaced");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH OAS XML unit tests")
    .description("Models and endpoints generated from library.json")
    .add("xml-models", testModels)
    .add("xml-json-names", testJsonNames)
    .add("xml-schema", testSchema)
    .add("xml-generated-schemas", testGeneratedSchemas)
    .add("xml-schemas-types", testSchemasTypes)
    .add("xml-server", testServer)
    .add("xml-client", testClient)
    ;
}
