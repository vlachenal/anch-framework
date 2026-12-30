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

#include "crypto/openssl/detail/bio.hpp"

namespace anch::crypto::openssl::detail {

  /*!
   * Write data with the transport
   *
   * \param bio the BIO
   * \param data the data
   * \param size the data size
   * \param written the bytes written
   *
   * \return \c 1 on success, \c 0 on error (retry flag set when the transport would block)
   */
  int
  bioWrite(BIO* bio, const char* data, std::size_t size, std::size_t* written) {
    BIO_clear_retry_flags(bio);
    Channel* channel = static_cast<Channel*>(BIO_get_data(bio));
    const TlsResult res = channel->transport->write(std::as_bytes(std::span<const char>(data, size)));
    switch(res.status) {
    case TlsStatus::OK:
      *written = res.size;
      return 1;
    case TlsStatus::WOULD_BLOCK:
      BIO_set_retry_write(bio);
      return 0;
    case TlsStatus::CLOSED:
      channel->error = EPIPE;
      return 0;
    case TlsStatus::SYSTEM_ERROR:
      channel->error = (res.error == 0) ? EIO : res.error;
      return 0;
    }
    return 0;
  }

  /*!
   * Read data with the transport
   *
   * \param bio the BIO
   * \param data the buffer
   * \param size the buffer size
   * \param read the bytes read
   *
   * \return \c 1 on success, \c 0 at end of stream or on error (retry flag set when the transport would block)
   */
  int
  bioRead(BIO* bio, char* data, std::size_t size, std::size_t* read) {
    BIO_clear_retry_flags(bio);
    Channel* channel = static_cast<Channel*>(BIO_get_data(bio));
    const TlsResult res = channel->transport->read(std::as_writable_bytes(std::span<char>(data, size)));
    switch(res.status) {
    case TlsStatus::OK:
      *read = res.size;
      return 1;
    case TlsStatus::WOULD_BLOCK:
      BIO_set_retry_read(bio);
      return 0;
    case TlsStatus::CLOSED:
      return 0;
    case TlsStatus::SYSTEM_ERROR:
      channel->error = (res.error == 0) ? EIO : res.error;
      return 0;
    }
    return 0;
  }

  /*!
   * Control operations
   *
   * \param command the operation
   *
   * \return \c 1 for flush, \c 0 otherwise (not supported)
   */
  long
  bioControl(BIO*, int command, long, void*) {
    return (command == BIO_CTRL_FLUSH) ? 1 : 0;
  }

  const BIO_METHOD*
  transportMethods() {
    static const BIO_METHOD* const methods = []() {
      BIO_METHOD* res = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "anch::crypto TLS transport");
      if(res == NULL || BIO_meth_set_write_ex(res, bioWrite) != 1 || BIO_meth_set_read_ex(res, bioRead) != 1
	 || BIO_meth_set_ctrl(res, bioControl) != 1
	 || BIO_meth_set_create(res, [](BIO* bio) { BIO_set_init(bio, 1); return 1; }) != 1) {
	throw TlsException(withErrors("Unable to create TLS transport BIO"), TlsError::CONFIGURATION);
      }
      return res;
    }();
    return methods;
  }

}
