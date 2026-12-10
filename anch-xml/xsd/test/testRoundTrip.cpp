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
// Round trip tests: schema -> models (anch-xsd-gen) -> schemas (anch::xsd::generate) -> models, and documents
// validated by the schemas and read by the models.
// Generated at build time (see CMakeLists.txt) in gen/:
// - shop.hpp: models of the hand-written schema xsd-main.xsd (namespace shop::hand) ;
// - schemas/zoo and schemas/shop: schemas generated from the models of zoo.hpp and from shop.hpp ;
// - zoo-gen.hpp and shop-gen.hpp: models of the generated schemas (namespaces zoo::gen and shop::gen).
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>

#include "xml/xml.hpp"
#include "xsd/generator.hpp"
#include "xsd/modelGenerator.hpp"
#include "xsd/validator.hpp"

#include "shop-gen.hpp"
#include "shop.hpp"
#include "zoo-gen.hpp"
#include "zoo.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

namespace {

  /*! File content */
  std::string
  read(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    anch::ut::assertThat(static_cast<bool>(input), "Unable to read {}", path);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  }

  /*! Document without its trailing new line */
  std::string
  document(const std::string& path) {
    std::string content = read(path);
    while(!content.empty() && content.back() == '\n') {
      content.pop_back();
    }
    return content;
  }

  /*! Schemas read from files, with the locations given by anch::xsd::generate (file names) */
  anch::xsd::SchemaSet
  load(const std::string& path) {
    anch::xsd::SchemaSet loaded = anch::xsd::load(path);
    anch::xsd::SchemaSet res;
    for(const auto& [uri, schema] : loaded.schemas()) {
      anch::xsd::Schema& copy = res.schema(uri);
      copy = schema;
      copy.location = std::filesystem::path(schema.location).filename().string();
    }
    return res;
  }

  /*! Schemas as text (differences are shown on failure) */
  std::string
  text(const anch::xsd::SchemaSet& schemas) {
    anch::xml::MappingOptions options;
    options.prettify_nbs = 2;
    std::string res;
    for(const auto& [uri, schema] : schemas.schemas()) {
      res += schema.location + ":\n" + anch::xsd::write(schema, options) + "\n";
    }
    return res;
  }

  /*! Read a document with a model and write it */
  template<typename T>
  std::string
  rewrite(const std::string& doc) {
    std::istringstream input(doc);
    return anch::xml::serialize(anch::xml::deserialize<T>(input));
  }

  /*! Validate a document, read and write it with a model, validate the written document, which is written again
   *  identically */
  template<typename T>
  std::string
  rewritten(const std::string& doc, std::initializer_list<const anch::xsd::Validator*> validators) {
    for(const anch::xsd::Validator* validator : validators) {
      validator->validate(doc);
    }
    const std::string written = rewrite<T>(doc);
    for(const anch::xsd::Validator* validator : validators) {
      validator->validate(written);
    }
    const std::string again = rewrite<T>(written);
    anch::ut::assertThat(again == written, "Document written differently:\n{}\n{}", written, again);
    return written;
  }

  /*! Check that a document is refused by a validator and by a model */
  template<typename T>
  void
  refused(const anch::xsd::Validator& validator, const std::string& doc, std::string_view expected) {
    bool error = false;
    try {
      validator.validate(doc);
    } catch(const anch::xml::MappingError& e) {
      anch::ut::assertThat(std::string_view(e.what()).find(expected) != std::string_view::npos,
			   "Unexpected validation error: {}", e.what());
      error = true;
    }
    anch::ut::assertThat(error, "Document is valid: {}", doc);
    error = false;
    try {
      std::istringstream input(doc);
      anch::xml::deserialize<T>(input);
    } catch(const anch::xml::MappingError& e) {
      anch::ut::assertThat(std::string_view(e.what()).find(expected) != std::string_view::npos,
			   "Unexpected mapping error: {}", e.what());
      error = true;
    }
    anch::ut::assertThat(error, "Document is read: {}", doc);
  }

  /*! Replace the first occurrence of a text */
  std::string
  replace(std::string doc, std::string_view from, std::string_view to) {
    const std::size_t pos = doc.find(from);
    anch::ut::assertThat(pos != std::string::npos, "'{}' not found in {}", from, doc);
    return doc.replace(pos, from.size(), to);
  }

}

void
testSchemas() {
  // Schemas generated by anch::xsd::generate -> models -> the same schemas
  const anch::xsd::SchemaSet zoo = anch::xsd::generate<zoo::gen::Zoo, zoo::gen::Animal>().schemas;
  const anch::xsd::SchemaSet zooLoaded = load("gen/schemas/zoo/urn_zoo.xsd");
  anch::ut::assertThat(zoo == zooLoaded, "Zoo schemas differ:\n{}\nexpected:\n{}", text(zoo), text(zooLoaded));
  // Hand-written schema -> models -> schemas -> models -> the same schemas
  const anch::xsd::SchemaSet shop = anch::xsd::generate<shop::gen::Order, shop::gen::Entity, shop::gen::Amount>().schemas;
  const anch::xsd::SchemaSet shopLoaded = load("gen/schemas/shop/urn_shop.xsd");
  anch::ut::assertThat(shop == shopLoaded, "Shop schemas differ:\n{}\nexpected:\n{}", text(shop), text(shopLoaded));
}

void
testModels() {
  // Models of the schemas generated from the generated models: the same models
  anch::xsd::ModelOptions options;
  options.ns = "zoo::gen";
  options.name = "zoo-gen";
  const std::string zoo = anch::xsd::generateModels(anch::xsd::generate<zoo::gen::Zoo, zoo::gen::Animal>().schemas,
						    options).header;
  anch::ut::assertThat(zoo == read("gen/zoo-gen.hpp"), "Zoo models differ:\n{}", zoo);
  options.ns = "shop::gen";
  options.name = "shop-gen";
  const std::string shop = anch::xsd::generateModels(
    anch::xsd::generate<shop::gen::Order, shop::gen::Entity, shop::gen::Amount>().schemas, options).header;
  anch::ut::assertThat(shop == read("gen/shop-gen.hpp"), "Shop models differ:\n{}", shop);
}

void
testHandWrittenDocuments() {
  // Valid for the hand-written schema and for the schemas generated from its models, read and written by both models:
  // the same documents, valid, written again identically
  const std::string order = document("xsd-order.xml");
  const anch::xsd::Validator schema(anch::xsd::load("xsd-main.xsd"));
  const anch::xsd::Validator generated(anch::xsd::load("gen/schemas/shop/urn_shop.xsd"));
  const std::string hand = rewritten<shop::hand::Order>(order, {&schema, &generated});
  const std::string gen = rewritten<shop::gen::Order>(order, {&schema, &generated});
  anch::ut::assertThat(hand == gen, "Orders differ:\n{}\n{}", hand, gen);
}

void
testGeneratedDocuments() {
  // Valid for the generated schemas, read and written by the described models and by the generated ones: valid,
  // written again identically (and as read by the generated models)
  const std::string doc = document("xsd-zoo.xml");
  const anch::xsd::Validator generated(anch::xsd::load("gen/schemas/zoo/urn_zoo.xsd"));
  rewritten<zoo::Zoo>(doc, {&generated});
  const std::string written = rewritten<zoo::gen::Zoo>(doc, {&generated});
  anch::ut::assertThat(written == doc, "Zoo written by the generated models: {}", written);
}

void
testInvalidDocuments() {
  // Refused by the schemas and by the models
  const std::string order = document("xsd-order.xml");
  const anch::xsd::Validator shop(anch::xsd::load("xsd-main.xsd"));
  refused<shop::hand::Order>(shop, replace(order, "ABC-1", "abc"), "/order/line[1]/code");
  refused<shop::hand::Order>(shop, replace(order, "<id>12</id>", "<id>0</id>"), "/order/id");
  refused<shop::hand::Order>(shop, replace(order, " status=\"paid\"", ""), "status");
  const std::string zoo = document("xsd-zoo.xml");
  const anch::xsd::Validator generated(anch::xsd::load("gen/schemas/zoo/urn_zoo.xsd"));
  refused<zoo::gen::Zoo>(generated, replace(zoo, "<name>Rex</name>", "<name>Rex the very good dog</name>"),
			 "/zoo/animal[1]/name");
  refused<zoo::gen::Zoo>(generated, replace(zoo, "kind=\"dog\"", "kind=\"cow\""), "/zoo/animal[1]/@kind");
  refused<zoo::gen::Zoo>(generated, replace(zoo, "unit=\"kg\"", "unit=\"gram\""), "/zoo/animal[1]/weight/@unit");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH XSD round trip unit tests")
    .description("Test schemas -> models -> schemas, and documents validated by the schemas and read by the models")
    .add("schemas", testSchemas)
    .add("models", testModels)
    .add("hand-written-documents", testHandWrittenDocuments)
    .add("generated-documents", testGeneratedDocuments)
    .add("invalid-documents", testInvalidDocuments)
    ;
}
