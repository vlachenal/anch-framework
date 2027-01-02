# Changelog {#changelog}

All notable changes of AnCH Framework are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions are numbered A.B.C: until
1.0.0, API and ABI can change on every B change (shared libraries SONAME is `libanch-<name>.so.A.B`); from 1.0.0, A
changes break API, B changes add features and C changes fix bugs.

Deprecation policy: until 1.0.0, APIs are changed or removed directly, without deprecation (see Breaking changes).
From 1.0.0, B and C versions keep backward compatibility: a deprecated API is marked with `[[deprecated("...")]]`
and `\deprecated` in its documentation, which give its replacement, and it is removed in the next A version.

## [Unreleased]

### Breaking changes

- anch-msg-stomp, anch-cache-memcached: `msg/stompFrame.hpp` (`anch::msg::stomp::Frame` and `FrameParser`) and
  `cache/memcachedProtocol.hpp` (`anch::cache::memcached::Response`, ...) are not installed any more: only the drivers
  need them.
- anch-sql: the headers of the statements and of the results of the drivers (`sql/mysqlPreparedStatement.hpp`,
  `sql/mysqlPreparedStatementResultSet.hpp`, `sql/mysqlResultSet.hpp`, `sql/postgresqlPreparedStatement.hpp`,
  `sql/postgresqlResultSet.hpp`, `sql/sqlite3PreparedStatement.hpp`, `sql/sqlite3ResultSet.hpp`) are not installed any
  more, and their classes are not exported: use `sql/preparedStatement.hpp` and `sql/resultSet.hpp`. The headers of the
  connections do not change.
- anch-sql: the entry points of the driver libraries, loaded with `dlsym`, have the prefix `anch_sql_`:
  `anch_sql_create_connection`, `anch_sql_create_shared_connection` and `anch_sql_delete_connection`. This only concerns
  the drivers which are not in the framework.
- anch-sql: with SQLite, the points in time written as `YYYY-MM-DD HH:MM:SS.mmm` are read in UTC, as SQLite does,
  instead of local time. Texts which were written in local time have to be converted
  (`strftime('%Y-%m-%d %H:%M:%f', column, 'utc')`) or written with their offset.
- anch-json: `json/impl/numericsMapper.hpp` is deleted: nothing used it, and it did not compile alone.
- anch-crypto (experimental): `crypto/experimental/cipher/aes.hpp` does not define the macro `ALIGN16` any more.
- anch-rest-oauth2: `clientCredentialsProvider` returns a `std::shared_ptr<anch::rest::RenewableToken>` instead of an
  `anch::rest::TokenProvider`. Nothing changes when it is given to `bearerAuth` or `propagateAuth`; otherwise the token
  is given by its method `get`.
- anch-val: `anch::val::pattern` uses `anch::val::Regex` by default, instead of `std::regex`. As before,
  `anch::val::setPatternCompiler` plugs another engine.
  - Patterns and values are made of characters, not of bytes: `^.$` matches `é`, `[à-ý]` is a range of characters, and
    `\s` contains the Unicode spaces. Patterns written for the bytes of UTF-8 characters (`\xC3[\xA0-\xBF]`) have to be
    changed.
  - Back references (`\1`), POSIX classes (`[[:alpha:]]`) and escape sequences of other languages (`\A` and `\z`, which
    were read as the letters `A` and `z`) are refused when the constraint is created.
  - A refused pattern raises `std::invalid_argument` instead of `std::regex_error`.

### Added

- anch-oas: `anch::oas::Validator` (`oas/validator.hpp`) validates JSON values against the schemas of an OpenAPI 3.0,
  OpenAPI 3.1 or Swagger 2.0 document read at run time, without code generation. Each violation gives the path of the
  value, the keyword of the schema and a message ; the result also tells if a part of the value has not been checked.
  Documents and values can come from anywhere: depth, number of schemas, duration and memory of the patterns are
  limited (`ValidatorOptions`). `anch-oas-gen` still needs an OpenAPI 3.0 document.
- anch-oas: `anch::oas::Validator::validateResponse` compares an HTTP response (status, headers, body) with the
  description of its endpoint, for the same versions: status, required headers, media type, and JSON body validated by
  its schema. Each difference gives its kind, a message, and what the document describes.
- anch-val: `anch::val::Regex` (`val/regex.hpp`) searches ECMAScript regular expressions (the patterns of JSON Schema
  and OpenAPI) in UTF-8 texts, without backtracking: the time is at most proportional to the size of the text multiplied
  by the size of the pattern, and a search can be stopped at a deadline. It supports the lookbehind assertions and the
  named groups, which `std::regex` refuses. Unicode properties (`\p{L}`) and back references are refused.
- anch-val: `anch::val::checkFormat` checks a text with the validator of a format, and tells if the format is unknown.
- anch-json: `anch::json::Value` (`json/value.hpp`), a JSON value of any type and structure which owns its content:
  `parse` and `serialize`, access by name, index or JSON Pointer (RFC 6901), modification, comparison.
  `anch::json::Number` keeps the digits of the document and compares exact values (`1` and `1.0` are equal, two
  integers of 20 digits are not rounded, `0.3` is a multiple of `0.1`), `anch::json::Object` keeps the order of its
  fields. They can be fields of objects described by `anch::Mapping`, for the parts which have no description.
- anch-json: `MappingOptions::deserialize_replace_lone_surrogates` replaces the lone UTF-16 surrogates of the escape
  sequences (`\ud83d` without the other half of its pair), which JavaScript applications can send, by U+FFFD instead of
  refusing the document (default).
- anch-crypto: `anch::crypto::KeyWrap` (`crypto/keyWrap.hpp`) encrypts a key with another key: AES key wrap (RFC 3394,
  `Aes128Kw`, `Aes192Kw`, `Aes256Kw`) and AES key wrap with padding (RFC 5649, `Aes128Kwp`, `Aes192Kwp`, `Aes256Kwp`).
- anch-log: the `format=logstash` option of the writers writes each message as a JSON object on one line, with the
  field names of Logstash (`@timestamp`, `level`, `logger_name`, `message`, ...) and the entries of the map diagnostic
  context: a collecting agent reads the console or the files without parsing rules.
- anch-log: the `logstash` module sends these lines to Logstash over a TCP or TLS connection
  (`anch::log::LogstashWriter`, library `anch-log-logstash`, loaded when it is configured). Logging never waits for the
  network: a dedicated thread sends the messages, which are kept in a bounded queue when Logstash is not available.
- anch-log: writer modules can be in their own library, `libanch-log-<module>.so` (`WriterRegistry::load`).
- anch-rest-client: `anch::rest::RenewableToken`, a bearer token renewed when a server refuses it. With it,
  `bearerAuth` and `propagateAuth` send a request answered with `401` again, once, with a new token. The tokens of
  `anch::rest::oauth2::clientCredentialsProvider` are renewed in this way.
- anch-rest: the streamed multipart bodies can be read again from their start, to follow a `307` or `308` redirection
  or to be sent with a new token.
- anch-sql: `Connection::pipeline` executes several queries together (`anch::sql::one`, `anch::sql::list` and
  `anch::sql::execute`) and returns their results in a `std::tuple`. With PostgreSQL, they take one round trip; the
  other databases execute them one after the other. Without transaction, queries which change data are all kept or all
  cancelled.
- anch-network: `Socket::connect` accepts a maximum duration.
- anch-json: `anch::json::writeString` (`json/writeString.hpp`) appends any text to a `std::string` as a JSON string.
- anch-json: `MappingError::prependPath`, for the readers which know the whole path of the value in error.

### Changed

- anch-log: an invalid logging configuration gives its reason on the standard error, before the default one is loaded.
- anch-val: usual patterns are checked 3 to 5 times faster.
- anch-oas: `anch-oas-gen` checks the patterns with `anch::val::Regex`. Patterns with a lookbehind assertion or a named
  group are now generated ; the ones that it refuses are still ignored with a warning, which gives the reason.

### Fixed

- anch-val: the check of `anch::val::pattern` could take an exponential time (`^(a+)+$` on 28 `a` followed by `!` did
  not end in 20 seconds), and a long value could crash the application by a stack overflow (from 50,000 characters for
  `^[a-z]*$` with GCC 13). These values are often sent by the clients of a server.
- anch-json: a `\0` character after the value was taken for the end of the document, and what followed it was ignored.
  It is now refused (`INVALID_FORMAT`), as the XML and YAML readers do. A `std::ispanstream` built directly from a
  string literal contains the `\0` which ends the literal: build it from a `std::string_view`.
- anch-uuid, anch-crypto (experimental): the `<<` operators of `anch::UUID` and of the hashes were in the global
  namespace. They were not found from a namespace which has other `<<` operators: `logger.info("id: ", uuid)`
  (anch-log) and `std::ostream_iterator<anch::UUID>` did not compile. They are now in the namespaces of their classes.
- anch-cli: an RGB color of `Formatter` was ignored when a predefined one had been set before
  (`fgColor(Color::RED).fgColor({1, 2, 3})`). The last color is now used.
- anch-cli: `ArgHandler::printBanner` printed the file of `App::bannerPath` and the text of `App::banner` when both were
  set. As documented, the file is now used only when there is no text.
- anch-ini, anch-cli: two internal functions were in the global namespace (`toNumber`, `setNum`). With the static
  libraries, a function of the application with the same name and parameters could replace them, and values were wrong.
- anch-oas: the models generated for an `enum` of numbers did not compile with Clang when `float` or `double` can not
  hold one of them exactly (`16777217` for a `float`). The values are now literals of the type of the property, and an
  `enum` with a number outside the range of `float` is ignored with a warning.
- anch-rest-curl: a streamed body which did not start at the beginning of its stream was sent again from the beginning
  of the stream after a `307` or `308` redirection.
- anch-oas: the XML warnings about the properties of a schema used in `allOf` were written several times.
- anch-sql: `exists` and `notExists` of the `SELECT` builder were ignored when nothing else was in the same clauses:
  `where(clauses().exists(query))` selected every row, without error.
- anch-sql: `windowByRowNumber` and `windowByRank` of the `SELECT` builder always built invalid queries. The maximum
  row number is excluded, and 0 means no limit.
- anch-sql: `in` and `notIn` of the `SELECT` builder with a `std::vector` (`field("id").in(ids)`) were declared
  without being defined, and could not be linked. The list is a named parameter ; when it is empty, `in` is false and
  `notIn` is true.
- anch-sql: `ResultSet::get` raised `std::invalid_argument` for the texts which are not points in time
  (`anch::date::DateTime`, `std::chrono::sys_time`). It raises a non fatal `SqlException`, as documented and as for the
  other types.
- anch-sql: a `double` too large for `float` was read as infinity by `ResultSet::get<float>`. It is now refused, as the
  same number in a text.
- anch-sql: PostgreSQL results of queries with parameters:
  - some `timestamp` of the years after 32767 were read as other points in time, without error ;
  - a `date` out of the years 0 to 9999 could not be read, even as a string ;
  - the texts of these values, and of the years BC, are now the ones of PostgreSQL (`0044-03-15 00:00:00 BC` instead of
    `-0043-03-15 00:00:00.000000`).
- anch-sql: a number too large for a PostgreSQL `float4` was written as infinity. The server now refuses it.
- anch-sql: with SQLite, `ResultSet::get<anch::date::DateTime>` refused the texts without milliseconds, as the ones of
  `CURRENT_TIMESTAMP` and `datetime()`. They are read in UTC.
- anch-sql: the MySQL driver did not compile with the client library of MySQL (libmysqlclient), only with the one of
  MariaDB.
- anch-msg-rabbitmq: the build failed with the versions of librabbitmq-c before 0.14, as the one of Ubuntu 24.04 (0.11).
  The driver is now skipped with a status message, as it is when the library is not found.
- anch-log: the `thread-safe` and `low-priority` options of a file writer did not override the global ones:
  `low-priority=false` was ignored when it was `true` globally, and `thread-safe=false` was always ignored. File
  writers with `thread-safe=false` are now really not protected against concurrent access.
- anch-json: the messages of `MappingError` could contain bytes which are not UTF-8 (character of the input cut in the
  middle, or invalid input), so they could not be written in a JSON response or stored in a database. They now quote
  whole characters, and U+FFFD in place of the invalid bytes.

## [0.5.0] - 2026-12-28

### Breaking changes

- anch-ini: `#` and `;` start a comment at the beginning of a line or after a space or a tab only: glued to a
  value, they are part of it (`color=#ff0000`, `url=http://host/page#anchor`, `list=a;b` ; they ended the value
  wherever they were). `\#` and `\;` are still part of the value.
- anch-sql: the SQLite3 driver creates the database file when it does not exist (SQLite default behavior ; the
  `?mode=rw` URI parameter refuses to create it).
- anch-rest-client: `base64Encode` removed (use `anch::crypto::Base64::encode`): anch-rest-client depends on
  anch-crypto.
- anch-json: `WriterContext` buffers the characters it writes (blocks of `WriterContext::BUFFER_SIZE`): code which
  writes directly in `WriterContext::output` while the context is used has to call the new `flush()` first. Output
  stream errors are reported when the buffer is written. `serialize` of an `anch::Flux` still writes each value as
  it comes.
- anch-sql: `ResultSet::readString` virtual method (drivers): reads a column as `std::string` for
  `ResultSet::get<std::string>`.
- anch-log: writers receive each message as an `anch::log::Record` (logger name, level, message):
  `Writer::write(const Record&)` replaces `write(const std::string&)` and `Writer::format(record, line)` appends the
  log line to a string. The level and the logger name are no longer put in the MDC (`$C{level}` and `$C{logger}`
  patterns: use `$p` and `$c`). Pattern items (`anch::log::fmt::IFormatter`) append to the line
  (`format(const Record&, std::string&)`): `formatValue`, `getType` and `FormatterType` are removed.
  `Logger::write` takes a `std::string_view`.
- anch-date: `IDatePartFormatter::format` (custom parts of `DateFormatter`) appends to a `std::string` instead of
  writing in a `std::ostream`, and can throw `std::bad_alloc`.
- anch-json: names of described fields are prepared once (`anch::json::FieldName`): `GenericMapper::serialize(field,
  value, context)` and `WriterContext::writeNull`, `writeEmptyArray` and `writeEmptyObject` take a
  `const FieldName&` ; `WriterContext::writeField(std::string_view)` still writes names known at run time (map keys).
- anch-sql: result sets keep the names of their columns in a list (`ResultSet::_columnNames`, protected member
  filled by drivers) instead of the `_fields` map.
- anch-sql: without transaction, `Connection::batchUpdate` executes a batch of several values in its own
  transaction: an error (of the database, of the mapper, ...) leaves none of its rows (each value was committed on
  its own and an error left the rows of the previous values). In a transaction, the rows of a batch are still part
  of it.
- anch-sql: a transaction begins on the database with its first statement: `Connection::startTransaction` (and
  `begin`) sends nothing and the error to begin it, if any, is raised by the first statement ; `commit` and
  `rollback` of a transaction without statement send nothing (PostgreSQL `now()` gives the time of the first
  statement).
- anch-sql: the PostgreSQL driver needs libpq 14 or later (pipeline mode) ; `PostgreSQLPreparedStatement` is built
  with its `PostgreSQLConnection` instead of the `PGconn*`.
- anch-rest: `Headers` keeps the header fields (name and value) in insertion order instead of a `std::map` of the
  values by name (`Headers::Map` is removed): headers are iterated by field, one by value
  (`for(const auto& [name, value] : headers)`, `Headers::Field`), `getAll` returns `std::vector<std::string_view>`,
  `size()` counts the fields, `set()` keeps the place of the first field of the header and `operator==` compares the
  fields in order (names case insensitive).
- anch-rest-server: an unknown path is answered with a `404` response instead of an `HttpException` thrown through
  the filters: filters get it from `next()`, as `405` responses.
- anch-rest: `Request::getPathParameters()` and `setPathParameters()` use the names and decoded values in pattern
  order (`std::vector<std::pair<std::string, std::string>>`) instead of a `std::map` ; `Route::handle(Request&)` reads
  the path parameters in the request (the vector of values argument is removed).
- anch-json: the SAX reader (`anch::json::Reader`) refuses invalid documents that it accepted, as the deserialization
  of objects does: any other character than `,` between the values of an array (`[1;2]` gave 1 and 2, now
  `UNEXPECTED_FIELD`) and numbers without digit before or after the dot (`1.`, `-.5`, `1.e5`, now `INVALID_FORMAT`).
- anch-conf: the `yaml` and `yml` extensions are read by anch-conf when it is built with anch-yaml: an application can
  not register its own parser for them (`PARSER_PROTECTED`), and a file with these extensions, which was ignored, is
  now read as the other configuration files.
- anch-crypto: in the experimental module, the CBC mode always adds a padding, as OpenSSL does: a whole block when the
  size of the text is a multiple of 16 bytes. Without it, the end of such a text was lost when it looked like a padding,
  and an empty text could not be deciphered. Data without valid padding (truncated, wrong key) are now refused
  (`InvalidBlockException`). So are the texts of these sizes ciphered by a previous version, which have no padding:
  they have to be deciphered with that version.

### Added

- anch-crypto: asymmetric keys and signatures (`crypto/keys.hpp`, `crypto/signature.hpp`): `PublicKey` and
  `PrivateKey` (PEM, DER, JWK components, encrypted PEM private keys, generation), `Signature<A>` with
  `RsaPkcs1<H>`, `RsaPss<H>`, `Ecdsa<C, H>` (NIST P-256, P-384, P-521, signatures `r||s` as in JWS) and `Ed25519` ;
  backend concepts `KeyBackend` and `SignatureBackend` (OpenSSL backend).
- anch-crypto: `Base64Url` (`crypto/b2t/base64url.hpp`): base64url without padding, strict decoding (only canonical
  texts, `std::invalid_argument` otherwise).
- anch-json-jwt (`anch-json/jwt`, option `ANCH_JSON_JWT`, namespace `anch::jwt`): JSON Web Tokens verification
  (`Verifier`: keys bound to one algorithm, `exp` / `nbf` with clock skew tolerance, issuer, audience) and signing
  (`Signer`) with HMAC, RSA PKCS#1 and PSS, ECDSA and Ed25519 ; custom claims described by `anch::Mapping` ; JWK and
  JWK sets reading and writing.
- anch-rest-server: endpoints security (`rest/security.hpp`): `Api::security(SecurityOptions)` with Basic
  (`BasicAuthenticator`, RFC 7617) and Bearer (`BearerAuthenticator`, RFC 6750) authentication ; principal of the
  request in a `thread_local` context (`SecurityContext`, `Principal`: anch-rest-common, `rest/securityContext.hpp`) ;
  access rules of routes (`.anonymous()`, `.authenticated()`, `.roles(...)`), routes authenticated by default once
  security is enabled ; `401` with `WWW-Authenticate` challenges, `403` without role.
- anch-json-jwt: key sets of verifiers (`KeySet`, `StaticKeySet`) and remote JWK sets (`RemoteKeySet`): cache
  (`max-age` of the issuer or default duration), key rotation (unknown `kid` reads the JWK set again, at most once by
  refresh interval), previous keys used while the issuer is unavailable ; anch-rest-jwt: `jwksFetcher`, JWK set read
  over HTTP with the anch-rest client (`Cache-Control` `max-age`).
- anch-rest-jwt (built with anch-rest-server, anch-rest-client and anch-json-jwt): `JwtAuthenticator`, Bearer
  authentication with JSON Web Tokens (roles read from a configurable claim: array or space separated string, nested
  members).
- anch-rest-server: `ApiKeyAuthenticator` (key in a header, a query parameter or a cookie),
  `Authenticator::credentials(request)` (credentials read by each authenticator) ; route rules `.requirements()`
  (every role of one of the requirements: OpenAPI scopes) and `.schemes()` (accepted schemes).
- anch-oas: security generation: access rules of the routes from the security requirements and schemes
  (`.anonymous()`, `.schemes()`, `.requirements()`), client filters of the API key schemes, security of each operation
  in the documentation.
- anch-rest-oauth2 (built with anch-rest-client, namespace `anch::rest::oauth2`): OAuth 2.0 client: provider metadata
  (`discover`, OpenID Connect Discovery), token endpoint (`TokenClient`: `client_credentials`, `refresh_token`,
  `authorization_code` with PKCE), `clientCredentialsProvider` (token provider of `bearerAuth` and `propagateAuth`: cache
  shared between threads, renewal before expiration), PKCE (`codeChallenge`, `randomText`) ; `https` required except on
  the loopback interface.
- anch-rest-oidc (built with anch-rest-jwt, namespace `anch::rest::oidc`): login delegated to an OpenID Connect provider
  (`OidcLogin`: authorization code with PKCE, verified ID token, claims read in described objects), logins in progress
  in an encrypted cookie (`SealedStateStore`) or in another store (`LoginStateStore`), provider read by the first login.
- anch-rest examples: minimal OpenID Connect provider (`anch-rest/examples/oidc`), skeleton to copy for tests.
- anch-rest: cookies (`rest/cookie.hpp`): `Request::getCookie`, `Request::getCookies`, `Response::cookie` and `SetCookie`
  (`Secure`, `HttpOnly` and `SameSite=Lax` by default, checked names, values and attributes, `expired()` to remove a cookie).
- anch-rest: `HttpException::header` (response headers of an error, such as `Retry-After`).
- anch-rest-client: `propagateAuth(fallback)`, filter which sends the Bearer token of the request being served
  (`Principal::token`) to keep the identity of the caller when a service calls another one, or the token of a
  provider without token to propagate ; overridden by an `Authorization` header of the call.
- anch-rest-client: `bearerAuth(TokenProvider)`, Bearer authentication filter with a token provider called for each
  request (renewed tokens).
- anch-sql: `busy-timeout` connection configuration key (`SqlConnectionConfiguration::busyTimeout`, milliseconds):
  SQLite3 connections wait for the locks held by other connections instead of failing with `SQLITE_BUSY`.
- anch-codec: `thriftProtocol` overload on a `TMemoryBuffer`: binary and compact protocols use the buffer directly
  instead of a virtual call to the transport for each value.
- anch-date: `DateFormatter::append`, appends a formatted date to a string.
- anch-sql: drivers can execute the values of a batch together (`Connection::executeBatch`, protected virtual
  method: values bound one after the other by a function) ; `Connection::ensureBegun`,
  `PreparedStatement::prepareExecution` and `PreparedStatement::reshapes` (protected).
- anch-json: `FieldName` (field name escaped and quoted once) and `WriterContext::writeField(const FieldName&)`.
- anch-rest: `Headers::count` (number of values of a header), `Headers::reserve`, `anch::rest::equalsIgnoreCase`
  (header names, authentication schemes).
- anch-codec: `ValueContentType` concept (codecs which give the content type of each value, such as multipart).
- Micro-benchmarks (`bench/`, option `ANCH_BUILD_BENCH`, `bench` preset): one executable per domain
  (`anch-bench-utils`, `-log`, `-date`, `-uuid`, `-json`, `-yaml`, `-codec`, `-thrift`, `-sql`, `-rest`) which prints
  the wall time, the CPU time and the allocations of each operation, writes CSV results and compares them with a
  baseline. PostgreSQL is measured when `ANCH_BENCH_POSTGRESQL` is set. Analysis and optimization plan in
  `performance.todo`.
- anch-sql: `ResultSet::rowCount`, number of rows of the current result when the driver knows it (PostgreSQL, once
  `next` has been called) ; `Connection::queryList` reserves its vector with it (PostgreSQL, 1001 rows read as
  described objects: 10 % faster, CPU time 14 % lower).
- anch-codec: `ThriftConcreteProtocol<P, Transport>`, concrete type of a Thrift protocol
  (`TCompactProtocolT<TMemoryBuffer>` for the compact protocol on a memory buffer, ...): protocols created by
  `thriftProtocol` on a `TMemoryBuffer` are of this type, and code generated with the `templates` option
  (`thrift --gen cpp:templates`) and instantiated on it calls them without a virtual call per value (processors
  installed with `installThrift`).
- anch-rest-thrift: `thriftClientProtocol<P>(client, path)`, protocol of a Thrift client over a `ThriftTransport`
  instantiated on the transport type (`ThriftConcreteProtocol<P, ThriftTransport>`): no virtual call to the
  transport, and a client generated with the `templates` option and instantiated on it calls the protocol without a
  virtual call per value.
- anch-rest: `Response::content() &&`, body of an expiring response moved out without copy.
- anch-ini: `Section::getAllValues`, values of a section and of its subsections by path.
- anch-yaml (target `anch::yaml`, option `ANCH_BUILD_YAML`), YAML 1.2 reader without external library. The whole syntax
  is read, except objects and arrays used as names of fields:
  - conversion to JSON (`anch::yaml::toJson`), from a text or an input stream, to a string or an output stream;
  - pull reader (`anch::yaml::ReaderContext`): events in the data model of JSON, types of the YAML 1.2 core schema,
    tags, anchors and aliases, several documents, scalars as they are written (`raw_scalars` option);
  - SAX reader (`anch::yaml::Reader`: `YAMLItem`, read bytes and `MappingError` notified to `anch::events` observers);
  - errors with their line and column, duplicated names refused, limits for untrusted documents
    (`anch::yaml::MappingOptions`: payload, depth, expansion of the aliases). Checked with the YAML Test Suite, fuzzed
    by `yaml`.
- anch-conf: configuration files in YAML format (`yaml` and `yml` extensions) when anch-conf is built with anch-yaml,
  which becomes a private dependency. Main file, included files and profiles can be in YAML and in INI: objects are
  sections, values are the texts of the file, arrays are the lists separated by commas. Errors give the file, the line
  and the column.
- anch-oas: OpenAPI documents in YAML format, read by `anch::oas::parse` and `anch-oas-gen` when anch-oas is built with
  anch-yaml. The format is found from the content (a JSON document starts with `{`). Errors give the line, the column
  and the path of the value ; merge keys (`<<`) are refused.

### Changed

- anch-rest-client: `basicAuth` refuses users with `:` and credentials with control characters, `bearerAuth` refuses
  tokens which are not RFC 6750 `b64token` (`std::invalid_argument`): no header injection.
- anch-codec, anch-rest: Thrift codec and RPC endpoints (`installThrift`) write and read through protocols on
  `TMemoryBuffer` (list of 1001 structures written about twice faster with the compact protocol) and no longer copy
  request bodies twice.
- anch-codec: Thrift codecs write and read structures with their concrete protocol (`ThriftConcreteProtocol`)
  instead of a `TProtocol` given to a `std::function`, and no longer copy the encoded structure (in a string when
  writing, in a vector when reading). Structures generated with the `templates` option, list of 1001 structures:
  written with 37 % fewer cycles and read with 19 % fewer with the compact protocol (13 % and 26 % with the binary
  protocol).
- anch-rest-thrift: `ThriftTransport` reads its response in place (`readAll`, `borrow` and `consume`: binary and
  compact protocols read strings and variable length integers in the response instead of byte by byte) and takes
  the response body without copy. Client call of a list of 1001 structures with the compact protocol: 16 % fewer
  cycles with an existing client, 34 % with `thriftClientProtocol`, 38 % with a client generated with `templates`.
- anch-rest-curl: the body of a response whose `Content-Length` is known is reserved (bounded by
  `TransportConfig::maxResponseSize`) and read without reallocation: JSON list of 87 KB received with 32 % fewer
  cycles and without page fault (the body grew to 128 KiB, a block that glibc maps and unmaps for each response).
- anch-sql: the PostgreSQL driver reads texts (`text`, `varchar`, `bpchar`, `name`, `json`) and UUID as
  `std::string` without intermediate `anch::sql::Value` (UUID are written from their 16 bytes instead of being
  decoded then formatted): 1001 rows of a UUID and two texts are read about 20 % faster.
- anch-json: serialization writes in a buffer of the writer context instead of a stream buffer call for each token,
  and looks for characters to escape 8 bytes at a time: list of 1001 objects written about 24 % faster.
- Hardening options (`ANCH_HARDENING`): `-fstack-protector-strong` instead of `-fstack-protector-all`, without
  `-ftrapv` (signed integer overflows no longer abort the process: they are checked by UndefinedBehaviorSanitizer in
  the `asan`, `asan-clang` and `fuzz` presets), with `-fstack-clash-protection`, `-fcf-protection` (x86) and
  `_FORTIFY_SOURCE=3` (level 2 with glibc < 2.34). Integer conversions and RFC 3339 parsing are about 4 times
  faster, a REST request of one object and a formatted log message about 8 % faster (micro-benchmarks median: 4 %).
- anch-utils: `ResourcePool` lends the last released resource first (LIFO, it was FIFO): the most recently used
  resources stay warm (database connection caches) while the others stay idle, and the pool no longer allocates
  memory while resources are borrowed and released. Waiting borrowers are still served in arrival order.
- anch-date: numbers written without `std::format` in RFC 3339 formatting and in `DateFormatter`:
  `rfc3339::formatDateTime` about 14 times faster in UTC (7 times with the local offset), `rfc3339::formatDate`
  18 times, `DateFormatter::format` 5 times (JSON writing of an object with a date about 30 % faster, REST request
  of one object about 10 %).
- anch-log: level methods concatenate messages in a stream reused by the thread, writers format lines in a reused
  string without stream and receive the level and the logger name instead of reading them in the MDC: a formatted
  message is about 4 times faster (1.1 µs to 0.29 µs) and no longer allocates memory, a message written in a file
  1.6 times faster, by the low priority writer 3 times ; a disabled level costs a comparison (`Logger::isEnabled`
  is inline).
- anch-json: names of described fields are escaped once, separators are tracked without `std::deque` (no memory
  allocation to write an object in a stream), strings are read 8 bytes at a time and fields of described objects
  are looked up from the field which follows the last one found (instead of a `std::map`): objects are written
  about 20 % faster and read 15 to 20 % faster.
- anch-val: code points of `minLength` and `length` constraints are counted 8 bytes at a time.
- anch-codec: `MediaType::parse` and `MediaType::parseAccept` without intermediate vectors (an `Accept` header of
  a browser is parsed and negotiated about twice faster, with one memory allocation instead of 15) ; codec media
  types are parsed once (`contentTypeOf`, `Codecs`). REST requests of one object are about 10 % faster, of a list
  of 1001 objects 16 %.
- anch-sql: SQLite connections are opened in multi-thread mode (`SQLITE_OPEN_NOMUTEX`: SQLite does not lock them, a
  connection is used by one thread at a time as every connection) and read texts without intermediate
  `anch::sql::Value` ; prepared statements keep their parameters values (strings reuse their buffers) and their
  sending arrays between executions, PostgreSQL strings and bytes are sent without copy ; result sets keep their
  columns names in a list (one memory allocation instead of one per column). SQLite: 1001 rows read 40 % faster, a
  query of one row 18 % (11 memory allocations to 7) ; PostgreSQL: client CPU time of a query of one row 5 % lower
  (16 memory allocations to 7).
- anch-sql: PostgreSQL sends `START TRANSACTION` with the first prepared statement of a transaction, and the values of
  a batch together, with the `START TRANSACTION` and the `COMMIT` of its own transaction, in one round trip (libpq
  pipeline mode): a transaction of 3 inserts takes 4 round trips instead of 5 (client CPU time 16 % lower), an insert
  and a batch of 2 rows in a transaction 3 instead of 5 (30 %), a batch of 100 rows without transaction 1 round trip
  and 1 commit instead of 100 (34 ms to 0.9 ms with a local server). SQLite: batch of 100 rows about 37 % faster (one
  transaction).
- anch-sql: rows read as described objects (`queryList`, `queryOne`, `queryEach`, `readRow`, `rowAs`) format the
  error message of a `NULL` column only when the error occurs, not for each field of each row: 1001 rows of 4 text
  columns read 42 % faster with SQLite (4022 memory allocations to 2020), 34 % with PostgreSQL (CPU time 45 %
  lower).
- anch-rest: routes are searched on the request path segments without copy (decoded copies only for a
  percent-encoded path) nor exception (`404` response), path parameters are kept in a vector ; headers are fields in
  a vector (case insensitive comparison without intermediate ordering) ; an `Accept` header is parsed in place ; the
  content type of an endpoint response is formatted once by codec and a body writer owns the endpoint result (no
  shared copy) ; the nginx bridge reuses the reading and writing areas of each thread. Request of one object about
  40 % faster (2.1 µs to 1.3 µs, 50 memory allocations to 19 ; by the nginx bridge 2.4 µs to 1.5 µs), creation 30 %,
  unknown object 50 %, unknown path 8 times (2.3 µs to 0.29 µs, 22 memory allocations to 4).
- anch-conf: the error raised when a file is not found gives the registered extensions.

### Fixed

- anch-rest-thrift: sizes read in a response by a Thrift client over `ThriftTransport` (strings, containers) are
  checked against its bytes left: a response which announces more elements than it holds is refused before they
  are allocated (the limit was the maximum message size of the Thrift configuration, 100 MB by default).
- anch-ini: a multiline value (`\\` at the end of a line) always raised a `ParserError` (`PARSING_ERROR`): the
  next line is appended to the value.
- anch-rest: `rest/anch_rest_nginx.h` (nginx module C ABI, included by `rest/nginxApplication.hpp`) is installed
  with the public headers: nginx applications could not be built with an installed framework.
- anch-sql: columns of the same name (joins: `SELECT c.id, c.name, a.id, a.street`): result sets counted the
  distinct names only, the following columns could not be read by index (`Index out of range`) and
  `ResultSet::columns` lost them. `columnIndex` and `get` by name still give the last column of a name.
- anch-sql: a PostgreSQL result set read until its end and deleted after another statement of its connection read
  the results of this statement, which were lost (empty result set, without error).
- anch-json: the SAX reader (`anch::json::Reader`) notified an undefined value for a number out of the range of
  `double` (`1e400`, `1e-400`). `POTENTIAL_OVERFLOW` is notified to the error observers, the error that the
  deserialization of objects raises.
- anch-msg, anch-cache: driver parameters whose key contains `.` (`kafka.linger.ms`) were ignored, without error, when
  they were read from a configuration file. A Kafka configuration with an unknown `kafka.<property>` is now refused, as
  documented.
- anch-sql: `SqlConnectionFactory` crashed when the configuration had no `anch::sql` section. The factory is now created
  without database: `createConnection` and `getPool` raise a `SqlException`.
- anch-ini, anch-conf: the reading of a configuration file never ended when it failed, for example with a directory
  named `application.ini`. anch-ini now raises a `ParserError` (`NOT_READABLE`) and anch-conf ignores directories.
- anch-crypto: `Base64`, and in the experimental module the hash functions and the parallel cipher, never ended when the
  reading of their input stream failed. They now stop, and `bad()` is `true` on the stream. The hash of a stream which
  is already in error is no longer the previous one: it is the hash of an empty content.
- anch-crypto: in the experimental module, the parallel decipher of incomplete or empty data in CBC mode could crash or
  write wrong bytes, then refused valid data. The sequential one wrote 16 bytes of uninitialized memory when its input
  stream could not be read.
- anch-crypto: in the experimental module, the parallel cipher and decipher never ended after `setNbThread(0)`, which
  now sets the number of CPU, as the constructor does.

## [0.4.0] - 2026-12-12

### Breaking changes

- anch-sql: parameter and column values are `anch::sql::Value` (`std::variant` of `NULL`, `bool`, `int64_t`,
  `uint64_t`, `double`, `std::string`, `anch::sql::Bytes`, dates and `anch::UUID`) instead of
  `std::optional<std::string>`: `anch::sql::ParameterValue` is removed, `toParameter` returns typed values
  (`anch::sql::toText` gives their text), `ValueChecker` of the query builder returns `std::optional<Value>`, and
  drivers implement `ResultSet::getValue(idx) -> Value` instead of the two text `getValue` methods.
- anch-sql: `ResultSet::get<T>` conversions are strict: a value outside the range of the type (negative value read
  as an unsigned integer, which was accepted modulo 2^n), a fraction read as an integer or a text which is not
  entirely a value raise a non fatal `SqlException`.
- anch-sql SQLite: parameters are bound with their storage class (`INTEGER`, `REAL`, `TEXT`, `BLOB`) instead of
  text, and columns are read with theirs; `anch::date::DateTime` (and `std::chrono::sys_time`) parameters are
  ISO 8601 texts in UTC with microseconds (`2026-11-30T12:34:56.789123Z`) instead of local time with milliseconds.
  `ResultSet::get<anch::date::DateTime>` reads both forms.
- anch-sql MySQL / MariaDB: prepared statements bind parameters and read columns in binary protocol (integers,
  `DOUBLE`, `TINYINT` booleans, strings, `BLOB`, `DATE`, `TIME`, `DATETIME` with microseconds) instead of text;
  `anch::date::DateTime` values are written and read in UTC (`DATETIME` and `TIMESTAMP` columns, also by queries
  without parameters) instead of local time; binary columns are read as `anch::sql::Bytes`.
- anch-sql PostgreSQL: prepared statements use the binary format: parameters are encoded for the types inferred
  by the server (`PQdescribePrepared`; other types, integers out of range and strings are sent as text) and
  columns are decoded according to their types; results with other column types (`numeric`, arrays, ...) and
  queries without parameters stay in text format. `timestamp` columns are UTC.
- anch-sql: the text of `anch::date::DateTime` values (`anch::sql::toText`, PostgreSQL arrays, ...) is ISO 8601 in
  UTC with microseconds (`2026-11-30T12:34:56.789123Z`) instead of local time with milliseconds.
- anch-oas: `anch::oas::Schema::properties` is an `anch::oas::Properties` (properties in the order of the document,
  `entries`, `find`) instead of a `std::map`; generated models declare and register their fields in the order of the
  document instead of the alphabetical order (JSON fields are written in this order).

- anch-rest: `anch::rest::percentDecode` and `anch::rest::percentEncode` are moved to anch-utils
  (`stringUtils.hpp`): `anch::percentDecode` and `anch::percentEncode`, same behaviour.
- anch-msg RabbitMQ: integer parameters (`prefetch`, `heartbeat`, `queue-expires`) are read as the other drivers
  ones: leading spaces and `+` sign are refused.

### Added

- anch-utils: `anch::percentDecode` (optional `+` as space) and `anch::percentEncode` (RFC 3986) in
  `stringUtils.hpp`, used by anch-rest and by the URLs of the messaging and cache drivers.
- anch-msg, anch-cache: `ConnectionConfiguration::integer` / `boolean` and `StoreConfiguration::integer` /
  `boolean`, checked parameters of the drivers (same error messages for every driver).
- anch-network: `anch::network::tlsOptions` and `anch::network::tlsParameter` (`network/tlsParameters.hpp`), TLS
  options of a client from the `tls-ca`, `tls-cert`, `tls-key`, `tls-key-password` and `tls-verify` parameters,
  shared by the STOMP, RabbitMQ, Redis and memcached drivers.
- anch-msg: `msg/driver.hpp`, conventions shared by the drivers: names of the AnCH headers (`x-anch-id`,
  `x-anch-timestamp`, ...) and their reserved prefix, `nanos` and `millis` instants.
- anch-val: `val/constraints.hpp` is split into headers which can be included alone: `val/strings.hpp`,
  `val/numbers.hpp`, `val/collections.hpp`, `val/checks.hpp` (`required`, constraints concepts and checks),
  `val/context.hpp` (validation context) and `val/scalar.hpp` (`IsScalar`); `val/constraints.hpp` includes them.
- anch-sql: binary values `anch::sql::Bytes` (`std::vector<std::byte>`) bound as parameters and read from columns
  (also as fields of described objects).

- anch-utils: `anch::ScalarMapping<T>`, text form of value types (enumerations, identifiers, ...) shared by every
  format: enumerated values (`values` of `anch::ScalarValue<T>`) or `toString` / `fromString` functions;
  `anch::scalarToString`, `anch::scalarFromString`, concepts `anch::MappedScalar` and `anch::EnumeratedScalar`.
  anch-json writes mapped values as JSON strings, anch-csv as fields, anch-val considers them as scalars.
- anch-utils: field options of a format (concept `anch::FieldOption`), given to `registerField` with the constraints:
  formats and anch-val ignore the options they do not know (an XML attribute option does not change JSON).
- anch-xml (target `anch::xml`, option `ANCH_BUILD_XML`), XML 1.0 with namespaces and an API shaped like anch-json,
  without external dependency:
  - objects mapping: `anch::xml::serialize` / `deserialize` of objects described by `anch::Mapping`, of collections,
    maps and `anch::Flux` of them, on streams; `XMLMapper`, `XmlFormat`; field options `attribute`, `text`,
    `wrapped`, `name` (XML name of a field, the other formats keep the name of the field), `ns`, `collapse`; root elements declared by `anch::xml::Element<T>`; strict reading in the
    registration order, `xsi:nil` only on nullable values and `xsi:type` refused (as XML Schema), anch-val
    constraints, errors with the XPath of the value;
  - XML schemas, in a library of their own (target `anch::xsd`, option `ANCH_BUILD_XSD`, `anch-xml/xsd/`):
    `anch::xsd::generate<T...>()` generates the schemas of described objects (model
    `anch::xsd::SchemaSet`, `Schema`, `ComplexType`, `SimpleType`, ...; one schema by namespace with their
    imports; constraints as facets, other ones as annotations and warnings), `anch::xsd::write` writes them,
    `anch::xsd::parse` / `load` read them (supported subset, other constructs refused with their path,
    `xs:include` and `xs:import` found by a `Resolver`), `anch::xsd::Validator` validates documents against
    them (native, streamed, errors with their path), `anch::xsd::generateModels` and the `anch-xsd-gen` tool
    (installed) generate C++ models (structures, enumerations, descriptions with the XML options and the constraints
    of the facets, root elements) from schemas, stable after one generation;
  - DOM (`anch::xml::dom`: `parse`, `Document`, `Element`, `Node`, `serialize` with the missing namespace
    declarations added);
  - SAX reader (`anch::xml::Reader`: `XMLItem`, read bytes and `MappingError` notified to `anch::events` observers);
  - pull reader context (`anch::xml::ReaderContext`: events, names with their namespace, attributes, namespace
    declarations, texts, comments and processing instructions with the `read_comments` option) and writer context
    (`anch::xml::WriterContext`: escaping, namespace declarations, comments, processing instructions, indentation).

  Safe for untrusted documents: document type declarations refused (no external entity, no entity expansion), UTF-8
  only, limits of `anch::xml::MappingOptions` (payload, depth, names, attributes, texts). Readers fuzzed by
  `xml-reader`, DOM by `xml-dom`, objects by `xml-objects`, schemas by `xsd-reader`, validation by `xsd-validator`
  (`anch-xml/anch-xml.todo`).
- anch-codec: XML plugin (target `anch::codec-xml`, option `ANCH_CODEC_XML`, built with anch-xml): codecs
  `anch::codec::Xml` (`application/xml`) and `anch::codec::XmlText` (`text/xml`, same options) of described objects
  with their root element, and of collections and maps of them, listed in `anch::codec::Available` after CSV.
  `SERVER` checks constraints of read values and bounds them to 2 MiB (`ContentTooLarge`), `CLIENT` checks written
  values and ignores unknown fields; anch-rest and anch-msg read and write XML bodies without code of their own.

### Changed

- anch-xsd: run-time description of the documents (`xsd/description.hpp`: `Descriptions`, `ObjectDescription`,
  `FieldDescription`, `ValueDescription`, `SimpleDescription`), built from `anch::Mapping` by
  `anch::xsd::describe<T...>()` or by other generators, and `anch::xsd::generate(descriptions)`:
  `generate<T...>()` generates the schemas of `describe<T...>()`.
- anch-oas: XML representation of the generated models, by default when the document has `xml` objects or XML
  bodies (`--xml` / `--no-xml`, `ModelOptions::xml`): `xml` objects read (`anch::oas::XmlObject`), field options
  (`attribute`, `name`, `wrapped`, `ns`) and root elements (`anch::xml::Element`); `application/xml` and `text/xml`
  bodies of objects use `anch::codec::Xml` and `anch::codec::XmlText` in the generated endpoints.
- anch-oas: XML schemas of the generated models (`--xsd`, `ModelOptions::xsd`, `GeneratedModels::schemas`): one
  schema by namespace, every model is a root element, the schemas anch-xsd generates from the compiled models
  (anch-oas is linked with anch-xsd when it is built).
- anch-oas: enumerations are generated with their `anch::ScalarMapping` in the models header, instead of anch-json
  mappers in the source file (the source only includes the header). Their texts are used by every format.

### Fixed

- anch-rest nginx module: a HTTP/2 stream reset by the client (or a HTTP/2 connection closed by the client) while a
  thread pool handler was writing its response did not cancel the handler: it waited forever for response buffers,
  its request and connection were never closed and nginx workers never stopped (graceful shutdown) or stayed busy
  after `SIGTERM`.

## [0.3.0] - 2026-12-06

### Breaking changes

- anch-crypto is always built (option `ANCH_BUILD_CRYPTO` removed): anch-network depends on it (TLS API). The framework
  needs OpenSSL >= 3.0 (libcrypto and libssl).
- anch-crypto needs OpenSSL >= 3.0 (default backend of the cryptography API): `ANCH_BUILD_CRYPTO` fails without it.
- anch-crypto: the historical implementations move to anch-crypto-experimental (built with
  `ANCH_CRYPTO_EXPERIMENTAL`), in the `anch::crypto::experimental` namespace and under `crypto/experimental/`
  (`crypto/experimental/hash/sha256.hpp`, `anch::crypto::experimental::SHA256`, ...): hash functions, `AES`, the
  `CBC`, `CFB`, `OFB` and `CTR` modes, the `PKCS5Padding`, `ISO7816_4Padding` and `ANSIX923` paddings. `anch::crypto`
  keeps the cryptography API, base64 and the UUID providers. Use the API (`anch::crypto::Digest`, `Mac`, `Aead`) with
  the OpenSSL backend instead.
- anch-crypto: the `ECB` and `PCBC` modes, `ZeroPadding` and the `HMAC` function (`std::string` keys, wrong result with
  keys longer than the hash block) are removed: use `anch::crypto::Mac<anch::crypto::Hmac<H>>` and
  `anch::crypto::Aead`.
- anch-crypto: `registerMD5UUIDProvider` and `registerSHA1UUIDProvider` are declared in `crypto/uuid.hpp` (instead of
  `crypto/hash/md5.hpp` and `crypto/hash/sha1.hpp`) and compute digests with OpenSSL.
- `ANCH_CPU_AES` and `ANCH_CPU_DETECTION` (AES-NI) only apply to anch-crypto-experimental: anch-crypto no longer
  depends on anch-device.
- anch-date: `anch::date::Date` (a point in time) is renamed `anch::date::DateTime` (`date/dateTime.hpp`);
  `anch::date::Date` (`date/date.hpp`) is a calendar day (0000-01-01 to 9999-12-31, always valid) which replaces
  `std::chrono::year_month_day`: RFC 3339 `full-date` (`rfc3339::parseDate`, `formatDate`), anch-json, anch-csv,
  anch-val scalars and anch-oas `date` format use it. It is ordered, days, months and years can be added
  (`plusDays`, `plusMonths`, `plusYears`, `daysUntil`), it is parsed and formatted (`parse`, `format`,
  `operator<<`) and explicitly converted from and to `year_month_day` and `sys_days`; conversions with points in
  time give the time zone (`anch::date::Zone`: `DateTime::date(zone)`, `Date::startOfDay(zone)`, `Date::today`).
- anch-date: `DateTime` only holds its point in time (8 bytes instead of 12 fields and a virtual destructor): its
  broken down representation is computed by `fields(zone)` (`DateFields`: local time or UTC, months 1-12, ISO
  weekday). The default constructor is epoch (`DateTime(bool init = true)` is removed: `DateTime::now()` gives the
  current time) and `DateTime(const DateFields&)` builds a point in time from local fields. `IDatePartFormatter`
  formats and parses `DateFields` (its protected accessors are removed): `DateFormatter` computes them once.
- anch-date: `anch::date::Time` (`date/time.hpp`) is a time of day (00:00:00 to 23:59:59.999999999, without time
  zone, always valid): RFC 3339 `partial-time` (`rfc3339::parseTime`, `formatTime`, `Time::parse`, `format`,
  `operator<<`), ordered, `plus` (wraps around midnight), `now(zone)`, explicit conversion to the duration since
  midnight; conversions with points in time give the time zone (`DateTime::time(zone)`, `Date::at(time, zone)`).
  anch-json, anch-csv and anch-val (scalar) map it. `Date::startOfDay(Zone::UTC)` checks the range of points in
  time (an out of range day overflowed).
- anch-sql: `anch::sql::Time` is removed: TIME columns and parameters are `anch::date::Time`
  (`ResultSet::get<anch::date::Time>`); `ResultSet::getTimeFormatter` and `getDefaultTimeFormatter` are removed.
- anch-sql: `anch::sql::Date` and `anch::sql::Timestamp` are removed: DATE columns and parameters are
  `anch::date::Date` (years before 1678 can be read), timestamps are `anch::date::DateTime`
  (`ResultSet::get<anch::date::Date>`, `get<anch::date::DateTime>`); `ResultSet::getDateFormatter` and
  `getDefaultDateFormatter` are removed.
- anch-sql: the `SELECT` builder generates named parameters from columns (`t.id = :t_id`, `BETWEEN :t_id_min AND
  :t_id_max`, `_2`, `_3`, ... for a name already used); merged clauses, subqueries and unions rename their
  colliding names and keep their parameters (`UNION` and `IN` / `EXISTS` subqueries lost them). `SQLQuery` holds
  `Parameters` (`getParameters()` replaces `getValues()`). `ClauseMaker` receives the parameters names
  (`equals(column, names)`, ...); the `exists` and `notExists` clause makers and the `isValidValue` specializations
  of `SelectBuilder`, `SQLQuery` and `Fluent` (which bound SQL text as values) are removed: `isValidValue` accepts
  every `Bindable` value (an empty `std::optional` or string skips the clause) and values are `const`.
  `Connection::batchUpdate` maps each value to `Parameters` (`std::function<void(Parameters&, const T&)>`).
- anch-sql: prepared statements use named parameters (`:name`) instead of `?`: `?` (and PostgreSQL `$1`, SQLite
  `?1`, `@name`, `$name`) are refused. `PreparedStatement::set(name, value)` and `setNull(name)` replace
  `set(idx, value)` and `setNull(idx)`; `set(Parameters)`, `getParameterNames()` and `getQuery()` are added; every
  missing parameter is reported by name before execution, an unknown name when it is bound. `Connection::query`,
  `queryMapRow`, `queryExtract` and `update` take `Parameters` instead of positional values (the parameters of
  previous executions of a cached statement are not reused). A name used several times is bound once (MySQL: each
  `?` points to the same value). PostgreSQL `jsonb` `?` operators can be used in prepared statements;
  `PQdescribePrepared` is no longer called. `findPlaceholders` and `numberPlaceholders` are removed.
- anch-json: `Factory<T>::getInstance()` returns a constant mapper: fields are registered once, when the mapper is
  built from the description of the type (`registerField` could change the shared mapper of a type afterwards).
- anch-val: `Violation::path` is an `anch::val::Path` (segments: field names, map keys and items indexes) instead of a
  JSON Pointer string: `path.pointer()` formats it as a JSON Pointer (also written by `operator<<`), other formats
  (XML) will format the segments their way.
- anch-val: `validate` refuses at compile time fields whose class is neither described nor a scalar (their
  description is probably not visible: it was silently not validated); `anch::val::IsScalar<T>` declares value types
  (numbers, enumerations, strings, UUID, dates and `std::chrono` types are scalars), `anch::val::Validatable<T>` tells
  whether a type can be validated. Descriptions (`anch::Mapping<T>`) have to be declared in the header of their type.
- anch-json: `anch::json::validate` and `isValid` are replaced by `anch::val::validate` and `isValid` (anch-val,
  `val/validation.hpp`), which validate the common description of objects (`anch::Mapping`) without format.
- anch-json: `anch::json::registerObject` is removed: types are described by an `anch::Mapping<T>` specialization
  (anch-utils, `mapping.hpp`), shared by formats, whose `registerObject(anch::ObjectMapper<T> auto& mapper)` function
  registers the fields. Fields of `std::optional`, pointers, collections and maps are mapped with the mapper of their
  value type: the explicit mapper type forms (`registerField<MapperType>(...)`, getters and setters
  `registerField<P, MapperType>(...)`) are removed, descriptions only use the forms of the `anch::ObjectMapper`
  concept, common to formats. Code
  generated by anch-oas declares the descriptions in the models header (the source only holds enumeration mappers).
- anch-json: fields constraints have moved to anch-val, without deprecated aliases: `anch::json::required`,
  `minLength`, `maxLength`, `pattern`, `format`, `minimum`, `maximum`, `exclusiveMinimum`, `exclusiveMaximum`,
  `multipleOf`, `minItems`, `maxItems`, `uniqueItems`, `minProperties`, `maxProperties`, `allowed`, `items`, `custom`,
  their types, `setPatternCompiler`, `registerFormat`, `Violation`, `ValidationContext`, `StringLike`, `MapLike`,
  `Collection`, `Number` are in `anch::val` (header `val/constraints.hpp`). `anch::json::validate` and `isValid`
  are unchanged and return `anch::val::Violation`. Code generated by anch-oas uses `anch::val`.
- anch-crypto: `CTR` follows NIST SP 800-38A, as OpenSSL: the nonce is the initial counter block, incremented as a
  big endian integer of the block size for each block. Data ciphered by previous versions can not be deciphered: the
  index of the block was written in the 2 last bytes of the nonce, in the CPU byte order, and the key stream was
  reused every 65536 blocks (1 MiB with AES). The block index of modes of operation (`cipherBlock`,
  `decipherBlock`) is a `uint64_t`.
- anch-json: strings are read as RFC 8259 and RFC 3629 require: unescaped control characters (below `0x20`) and
  invalid UTF-8 (invalid bytes, truncated sequences, overlong encodings, surrogates, code points above U+10FFFF) are
  refused with `ErrorCode::INVALID_FORMAT`. Strings of ignored fields are checked as mapped ones, escape sequences
  included.
- anch-rest: `ThriftCodec::deserialize` and `Protobuf::deserialize` take the `Side` which reads the body; server side
  Protobuf, Protobuf JSON and Thrift bodies are bounded by `anch::codec::maxBodySize` (2 MiB by default, as JSON and
  form bodies; `413` above).
- anch-rest: codecs have moved to anch-codec, without deprecated aliases: `anch::rest::Json`, `Text`, `Side`,
  `MediaType`, `ContentTooLarge`, `Serializer`, `Deserializer`, `contentTypeOf`, `readContent`, `negotiate`,
  `anch::rest::media::*`, `Protobuf`, `ProtobufJson`, `ProtobufMessage`, `ThriftStruct`, `ThriftProtocol`,
  `ThriftCodec`, `ThriftBinary`, `ThriftCompact`, `ThriftJson`, `thriftMediaType`, `thriftProtocolOf`,
  `thriftProtocol`, `thriftWrite`, `thriftRead` have the same names in `anch::codec`; `anch::rest::serializeBody` and
  `deserializeBody` are `anch::codec::serialize` and `deserialize`. Headers `rest/codec.hpp`, `rest/mediaType.hpp`,
  `rest/jsonCodec.hpp`, `rest/protobufCodec.hpp`, `rest/thriftCodec.hpp` are replaced by `codec/codec.hpp`,
  `codec/text.hpp`, `codec/mediaType.hpp`, `codec/json.hpp`, `codec/protobuf.hpp`, `codec/thrift.hpp`
  (`anch::rest::BodyStream` is in `rest/bodyStream.hpp`). anch-rest-common depends
  on anch-codec-json, anch-rest-protobuf and anch-rest-thrift on anch-codec-protobuf and anch-codec-thrift (their
  codecs are no longer part of them); anch-rest-thrift is header only. `ANCH_REST_PROTOBUF` and `ANCH_REST_THRIFT`
  only build RPC libraries, the codecs are built according to `ANCH_CODEC_PROTOBUF` and `ANCH_CODEC_THRIFT`. Code
  generated by anch-oas uses the anch-codec names and headers.
- anch-ut: `ut/socketClientRunner.hpp` and `ut/socketServerRunner.hpp` (not implemented) are no longer installed, and
  the unimplemented `--runner`, `--start`, `--stop` and `--gen-ctest` options are removed.
- anch-ut: the deprecated `anch::ut::assert` alias is removed: use `anch::ut::assertThat`.
- anch-cli: the first `--` ends options (POSIX convention); next arguments, `--` included, are positional arguments.
  Each `--` used to toggle options parsing.

### Added

- anch-cache (target `anch::cache`, option `ANCH_BUILD_CACHE`, ON by default, header only): cache API
  `anch::cache::Cache<K, V>` (`get`, `getAll`, `put` with a time to live, `putIfAbsent`, `remove`, `getOrLoad`) and
  in-process cache `LocalCache<K, V>`: segments with their own lock, LRU eviction by number of entries or weight,
  expiration after write or access, removal listener, statistics, a single load of a key at a time by `getOrLoad`.
  Distributed caches: `RemoteCache<K, V, C>` (values serialized by an anch-codec codec, keys prefixed by the cache
  name) over a `Store` (bytes by text keys) created by `StoreFactory` from the `anch::cache` configuration section
  (drivers loaded with `dlopen("libanch-cache-<driver>.so")`, `memory` driver), failures policy (`failures=miss` or
  `throw`).
- anch-cache-memcached (target `anch::cache-memcached`, option `ANCH_CACHE_MEMCACHED`, ON by default, without external
  dependency): memcached driver (`driver=memcached`, meta protocol of memcached >= 1.6, anch-network connections):
  several servers (consistent hashing compatible with the ketama distribution of libmemcached), connections pool,
  unavailable servers skipped during `retry-delay`, TLS (`tls=true` and `tls-*` parameters), authentication,
  invalid keys hashed. Replies parser fuzzed by `memcached-response`.
- anch-cache-redis (target `anch::cache-redis`, option `ANCH_CACHE_REDIS`, skipped when hiredis is not found): Redis
  driver (`driver=redis`, Redis >= 6.2 and Valkey): `redis://` and `rediss://` URLs (anch-network connections, TLS
  parameters as the anch-msg drivers), connections pool, `key-prefix`, durable by default (no time to live,
  `failures=throw`). Its connections are the ones of the anch-msg Redis driver (internal Redis client shared by both
  drivers).
- anch-msg (target `anch::msg`, option `ANCH_BUILD_MSG`, ON by default): messaging API inspired by JMS 2.0, with
  interchangeable providers. `Message` (UUID v7 identifier, timestamp, correlation identifier, reply destination,
  ordering key, properties, body written and read by anch-codec codecs: `Message::of<C>`, `body<C>`), destinations
  (`Queue`, `Topic`, temporary, durable or shared `Subscription`), `Connection` shared by threads, `Session` confined
  to a thread (`send` with priority, time to live and delay options, `receiver`, `unsubscribe`), `Receiver` (pulled
  reception with a timeout) and `Delivery` (`acknowledge`, `reject` with or without new delivery, delivery count),
  `AUTO`, `CLIENT` and `DUPS_OK` acknowledgement modes, `Capabilities` declared by providers (an absent capability
  raises `MsgException`), `Listener` (threads, acknowledgement after processing, new deliveries until a maximum, then
  dead letter ; invalid bodies rejected at once). In-process provider `MemoryBroker` (every capability but
  transactions). anch-codec is built with anch-rest or anch-msg.
- anch-msg: `ConnectionFactory` creates connections from the `anch::msg.<name>` configuration sections (`driver` and
  driver parameters): `memory` driver, drivers registered with `registerDriver`, or loaded from
  `libanch-msg-<driver>.so` (`anch_msg_create_connection`).
- anch-msg-rabbitmq (target `anch::msg-rabbitmq`, option `ANCH_MSG_RABBITMQ`, skipped when librabbitmq-c is not found):
  RabbitMQ driver (AMQP 0-9-1): durable queues with priorities and dead letter queue, fanout exchanges for topics,
  durable, shared and temporary subscriptions, acknowledgements, delivery count, expiration, properties, transactions.
- anch-msg: anch-events adapter (`msg/events.hpp`): `EventPublisher` sends the events of an `EventBus` or an
  `Observable` to a queue or a topic, `EventSubscriber` gives the messages of a queue or a subscription to a bus or an
  observable ; received events have the header `x-anch-msg-source` and are not sent again. anch-msg depends on
  anch-events.
- anch-msg-rabbitmq: `amqps` URLs (TLS 1.2 at least, handled by librabbitmq-c) with parameters `tls-ca`, `tls-cert`,
  `tls-key`, `tls-key-password` and `tls-verify`.
- anch-msg-stomp (target `anch::msg-stomp`, option `ANCH_MSG_STOMP`, ON by default, without external dependency):
  STOMP 1.2 driver (`driver=STOMP`) for RabbitMQ (plugin `rabbitmq_stomp`), ActiveMQ Classic, ActiveMQ Artemis and
  generic brokers (`broker` parameter): queues, topics, durable subscriptions, shared subscriptions (RabbitMQ,
  Artemis), acknowledgements, dead letter queue, delivery count, priorities (RabbitMQ, Artemis), expiration,
  properties, transactions, sendings confirmed by receipts, TLS (`stomp+ssl://` with anch-network, parameters `tls-ca`,
  `tls-cert`, `tls-key`, `tls-key-password`, `tls-verify`). STOMP frames are encoded and parsed by
  `anch::msg::stomp::Frame` and `FrameParser` (`msg/stompFrame.hpp`, fuzz target `stomp-frame`).
- anch-msg-kafka (target `anch::msg-kafka`, option `ANCH_MSG_KAFKA`, skipped when librdkafka is not found): Apache
  Kafka driver (`driver=Kafka`): queues read by consumer groups or share groups (`queues=share`, Kafka 4.2, when
  librdkafka has the share consumer), topics, shared durable and temporary subscriptions, acknowledgements (positions
  committed by partition, message by message with share groups), new delivery, dead letter topic, expiration
  (discarded by receivers), delivery count (share groups), properties, group key as Kafka key, topics created at
  their first use, sendings confirmed by the brokers, TLS and SASL by librdkafka (`kafka.<property>` parameters).
- anch-crypto: TLS API chosen at run time (`crypto/tls.hpp`), used by the framework libraries without referring to a
  cryptographic library: `TlsContext` (client or server configuration loaded once and shared by threads, from
  `TlsOptions`: trusted authorities, certificate and key, key password, peer verification, minimum version, ALPN
  protocols, client certificate request), `TlsSession` (handshake, read, write and TLS closure over a `TlsTransport`
  of the caller, negotiated version, ALPN protocol and peer subject), `TlsProvider` (OpenSSL by default, replaced by
  `setTlsProvider`), `TlsException` (`TlsError` codes of `tlsCategory()`).
- anch-network: TLS connections with the TLS API of anch-crypto: `TlsSocket` (methods and semantics of a TCP
  `Socket`, server name and certificate chain verified by default), `TlsStream` and `TlsServer` (TLS `TcpStream` and
  `TcpServer`), `TlsException` (an `IOException` of `anch::crypto::tlsCategory()`). `cmake/tls-certificates.sh`
  creates test certificates.
- anch-msg-redis (target `anch::msg-redis`, option `ANCH_MSG_REDIS`, skipped when hiredis is not found): Redis streams
  driver (`driver=Redis`) for Redis (6.2 at least) and Valkey: queues and subscriptions as consumer groups, shared
  durable and temporary subscriptions, acknowledgements (`XACKDEL ACKED` when available: acknowledged entries are
  deleted), delivery count, new delivery (`XNACK` with Redis 8.8), messages of stopped receivers delivered again after
  `claim-idle`, dead letter stream, expiration (discarded by receivers), properties, transactions (`MULTI` / `EXEC`),
  TLS (`rediss://` with anch-network, parameters `tls-ca`, `tls-cert`, `tls-key`, `tls-key-password`, `tls-verify`).
- anch-crypto: cryptography API implemented by backends (backend as template parameter, algorithms as types):
  `Digest` (MD5, SHA-1, SHA-2, SHA-3), `Mac` (`Hmac`, constant time `verify`), `Aead` (AES-128-GCM, AES-256-GCM,
  ChaCha20-Poly1305: `seal` generates the nonce, `open` returns `std::expected` and refuses modified messages), `Kdf`
  (`Hkdf`), `randomBytes`, `SecretKey` (not copyable, erased when destroyed), `constantTimeEquals`, `toHex`. Backends
  satisfy the `DigestBackend`, `MacBackend`, `AeadBackend`, `KdfBackend` and `RandomBackend` concepts: an algorithm
  which a backend does not provide is refused at compile time.
- anch-crypto: OpenSSL backend (`anch::crypto::OpenSSL`, default backend of the API), through the EVP API.
- anch-crypto-experimental (target `anch::crypto-experimental`, option `ANCH_CRYPTO_EXPERIMENTAL`, OFF by default and
  ON in the `debug` preset and the presets which inherit it): experimental
  backend (`anch::crypto::Experimental`, never the default backend, not audited) on the historical implementations:
  MD5, SHA-1 and SHA-2 digests, HMAC and HKDF, AES-GCM (GHASH without table nor branch on data), random bytes of the
  operating system. It is compared with OpenSSL by differential tests and a fuzz target (`crypto-differential`).
- `anch::date::OffsetTime` in formats (with `ANCH_DATE`): anch-json and anch-csv map it as RFC 3339 `full-time`,
  anch-val takes it as a scalar and registers the `time` format (`full-time`), anch-oas maps the `time` string format
  to it (`--no-date` maps it to `std::string`), anch-sql binds it as `full-time` (PostgreSQL `time with time zone`)
  and reads it with `ResultSet::get<anch::date::OffsetTime>` and in described objects (PostgreSQL offsets without
  minutes, `+01`, are read).
- anch-date: `anch::date::OffsetTime` (`date/offsetTime.hpp`): a time of day with a fixed offset from UTC (-23:59 to
  +23:59), RFC 3339 `full-time` (`rfc3339::parseFullTime`, `formatFullTime`, `OffsetTime::parse`, `format`,
  `operator<<`), the `time` format of JSON schema and OpenAPI. `==` compares the time and the offset,
  `isSameInstant` the UTC times, order compares the UTC times on the same day then the local times; `utc()`,
  `withOffset(offset)`, `now(zone)`. Conversions with points in time need no time zone: `Date::at(OffsetTime)`,
  `DateTime::offsetTime(zone)` (design in `anch-date/offset-time.todo`).
- anch-sql: result rows read as described objects (`anch::Mapping<T>`) or values: `Connection::queryList<T>` (all
  the rows), `queryOne<T>` (the only row: `std::nullopt` without row, non fatal error with several rows) and
  `queryEach<T>` (one row at a time), without parameter, with `Parameters` or with `fieldsOf`; `readRow` and
  `rowAs<T>` read the current row of a result set. Columns fill the fields of the same names, ASCII case ignored
  (`RowMapper<T>`: members and setters; other columns are ignored, fields without column keep their value, a `NULL`
  column needs a `std::optional` field, fields which can not be read are refused at compile time, concepts
  `ReadableScalar`, `Readable` and `Row`); a value (`queryList<int64_t>`) is read from the first column.
- anch-sql: booleans and floating point numbers in result sets: `ResultSet::get<double>`, `get<float>` (PostgreSQL
  `NaN` and `Infinity` included) and `get<bool>` (`1` / `0`, `t` / `f`, `true` / `false`); `bool` parameters
  (`1` / `0`, only `bool` values: pointers are not booleans). `ResultSet::columns()` and `columnIndex(name)` give
  the columns names (design in `anch-sql/described-results.todo`).
- anch-sql: `std::chrono::system_clock` points in time parameters and fields (`std::chrono::sys_time<Duration>`:
  `sys_seconds`, `sys_days`, ...): `toParameter` binds them as `anch::date::DateTime` (milliseconds, local time),
  `ResultSet::get<std::chrono::sys_time<Duration>>` reads them as `DateTime` rounded down to their precision
  (`anch::sql::SystemTimePoint`). Points in time of other clocks are refused at compile time.
- anch-sql: UUID parameters and fields with `ANCH_UUID` (option shared with anch-json and anch-csv: anch-sql
  depends on anch-uuid): `toParameter(const anch::UUID&)` binds the canonical form (PostgreSQL `uuid`, MariaDB
  `UUID`, `CHAR(36)` columns ; lists are PostgreSQL `uuid[]` arrays), `ResultSet::get<anch::UUID>` reads it (an
  invalid UUID is a non fatal `SqlException`). The specializations of `ResultSet::get` are declared in
  `sql/resultSet.hpp` (design in `anch-sql/uuid-time-points.todo`).
- anch-sql: named parameters (`:name`) analysis, `anch::sql::NamedQuery`: a query is parsed once (string literals,
  quoted identifiers, comments, PostgreSQL casts `::`, array slices and `jsonb` `?` operators, MySQL `:=` are not
  parameters) and rendered in the parameters style of a driver (`ParameterStyle`: PostgreSQL `$1`, SQLite `?1`,
  MySQL `?`); a name used several times is bound once, a list bound to `IN (:ids)` is a PostgreSQL array
  (`= ANY($1)`, `<> ALL($1)` for `NOT IN`) or is expanded (`IN (?, ?, ?)`, an empty list is an empty subquery);
  positional parameters (`?`, `$1`, SQLite `@name` and `$name`) are refused. Prepared statements of every driver
  use it (design in `anch-sql/named-parameters.todo`). `anch::sql::Parameters` gives the named parameters of a
  query (`{{"id", 3}, {"name", "Rex"}}` or `Parameters().add("id", 3).addNull("email")`), `toParameter` converts
  values and `Bindable` tells which values can be bound (integers, floating point numbers, strings, SQL dates and
  `std::optional` of them). Objects described by their common description (`anch::Mapping<T>`) are SQL parameters:
  `fieldsOf(object)` binds each parameter of a query to the field of the same name (`FieldsMapper<T>`: members and
  getters ; the other fields are ignored, fields which can not be bound are refused at compile time), taken by
  `Connection::query`, `queryMapRow`, `queryExtract`, `update`, and `batchUpdate(query, objects)` binds each
  described object of a range. Lists of values (`std::vector`, `std::list`, `std::set`, ...: `BindableList`) can be
  bound: `IN (:ids)` is rewritten in `= ANY($1)` (`<> ALL($1)` for `NOT IN`) with a PostgreSQL array (one prepared
  statement whatever the list size), and is expanded (`IN (?, ?, ?)`, the statement is prepared again when the size
  changes, an empty list is an empty subquery) for MySQL and SQLite; the builder `in` and `notIn` clauses take lists
  (an empty list skips the clause).
- anch-utils: common description of objects for every format (`mapping.hpp`): `anch::Mapping<T>` (specialized with
  a `registerObject(anch::ObjectMapper<T> auto& mapper)` function), `anch::ObjectMapper<M, T>` concept (fields
  registered with a member pointer, a getter, a setter or both), `anch::Described<T>` and `anch::describe<T>(mapper)`.
  anch-json reads it (its mappers satisfy `anch::ObjectMapper`, their `registerField` functions are public).
- anch-val: fields constraints shared by formats (out of anch-json) and their checks in a context
  (`CheckContext<X>`, specialized by formats: anch-json reader and writer contexts, `ValidationContext`); objects
  validation on their description (`validate`, `isValid`, `ValidationMapper<T>`); `uuid`,
  `date-time` and `date` formats with anch-uuid and anch-date as optional dependencies (`ANCH_UUID`, `ANCH_DATE`).
  XSD facets: `length` (code points of strings, items of lists), `totalDigits` and `fractionDigits` (numbers and
  decimal strings), `xsdPattern` (XSD patterns, matched on the whole value) with a pattern compiler by syntax
  (`PatternSyntax`, `setPatternCompiler(syntax, compiler)`); the default XSD compiler translates patterns to
  `std::regex` and refuses Unicode properties and character class subtractions.
- anch-csv (option `ANCH_BUILD_CSV`, ON): CSV records reading and writing (RFC 4180) as streams. `Reader` reads one
  record at a time (fields as `std::string_view`, empty and empty quoted fields distinguished, `CRLF` and `LF`, BOM
  skipped, limits of record size and columns count), `Writer` quotes fields when needed (`writeRow` formats numbers
  with `std::to_chars`), `Options` (separator, quote, line ending, header, BOM), `CsvError` (code, line and column).
  libFuzzer target `csv`. The former CMake files (out of the build) are removed. Objects mapping on their common
  description (`anch::Mapping`): `ObjectReader<T>` (columns by name or by position: without header, each registered
  field is a column for reading and writing, getter only and setter only fields included; unknown columns ignored or
  refused, required columns, conversion and anch-val constraints errors with line and column) and `ObjectWriter<T>`
  (header, absent values as empty fields, empty strings as `""`); fields are strings, booleans, numbers, UUID, dates
  or `std::optional` of them. `records<T>(input)` reads objects one by one (input range), `deserialize` and
  `serialize` read and write vectors (and ranges). `Options::maxSize` bounds the read input. anch-csv depends on anch-utils and anch-val (anch-uuid and anch-date with `ANCH_UUID`
  and `ANCH_DATE`).
- anch-codec: codecs shared by anch-rest and future libraries (messaging), out of anch-rest. The core
  (`anch::codec`) has no format dependency: codec concepts, `MediaType` and `Accept` negotiation, limits, `Side`
  (trust policy), `Text`, `Codecs<...>` (codec of a content type or of a negotiation among a list resolved at
  compilation). Formats are plugins built according to their option:
  anch-codec-json (`Json`, `ANCH_CODEC_JSON`), anch-codec-protobuf (`Protobuf`, `ProtobufJson`,
  `ANCH_CODEC_PROTOBUF`) and anch-codec-thrift (`ThriftBinary`, `ThriftCompact`, `ThriftJson`, `ANCH_CODEC_THRIFT`).
  `codec/all.hpp` (target `anch::codec-all`) is generated with the plugins built and declares
  `anch::codec::Available`; `Json` handles the types the format maps (`anch::json::Mappable<T>`: primitives,
  enumerations, described types and their containers), Protobuf messages and Thrift structures are left to their
  codecs.
  Data formats (`DataFormat`, `FormatSerializer`, `FormatDeserializer` concepts) get a generic codec,
  `FormatCodec<F>`, whose side options are configured by `FormatPolicy<F>` (specialized by plugins, which also
  translate errors): `anch::codec::Json` is `FormatCodec<anch::json::JsonFormat>` (format type `anch::json::JsonFormat`,
  `json/format.hpp`), and the new anch-codec-csv plugin (`ANCH_CODEC_CSV`) provides `anch::codec::Csv`,
  `FormatCodec<anch::csv::CsvFormat>` (`text/csv`, lists of described objects, format type `anch::csv::CsvFormat`,
  `csv/format.hpp`).
- anch-codec: `anch::codec::maxBodySize(Side)` and `readBody` (bodies read in memory by Protobuf and Thrift codecs,
  `0` for no limit) and `Protobuf::read(message, std::string_view)`.
- anch-utils: `anch::tryConvert<N>(std::string_view)` converts a string to a number without exception
  (`std::expected<N, std::errc>`), with the rules of `anch::convert`; anch-cli, anch-ini and anch-rest use it.
- anch-rest: `TransportConfig::maxResponseSize` bounds the response body read in memory by the client (64 MiB by
  default, `0` for no limit).

### Changed

- anch-val: a pattern (`pattern`, `xsdPattern`) is compiled once for every format (each format registers the
  description of a type: JSON, CSV and validation compiled it each time); its matcher is shared until the compiler of
  its syntax is changed (`setPatternCompiler`).
- anch-oas: inconsistent constraints (`minLength` greater than `maxLength`, `minItems` greater than `maxItems`,
  `minProperties` greater than `maxProperties`, `minimum` greater than `maximum`) and required properties missing from
  `properties` are reported with a warning (error with `--strict`).
- anch-rest is built by default (`ANCH_BUILD_REST` is ON); `anch-rest-curl` is skipped with a CMake status message
  when libcurl is not found, as Protobuf, gRPC and Thrift libraries.
- anch-rest: the nginx module integration test covers HTTP/2 (h2c).
- anch-log: `ANCH_LOG_MIN_LEVEL` also applies to level methods (`trace`, `debug`, ...): messages in lower levels are
  removed at compile time, as with the stream API. `anch::log::MIN_LEVEL` is declared in `log/levels.hpp`.
- `ANCH_NATIVE_ARCH` (`-march=native`) is OFF by default: binaries built for the build machine CPU may not run on
  other CPUs (installed packages, CI runners sharing a compilation cache).
- Documentation examples are compiled, and run when they need neither database nor network service: they are files of
  `<module>/examples/` (`ANCH_BUILD_EXAMPLES`, ON with tests) included in documentation with `\snippet`. Fixed
  examples: anch-ini (`std::optional` written to a stream), anch-json (missing includes), anch-utils (`convert`
  raises `std::bad_cast`), anch-oas (service with every operation of its document), anch-ut (caption).
- Doxygen documentation is no longer committed under `docs/`: `doxygen Doxyfile` writes it in `build/docs` (`build/`
  has to exist), the `docs` workflow generates it (warnings are errors) and deploys it to GitHub Pages from `master`.
- anch-log: `LoggerFactory::getLogger` takes a `std::string_view`: GCC 13 reported a possibly dangling reference
  (`-Wdangling-reference`) on `const Logger& LOG = LoggerFactory::getLogger("name");`, the documented usage.
- `Release` builds use an explicit optimization level, `ANCH_OPTIMIZATION_LEVEL` (`3` by default, `1` to `3`),
  instead of CMake default flags. New `asan-clang` preset: Clang in `Release` with `-O2`, AddressSanitizer and
  UndefinedBehaviorSanitizer (also run by the CI).
- CMake presets use the Ninja generator (`ninja` has to be installed): builds are parallel by default and
  incremental builds are faster. Build directories configured with Makefiles (`build/<preset>`) have to be removed.
  anch-crypto file tests read `COPYING` instead of the generated `Makefile` (`base64-enc-file`, `md5-file`).

### Fixed

- anch-sql: conversion errors of `ResultSet::get<T>(idx)` for integers named `int64_t` whatever the requested type.
- anch-sql: MySQL prepared statements without parameter (and result sets without column) called `memset` on a null
  pointer (undefined behavior: crash of optimized Clang builds).
- anch-sql: a prepared statement used by an alive result set is no longer executed again by a nested query with the
  same SQL text (with SQLite, the outer result set was reset at each row and the loop never ended): an other
  statement is prepared. A PostgreSQL statement
  invalidated by the server (`cached plan must not change result type` after a schema change, statement deallocated
  by `DISCARD ALL`) fails once and is prepared again by the next `prepareStatement`, instead of failing until it is
  evicted from the cache.
- anch-date: `Date(std::time_t)` and `Date(std::timespec)` raise `std::invalid_argument` for dates out of years 1678
  to 2261 (as `Date(const std::tm*)`) instead of aborting, and refuse a `tv_nsec` out of [0, 999999999].
- anch-rest: a `Content-Length` header followed by other characters (`12abc`) is ignored instead of being read as
  its numeric prefix (`HEAD` responses with nginx, request bodies of `CurlTransport`).
- anch-oas: bounds, `multipleOf` and enumeration values outside `double` range are ignored with a warning (generated
  code did not compile); `??` in descriptions and patterns no longer produces trigraphs in generated code.
- anch-rest: multipart names and file names keep backslashes (only escaped quotes and backslashes are escape
  sequences) and decode `%22`, `%0D` and `%0A` as browsers encode them; every value of multi-valued RPC response
  metadata is sent (Connect and gRPC-Web); `HEAD` responses have the `Content-Length` of the `GET` response instead
  of `0` with nginx.
- anch-rest: `CurlTransport` rewinds streamed request bodies to follow 307 / 308 redirections and refuses request
  headers with CR, LF or NUL (header injection).
- anch-crypto: `MD5`, `SHA1` and SHA-2 classes hid the data hashing methods of `Hash` (`digest(const std::string&)`,
  `digest(const uint8_t*, std::size_t)`, `digest(std::istream&)`, ...): a hash object can be reused.
- anch-crypto: `MD5` computed its buffer offset in 32 bits words instead of bytes when data was added to a partially
  filled block (wrong digest and out of bounds write; not reached by `digest` methods, undefined behavior on each
  call). Software AES no longer accesses its state through a `uint32_t` pointer (strict aliasing).

## [0.2.0] - 2026-11-19

Version 0.2 is a stabilization of the whole framework: single CMake project, C++23, rewritten libraries (anch-network,
anch-date, anch-rest), many fixes found by analyses, sanitizers and fuzzing, and a continuous integration. Version
0.1 was never tagged: this section compares with the code before 2026-10-27.

### Breaking changes

Build and packaging:
- C++23 and GCC >= 13 (or Clang) are required. The build is a single CMake project (CMake >= 3.25) with presets:
  consumers use `find_package(Anch)` and `anch::<name>` targets (`anch::conf`, `anch::log`, ...).
- Shared libraries are built with hidden symbols visibility: only classes, functions and variables marked with the
  `ANCH_<NAME>_EXPORT` macros (generated `anch-<name>-export.hpp` headers) are exported. Helpers defined in source
  files have internal linkage and are no longer exported in the global namespace.
- Shared libraries SONAME is `libanch-<name>.so.0.2`.

Libraries:
- anch-utils: `Singleton<T>` prohibits copy and move, has protected constructor and destructor and checks that `T`
  inherits from it. `ThreadPool` is rewritten with persistent workers: `add()` returns `false` when the task is
  rejected, the destructor drops queued tasks. `convert` takes a `std::string_view` and refuses negative values for
  unsigned types and out of range values. `Optional` inherits publicly from `std::optional`.
- anch-events: `EventBus::fireEvent` no longer blocks (it behaves as former `scheduleDeferred`) and the bus uses a
  permanent thread; `Observer` has a virtual destructor.
- anch-network: rewritten. `TcpStream` is a `std::iostream`, `TcpServer` accepts connections as `TcpStream`,
  `UdpSocket` sends and receives datagrams, IPv4 and IPv6 are supported, `IOException` derives from
  `std::system_error`. Message based `TcpSocket`, `SocketEvent` events, `TcpStreamServer` / `TcpStreamClient` and
  Windows definitions are removed.
- anch-date: rewritten on `std::chrono`. Constructors and conversions are explicit, `DateFormatter` is not copyable and
  its `parse(str)` returns the `Date` by value; the 11 per field formatter classes are replaced by internal classes.
  Parsing is strict.
- anch-uuid: deprecated methods are removed; `UUID` is a 16 bytes value type.
- anch-cli: `bindNum` refuses empty and out of range values, `bindIFS` / `bindOFS` refuse files which can not be
  opened, a multiple positional argument has to be the last one. Formatting is disabled when the output is not a
  terminal, when `NO_COLOR` is set or when `ANCH_CLI_NO_FMT=1`.
- anch-ini: spaces before `=` are no longer part of the key; `getValue<bool>` accepts only `true` and `false` (case is
  ignored) and raises `ParserError` (`BAD_CAST`) otherwise; commented lines containing `=` are ignored and empty
  values are read.
- anch-conf: profiles are given by `ANCH_PROFILES` and the `default-profiles` key (`default-profile` is still
  accepted); loading order is main file, includes, then each profile of each file. anch-conf no longer depends on
  anch-events.
- anch-log: `FormatterType::ANCH_DATE` is renamed `PRECISE_DATE` (it clashed with the `ANCH_DATE` definition of
  anch-json); `LoggerFactory` diagnostics are written on standard error.
- anch-json: data after the root value is refused (`INVALID_FORMAT`), a trailing comma in objects is refused,
  `deserialize_max_field_char` (never applied) is removed and `max_payload` raises the new `PAYLOAD_TOO_LARGE` error
  code instead of `POTENTIAL_OVERFLOW`. `anch::date::Date` and `std::chrono::year_month_day` are mapped to RFC 3339
  strings when `ANCH_DATE` is defined.
- anch-sql: `Connection::release()` (called when a connection goes back to its pool) rolls back the current
  transaction: a transaction is committed only by `commit()`. Prepared statements refuse unbound parameters and
  invalid indexes; fatal errors invalidate the connection.
- anch-crypto: `Hash` no longer keeps a `_digest` pointer: `digest(...)` methods return the virtual `digest()`.
- anch-ut: assertions in threads have to go through `ThreadErrors`; tests run in registration order; runner options
  which are not implemented are refused.
- anch-rest: rewritten (HTTP model, server API, client, libcurl transport, nginx module); it is still not built by
  default (`ANCH_BUILD_REST`). The nginx module C ABI is at version 2: request and response bodies are streamed.

### Added

- Build: CMake presets `release`, `debug`, `no-db`, `asan`, `tsan`, `clang`, `coverage` and `fuzz`; installation with a
  CMake package and relative RPATH (`ANCH_INSTALL_RPATH`); `ANCH_LOG_MIN_LEVEL` option.
- Continuous integration: GCC and Clang release builds, GCC 13 on Ubuntu 24.04, AddressSanitizer,
  UndefinedBehaviorSanitizer and ThreadSanitizer, installation test with shared and static libraries, coverage,
  libFuzzer targets (JSON, multipart, forms, media types, UUID, dates, Base64, INI), nginx module integration test
  and exported symbols check (`cmake/check-exports.sh`).
- anch-utils: `ResourcePool` serves waiting borrowers in arrival order.
- anch-events: `EventHandler::unsubscribe`.
- anch-date: RFC 3339 date-time and full-date formatting and parsing (`anch::date::rfc3339`).
- anch-device: network interfaces listed with `getifaddrs` (every interface, IPv6), `NetworkInterface::isUp()` and
  `getIpv6Addresses()`; CPU detection compiles on non x86 architectures.
- anch-log: stream API with compile-time levels (`LOG << anch::log::lvl::debug << ...`); `max-size` with units and
  `max-rotate-files`.
- anch-conf: configuration cascade (includes and profiles) and event driven placeholders resolution
  (`${resolver=argument|default}`) with cycle detection.
- anch-json: required fields and value constraints (lengths, bounds, patterns, formats, ...), `validate()` /
  `isValid()`, JSON Pointer path in `MappingError`.
- anch-sql: SQL lexical scanner for placeholders, bounded prepared statements cache (LRU).
- anch-ut: assertion format checked at compile time (`assertThat`), failure location, `ThreadErrors`.
- anch-rest: content negotiation, forms, multipart/form-data (streamed parts), CORS, constraints checks by side,
  Protocol Buffers, gRPC-Web / Connect and Apache Thrift codecs and RPC.
- anch-oas: OpenAPI 3.0 models, constraints and anch-rest endpoints (server and client) generator (`anch-oas-gen`).

### Deprecated

- anch-ut: `anch::ut::assert` (conflicts with the `<cassert>` macro), replaced by `anch::ut::assertThat`; removed in
  0.3.

### Fixed

Most fixes are described in the `ANALYSE.md` files of each library. Main ones:
- anch-utils: `ThreadPool` threads which could outlive the pool, `ResourcePool` concurrency issues, `Fluent` copies,
  `Flux` readiness.
- anch-events: deadlocks and crashes when a handler used its bus or observable.
- anch-network: use-after-free and buffer overflow of the former sockets.
- anch-cutils: data corrupted in read / write mode, partial writes and write errors.
- anch-log: default pattern which did not write the message, `MDC`, `LowPriorityWriter`, file rotation, writers per
  logger, concurrent `getLogger`.
- anch-date: daylight saving time added twice, `timespec` milliseconds, `%y` and `%h`, years outside 1678-2261.
- anch-json: `0` refused, numeric overflows, unescaped / undecoded strings, unbounded recursion, ignored `max_payload`,
  ignored objects with several fields; lost wake-up in `Flux` serialization.
- anch-uuid: parsing validation, RFC 9562 compliant v3 / v5, monotonic v7.
- anch-sql: prepared statements placeholders, MySQL fatal errors never detected, DATE / TIME / TIMESTAMP columns read
  as the current date, transactions left open in pools.
- anch-crypto: out of bounds read in AES-192, uninitialized read and digest overflow in SHA-2, null SHA-1 digest,
  Base64 decoding of binary data and unpadded input.
- anch-conf: infinite loop with two profiles or includes.
- anch-ini: commented key / value lines read as values.
- anch-cli: out of range values, repeated options, ANSI codes in exception messages.

## 0.1

First version, never tagged: libraries written since 2012 (C++11 standard at first), built library by library.

[Unreleased]: https://github.com/vlachenal/anch-framework/compare/v0.5.0...HEAD
[0.5.0]: https://github.com/vlachenal/anch-framework/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/vlachenal/anch-framework/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/vlachenal/anch-framework/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/vlachenal/anch-framework/releases/tag/v0.2.0
