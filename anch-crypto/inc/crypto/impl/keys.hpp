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

#include <utility>

namespace anch::crypto {

  // Public key +
  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>::PublicKey(typename B::PublicKey impl): _impl(std::move(impl)) {
    // Nothing to do
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PublicKey<B>::fromPem(std::string_view pem) {
    return PublicKey<B>(B::PublicKey::fromPem(pem));
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PublicKey<B>::fromDer(std::span<const std::byte> der) {
    return PublicKey<B>(B::PublicKey::fromDer(der));
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PublicKey<B>::fromRsa(std::span<const std::byte> modulus, std::span<const std::byte> exponent) {
    return PublicKey<B>(B::PublicKey::fromRsa(modulus, exponent));
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PublicKey<B>::fromEc(KeyType curve, std::span<const std::byte> x, std::span<const std::byte> y) {
    return PublicKey<B>(B::PublicKey::fromEc(curve, x, y));
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PublicKey<B>::fromEd25519(std::span<const std::byte> bytes) {
    return PublicKey<B>(B::PublicKey::fromEd25519(bytes));
  }

  template<typename B>
  requires KeyBackend<B>
  KeyType
  PublicKey<B>::type() const noexcept {
    return _impl.type();
  }

  template<typename B>
  requires KeyBackend<B>
  std::size_t
  PublicKey<B>::bits() const noexcept {
    return _impl.bits();
  }

  template<typename B>
  requires KeyBackend<B>
  std::string
  PublicKey<B>::toPem() const {
    return _impl.toPem();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::toDer() const {
    return _impl.toDer();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::rsaModulus() const {
    return _impl.rsaModulus();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::rsaExponent() const {
    return _impl.rsaExponent();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::ecX() const {
    return _impl.ecX();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::ecY() const {
    return _impl.ecY();
  }

  template<typename B>
  requires KeyBackend<B>
  std::vector<std::byte>
  PublicKey<B>::ed25519() const {
    return _impl.ed25519();
  }

  template<typename B>
  requires KeyBackend<B>
  const typename B::PublicKey&
  PublicKey<B>::backend() const noexcept {
    return _impl;
  }
  // Public key -

  // Private key +
  template<typename B>
  requires KeyBackend<B>
  PrivateKey<B>::PrivateKey(typename B::PrivateKey impl): _impl(std::move(impl)) {
    // Nothing to do
  }

  template<typename B>
  requires KeyBackend<B>
  PrivateKey<B>
  PrivateKey<B>::fromPem(std::string_view pem, std::string_view password) {
    return PrivateKey<B>(B::PrivateKey::fromPem(pem, password));
  }

  template<typename B>
  requires KeyBackend<B>
  PrivateKey<B>
  PrivateKey<B>::fromDer(std::span<const std::byte> der) {
    return PrivateKey<B>(B::PrivateKey::fromDer(der));
  }

  template<typename B>
  requires KeyBackend<B>
  PrivateKey<B>
  PrivateKey<B>::generate(KeyType type, std::size_t bits) {
    return PrivateKey<B>(B::PrivateKey::generate(type, bits));
  }

  template<typename B>
  requires KeyBackend<B>
  KeyType
  PrivateKey<B>::type() const noexcept {
    return _impl.type();
  }

  template<typename B>
  requires KeyBackend<B>
  std::size_t
  PrivateKey<B>::bits() const noexcept {
    return _impl.bits();
  }

  template<typename B>
  requires KeyBackend<B>
  PublicKey<B>
  PrivateKey<B>::publicKey() const {
    return PublicKey<B>(_impl.publicKey());
  }

  template<typename B>
  requires KeyBackend<B>
  std::string
  PrivateKey<B>::toPem() const {
    return _impl.toPem();
  }

  template<typename B>
  requires KeyBackend<B>
  const typename B::PrivateKey&
  PrivateKey<B>::backend() const noexcept {
    return _impl;
  }
  // Private key -

}  // anch::crypto
