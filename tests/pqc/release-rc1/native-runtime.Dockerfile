ARG COMPILED_IMAGE=bnl-pqc-rc1-native-from-git:local
FROM ${COMPILED_IMAGE}
SHELL ["/bin/bash","-o","pipefail","-c"]
RUN cmake --build /tmp/bnl-pinned-release --target mongo -j 3
ENV LD_LIBRARY_PATH=/dot-catapult/lib:/dot-catapult/deps
RUN set -eu; mkdir -p /dot-catapult/{bin,lib,deps}; \
    cp /tmp/bnl-pinned-release/bin/catapult.server /tmp/bnl-pinned-release/bin/catapult.broker /tmp/bnl-pinned-release/bin/catapult.recovery /tmp/bnl-pinned-release/bin/catapult.tools.nemgen /dot-catapult/bin/; \
    cp -a /tmp/bnl-pinned-release/bin/*.so* /dot-catapult/lib/; \
    cp -a /tmp/dot-mongo-pinned/lib/*.so* /tmp/bnl-openssl/lib/*.so* /tmp/bnl-rocksdb/lib/*.so* /mybuild/lib/*.so* /dot-catapult/deps/; \
    for f in /dot-catapult/bin/* /dot-catapult/lib/*.so; do test -e "$f" && ldd "$f"; done >/tmp/dot-runtime-libraries.txt; \
    ! grep -F 'not found' /tmp/dot-runtime-libraries.txt; \
    grep -q 'libmongocxx.so._noabi => /dot-catapult/deps/' /tmp/dot-runtime-libraries.txt; \
    readlink -f /dot-catapult/deps/libmongocxx.so._noabi | grep -F /dot-catapult/deps/libmongocxx.so.4.1.4; \
    readlink -f /dot-catapult/deps/libmongoc2.so.2 | grep -F /dot-catapult/deps/libmongoc2.so.2.2.1
