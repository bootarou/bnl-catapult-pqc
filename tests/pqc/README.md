# BNL PQC release checks: pqc-finish

Status: local release candidate, not approved for production. The node, broker, recovery tool,
nemesis tool and extensions/plugins built from a clean source snapshot using the pinned MongoDB
C++ 4.1.4 and C 2.2.1 driver releases. No public release or production changes.

## Verified on 2026-12-15

- The build resolved both MongoDB drivers to the pinned installations and completed all 801
  steps offline, after checking the two upstream source archives against their published SHA-256
  digests. The public-delegation smoke test passed against these exact native build outputs.
  The separate Mongo CMake target built another 117 steps. Both driver versions were
  checked again while packaging the offline runtime for the isolated networks.
- A transfer on a fresh isolated network was confirmed at height 6. The API node and both
  peers independently recorded the same block and state hashes; REST reported both
  matching hashes. Block hash: `762DC77AA74483946E4AE3025D27EA0D976526157DD497E94A1404BC89EBD1B3`.
  State hash: `F80E50C82528B0A20A3413C0610F95A11866C8BEA99643377612A93468EE6424`.

- A separate fresh voting network, using the same pinned native runtime and a new voting
  tree, finalized height 12 in epoch 2. REST returned the block and finalization proof
  with HTTP 200; the proof included two message groups and both hashes matched
  `AC84F8E3DF9ED044989E33C5873958482761A15938D8F918C56262F54D4B0192`.
  This is a single-voter test, not a multi-voter quorum or a production upgrade test.
- The dedicated rollback test network adopted a different branch at height 13; the original
  reservation was removed. The replacement reservation confirmed at height 24 and took effect
  at height 33. REST and the replica's block file agreed on the height-33 block hash.
- The native public-delegation smoke test uses SDK-generated ML-KEM payloads and the
  harvesting file queue. It checks restoration of the eligible previous keys after receiving
  the rollback notification, then a second restart. It also checks fallback through two
  consecutive delegation updates in encrypted storage.
- JavaScript PQC regression suite: 114 passing. Includes the OpenSSL 3.6.2 ML-DSA-44 public-key
  fixture, ML-KEM round trips, malformed messages, voting-key signatures and the iVRF boundary.

## JavaScript SDK transaction coverage

- On the pinned native runtime, SDK-generated and signed transactions were sent through REST.
  An independent scan of the saved blocks after genesis found **30 confirmed transactions
  covering all 26 SDK transaction type IDs**, including embedded transactions.
- Included v3 Aggregate Complete; v3 Aggregate Bonded with Hash Lock, partial announcement,
  detached cosignature and confirmation; multisig creation and spend; token and namespace
  operations; metadata; and iVRF link and reservation. Two deliberately prohibited transfers
  returned the expected address/operation restriction errors.
- The older REST image omitted iVRF activation and reservation fields. With the current
  REST account schema, status and account-link plugin plus matching SDK models overlaid on
  that image, a reservation confirmed at height 63. The account route returned its next
  root and activation height 65540. This confirms registration, not activation at that
  future height. Ship the matching REST build with the node to expose the new fields.
- Coverage is for representative valid operations on this JS SDK, not all transaction
  versions, Python/legacy SDK compatibility, or BEYOND Actions end-to-end.

## Run the focused checks

From the repository root, with the JavaScript SDK dependencies installed:

```sh
npm --prefix sdk/javascript run test:pqc
```

For the native smoke test, generate synthetic fixtures into an empty directory on a machine
with Node.js and the JavaScript SDK dependencies:

```sh
node tests/pqc/prepare-delegation-fixtures.mjs /path/to/empty-fixtures
```

When building the release candidate, include the explicit `mongo` target; it is not covered by
`extensions`. Apply the normal pinned dependency configuration before running:

```sh
cmake --build "$BNL_BUILD" --target catapult.server catapult.broker catapult.recovery \
    catapult.tools.nemgen extensions plugins mongo
```

In a new test deployment, start MongoDB and verify it responds over the deployment network
before starting the broker and then the server. Generate a fresh voting tree for a fresh genesis;
do not rewind persisted voting-key metadata or reuse a tree from an earlier test run.

In the existing Linux BNL build environment, set `BNL_BUILD` to the completed CMake build
directory, `BNL_FIXTURES` to the generated fixtures and `BNL_WORK` to a new temporary
directory. Set the dependency prefixes as appropriate. For the local build environment:

```sh
export BOOST_PREFIX=/mybuild
export OPENSSL_PREFIX=/tmp/bnl-openssl
export ROCKSDB_PREFIX=/tmp/bnl-rocksdb
bash tests/pqc/run-delegation-smoke.sh
```

## Remaining before production release

- Record a pinned commit for the verified source snapshot and rehearse migration and recovery
  on the exact release binaries. Expand testing to a multi-voter quorum, empty-block policies,
  and a public-delegation reorg/restart driven by peer sync.
- Define how to age out old encrypted delegation records after finalization before long-term
  use. They are kept for rollback recovery and must stay in protected node storage.
- Update or explicitly separate the inherited legacy test vectors. The unfiltered JavaScript
  `npm test` still stops on upstream NEM's 64-byte signature fixture against the fork's
  2420-byte PQC type. The dedicated PQC suite does not imply all inherited suites pass.
