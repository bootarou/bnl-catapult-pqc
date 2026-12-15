# PQC RC1 packaging and release gates

This is a **local, amd64 test-distribution candidate**, not a mainnet migration or a published tag.

- Server/tools: `nftdrive/bnl-catapult-server-pqc:1.0.3.9-bnl-pqc-rc.1`.
- REST: `nftdrive/bnl-catapult-rest-pqc:2.4.3-bnl-pqc-rc.1`.
- Native source snapshot SHA-256: `273BC14195B71740CDBBF79D5556C98278926B725BD8B0F5F7689EE59DCA9082`.
- The native package uses the already verified build stage with pinned MongoDB C++ 4.1.4 / C 2.2.1. The stage and its compiler layers are not part of the final server image.
- The REST recipe uses the pinned earlier image plus exactly the current REST account schema, status table, account-link plugin and JavaScript transaction models. It does not need runtime host overrides.

## Local packaging

With the verified native build stage available as `bnl-pqc-rc-pinned-runtime:local`, run the following from the Catapult repository root. Stage the four REST files in an otherwise empty build directory; do not send a workspace or test network to the Docker daemon as build context.

```sh
dir=tests/pqc/release-rc1
docker build --network none -f "$dir/tools.Dockerfile" -t bnl-pqc-rc1-packaging-tools:local "$dir"
docker build --network none -f "$dir/server.Dockerfile" -t nftdrive/bnl-catapult-server-pqc:1.0.3.9-bnl-pqc-rc.1 "$dir"

rest_stage=$(mktemp -d)
cp "$dir/rest.Dockerfile" "$rest_stage/Dockerfile"
cp client/rest/src/catapult-sdk/model/{ModelSchemaBuilder,status}.js \
   client/rest/src/catapult-sdk/plugins/accountLink.js sdk/javascript/src/symbol/models.js "$rest_stage/"
docker build --network none -t nftdrive/bnl-catapult-rest-pqc:2.4.3-bnl-pqc-rc.1 "$rest_stage"
```

Check that MongoDB is reachable over the deployment network before starting the broker.
Bootstrap run on Windows may generate a shell script with CRLF; run the Linux manager or generate the shell script with LF. Do not expose the manager/admin API to the public internet.

## RC1 local verification

- Both release candidate tags only, without REST source bind mounts: created a new genesis,
  started the native server/broker and packaged REST, and confirmed 30 SDK transactions
  covering all 26 transaction types, plus two expected restriction rejections.
- The iVRF reservation confirmed at height 11, with its reserved value and planned height
  65541 read back through packaged REST and the new Explorer SDK. This does not claim
  activation at that future height or end-to-end browser UI coverage.
- The separately built Launcher starts on an isolated container without a Docker socket
  and returns its status API. Its UI responded over loopback inside the container, and
  POST /api/preset wrote the exact candidate server, tools and REST tags to Bootstrap YAML.
  A compatible backend dependency update removed two critical npm audit findings; one
  high and five moderate runtime findings remained in the isolated dependency audit.
  The full generate/start workflow through the Launcher UI remains a separate check.

## Publication order

Record the exact native source commit, check that publication is authorized, and verify new tags do not already exist. Push only the verified node/REST pair. Publish the Launcher branch after those tags resolve. Publish the Explorer SDK first, then pin an immutable SDK commit in Explorer's package and lock file before distributing its build. The local override is for testing only.

Registry/GitHub credentials, seed material, test account files, and chain databases are not part of this release directory.
