# Rebuilding the amd64 PQC release candidate

The source revision for the runtime candidate is
`8f4fcefa29ad6b0f2eb8120dfec7403d8443d89a`. Use a clean clone at that revision
for the build, rather than a GitHub source ZIP: Catapult's CMake reads Git
metadata to embed a version string. This procedure verifies source and build
inputs, but does not promise bit-for-bit equality across build hosts. The node
targets x86-64 Skylake or a compatible CPU.

## Prepare the build environment

The validation toolchain was GCC 15.2.0, CMake 3.28.1, Ninja 1.13.2,
Boost 1.91.0, ZeroMQ 4.3.5 and cppzmq 4.11.0 on Ubuntu Linux. Use the
repository's compiler and dependency templates under `jenkins/catapult`
as a starting point. Install Boost into `/mybuild` with shared libraries.
Select the following source archives and verify their SHA-256 sums before extraction.

| Input | SHA-256 |
| --- | --- |
| OpenSSL 3.6.2 (GitHub codeload tag `openssl-3.6.2`) | `bc7dc809d1842e4a9c190765d83fb6a88084c75c8b04b4c3c304a929d33a5108` |
| RocksDB 10.6.2 (GitHub codeload tag `v10.6.2`) | `14c619b8a10f994aa6061bd12182b20270c4c27c2f3d9cb4376d57f3cd1c5d7f` |
| MongoDB C driver 2.2.1 | `bc56f9acd91454eca5121e030fc1bb236283a94f4522b749beeb55e5e30343fb` |
| MongoDB C++ driver r4.1.4 | `c6edd29b7518cc123ae11a926c07f3c968a683190a2fcf5c7082f7dd7c908077` |

Configure OpenSSL with `./Configure --prefix=/tmp/bnl-openssl --libdir=lib no-tests`,
then run `make -j3 && make install_sw`. Confirm ML-DSA-44 appears in the
signature algorithms of this build.

Install shared RocksDB 10.6.2 into `/tmp/bnl-rocksdb`. Configure with
`-DCMAKE_BUILD_TYPE=Release -DUSE_RTTI=ON -DWITH_TESTS=OFF -DWITH_TOOLS=OFF
-DWITH_BENCHMARK_TOOLS=OFF -DWITH_CORE_TOOLS=OFF -DWITH_GFLAGS=OFF
-DFAIL_ON_WARNINGS=OFF`. The release-mode default `AUTO` does **not** supply
the RTTI required by Catapult. Before starting the node build, check the
library exports `_ZTIN7rocksdb12CustomizableE` (for example, with `nm -D`).
The RocksDB binary used as the validation oracle, before packaging strips
debug sections, has SHA-256
`0ab214317394766afe21ea9db89cd5359910222e81e23b40ab8e4a90c3d1668d`.
Do not substitute a different prebuilt library solely because its SONAME matches.

## Build

The companion `native-mongo.sh` builds the verified MongoDB driver pair
offline from archives in `/input`, installing them under `/tmp/dot-mongo-pinned`.
Put the clean checkout at `/snapshot` and then run `native-compile.sh`
with Bash. It builds the node, broker, recovery, Mongo extension, plugins and
Bootstrap tools. Package from the same builds using the local recipes in
[README.md](README.md), then verify shared-library resolution, genesis creation,
single-network transactions, and REST reads before distributing an image.
The validation checkout, build image and original binary candidate remain
distinct: a new build may embed different version metadata or attestations.

When the compiled filesystem is available as
`bnl-pqc-rc1-native-from-git:local`, assemble the runtime staging image
before following the packaging commands in README:

```sh
dir=tests/pqc/release-rc1
docker build --network none -f "$dir/native-runtime.Dockerfile" \
  -t bnl-pqc-rc-pinned-runtime:local "$dir"
```

The intermediate image is build-only. It is not a distribution tag.
