#!/bin/sh
# Create the certificates of anch-msg RabbitMQ and STOMP TLS tests and the RabbitMQ configuration of its TLS listeners.
#
# Usage: rabbitmq-tls.sh [directory] (/etc/rabbitmq/tls by default, default directory of the tests)
#
# Files: certificates of cmake/tls-certificates.sh (authority ca.pem, broker certificate server.pem / server.key,
# client certificates client.pem / client.key / client-protected.key, ...) and
# - rabbitmq.conf: TLS listeners on ports 5671 (AMQP) and 61614 (STOMP plugin), client certificate checked when
#   there is one
#
# The broker reads rabbitmq.conf from /etc/rabbitmq: copy it there (or append it to the existing file) and restart
# the broker. Run as root, the broker key is given to the rabbitmq group.
set -eu

dir="${1:-/etc/rabbitmq/tls}"
sh "$(dirname "$0")/../../cmake/tls-certificates.sh" "${dir}"
cd "${dir}"

# Tests read client keys ; only the broker reads its key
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
stomp.listeners.ssl.1 = 61614
CONF
echo "RabbitMQ TLS files created in ${dir}"
