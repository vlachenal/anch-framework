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
#pragma once

#include "anch-xml-export.hpp"

#include <istream>
#include <optional>
#include <ostream>
#include <ranges>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"

/*!
 * \brief XML DOM: documents as modifiable trees
 *
 * \since 0.4
 */
namespace anch::xml::dom {

  class Node;

  /*!
   * \brief Attribute of an element (namespace declarations excluded)
   *
   * \since 0.4
   */
  struct Attribute {
    /*! Namespace URI (empty for an attribute without prefix) */
    std::string uri;
    /*! Prefix (empty without namespace ; chosen when the document is written for an attribute with a namespace and
     * no prefix) */
    std::string prefix;
    /*! Local name */
    std::string local;
    /*! Value */
    std::string value;

    /*!
     * Equality operator
     *
     * \return \c true when the attributes are equal
     */
    bool operator==(const Attribute&) const = default;
  };

  /*!
   * \brief Namespace declaration of an element ( \c xmlns and \c xmlns:prefix attributes)
   *
   * \since 0.4
   */
  struct Namespace {
    /*! Prefix (empty for the default namespace) */
    std::string prefix;
    /*! Namespace URI (empty to undeclare the default namespace) */
    std::string uri;

    /*!
     * Equality operator
     *
     * \return \c true when the declarations are equal
     */
    bool operator==(const Namespace&) const = default;
  };

  /*!
   * \brief Text node: character data
   *
   * Character data, CDATA sections and references of a parsed document are gathered in one text node.
   *
   * \since 0.4
   */
  struct Text {
    /*! Text */
    std::string value;
    /*! Write the text as a CDATA section */
    bool cdata = false;

    /*!
     * Equality operator
     *
     * \return \c true when the texts are equal
     */
    bool operator==(const Text&) const = default;
  };

  /*!
   * \brief Comment node
   *
   * \since 0.4
   */
  struct Comment {
    /*! Comment content */
    std::string value;

    /*!
     * Equality operator
     *
     * \return \c true when the comments are equal
     */
    bool operator==(const Comment&) const = default;
  };

  /*!
   * \brief Processing instruction node
   *
   * \since 0.4
   */
  struct ProcessingInstruction {
    /*! Target */
    std::string target;
    /*! Data */
    std::string data;

    /*!
     * Equality operator
     *
     * \return \c true when the processing instructions are equal
     */
    bool operator==(const ProcessingInstruction&) const = default;
  };

  /*!
   * \brief Element node: name with its namespace, attributes, namespace declarations and children
   *
   * Namespace declarations are kept as they are read. When a document is written, the declarations which are
   * missing for the names of the elements and the attributes are added.
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp dom build
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Element {

    // Attributes +
  private:
    /*! Namespace URI */
    std::string _uri;

    /*! Prefix */
    std::string _prefix;

    /*! Local name */
    std::string _local;

    /*! Attributes */
    std::vector<anch::xml::dom::Attribute> _attributes;

    /*! Namespace declarations */
    std::vector<anch::xml::dom::Namespace> _namespaces;

    /*! Children */
    std::vector<anch::xml::dom::Node> _children;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Element constructor
     *
     * \param local the local name
     * \param uri the namespace URI (empty without namespace)
     * \param prefix the prefix (empty for the default namespace)
     */
    explicit Element(std::string_view local, std::string_view uri = {}, std::string_view prefix = {});
    // Constructors -

    // Accessors +
  public:
    /*!
     * Namespace URI getter
     *
     * \return the URI (empty without namespace)
     */
    const std::string& uri() const noexcept;

    /*!
     * Prefix getter
     *
     * \return the prefix (empty for the default namespace)
     */
    const std::string& prefix() const noexcept;

    /*!
     * Local name getter
     *
     * \return the local name
     */
    const std::string& local() const noexcept;

    /*!
     * Qualified name getter
     *
     * \return \c prefix:local , or \c local without prefix
     */
    std::string qualifiedName() const;

    /*!
     * Attributes getter, in document order
     *
     * \return the attributes
     */
    const std::vector<anch::xml::dom::Attribute>& attributes() const noexcept;

    /*!
     * Attribute value getter
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without prefix)
     *
     * \return the value, if the attribute is present
     */
    std::optional<std::string_view> attribute(std::string_view local, std::string_view uri = {}) const noexcept;

    /*!
     * Set an attribute value (an attribute with the same local name and URI is replaced, its prefix is kept when
     * \c prefix is empty)
     *
     * \param local the local name
     * \param value the value
     * \param uri the namespace URI (empty for an attribute without prefix)
     * \param prefix the prefix (empty to keep the prefix of the replaced attribute, or to choose it when the
     *        document is written)
     *
     * \return this element
     */
    Element& setAttribute(std::string_view local, std::string_view value, std::string_view uri = {},
			  std::string_view prefix = {});

    /*!
     * Remove an attribute
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without prefix)
     *
     * \return \c true when the attribute has been removed
     */
    bool removeAttribute(std::string_view local, std::string_view uri = {});

    /*!
     * Namespace declarations getter, in document order
     *
     * \return the namespace declarations of this element
     */
    const std::vector<anch::xml::dom::Namespace>& namespaces() const noexcept;

    /*!
     * Declare a namespace on this element (a declaration of the same prefix is replaced)
     *
     * \param prefix the prefix (empty for the default namespace)
     * \param uri the namespace URI
     *
     * \return this element
     */
    Element& declareNamespace(std::string_view prefix, std::string_view uri);

    /*!
     * Children getter
     *
     * \return the children, in document order
     */
    const std::vector<anch::xml::dom::Node>& children() const noexcept;

    /*!
     * Modifiable children getter
     *
     * \return the children, in document order
     */
    std::vector<anch::xml::dom::Node>& children() noexcept;

    /*!
     * Child elements
     *
     * \return a view of the child elements (references to \c const \ref Element )
     */
    auto elements() const;

    /*!
     * Child elements with a name
     *
     * \param local the local name
     * \param uri the namespace URI (empty without namespace)
     *
     * \return a view of the child elements with this name (references to \c const \ref Element )
     */
    auto elements(std::string_view local, std::string_view uri = {}) const;

    /*!
     * First child element with a name
     *
     * \param local the local name
     * \param uri the namespace URI (empty without namespace)
     *
     * \return the element, \c nullptr when there is none
     */
    const Element* firstElement(std::string_view local, std::string_view uri = {}) const noexcept;

    /*!
     * First child element with a name (modifiable)
     *
     * \param local the local name
     * \param uri the namespace URI (empty without namespace)
     *
     * \return the element, \c nullptr when there is none
     */
    Element* firstElement(std::string_view local, std::string_view uri = {}) noexcept;

    /*!
     * Text content: texts of the element and of its descendants, in document order
     *
     * \return the text
     */
    std::string text() const;
    // Accessors -

    // Methods +
  public:
    /*!
     * Append a child element
     *
     * \param local the local name
     * \param uri the namespace URI (empty without namespace)
     * \param prefix the prefix (empty for the default namespace)
     *
     * \return the new element (valid until the next change of the children)
     */
    Element& appendElement(std::string_view local, std::string_view uri = {}, std::string_view prefix = {});

    /*!
     * Append a child element
     *
     * \param element the element
     *
     * \return the new element (valid until the next change of the children)
     */
    Element& appendElement(Element element);

    /*!
     * Append a text (appended to the last child when it is a text of the same kind)
     *
     * \param value the text
     * \param cdata write the text as a CDATA section
     *
     * \return this element
     */
    Element& appendText(std::string_view value, bool cdata = false);

    /*!
     * Append a comment
     *
     * \param value the comment content
     *
     * \return this element
     */
    Element& appendComment(std::string_view value);

    /*!
     * Append a processing instruction
     *
     * \param target the target
     * \param data the data
     *
     * \return this element
     */
    Element& appendProcessingInstruction(std::string_view target, std::string_view data = {});

    /*!
     * Equality operator: names, attributes (in order), namespace declarations and children
     *
     * \param other the element to compare
     *
     * \return \c true when the elements are equal
     */
    bool operator==(const Element& other) const;
    // Methods -

  };

  /*!
   * \brief DOM node: element, text, comment or processing instruction
   *
   * A node is a \c std::variant : use \c std::get_if , \c std::holds_alternative or \c std::visit .
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Node: public std::variant<anch::xml::dom::Element,
						  anch::xml::dom::Text,
						  anch::xml::dom::Comment,
						  anch::xml::dom::ProcessingInstruction> {
  public:
    using std::variant<anch::xml::dom::Element,
		       anch::xml::dom::Text,
		       anch::xml::dom::Comment,
		       anch::xml::dom::ProcessingInstruction>::variant;

    /*!
     * Element getter
     *
     * \return the element, \c nullptr when the node is not an element
     */
    const anch::xml::dom::Element* element() const noexcept;

    /*!
     * Modifiable element getter
     *
     * \return the element, \c nullptr when the node is not an element
     */
    anch::xml::dom::Element* element() noexcept;

    /*!
     * Text getter
     *
     * \return the text, \c nullptr when the node is not a text
     */
    const anch::xml::dom::Text* text() const noexcept;

    /*!
     * Equality operator
     *
     * \param other the node to compare
     *
     * \return \c true when the nodes are equal
     */
    bool operator==(const Node& other) const;
  };

  /*!
   * \brief Node before or after the root element: comment or processing instruction
   *
   * \since 0.4
   */
  using Misc = std::variant<anch::xml::dom::Comment, anch::xml::dom::ProcessingInstruction>;

  /*!
   * \brief XML document: root element, with the comments and processing instructions around it
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp dom parse
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Document {

    // Attributes +
  private:
    /*! Nodes before the root element */
    std::vector<anch::xml::dom::Misc> _prolog;

    /*! Root element */
    anch::xml::dom::Element _root;

    /*! Nodes after the root element */
    std::vector<anch::xml::dom::Misc> _epilog;

    /*! Write the XML declaration */
    bool _declaration;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Document constructor
     *
     * \param root the root element
     */
    explicit Document(anch::xml::dom::Element root);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Root element getter
     *
     * \return the root element
     */
    const anch::xml::dom::Element& root() const noexcept;

    /*!
     * Modifiable root element getter
     *
     * \return the root element
     */
    anch::xml::dom::Element& root() noexcept;

    /*!
     * Prolog getter: comments and processing instructions before the root element
     *
     * \return the nodes
     */
    std::vector<anch::xml::dom::Misc>& prolog() noexcept;

    /*!
     * Prolog getter: comments and processing instructions before the root element
     *
     * \return the nodes
     */
    const std::vector<anch::xml::dom::Misc>& prolog() const noexcept;

    /*!
     * Epilog getter: comments and processing instructions after the root element
     *
     * \return the nodes
     */
    std::vector<anch::xml::dom::Misc>& epilog() noexcept;

    /*!
     * Epilog getter: comments and processing instructions after the root element
     *
     * \return the nodes
     */
    const std::vector<anch::xml::dom::Misc>& epilog() const noexcept;

    /*!
     * XML declaration getter
     *
     * \return \c true when the XML declaration is written (default)
     */
    bool declaration() const noexcept;

    /*!
     * XML declaration setter
     *
     * \param declaration \c true to write the XML declaration
     */
    void declaration(bool declaration) noexcept;
    // Accessors -

    // Methods +
  public:
    /*!
     * Equality operator
     *
     * \return \c true when the documents are equal
     */
    bool operator==(const Document&) const = default;
    // Methods -

  };

  /*!
   * Parse a document.\n
   * Comments and processing instructions are kept. The indentation is removed, unless
   * \ref MappingOptions::dom_whitespace is \c true : texts which contain white spaces only are removed from the
   * elements which have other children (elements, comments, processing instructions) and no other text. White spaces
   * of mixed contents ( \c &lt;p>Hello &lt;b>you&lt;/b> &lt;i>all&lt;/i>&lt;/p> ) are kept.
   *
   * \param input the input stream
   * \param options the options (limits)
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid document or limit
   */
  ANCH_XML_EXPORT anch::xml::dom::Document parse(std::istream& input,
						 const anch::xml::MappingOptions& options
						 = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Parse a document
   *
   * \param input the document
   * \param options the options (limits)
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid document or limit
   */
  ANCH_XML_EXPORT anch::xml::dom::Document parse(std::string_view input,
						 const anch::xml::MappingOptions& options
						 = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a document.\n
   * Missing namespace declarations are added ; a prefix is chosen for the attributes which have a namespace and no
   * prefix.
   *
   * \param document the document
   * \param output the output stream
   * \param options the options (indentation)
   *
   * \throw anch::xml::MappingError invalid name, text or namespace (prefix without namespace, prefix bound to two
   *        namespaces in one element)
   */
  ANCH_XML_EXPORT void serialize(const anch::xml::dom::Document& document,
				 std::ostream& output,
				 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a document
   *
   * \param document the document
   * \param options the options (indentation)
   *
   * \return the document
   *
   * \throw anch::xml::MappingError invalid name, text or namespace
   */
  ANCH_XML_EXPORT std::string serialize(const anch::xml::dom::Document& document,
					const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write an element as a document without XML declaration (fragment)
   *
   * \param element the element
   * \param output the output stream
   * \param options the options (indentation)
   *
   * \throw anch::xml::MappingError invalid name, text or namespace
   */
  ANCH_XML_EXPORT void serialize(const anch::xml::dom::Element& element,
				 std::ostream& output,
				 const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

}  // anch::xml::dom

#include "xml/impl/dom.hpp"
