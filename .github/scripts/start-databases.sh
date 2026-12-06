#!/bin/sh
# Start MariaDB, PostgreSQL, RabbitMQ, Valkey and memcached in the CI container (no systemd) and create anch-sql
# test databases.
# Tests connect to localhost: MariaDB through /run/mysqld/mysqld.sock, PostgreSQL and RabbitMQ (guest account,
# anch-msg tests) through TCP.
# Usage: start-databases.sh <repository root>
set -eu

root=$(realpath "${1:-.}")

# MariaDB +
mkdir -p /run/mysqld
chown mysql:mysql /run/mysqld
mariadb-install-db --user=mysql --basedir=/usr --datadir=/var/lib/mysql > /dev/null
nohup mariadbd-safe --user=mysql --datadir=/var/lib/mysql > /tmp/mariadb.log 2>&1 &
for _ in $(seq 60); do
  mariadb-admin ping --silent 2> /dev/null && break
  sleep 1
done
mariadb-admin ping
mariadb -u root <<'SQL'
CREATE DATABASE anch_test;
CREATE USER 'anch'@'localhost' IDENTIFIED BY 'anch';
GRANT ALL PRIVILEGES ON anch_test.* TO 'anch'@'localhost';
SQL
mariadb -u anch -panch anch_test < "${root}/anch-sql/test/mysql_init.sql"
# MariaDB -

# PostgreSQL +
# postgres account is expired in Arch Linux image: su (PAM) refuses it, setpriv does not use PAM
as_postgres() {
  (cd /tmp && setpriv --reuid=postgres --regid=postgres --init-groups "$@")
}
mkdir -p /run/postgresql
chown postgres:postgres /run/postgresql
as_postgres initdb -D /var/lib/postgres/data -E UTF8 --locale=C --auth-local=trust --auth-host=scram-sha-256 > /dev/null
as_postgres pg_ctl -D /var/lib/postgres/data -l /tmp/postgresql.log -w start
as_postgres psql -q -c "CREATE USER anch PASSWORD 'anch'"
as_postgres createdb -O anch anch_test
PGPASSWORD=anch psql -q -h localhost -U anch -d anch_test -v ON_ERROR_STOP=1 -f "${root}/anch-sql/test/postgresql_init.sql"
# PostgreSQL -

# RabbitMQ +
# Started as rabbitmq without PAM (as PostgreSQL), node name independent of the container host name
as_rabbitmq() {
  (cd /var/lib/rabbitmq && setpriv --reuid=rabbitmq --regid=rabbitmq --init-groups \
    env HOME=/var/lib/rabbitmq RABBITMQ_NODENAME=rabbit@localhost "$@")
}
mkdir -p /var/lib/rabbitmq /var/log/rabbitmq
chown -R rabbitmq:rabbitmq /var/lib/rabbitmq /var/log/rabbitmq
# TLS listener on port 5671 (anch-msg amqps tests)
sh "${root}/.github/scripts/rabbitmq-tls.sh" /etc/rabbitmq/tls
cat /etc/rabbitmq/tls/rabbitmq.conf >> /etc/rabbitmq/rabbitmq.conf
# STOMP plugin on port 61613 (anch-msg STOMP driver tests)
as_rabbitmq /usr/lib/rabbitmq/bin/rabbitmq-plugins enable --offline rabbitmq_stomp
as_rabbitmq /usr/lib/rabbitmq/bin/rabbitmq-server -detached
# The detached node registers itself after a while: wait for it, then for the end of its startup
for _ in $(seq 60); do
  as_rabbitmq /usr/lib/rabbitmq/bin/rabbitmq-diagnostics -q ping > /dev/null 2>&1 && break
  sleep 1
done
as_rabbitmq /usr/lib/rabbitmq/bin/rabbitmqctl --timeout 120 await_startup
# RabbitMQ -

# Valkey +
# anch-msg Redis streams driver tests (ANCH_TEST_VALKEY_URL), without persistence ; TLS port 6390
# (ANCH_TEST_VALKEY_TLS_URL), certificates of cmake/tls-certificates.sh in /etc/valkey/tls, client certificates
# checked when there is one
sh "${root}/cmake/tls-certificates.sh" /etc/valkey/tls
valkey-server --daemonize yes --port 6379 --bind 127.0.0.1 --save "" --appendonly no --logfile /tmp/valkey.log \
  --tls-port 6390 --tls-cert-file /etc/valkey/tls/server.pem --tls-key-file /etc/valkey/tls/server.key \
  --tls-ca-cert-file /etc/valkey/tls/ca.pem --tls-auth-clients optional
for _ in $(seq 30); do
  valkey-cli -p 6379 ping > /dev/null 2>&1 && break
  sleep 1
done
valkey-cli -p 6379 ping
# Valkey -

# memcached +
# anch-cache memcached driver tests (ANCH_TEST_MEMCACHED_SERVERS, ANCH_TEST_MEMCACHED_AUTH_SERVER): the Arch Linux
# package is built without TLS
sh "${root}/.github/scripts/start-memcached.sh" "${root}" /etc/memcached/tls
# memcached -
