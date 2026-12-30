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
#pragma once

#include <cstddef>

/*!
 * UTF-8 sequences in the buffer of the reader (RFC 3629)
 */
namespace anch::json::detail {

  /*!
   * Get the number of continuation bytes of an UTF-8 sequence and the allowed range of its second byte
   * (RFC 3629: no overlong encoding, no surrogate, code point up to U+10FFFF)
   *
   * \param lead the first byte of the sequence (>= 0x80)
   * \param min the minimum value of the second byte
   * \param max the maximum value of the second byte
   *
   * \return the number of continuation bytes, \c 0 when \c lead can not start a sequence
   */
  inline std::size_t
  utf8Sequence(unsigned char lead, unsigned char& min, unsigned char& max) {
    min = 0x80;
    max = 0xBF;
    if(lead >= 0xC2 && lead <= 0xDF) {
      return 1;
    }
    if(lead >= 0xE0 && lead <= 0xEF) {
      if(lead == 0xE0) {
	min = 0xA0; // overlong encoding
      } else if(lead == 0xED) {
	max = 0x9F; // UTF-16 surrogates
      }
      return 2;
    }
    if(lead >= 0xF0 && lead <= 0xF4) {
      if(lead == 0xF0) {
	min = 0x90; // overlong encoding
      } else if(lead == 0xF4) {
	max = 0x8F; // > U+10FFFF
      }
      return 3;
    }
    return 0; // continuation byte, overlong 2 bytes sequence (0xC0, 0xC1) or > U+10FFFF
  }

  /*!
   * Check an UTF-8 sequence in the reader buffer (fast path).\n
   * Bytes after data are '\0' up to the sentinel: reading stops on them since they are not continuation bytes.
   *
   * \param seq the sequence first byte (>= 0x80)
   *
   * \return the sequence length, \c 0 when it is invalid or does not end in the buffer
   */
  inline std::size_t
  utf8InBuffer(const char* seq) {
    unsigned char min;
    unsigned char max;
    std::size_t nbCont = utf8Sequence(static_cast<unsigned char>(seq[0]), min, max);
    if(nbCont == 0) {
      return 0;
    }
    for(std::size_t i = 1 ; i <= nbCont ; ++i) {
      unsigned char byte = static_cast<unsigned char>(seq[i]);
      if(byte < min || byte > max) {
	return 0;
      }
      min = 0x80;
      max = 0xBF;
    }
    return nbCont + 1;
  }

}
