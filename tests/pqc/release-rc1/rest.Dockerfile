FROM nftdrive/bnl-catapult-rest-pqc@sha256:570ee2e29bc3b3747c4749cce46f3db6e1aaf99696c3a51765a21deca3c447d6
LABEL org.opencontainers.image.source="https://github.com/bootarou/bnl-catapult-pqc" org.opencontainers.image.version="2.4.3-bnl-pqc-rc.1"
COPY ModelSchemaBuilder.js /app/src/catapult-sdk/model/ModelSchemaBuilder.js
COPY status.js /app/src/catapult-sdk/model/status.js
COPY accountLink.js /app/src/catapult-sdk/plugins/accountLink.js
COPY models.js /sdk/src/symbol/models.js
RUN node --check /app/src/catapult-sdk/model/ModelSchemaBuilder.js && node --check /app/src/catapult-sdk/model/status.js && node --check /app/src/catapult-sdk/plugins/accountLink.js && node --check /sdk/src/symbol/models.js
