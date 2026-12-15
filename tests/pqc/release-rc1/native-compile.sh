set -euo pipefail
test -e /snapshot/.git
prefix=/tmp/dot-mongo-pinned
export BOOST_ROOT=/mybuild CCACHE_DIR=/tmp/dot-pinned-ccache
export LD_LIBRARY_PATH="$prefix/lib:/tmp/bnl-openssl/lib:/tmp/bnl-rocksdb/lib:/mybuild/lib"
cmake -S /snapshot/client/catapult -B /tmp/bnl-pinned-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DARCHITECTURE_NAME=skylake -DCMAKE_PREFIX_PATH="$prefix;/tmp/bnl-rocksdb" -DOPENSSL_ROOT_DIR=/tmp/bnl-openssl -DOPENSSL_INCLUDE_DIR=/tmp/bnl-openssl/include -DOPENSSL_CRYPTO_LIBRARY=/tmp/bnl-openssl/lib/libcrypto.so -DOPENSSL_SSL_LIBRARY=/tmp/bnl-openssl/lib/libssl.so -DCATAPULT_BUILD_RELEASE=ON -DENABLE_TESTS=OFF
grep -E '^(MONGOCXX_DIR|mongoc_DIR):' /tmp/bnl-pinned-release/CMakeCache.txt | tee /tmp/dot-pinned-mongo-paths.txt
test "$(grep -c '=/tmp/dot-mongo-pinned/' /tmp/dot-pinned-mongo-paths.txt)" = 2
cmake --build /tmp/bnl-pinned-release --target catapult.server catapult.broker catapult.recovery catapult.tools.nemgen extensions plugins mongo catapult.tools.votingkey catapult.tools.ssl catapult.tools.linker catapult.tools.address catapult.tools.health catapult.tools.verify catapult.importer -j 3
