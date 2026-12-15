#!/usr/bin/env bash
set -euo pipefail
: "${BNL_BUILD:?set BNL_BUILD to the completed Catapult CMake build directory}"
: "${BNL_FIXTURES:?set BNL_FIXTURES to the generated delegation fixtures}"
: "${BNL_WORK:?set BNL_WORK to a new scratch directory}"
: "${BOOST_PREFIX:?set BOOST_PREFIX to the Boost prefix}"
: "${OPENSSL_PREFIX:?set OPENSSL_PREFIX to the OpenSSL prefix}"
: "${ROCKSDB_PREFIX:?set ROCKSDB_PREFIX to the RocksDB prefix}"

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir "$BNL_WORK"
export LD_LIBRARY_PATH="$BOOST_PREFIX/lib:$OPENSSL_PREFIX/lib:$ROCKSDB_PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

"${CXX:-c++}" -std=c++17 -DBOOST_LOG_DYN_LINK \
	-I "$repo/client/catapult/src" -I "$repo/client/catapult/extensions" \
	-I "$BOOST_PREFIX/include" -I "$OPENSSL_PREFIX/include" -I "$ROCKSDB_PREFIX/include" \
	"$repo/tests/pqc/delegation-smoke.cpp" \
	-Wl,--start-group "$BNL_BUILD"/lib/libcatapult*.a -Wl,--end-group \
	-L "$BOOST_PREFIX/lib" -L "$OPENSSL_PREFIX/lib" -L "$ROCKSDB_PREFIX/lib" \
	-lboost_log -lboost_log_setup -lboost_filesystem -lboost_thread -lboost_atomic -lboost_chrono -lboost_regex \
	-lcrypto -lssl -lrocksdb -pthread -o "$BNL_WORK/delegation-smoke"
"$BNL_WORK/delegation-smoke" "$BNL_FIXTURES" "$BNL_WORK/data"
