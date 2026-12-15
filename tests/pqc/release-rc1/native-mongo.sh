set -euo pipefail
mkdir -p /tmp/dot-mongo-c-source /tmp/dot-mongo-cxx-source
tar -xf /input/mongo-c-driver-2.2.1.tar.gz -C /tmp/dot-mongo-c-source --strip-components=1
tar -xf /input/mongo-cxx-driver-r4.1.4.tar.gz -C /tmp/dot-mongo-cxx-source --strip-components=1
export OPENSSL_ROOT_DIR=/tmp/bnl-openssl
prefix=/tmp/dot-mongo-pinned
cmake -S /tmp/dot-mongo-c-source -B /tmp/dot-mongo-c-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DENABLE_TESTS=OFF -DENABLE_EXAMPLES=OFF -DENABLE_SASL=OFF -DENABLE_SSL=OPENSSL -DENABLE_ZSTD=OFF -DENABLE_SNAPPY=OFF -DENABLE_MONGODB_AWS_AUTH=OFF -DENABLE_CLIENT_SIDE_ENCRYPTION=OFF -DCMAKE_INSTALL_RPATH=/tmp/bnl-openssl/lib
cmake --build /tmp/dot-mongo-c-build -j 3
cmake --install /tmp/dot-mongo-c-build
cmake -S /tmp/dot-mongo-cxx-source -B /tmp/dot-mongo-cxx-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=17 -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_INSTALL_RPATH="$prefix/lib;/tmp/bnl-openssl/lib" -DENABLE_TESTS=OFF -DBUILD_TESTING=OFF -DENABLE_EXAMPLES=OFF -DBUILD_SHARED_LIBS=ON -DBUILD_VERSION=4.1.4
cmake --build /tmp/dot-mongo-cxx-build -j 3
cmake --install /tmp/dot-mongo-cxx-build
echo BNL_PQC_PINNED_MONGO_DEPS_BUILT
