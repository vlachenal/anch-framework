#!/bin/sh
# Create the certificates of anch-msg RabbitMQ TLS tests and the RabbitMQ configuration of its TLS listener.
#
# Usage: rabbitmq-tls.sh [directory] (/etc/rabbitmq/tls by default, default directory of the tests)
#
# Files:
# - ca.pem: tests authority
# - server.pem, server.key: broker certificate (localhost only: 127.0.0.1 is refused by host name verification)
# - client.pem, client.key: client certificate (mutual authentication)
# - client-protected.key: client key protected by the password 'anch'
# - rabbitmq.conf: TLS listener on port 5671, client certificate checked when there is one
#
# The broker reads rabbitmq.conf from /etc/rabbitmq: copy it there (or append it to the existing file) and restart
# the broker. Run as root, the broker key is given to the rabbitmq group.
set -eu

dir="${1:-/etc/rabbitmq/tls}"
mkdir -p "${dir}"
cd "${dir}"

# Authority +
openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj "/CN=AnCH test authority" \
  -keyout ca.key -out ca.pem 2> /dev/null
# Authority -

# Certificate signed by the authority: sign <name> <subject> <extensions>
sign() {
  openssl req -newkey rsa:2048 -nodes -subj "$2" -keyout "$1.key" -out "$1.csr" 2> /dev/null
  printf '%s\n' "$3" > "$1.ext"
  openssl x509 -req -in "$1.csr" -CA ca.pem -CAkey ca.key -CAcreateserial -days 3650 -extfile "$1.ext" \
    -out "$1.pem" 2> /dev/null
  rm -f "$1.csr" "$1.ext"
}
sign server "/CN=localhost" "subjectAltName=DNS:localhost
extendedKeyUsage=serverAuth"
sign client "/CN=anch-test-client" "extendedKeyUsage=clientAuth"
openssl pkey -in client.key -aes256 -passout pass:anch -out client-protected.key
rm -f ca.key ca.srl

# Tests read client keys ; only the broker reads its key
chmod 644 ca.pem server.pem client.pem client.key client-protected.key
chmod 640 server.key
if [ "$(id -u)" = 0 ] && getent group rabbitmq > /dev/null; then
  chgrp rabbitmq server.key
fi

cat > rabbitmq.conf <<CONF
listeners.ssl.default = 5671
ssl_options.cacertfile = ${dir}/ca.pem
ssl_options.certfile = ${dir}/server.pem
ssl_options.keyfile = ${dir}/server.key
ssl_options.verify = verify_peer
ssl_options.fail_if_no_peer_cert = false
CONF
echo "RabbitMQ TLS files created in ${dir}"
