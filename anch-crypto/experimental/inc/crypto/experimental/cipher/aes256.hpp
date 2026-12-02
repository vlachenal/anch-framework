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

#include "crypto/experimental/cipher/aes.hpp"

#include "crypto/experimental/cipher/cbc.hpp"
#include "crypto/experimental/cipher/cfb.hpp"
#include "crypto/experimental/cipher/ofb.hpp"
#include "crypto/experimental/cipher/ctr.hpp"

#include "crypto/experimental/padding/ansiX923.hpp"
#include "crypto/experimental/padding/iso7816_4Padding.hpp"
#include "crypto/experimental/padding/pkcs5Padding.hpp"

namespace anch::crypto::experimental {

  extern template class BlockCipher<16>;
  extern template class AES<8,14>;
  /*!
   * AES-256 defintion
   */
  using AES256 = AES<8,14>;

  /*!
   * Cipher block mode of operation definitions
   */
  extern template class BlockCipherModeOfOperation<CBC<AES256,ANSIX923>,AES256>;
  extern template class CBC<AES256,ANSIX923>;
  extern template class BlockCipherModeOfOperation<CBC<AES256,ISO7816_4Padding>,AES256>;
  extern template class CBC<AES256,ISO7816_4Padding>;
  extern template class BlockCipherModeOfOperation<CBC<AES256,PKCS5Padding>,AES256>;
  extern template class CBC<AES256,PKCS5Padding>;


  extern template class BlockCipherModeOfOperation<CFB<AES256>,AES256>;
  extern template class CFB<AES256>;

  extern template class BlockCipherModeOfOperation<OFB<AES256>,AES256>;
  extern template class OFB<AES256>;

  extern template class BlockCipherModeOfOperation<CTR<AES256>,AES256>;
  extern template class CTR<AES256>;

}  // anch::crypto::experimental
