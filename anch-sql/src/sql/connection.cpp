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
#include "sql/connection.hpp"

#include <algorithm>

using anch::sql::Connection;
using anch::sql::PipelineQuery;
using anch::sql::ResultSet;
using anch::sql::PreparedStatement;


// Constructors +
Connection::Connection(std::size_t statementCacheSize):
  _valid(true),
  _transaction(false),
  _begun(false),
  _stmts(),
  _stmtsIndex(),
  _stmtsMax(statementCacheSize) {
  if(statementCacheSize == 0) {
    throw SqlException("Prepared statement cache size has to be at least 1");
  }
}
// Constructors -

// Destructor +
Connection::~Connection() noexcept {
  clearStatements(); // connection can already be closed by driver: statements are not deallocated
}
// Destructor -

// Methods +
void
Connection::commit() {
  if(_transaction) {
    if(_begun) { // a transaction without statement has not been sent
      guard([this]() { sendCommit(); });
    }
    _transaction = false;
    _begun = false;
  }
}

void
Connection::rollback() {
  if(_transaction) {
    if(_begun) { // a transaction without statement has not been sent
      guard([this]() { sendRollback(); });
    }
    _transaction = false;
    _begun = false;
  }
}

void
Connection::startTransaction() {
  if(!_transaction) { // begun with its first statement (ensureBegun)
    _transaction = true;
    _begun = false;
  }
}

void
Connection::ensureBegun() {
  if(_transaction && !_begun) {
    sendStartTransaction();
    _begun = true;
  }
}

void
Connection::release() noexcept {
  if(!isValid()) {
    return;
  }
  if(_transaction) { // not ended with commit(): rolled back, even without error (application exception, ...)
    try {
      rollback();
    } catch(...) {
      // Checked below
    }
    if(_transaction) { // unknown transaction state: connection must not be reused
      _valid = false;
    }
  }
}

void
Connection::onError(const SqlException& error) noexcept {
  if(!error.isOK()) {
    _valid = false;
  }
}

bool
Connection::checkConnection() const noexcept {
  return true;
}

ResultSet*
Connection::query(const std::string& query) {
  return guard([this, &query]() {
    ensureBegun();
    ResultSet* res = executeQuery(query);
    res->_connection = this;
    return res;
  });
}

void
Connection::mapRow(ResultSet* res, std::function<void(ResultSet&)> rowMapper) {
  try {
    while(res->next()) {
      rowMapper(*res);
    }
  } catch(...) {
    delete res;
    throw;
  }
  delete res;
}

void
Connection::queryMapRow(const std::string& sqlQuery, std::function<void(ResultSet&)> rowMapper) {
  mapRow(query(sqlQuery), rowMapper);
}

void
Connection::extract(ResultSet* res, std::function<void(ResultSet&)> resExtractor) {
  try {
    resExtractor(*res);
  } catch(...) {
    delete res;
    throw;
  }
  delete res;
}

void
Connection::queryExtract(const std::string& sqlQuery, std::function<void(ResultSet&)> resExtractor) {
  extract(query(sqlQuery), resExtractor);
}

uint64_t
Connection::update(const std::string& query) {
  return guard([this, &query]() {
    ensureBegun();
    return executeUpdate(query);
  });
}

ResultSet*
Connection::query(const std::string& query, const anch::sql::Parameters& parameters) {
  PreparedStatement& stmt = prepareStatement(query);
  stmt.set(parameters);
  return stmt.executeQuery();
}

void
Connection::queryMapRow(const std::string& query, std::function<void(ResultSet&)> rowMapper, const anch::sql::Parameters& parameters) {
  mapRow(this->query(query, parameters), rowMapper);
}

void
Connection::queryExtract(const std::string& query, std::function<void(ResultSet&)> resExtractor, const anch::sql::Parameters& parameters) {
  extract(this->query(query, parameters), resExtractor);
}

uint64_t
Connection::update(const std::string& query, const anch::sql::Parameters& parameters) {
  PreparedStatement& stmt = prepareStatement(query);
  stmt.set(parameters);
  return stmt.executeUpdate();
}

uint64_t
Connection::executeBatch(PreparedStatement& stmt, const std::function<bool()>& next, bool commit) {
  uint64_t nbRows = 0;
  while(next()) {
    nbRows += stmt.executeUpdate();
  }
  if(commit) {
    this->commit();
  }
  return nbRows;
}

template<typename F>
auto
Connection::ownTransaction(bool own, F&& statements) -> decltype(statements()) {
  if(own) {
    startTransaction();
  }
  try {
    return guard(std::forward<F>(statements));
  } catch(...) {
    if(own) {
      try {
	rollback();
      } catch(...) { // unknown transaction state: connection must not be reused
	_valid = false;
      }
    }
    throw;
  }
}

uint64_t
Connection::batch(PreparedStatement& stmt, const std::function<bool()>& next, bool single) {
  const bool own = !_transaction && !single; // atomic batch: an error leaves none of its rows
  return ownTransaction(own, [this, &stmt, &next, own]() {
    const uint64_t nbRows = executeBatch(stmt, next, own);
    if(own) { // committed by executeBatch
      _transaction = false;
      _begun = false;
    }
    return nbRows;
  });
}

void
Connection::executePipeline(std::span<PipelineQuery* const> queries, bool commit) {
  for(PipelineQuery* query : queries) {
    PreparedStatement& stmt = prepareStatement(query->getQuery());
    query->bind(stmt);
    if(query->isUpdate()) {
      query->updated(stmt.executeUpdate());
    } else {
      query->read(stmt.executeQuery());
    }
  }
  if(commit) {
    this->commit();
  }
}

void
Connection::runPipeline(std::span<PipelineQuery* const> queries) {
  // A statement is atomic: no transaction for only one
  const bool own = !_transaction && queries.size() > 1
    && std::ranges::any_of(queries, [](const PipelineQuery* query) { return query->isUpdate(); });
  ownTransaction(own, [this, queries, own]() {
    executePipeline(queries, own);
    if(own) { // committed by executePipeline
      _transaction = false;
      _begun = false;
    }
  });
}

void
Connection::attach(ResultSet& res, PreparedStatement& stmt) noexcept {
  res._connection = this;
  res._statement = &stmt;
  ++stmt._openResults;
}

PreparedStatement&
Connection::prepareStatement(const std::string& query) {
  auto found = _stmtsIndex.find(std::string_view(query));
  if(found != _stmtsIndex.end()) {
    auto entry = found->second;
    PreparedStatement* cached = entry->statement;
    if(!cached->_invalid && cached->_openResults == 0) { // Cached => becomes the most recently used
      _stmts.splice(_stmts.begin(), _stmts, entry);
      return *cached;
    }
    // Invalidated statement is prepared again. A statement used by an alive result set is not executed again
    // (it would reset the result set): an other one is prepared, the busy one stays in cache without index entry
    // until it is evicted.
    _stmtsIndex.erase(found);
    if(cached->_openResults == 0) {
      _stmts.erase(entry);
      cached->deallocate();
      delete cached;
    }
  }
  // Not found => create, cache and return it +
  PreparedStatement* stmt = guard([this, &query]() { return makePrepared(query); });
  stmt->_connection = this;
  try {
    _stmts.push_front(CachedStatement{query, stmt});
  } catch(...) {
    stmt->deallocate();
    delete stmt;
    throw;
  }
  try {
    _stmtsIndex.emplace(std::string_view(_stmts.front().query), _stmts.begin());
  } catch(...) {
    _stmts.pop_front();
    stmt->deallocate();
    delete stmt;
    throw;
  }
  evictStatements();
  return *stmt;
  // Not found => create, cache and return it -
}

void
Connection::evictStatements() noexcept {
  auto iter = _stmts.end();
  while(_stmts.size() > _stmtsMax && iter != _stmts.begin()) {
    --iter;
    if(iter == _stmts.begin()) { // the most recently used statement is kept
      break;
    }
    if(iter->statement->_openResults > 0) { // statement is used by a result set
      continue;
    }
    PreparedStatement* stmt = iter->statement;
    // Key is a view of the entry query: erased first. Busy statements replaced by an other one have no index entry.
    auto indexed = _stmtsIndex.find(std::string_view(iter->query));
    if(indexed != _stmtsIndex.end() && indexed->second == iter) {
      _stmtsIndex.erase(indexed);
    }
    iter = _stmts.erase(iter);
    stmt->deallocate();
    delete stmt;
  }
}

void
Connection::clearStatements() noexcept {
  _stmtsIndex.clear();
  for(CachedStatement& entry : _stmts) {
    delete entry.statement;
  }
  _stmts.clear();
}
// Methods -

// Accessors +
std::size_t
Connection::getStatementCacheSize() const noexcept {
  return _stmtsMax;
}

void
Connection::setStatementCacheSize(std::size_t size) {
  if(size == 0) {
    throw SqlException("Prepared statement cache size has to be at least 1");
  }
  _stmtsMax = size;
  evictStatements();
}

std::size_t
Connection::getCachedStatementCount() const noexcept {
  return _stmts.size();
}
// Accessors -
