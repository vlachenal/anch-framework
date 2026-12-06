#!/bin/sh
# Start the memcached servers of the anch-cache memcached driver tests:
# - localhost:11211 and localhost:11212 (ANCH_TEST_MEMCACHED_SERVERS: keys spread on two servers) ;
# - localhost:11213 with authentication (ANCH_TEST_MEMCACHED_AUTH_SERVER, memcached -Y, user anch / anch) ;
# - localhost:11214 with TLS when memcached is built with it (ANCH_TEST_MEMCACHED_TLS_SERVER, memcached -Z: not with
#   the Arch Linux package), certificates of cmake/tls-certificates.sh in <TLS directory> (client certificates checked
#   when there is one).
# Usage: start-memcached.sh <repository root> <TLS directory>
set -eu

root=$(realpath "${1:-.}")
tls=${2:-/etc/memcached/tls}

# memcached refuses to run as root without -u
user=""
if [ "$(id -u)" = 0 ]; then
  user="-u root"
fi

# shellcheck disable=SC2086
memcached -d ${user} -l 127.0.0.1 -p 11211
# shellcheck disable=SC2086
memcached -d ${user} -l 127.0.0.1 -p 11212
mkdir -p /tmp/anch-memcached
echo "anch:anch" > /tmp/anch-memcached/auth
# shellcheck disable=SC2086
memcached -d ${user} -l 127.0.0.1 -p 11213 -Y /tmp/anch-memcached/auth
if memcached -h | grep -q -- '--enable-ssl'; then
  sh "${root}/cmake/tls-certificates.sh" "${tls}"
  # shellcheck disable=SC2086
  memcached -d ${user} -l 127.0.0.1 -p 11214 -Z \
    -o "ssl_chain_cert=${tls}/server.pem,ssl_key=${tls}/server.key,ssl_ca_cert=${tls}/ca.pem,ssl_verify_mode=1"
else
  echo "memcached without TLS: no TLS server"
fi
for port in 11211 11212 11213; do
  for _ in $(seq 30); do
    bash -c "exec 3<> /dev/tcp/127.0.0.1/${port}" 2> /dev/null && break
    sleep 1
  done
done
