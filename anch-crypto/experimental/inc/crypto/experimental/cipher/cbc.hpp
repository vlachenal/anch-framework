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

#include "crypto/experimental/cipher/bcModOp.hpp"

namespace anch::crypto::experimental {

  /*!
   * \brief Cipher-block chaining implementation.
   *
   * CBC is the most commonly used mode of operation.\n
   * The text is always padded: a whole block is added when its size is a multiple of the block size.
   * \ref PKCS5Padding is the padding of OpenSSL.\n
   * An invalid padding raises an \ref InvalidBlockException : whoever sends the data must not know it, as it helps to
   * decipher them (padding oracle). \c anch::crypto::Aead does not have this weakness.
   *
   * \since 0.1
   *
   * \author Vincent Lachenal
   */
  template<typename Cipher, typename Padding>
  class ANCH_CRYPTO_EXPERIMENTAL_EXPORT CBC: public BlockCipherModeOfOperation<CBC<Cipher,Padding>,Cipher> {

    // Attributes +
  private:
    /*! Initialization vector */
    std::array<uint8_t,Cipher::getBlockSize()> _initVect;

    /*! Context vector */
    std::array<uint8_t,Cipher::getBlockSize()> _ctxtVect;
    // Attributes -


    // Constructors +
  public:
    /*!
     * \ref CBC constructor
     *
     * \param initVect the initialization vector
     * \param nbThread the maximum number of thread to run in parallel (default to 1).
     *                 If is set to 0, it will be set to the number of CPU if found (1 otherwise).
     */
    CBC(const std::array<uint8_t,Cipher::getBlockSize()>& initVect, unsigned int nbThread = 1);
    // Constructors -


    // Destructor +
    /*!
     * \ref CBC destructor
     */
    virtual ~CBC();
    // Destructor -


    // Methods +
  protected:
    /*!
     * Cipher a block.\n
     * This method will handle initialization vector management.
     *
     * \param input the input block to cipher
     * \param nbRead the size of block which has been read: an incomplete or empty block is padded
     * \param output the output block
     * \param cipher the cipher instance
     *
     * \return the number of bytes to write
     */
    virtual std::size_t cipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				    std::streamsize nbRead,
				    std::array<uint8_t,Cipher::getBlockSize()>& output,
				    uint64_t, Cipher& cipher) override;

    /*!
     * Decipher a block.\n
     * This method will handle initialization vector management.
     *
     * \param input the input block to decipher
     * \param prevInput the previous input block to decipher
     * \param nbRead the size of block which has been read
     * \param lastBlock is last block to decipher
     * \param output the output block
     * \param cipher the cipher instance
     *
     * \return the number of bytes to write
     *
     * \throw InvalidBlockException the last block is not complete, or its padding is not valid
     */
    virtual std::size_t decipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				      std::array<uint8_t,Cipher::getBlockSize()>& prevInput,
				      std::streamsize nbRead,
				      bool lastBlock,
				      std::array<uint8_t,Cipher::getBlockSize()>& output,
				      uint64_t, Cipher& cipher) override;

    /*!
     * Reset block cipher mode of operation context
     *
     * \return the initial context
     */
    virtual const std::array<uint8_t,Cipher::getBlockSize()>& reset() override;
    // Methods -

  };

  // Constructors +
  template<typename Cipher, typename Padding>
  CBC<Cipher,Padding>::CBC(const std::array<uint8_t,Cipher::getBlockSize()>& initVect, unsigned int nbThread):
    BlockCipherModeOfOperation<CBC<Cipher,Padding>,Cipher>(false, true, nbThread),
    _initVect(initVect),
    _ctxtVect() {
    // Nothing to do
  }
  // Constructors -


  // Destructor +
  template<typename Cipher, typename Padding>
  CBC<Cipher,Padding>::~CBC() {
    // Nothing to do
  }
  // Destructor -


  // Methods +
  template<typename Cipher, typename Padding>
  std::size_t
  CBC<Cipher,Padding>::cipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				   std::streamsize nbRead,
				   std::array<uint8_t,Cipher::getBlockSize()>& output,
				   uint64_t, Cipher& cipher) {
    if(static_cast<std::size_t>(nbRead) != Cipher::getBlockSize()) {
      Padding::pad(input.data(), static_cast<std::size_t>(nbRead), Cipher::getBlockSize());
    }
    std::array<uint8_t,Cipher::getBlockSize()> data;
    for(std::size_t i = 0 ; i < Cipher::getBlockSize() ; ++i) {
      data[i] = input[i] ^ _ctxtVect[i];
    }
    cipher.cipher(data, output);
    for(std::size_t i = 0 ; i < Cipher::getBlockSize() ; ++i) {
      _ctxtVect[i] = output[i];
    }
    return Cipher::getBlockSize(); // This mode pad data => the number of bytes to write will always be a complete block
  }

  template<typename Cipher, typename Padding>
  std::size_t
  CBC<Cipher,Padding>::decipherBlock(std::array<uint8_t,Cipher::getBlockSize()>& input,
				     std::array<uint8_t,Cipher::getBlockSize()>& prevInput,
				     std::streamsize nbRead,
				     bool lastBlock,
				     std::array<uint8_t,Cipher::getBlockSize()>& output,
				     uint64_t, Cipher& cipher) {
    if(lastBlock && static_cast<std::size_t>(nbRead) != Cipher::getBlockSize()) {
      throw InvalidBlockException("Invalid block size");
    }
    std::array<uint8_t,Cipher::getBlockSize()> data;
    cipher.decipher(input, data);
    for(std::size_t i = 0 ; i < Cipher::getBlockSize() ; ++i) {
      output[i] = data[i] ^ prevInput[i];
    }
    if(!lastBlock) {
      return Cipher::getBlockSize();
    }
    const std::size_t length = Padding::length(output.data(), Cipher::getBlockSize());
    if(length == Cipher::getBlockSize()) { // the last block always has a padding
      throw InvalidBlockException("Invalid padding");
    }
    return length;
  }

  template<typename Cipher, typename Padding>
  const std::array<uint8_t,Cipher::getBlockSize()>&
  CBC<Cipher,Padding>::reset() {
    _ctxtVect = _initVect;
    return _initVect;
  }
  // Methods -

}  // anch::crypto::experimental
