FROM bnl-pqc-rc-pinned-runtime:local
SHELL ["/bin/bash","-o","pipefail","-c"]
RUN cmake --build /tmp/bnl-pinned-release --target catapult.tools.votingkey catapult.tools.ssl catapult.tools.linker catapult.tools.address catapult.tools.health catapult.tools.verify catapult.importer -j 3
