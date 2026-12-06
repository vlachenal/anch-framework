#!/bin/sh
# Create the certificates of TLS tests (anch-network, anch-msg drivers).
#
# Usage: tls-certificates.sh <directory>
#
# Files (PEM, valid 10 years, keys without password unless stated):
# - ca.pem: tests authority
# - server.pem, server.key: server certificate signed by the authority (localhost only: 127.0.0.1 is refused by host
#   name verification)
# - client.pem, client.key: client certificate signed by the authority (mutual authentication)
# - client-protected.key: client key protected by the password 'anch'
# - other-ca.pem: another authority, which has not signed the certificates above
# - other-server.pem, other-server.key: localhost server certificate signed by the other authority
set -eu

if [ $# -ne 1 ]; then
  echo "Usage: $0 <directory>" >&2
  exit 1
fi
dir="$1"
mkdir -p "${dir}"
cd "${dir}"

# Authority: authority <name> <subject>
authority() {
  openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj "$2" -keyout "$1.key" -out "$1.pem" 2> /dev/null
}

# Certificate signed by an authority: sign <authority> <name> <subject> <extensions>
sign() {
  openssl req -newkey rsa:2048 -nodes -subj "$3" -keyout "$2.key" -out "$2.csr" 2> /dev/null
  printf '%s\n' "$4" > "$2.ext"
  openssl x509 -req -in "$2.csr" -CA "$1.pem" -CAkey "$1.key" -CAcreateserial -days 3650 -extfile "$2.ext" \
    -out "$2.pem" 2> /dev/null
  rm -f "$2.csr" "$2.ext"
}

SERVER="subjectAltName=DNS:localhost
extendedKeyUsage=serverAuth"
authority ca "/CN=AnCH test authority"
authority other-ca "/CN=AnCH other test authority"
sign ca server "/CN=localhost" "${SERVER}"
sign ca client "/CN=anch-test-client" "extendedKeyUsage=clientAuth"
sign other-ca other-server "/CN=localhost" "${SERVER}"
openssl pkey -in client.key -aes256 -passout pass:anch -out client-protected.key
rm -f ca.key ca.srl other-ca.key other-ca.srl
chmod 644 ./*.pem ./*.key
echo "TLS test certificates created in ${dir}"
