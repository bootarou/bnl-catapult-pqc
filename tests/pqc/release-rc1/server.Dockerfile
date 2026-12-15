FROM bnl-pqc-rc1-packaging-tools:local AS builder
SHELL ["/bin/bash","-o","pipefail","-c"]
COPY package.sh /tmp/rc1-package.sh
RUN bash /tmp/rc1-package.sh
FROM ubuntu@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd
LABEL org.opencontainers.image.source="https://github.com/bootarou/bnl-catapult-pqc" org.opencontainers.image.version="1.0.3.9-bnl-pqc-rc.1" io.nftdrive.source-snapshot.sha256="273BC14195B71740CDBBF79D5556C98278926B725BD8B0F5F7689EE59DCA9082"
COPY --from=builder /pkg/usr/catapult /usr/catapult
COPY --from=builder /pkg/etc/ssl /etc/ssl
ENV LD_LIBRARY_PATH=/usr/catapult/lib:/usr/catapult/deps OPENSSL_CONF=/etc/ssl/openssl.cnf OPENSSL_MODULES=/usr/catapult/deps/ossl-modules
ENV PATH=/usr/catapult/bin:$PATH
WORKDIR /usr/catapult
RUN set -eu; for f in bin/* lib/*.so; do ldd "$f"; done >/tmp/ldd.txt; if grep 'not found' /tmp/ldd.txt; then exit 1; fi; rm /tmp/ldd.txt; openssl list -signature-algorithms | grep -F ML-DSA-44
USER ubuntu
