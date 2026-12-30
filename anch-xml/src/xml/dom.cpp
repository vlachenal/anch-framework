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
#include "xml/dom.hpp"

#include "xml/detail/chars.hpp"
#include "xml/readerContext.hpp"
#include "xml/writerContext.hpp"

#include <algorithm>
#include <span>
#include <spanstream>
#include <sstream>
#include <utility>

using anch::xml::ErrorCode;
using anch::xml::EventType;
using anch::xml::MappingError;
using anch::xml::MappingOptions;
using anch::xml::dom::Attribute;
using anch::xml::dom::Comment;
using anch::xml::dom::Document;
using anch::xml::dom::Element;
using anch::xml::dom::Misc;
using anch::xml::dom::Namespace;
using anch::xml::dom::Node;
using anch::xml::dom::ProcessingInstruction;
using anch::xml::dom::Text;

namespace {

  /*! Namespace of the xml prefix */
  constexpr std::string_view XML_URI = "http://www.w3.org/XML/1998/namespace";

  /*!
   * Check if a text contains white spaces only
   *
   * \param text the text
   *
   * \return \c true for white spaces only
   */
  bool
  whitespace(std::string_view text) {
    return std::ranges::all_of(text, [](char c) {
      return anch::xml::detail::isSpace(static_cast<unsigned char>(c));
    });
  }

  /*!
   * Qualified name
   *
   * \param prefix the prefix
   * \param local the local name
   *
   * \return the qualified name
   */
  std::string
  qualified(std::string_view prefix, std::string_view local) {
    if(prefix.empty()) {
      return std::string(local);
    }
    std::string name;
    name.reserve(prefix.size() + 1 + local.size());
    name.append(prefix).append(1, ':').append(local);
    return name;
  }

  /*!
   * \brief DOM writer: namespace declarations in scope
   */
  class Serializer {
  private:
    /*! Writer context */
    anch::xml::WriterContext& _writer;
    /*! Namespace declarations in scope */
    std::vector<Namespace> _bindings;

  public:
    explicit Serializer(anch::xml::WriterContext& writer): _writer(writer), _bindings() {
      // Nothing to do
    }

    void
    misc(const Misc& node) {
      if(const Comment* comment = std::get_if<Comment>(&node)) {
	_writer.comment(comment->value);
      } else {
	const ProcessingInstruction& instruction = std::get<ProcessingInstruction>(node);
	_writer.processingInstruction(instruction.target, instruction.data);
      }
    }

    void
    element(const Element& element) {
      const std::size_t start = _bindings.size();
      _writer.startElement(qualified(element.prefix(), element.local()));
      for(const Namespace& declaration : element.namespaces()) {
	declare(declaration.prefix, declaration.uri, start);
      }
      // Element name +
      if(lookup(element.prefix()) != std::optional<std::string_view>(element.uri())) {
	if(!element.prefix().empty() && element.uri().empty()) {
	  throw MappingError(ErrorCode::INVALID_FORMAT,
			     "element '" + element.qualifiedName() + "' has a prefix without namespace");
	}
	declare(element.prefix(), element.uri(), start);
      }
      // Element name -
      // Attributes: prefixes given, then chosen +
      for(const Attribute& attribute : element.attributes()) {
	if((attribute.prefix.empty() && attribute.local == "xmlns") || attribute.prefix == "xmlns") {
	  throw MappingError(ErrorCode::INVALID_FORMAT, "attribute '" + qualified(attribute.prefix, attribute.local)
			     + "' is a namespace declaration: use declareNamespace");
	}
	if(attribute.uri.empty()) {
	  if(!attribute.prefix.empty()) {
	    throw MappingError(ErrorCode::INVALID_FORMAT, "attribute '" + qualified(attribute.prefix, attribute.local)
			       + "' has a prefix without namespace");
	  }
	} else if(!attribute.prefix.empty() && lookup(attribute.prefix) != std::optional<std::string_view>(attribute.uri)) {
	  declare(attribute.prefix, attribute.uri, start);
	}
      }
      for(const Attribute& attribute : element.attributes()) {
	if(attribute.uri.empty() || !attribute.prefix.empty()) {
	  _writer.attribute(qualified(attribute.prefix, attribute.local), attribute.value);
	} else {
	  _writer.attribute(qualified(choosePrefix(attribute.uri, start), attribute.local), attribute.value);
	}
      }
      // Attributes: prefixes given, then chosen -
      for(const Node& child : element.children()) {
	if(const Element* childElement = child.element()) {
	  this->element(*childElement);
	} else if(const Text* text = child.text()) {
	  if(text->cdata) {
	    _writer.cdata(text->value);
	  } else {
	    _writer.text(text->value);
	  }
	} else if(const Comment* comment = std::get_if<Comment>(&child)) {
	  _writer.comment(comment->value);
	} else {
	  const ProcessingInstruction& instruction = std::get<ProcessingInstruction>(child);
	  _writer.processingInstruction(instruction.target, instruction.data);
	}
      }
      _writer.endElement();
      _bindings.resize(start);
    }

  private:
    /*!
     * Namespace URI of a prefix
     */
    std::optional<std::string_view>
    lookup(std::string_view prefix) const {
      if(prefix == "xml") {
	return XML_URI;
      }
      for(auto iter = _bindings.rbegin() ; iter != _bindings.rend() ; ++iter) {
	if(iter->prefix == prefix) {
	  return std::string_view(iter->uri);
	}
      }
      if(prefix.empty()) {
	return std::string_view();
      }
      return std::nullopt;
    }

    /*!
     * Declare a namespace on the current element (once per prefix)
     */
    void
    declare(std::string_view prefix, std::string_view uri, std::size_t start) {
      for(std::size_t i = start ; i < _bindings.size() ; ++i) {
	if(_bindings[i].prefix == prefix) {
	  if(_bindings[i].uri == uri) {
	    return;
	  }
	  throw MappingError(ErrorCode::INVALID_FORMAT,
			     "prefix '" + std::string(prefix) + "' is bound to two namespaces in one element");
	}
      }
      if(prefix == "xml" && uri == XML_URI) {
	return;
      }
      _writer.namespaceDeclaration(prefix, uri);
      _bindings.push_back(Namespace{std::string(prefix), std::string(uri)});
    }

    /*!
     * Prefix of an attribute namespace: a prefix in scope, or a new one
     */
    std::string
    choosePrefix(std::string_view uri, std::size_t start) {
      if(uri == XML_URI) {
	return "xml";
      }
      for(auto iter = _bindings.rbegin() ; iter != _bindings.rend() ; ++iter) {
	if(!iter->prefix.empty() && iter->uri == uri && lookup(iter->prefix) == std::optional<std::string_view>(uri)) {
	  return iter->prefix;
	}
      }
      for(std::size_t index = 1 ; ; ++index) {
	std::string prefix = "ns" + std::to_string(index);
	if(!lookup(prefix)) {
	  declare(prefix, uri, start);
	  return prefix;
	}
      }
    }
  };

}

// Element +
Element::Element(std::string_view local, std::string_view uri, std::string_view prefix):
  _uri(uri), _prefix(prefix), _local(local), _attributes(), _namespaces(), _children() {
  // Nothing to do
}

const std::string&
Element::uri() const noexcept {
  return _uri;
}

const std::string&
Element::prefix() const noexcept {
  return _prefix;
}

const std::string&
Element::local() const noexcept {
  return _local;
}

std::string
Element::qualifiedName() const {
  return qualified(_prefix, _local);
}

const std::vector<Attribute>&
Element::attributes() const noexcept {
  return _attributes;
}

std::optional<std::string_view>
Element::attribute(std::string_view local, std::string_view uri) const noexcept {
  for(const Attribute& attribute : _attributes) {
    if(attribute.local == local && attribute.uri == uri) {
      return std::string_view(attribute.value);
    }
  }
  return std::nullopt;
}

Element&
Element::setAttribute(std::string_view local, std::string_view value, std::string_view uri, std::string_view prefix) {
  for(Attribute& attribute : _attributes) {
    if(attribute.local == local && attribute.uri == uri) {
      attribute.value = value;
      if(!prefix.empty()) {
	attribute.prefix = prefix;
      }
      return *this;
    }
  }
  _attributes.push_back(Attribute{std::string(uri), std::string(prefix), std::string(local), std::string(value)});
  return *this;
}

bool
Element::removeAttribute(std::string_view local, std::string_view uri) {
  return std::erase_if(_attributes, [local, uri](const Attribute& attribute) {
    return attribute.local == local && attribute.uri == uri;
  }) != 0;
}

const std::vector<Namespace>&
Element::namespaces() const noexcept {
  return _namespaces;
}

Element&
Element::declareNamespace(std::string_view prefix, std::string_view uri) {
  for(Namespace& declaration : _namespaces) {
    if(declaration.prefix == prefix) {
      declaration.uri = uri;
      return *this;
    }
  }
  _namespaces.push_back(Namespace{std::string(prefix), std::string(uri)});
  return *this;
}

const std::vector<Node>&
Element::children() const noexcept {
  return _children;
}

std::vector<Node>&
Element::children() noexcept {
  return _children;
}

const Element*
Element::firstElement(std::string_view local, std::string_view uri) const noexcept {
  for(const Node& child : _children) {
    const Element* element = child.element();
    if(element != nullptr && element->_local == local && element->_uri == uri) {
      return element;
    }
  }
  return nullptr;
}

Element*
Element::firstElement(std::string_view local, std::string_view uri) noexcept {
  return const_cast<Element*>(std::as_const(*this).firstElement(local, uri));
}

std::string
Element::text() const {
  std::string text;
  // Iterative traversal: the depth of a document is not limited by the stack
  std::vector<std::pair<const Element*, std::size_t>> stack{{this, 0}};
  while(!stack.empty()) {
    auto& [element, index] = stack.back();
    if(index == element->_children.size()) {
      stack.pop_back();
      continue;
    }
    const Node& child = element->_children[index++];
    if(const Text* value = child.text()) {
      text += value->value;
    } else if(const Element* childElement = child.element()) {
      stack.emplace_back(childElement, 0);
    }
  }
  return text;
}

Element&
Element::appendElement(std::string_view local, std::string_view uri, std::string_view prefix) {
  return appendElement(Element(local, uri, prefix));
}

Element&
Element::appendElement(Element element) {
  return *_children.emplace_back(std::move(element)).element();
}

Element&
Element::appendText(std::string_view value, bool cdata) {
  if(!_children.empty()) {
    if(Text* last = std::get_if<Text>(&_children.back()); last != nullptr && last->cdata == cdata) {
      last->value += value;
      return *this;
    }
  }
  _children.emplace_back(Text{std::string(value), cdata});
  return *this;
}

Element&
Element::appendComment(std::string_view value) {
  _children.emplace_back(Comment{std::string(value)});
  return *this;
}

Element&
Element::appendProcessingInstruction(std::string_view target, std::string_view data) {
  _children.emplace_back(ProcessingInstruction{std::string(target), std::string(data)});
  return *this;
}

bool
Element::operator==(const Element& other) const = default;
// Element -

// Node +
const Element*
Node::element() const noexcept {
  return std::get_if<Element>(this);
}

Element*
Node::element() noexcept {
  return std::get_if<Element>(this);
}

const Text*
Node::text() const noexcept {
  return std::get_if<Text>(this);
}

bool
Node::operator==(const Node& other) const {
  using Variant = std::variant<Element, Text, Comment, ProcessingInstruction>;
  return static_cast<const Variant&>(*this) == static_cast<const Variant&>(other);
}
// Node -

// Document +
Document::Document(Element root): _prolog(), _root(std::move(root)), _epilog(), _declaration(true) {
  // Nothing to do
}

const Element&
Document::root() const noexcept {
  return _root;
}

Element&
Document::root() noexcept {
  return _root;
}

std::vector<Misc>&
Document::prolog() noexcept {
  return _prolog;
}

const std::vector<Misc>&
Document::prolog() const noexcept {
  return _prolog;
}

std::vector<Misc>&
Document::epilog() noexcept {
  return _epilog;
}

const std::vector<Misc>&
Document::epilog() const noexcept {
  return _epilog;
}

bool
Document::declaration() const noexcept {
  return _declaration;
}

void
Document::declaration(bool declaration) noexcept {
  _declaration = declaration;
}
// Document -

// Functions +
Document
anch::xml::dom::parse(std::istream& input, const MappingOptions& options) {
  MappingOptions readOptions = options;
  readOptions.read_comments = true;
  anch::xml::ReaderContext reader(input, readOptions);
  std::vector<Misc> prolog;
  std::vector<Misc> epilog;
  std::optional<Element> root;
  std::vector<Element*> stack; // open elements: only the last one gets children
  while(reader.next() != EventType::END_DOCUMENT) {
    switch(reader.event()) {
    case EventType::START_ELEMENT:
      {
	Element element(reader.name().local, reader.name().uri, reader.name().prefix);
	for(const anch::xml::Namespace& declaration : reader.namespaces()) {
	  element.declareNamespace(declaration.prefix, declaration.uri);
	}
	for(const anch::xml::Attribute& attribute : reader.attributes()) {
	  element.setAttribute(attribute.name.local, attribute.value, attribute.name.uri, attribute.name.prefix);
	}
	if(stack.empty()) {
	  root.emplace(std::move(element));
	  stack.push_back(&*root);
	} else {
	  stack.push_back(&stack.back()->appendElement(std::move(element)));
	}
      }
      break;
    case EventType::END_ELEMENT:
      {
	std::vector<Node>& children = stack.back()->children();
	stack.pop_back();
	// Indentation: white spaces between elements, comments and processing instructions, without other text
	if(!options.dom_whitespace
	   && std::ranges::any_of(children, [](const Node& node) { return node.text() == nullptr; })
	   && std::ranges::all_of(children, [](const Node& node) {
	     return node.text() == nullptr || whitespace(node.text()->value);
	   })) {
	  std::erase_if(children, [](const Node& node) { return node.text() != nullptr; });
	}
      }
      break;
    case EventType::TEXT:
      stack.back()->appendText(reader.text());
      break;
    case EventType::COMMENT:
      if(stack.empty()) {
	(root ? epilog : prolog).emplace_back(Comment{std::string(reader.text())});
      } else {
	stack.back()->appendComment(reader.text());
      }
      break;
    case EventType::PROCESSING_INSTRUCTION:
      if(stack.empty()) {
	(root ? epilog : prolog).emplace_back(ProcessingInstruction{std::string(reader.name().local),
								    std::string(reader.text())});
      } else {
	stack.back()->appendProcessingInstruction(reader.name().local, reader.text());
      }
      break;
    case EventType::END_DOCUMENT:
      break;
    }
  }
  Document document(std::move(*root));
  document.prolog() = std::move(prolog);
  document.epilog() = std::move(epilog);
  return document;
}

Document
anch::xml::dom::parse(std::string_view input, const MappingOptions& options) {
  std::ispanstream stream(std::span<const char>(input.data(), input.size()));
  return anch::xml::dom::parse(stream, options);
}

void
anch::xml::dom::serialize(const Document& document, std::ostream& output, const MappingOptions& options) {
  anch::xml::WriterContext writer(output, options);
  if(document.declaration()) {
    writer.declaration();
  }
  Serializer serializer(writer);
  for(const Misc& node : document.prolog()) {
    serializer.misc(node);
  }
  serializer.element(document.root());
  for(const Misc& node : document.epilog()) {
    serializer.misc(node);
  }
}

std::string
anch::xml::dom::serialize(const Document& document, const MappingOptions& options) {
  std::ostringstream output;
  anch::xml::dom::serialize(document, output, options);
  return output.str();
}

void
anch::xml::dom::serialize(const Element& element, std::ostream& output, const MappingOptions& options) {
  anch::xml::WriterContext writer(output, options);
  Serializer serializer(writer);
  serializer.element(element);
}
// Functions -
