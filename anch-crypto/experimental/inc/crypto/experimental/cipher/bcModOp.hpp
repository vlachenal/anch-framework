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

#include "anch-crypto-experimental-export.hpp"

#include "crypto/experimental/cipher/invalidBlockException.hpp"

#include <algorithm>
#include <istream>
#include <ostream>
#include <array>
#include <thread>
#include <condition_variable>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>


namespace anch::crypto::experimental {

  /*!
   * \brief Block cipher mode of operation interface
   *
   * Interface for all block cipher mode of operation implementations.
   *
   * \since 0.1
   *
   * \author Vincent Lachenal
   */
  template<typename Derived, typename Cipher>
  class ANCH_CRYPTO_EXPERIMENTAL_EXPORT BlockCipherModeOfOperation {

    // Attributes +
  private:
    /*! Cipher parallelization flag */
    bool _cipherParallelizable;

    /*! Decipher parallelization flag */
    bool _decipherParallelizable;

    /*! Maximum number of thread to run in parallel */
    unsigned int _nbThread;

    /*! Output stream mutex */
    std::mutex _streamMutex;

    /*! Write block condition variable */
    std::condition_variable _writeBlock;

    /*! End index */
    std::atomic<uint32_t> _endIdx;

    /*! Write index */
    std::atomic<uint32_t> _writeIdx;

    /*! Error flag */
    std::atomic<bool> _error;

    /*! Output stream */
    std::ostream* _stream;
    // Attributes -


    // Constructors +
  protected:
    /*!
     * \ref BlockCipherModeOfOperation constructor
     *
     * \param cipherParallelizable Is cipher parallelizable
     * \param decipherParallelizable Is decipher parallelizable
     * \param nbThread the maximum number of thread to run in parallel (default to 1).
     *                 If is set to 0, it will be set to the number of CPU if found (1 otherwise).
     */
    BlockCipherModeOfOperation(bool cipherParallelizable,
			       bool decipherParallelizable,
			       unsigned int nbThread = 1);
    // Constructors -


    // Destructor +
    /*!
     * \ref BlockCipherModeOfOperation destructor
     */
    virtual ~BlockCipherModeOfOperation();
    // Destructor -


    // Methods +
  public:
    /*!
     * Cipher input stream.\n
     * The stream is read until its end, or until a read error: the output is then incomplete, and \c bad() is \c true
     * on the input stream.
     *
     * \param input the input stream to cipher
     * \param output the ouput stream to write in
     * \param key the cipher key
     */
    void cipher(std::istream& input, std::ostream& output, const std::string& key);

    /*!
     * Decipher input stream.\n
     * The stream is read until its end, or until a read error: the output is then incomplete, and \c bad() is \c true
     * on the input stream.
     *
     * \param input the input stream to decipher
     * \param output the ouput stream to write in
     * \param key the decipher key
     *
     * \throw InvalidBlockException the last block is not complete, or its padding is not valid (modes with padding).
     *        The other blocks are written.
     */
    void decipher(std::istream& input, std::ostream& output, const std::string& key);

  protected:
    /*!
     * Cipher a block.\n
     * This method will handle initialization vector management.
     *
     * \param input the input block to cipher
     * \param nbRead the size of block which has been read. The last block is never complete: it is empty when the size
     *               of the data is a multiple of the block size.
     * \param output the output block
     * \param index the block index
     * \param cipher the cipher instance
     *
     * \return the number of bytes to write
     */
    virtual std::size_t cipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				    std::streamsize nbRead,
				    std::array<uint8_t,Cipher::getBlockSize()>& output,
				    uint64_t index,
				    Cipher& cipher) = 0;

    /*!
     * Decipher a block.\n
     * This method will handle initialization vector management.
     *
     * \param input the input block to decipher
     * \param prevInput the previous input block to decipher
     * \param nbRead the size of block which has been read
     * \param lastBlock is last block to decipher
     * \param output the output block
     * \param index the block index
     * \param cipher the cipher instance
     *
     * \return the number of bytes to write
     */
    virtual std::size_t decipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				      std::array<uint8_t,Cipher::getBlockSize()>& prevInput,
				      std::streamsize nbRead,
				      bool lastBlock,
				      std::array<uint8_t,Cipher::getBlockSize()>& output,
				      uint64_t index,
				      Cipher& cipher) = 0;

    /*!
     * Reset block cipher mode of operation context
     *
     * \return the initial context
     */
    virtual const std::array<uint8_t,Cipher::getBlockSize()>& reset() = 0;

  private:
    /*!
     * Cipher input stream into output stream sequentially
     *
     * \param input the input stream
     * \param output the output stream
     * \param key the cipher key
     */
    void cipherSequentially(std::istream& input, std::ostream& output, const std::string& key);

    /*!
     * Cipher input stream into output stream in parallel according to configuration put in constructor.
     *
     * \param input the input stream
     * \param output the output stream
     * \param key the cipher key
     */
    void cipherInParallel(std::istream& input, std::ostream& output, const std::string& key);

    /*!
     * Decipher input stream into output stream sequentially
     *
     * \param input the input stream
     * \param output the output stream
     * \param key the cipher key
     * \param prevData the previous data
     */
    void decipherSequentially(std::istream& input,
			      std::ostream& output,
			      const std::string& key,
			      std::array<uint8_t,Cipher::getBlockSize()>& prevData);

    /*!
     * Decipher input stream into output stream in parallel according to configuration put in constructor.
     *
     * \param input the input stream
     * \param output the output stream
     * \param key the cipher key
     * \param prevData the previous data
     */
    void decipherInParallel(std::istream& input,
			    std::ostream& output,
			    const std::string& key,
			    std::array<uint8_t,Cipher::getBlockSize()>& prevData);

    /*!
     * Cipher a block
     *
     * \param index the block index
     * \param input the input block to cipher
     * \param nbRead the number of bytes which have been read
     * \param cipher the cipher instance to use
     */
    void deferredCipherBlock(uint64_t index,
			     std::array<uint8_t,Cipher::getBlockSize()>& input,
			     std::streamsize nbRead,
			     std::array<uint8_t,Cipher::getBlockSize()>& output,
			     Cipher& cipher,
			     std::size_t& nbWrite);

    /*!
     * Decipher a block
     *
     * \param index the block index
     * \param input the input block to cipher
     * \param prevInput the previous input
     * \param nbRead the number of bytes which have been read
     * \param cipher the cipher instance to use
     */
    virtual void deferredDecipherBlock(uint64_t index,
				       std::array<uint8_t, Cipher::getBlockSize()>& input,
				       std::array<uint8_t, Cipher::getBlockSize()> prevInput,
				       std::streamsize nbRead,
				       bool lastBlock,
				       std::array<uint8_t, Cipher::getBlockSize()>& output,
				       Cipher& cipher,
				       std::size_t& nbWrite);
    // Methods -


    // Accessors +
  public:
    /*!
     * Maximum number of parallel thread setter
     *
     * \param nbThread the maximum number of parallel thread to set.
     *                 If is set to 0, it will be set to the number of CPU if found (1 otherwise).
     */
    void setNbThread(unsigned int nbThread);
    // Accessors -

  };

  // Constructors +
  template<typename Derived, typename Cipher>
  BlockCipherModeOfOperation<Derived,Cipher>::BlockCipherModeOfOperation(bool cipherParallelizable,
									 bool decipherParallelizable,
									 unsigned int nbThread):
    _cipherParallelizable(cipherParallelizable),
    _decipherParallelizable(decipherParallelizable),
    _nbThread(1),
    _writeBlock(),
    _endIdx(UINT32_MAX),
    _writeIdx(0),
    _error(false) {
    setNbThread(nbThread);
  }
  // Constructors -


  // Destructor +
  template<typename Derived, typename Cipher>
  BlockCipherModeOfOperation<Derived,Cipher>::~BlockCipherModeOfOperation() {
    // Nothing to do
  }
  // Destructor -


  // Methods +
  template<typename Derived, typename Cipher>
  void
  BlockCipherModeOfOperation<Derived,Cipher>::cipher(std::istream& input,
						     std::ostream& output,
						     const std::string& key) {
    if(input && output) {
      reset();
      if(!_cipherParallelizable || _nbThread == 1) {
	cipherSequentially(input, output, key);

      } else {
	cipherInParallel(input, output, key);
      }
    } else {
      throw std::ios_base::failure("Input and/or output streams are closed");
    }
  }

  template<typename Derived, typename Cipher>
  void
  BlockCipherModeOfOperation<Derived,Cipher>::decipher(std::istream& input,
						       std::ostream& output,
						       const std::string& key) {
    if(input && output) {
      std::array<uint8_t,Cipher::getBlockSize()> prevData = reset();
      if(!_decipherParallelizable || _nbThread == 1) {
	decipherSequentially(input, output, key, prevData);

      } else {
	decipherInParallel(input, output, key, prevData);
      }
    } else {
      throw std::ios_base::failure("Input and/or output streams are closed");
    }
  }

  template<typename Derived, typename Cipher>
  inline void
  BlockCipherModeOfOperation<Derived,Cipher>::cipherSequentially(std::istream& input,
								 std::ostream& output,
								 const std::string& key) {
    Cipher cipher(reinterpret_cast<const uint8_t*>(key.data()));
    std::array<uint8_t, Cipher::getBlockSize()> data;
    std::array<uint8_t, Cipher::getBlockSize()> out;
    uint64_t index = 0;
    std::streamsize nbRead = 0;
    do {
      input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
      if(input.bad()) { // no padding: the output must not look complete
	break;
      }
      nbRead = input.gcount();
      std::size_t nbBlocks = cipherBlock(data, nbRead, out, index, cipher);
      for(std::size_t i = 0 ; i < nbBlocks ; ++i) {
	output << out[i];
      }
      index++;
    } while(static_cast<std::size_t>(nbRead) == Cipher::getBlockSize()); // the last block is not complete, or empty
    output.flush();
  }

  template<typename Derived, typename Cipher>
  inline void
  BlockCipherModeOfOperation<Derived,Cipher>::cipherInParallel(std::istream& input,
							       std::ostream& output,
							       const std::string& key) {
    std::array<uint8_t,Cipher::getBlockSize()>* data = new std::array<uint8_t,Cipher::getBlockSize()>[_nbThread];
    std::array<uint8_t,Cipher::getBlockSize()>* result = new std::array<uint8_t,Cipher::getBlockSize()>[_nbThread];
    std::size_t* nbWrite = new std::size_t[_nbThread];
    uint64_t index = 0;
    std::deque<std::thread> threads;
    std::vector<Cipher> ciph;
    ciph.push_back(Cipher(reinterpret_cast<const uint8_t*>(key.data())));
    for(std::size_t i = 1 ; i < _nbThread ; ++i) {
      ciph.push_back(Cipher(ciph[0]));
    }
    while(input) { // eof() is never true after a read error
      for(std::size_t i = 0 ; i < _nbThread ; ++i) {
	input.read(reinterpret_cast<char*>(data[i].data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
	if(input.bad()) { // no padding: the output must not look complete
	  break;
	}
	std::streamsize nbRead = input.gcount();
	threads.push_back(std::thread(&Derived::deferredCipherBlock,
				      this,
				      index++,
				      std::ref(data[i]),
				      nbRead,
				      std::ref(result[i]),
				      std::ref(ciph[i]),
				      std::ref(nbWrite[i])));
	if(static_cast<std::size_t>(nbRead) != Cipher::getBlockSize()) {
	  break;
	}
      }
      for(uint32_t i = 0 ; !threads.empty() ; ++i) {
	std::thread& th = threads.front();
	th.join();
	for(uint32_t j = 0 ; j < nbWrite[i] ; ++j) {
	  output << result[i][j];
	}
	threads.pop_front();
      }
    }

    output.flush();
    delete[] data;
    delete[] result;
    delete[] nbWrite;
  }

  template<typename Derived, typename Cipher>
  void
  BlockCipherModeOfOperation<Derived,Cipher>::decipherSequentially(std::istream& input,
								   std::ostream& output,
								   const std::string& key,
								   std::array<uint8_t,Cipher::getBlockSize()>& prevData) {
    Cipher cipher(reinterpret_cast<const uint8_t*>(key.data()));
    std::array<uint8_t,Cipher::getBlockSize()> out;
    std::array<uint8_t,Cipher::getBlockSize()> data;
    std::array<uint8_t,Cipher::getBlockSize()> cipherData;
    input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
    if(input.bad()) { // there is nothing to decipher
      return;
    }
    std::streamsize nbRead = input.gcount();
    uint64_t index = 0;
    do {
      cipherData = data;
      std::streamsize read = nbRead;
      input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
      nbRead = input.gcount();

      const bool lastBlock = nbRead == 0 && !input.bad(); // the end is missing after a read error
      std::size_t end = decipherBlock(cipherData, prevData, read, lastBlock, out, index, cipher);
      for(std::size_t i = 0 ; i < end ; ++i) {
	output << out[i];
      }

      prevData = cipherData;
      index++;

    } while(nbRead != 0);
    output.flush();
  }

  template<typename Derived, typename Cipher>
  inline void
  BlockCipherModeOfOperation<Derived,Cipher>::decipherInParallel(std::istream& input,
								 std::ostream& output,
								 const std::string& key,
								 std::array<uint8_t,Cipher::getBlockSize()>& prevData) {
    std::vector<std::array<uint8_t,Cipher::getBlockSize()>> data(_nbThread + 1);
    std::vector<std::array<uint8_t,Cipher::getBlockSize()>> result(_nbThread);
    std::vector<std::size_t> nbWrite(_nbThread);
    uint64_t index = 0;
    std::deque<std::thread> threads;
    std::vector<Cipher> ciph;
    ciph.push_back(Cipher(reinterpret_cast<const uint8_t*>(key.data())));
    for(std::size_t i = 1 ; i < _nbThread ; ++i) {
      ciph.push_back(Cipher(ciph[0]));
    }
    bool lastBlock = false;
    _error = false;
    input.read(reinterpret_cast<char*>(data[0].data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
    if(input.bad()) { // there is nothing to decipher
      return;
    }
    std::size_t nbRead = static_cast<std::size_t>(input.gcount());
    do {
      for(std::size_t i = 0, idx = 1 ; i < _nbThread ; ++i, ++idx) {
	input.read(reinterpret_cast<char*>(data[idx].data()), static_cast<std::streamsize>(Cipher::getBlockSize()));
	std::streamsize nextCount = input.gcount();
	if(nextCount == 0) {
	  lastBlock = true;
	}
	threads.push_back(std::thread(&Derived::deferredDecipherBlock,
				      this,
				      index++,
				      std::ref(data[i]),
				      prevData,
				      nbRead,
				      lastBlock && !input.bad(), // the end is missing after a read error
				      std::ref(result[i]),
				      std::ref(ciph[i]),
				      std::ref(nbWrite[i])));
	if(lastBlock) {
	  break;
	}
	nbRead = static_cast<std::size_t>(nextCount);
	prevData = data[i];
      }
      for(uint32_t i = 0 ; !threads.empty() ; ++i) {
	std::thread& th = threads.front();
	th.join();
	for(uint32_t j = 0 ; j < nbWrite[i] ; ++j) {
	  output << result[i][j];
	}
	threads.pop_front();
      }
      if(_error) {
	throw InvalidBlockException("Error while decipher stream");
      }
      data[0] = data[_nbThread];
    } while(!lastBlock);

    output.flush();
  }

  template<typename Derived, typename Cipher>
  void
  BlockCipherModeOfOperation<Derived,Cipher>::deferredCipherBlock(uint64_t index,
								  std::array<uint8_t,Cipher::getBlockSize()>& input,
								  std::streamsize nbRead,
								  std::array<uint8_t,Cipher::getBlockSize()>& output,
								  Cipher& cipher,
								  std::size_t& nbWrite) {
    nbWrite = cipherBlock(input, nbRead, output, index, cipher);
  }

  template<typename Derived, typename Cipher>
  void
  BlockCipherModeOfOperation<Derived,Cipher>::deferredDecipherBlock(uint64_t index,
								    std::array<uint8_t, Cipher::getBlockSize()>& input,
								    std::array<uint8_t, Cipher::getBlockSize()> prevInput,
								    std::streamsize nbRead,
								    bool lastBlock,
								    std::array<uint8_t, Cipher::getBlockSize()>& output,
								    Cipher& cipher,
								    std::size_t& nbWrite) {
    try {
      nbWrite = decipherBlock(input, prevInput, nbRead, lastBlock, output, index, cipher);
    } catch(const InvalidBlockException& e) {
      nbWrite = 0;
      _error = true;
    }
  }
  // Methods -


  // Accessors +
  template<typename Derived, typename Cipher>
  inline void
  BlockCipherModeOfOperation<Derived,Cipher>::setNbThread(unsigned int nbThread) {
    // Keep at least 1 thread running when the number of CPU is not found
    _nbThread = nbThread == 0 ? std::max(1u, std::thread::hardware_concurrency()) : nbThread;
  }
  // Accessors -

}  // anch::crypto::experimental
