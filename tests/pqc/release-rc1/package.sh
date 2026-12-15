set -euo pipefail
root=/pkg/usr/catapult
mkdir -p "$root"/{bin,lib,deps,licenses} /pkg/etc/ssl
cp -a /dot-catapult/lib/*.so* "$root/lib/"
cp -a /dot-catapult/deps/*.so* "$root/deps/"
for program in catapult.server catapult.broker catapult.recovery catapult.importer catapult.tools.address catapult.tools.health catapult.tools.linker catapult.tools.nemgen catapult.tools.ssl catapult.tools.verify catapult.tools.votingkey; do
    install -m 0755 "/tmp/bnl-pinned-release/bin/$program" "$root/bin/$program"
done
install -m 0755 /tmp/bnl-openssl/bin/openssl "$root/bin/openssl"
cp -a /tmp/bnl-openssl/lib/ossl-modules "$root/deps/"
install -m 0644 /etc/ssl/openssl.cnf /pkg/etc/ssl/openssl.cnf
if test -f /etc/ssl/certs/ca-certificates.crt; then
    mkdir -p /pkg/etc/ssl/certs
    install -m 0644 /etc/ssl/certs/ca-certificates.crt /pkg/etc/ssl/certs/ca-certificates.crt
fi
export LD_LIBRARY_PATH="$root/lib:$root/deps"
for f in "$root"/bin/* "$root"/lib/*.so; do ldd "$f"; done | awk '$2=="=>" && $3 ~ "^/" {print $1,$3}' | sort -u > /tmp/pqc-runtime-ldd-map
while read -r soname resolved; do
    case "$soname" in libc.so.6|libm.so.6|libresolv.so.2|libpthread.so.0|libdl.so.2|librt.so.1|ld-linux*) continue;; esac
    case "$resolved" in "$root"/lib/*|"$root"/deps/*) continue;; esac
    cp -L "$resolved" "$root/deps/$soname"
done </tmp/pqc-runtime-ldd-map
find "$root"/deps -maxdepth 1 -name 'librocksdb.so.*' -type f -exec strip --strip-debug {} +
for sub in /snapshot/client/catapult /tmp/bnl-rocksdb /tmp/bnl-openssl /tmp/dot-mongo-pinned; do
    if test -d "$sub"; then
        package=$(basename "$sub")
        mkdir -p "$root/licenses/$package"
        find "$sub" -maxdepth 3 -type f \( -name 'LICENSE*' -o -name 'COPYING*' -o -name 'NOTICE*' \) -exec cp -n {} "$root/licenses/$package/" \;
    fi
done
