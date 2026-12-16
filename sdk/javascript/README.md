# BNL Post-Quantum Catapult JavaScript SDK (RC1)

BNL PQCテストチェーン向けのJavaScript SDKです。通常のSymbol/NEMとは互換性がありません。トランザクション署名にはML-DSA-44、メッセージ暗号化にはML-KEM-768、ハーベスティングの鍵登録にはiVRFを使用します。

Experimental JavaScript SDK for BNL Post-Quantum Catapult RC1 test chains. It does not work with public Symbol or NEM networks. The `symbol-sdk/nem` export remains upstream and is not PQC-enabled.

## RC1をアプリに導入 / Install in an app

**Node.js 24を推奨。** RC1の検証に使ったソースを固定して、ローカルでパッケージ化します。下の `npm pack` は公開を行いません。`npm install symbol-sdk` だけでは、npmレジストリから通常のSymbol版が入ります。

Use Node.js 24. Pin the exact RC1-tested source and pack it locally. A plain `npm install symbol-sdk` fetches the upstream package, not this fork.

```sh
git clone --branch release/pqc-rc1-source --single-branch https://github.com/bootarou/bnl-catapult-pqc.git
cd bnl-catapult-pqc
git checkout --detach 8f4fcefa29ad6b0f2eb8120dfec7403d8443d89a
cd sdk/javascript
npm pack --ignore-scripts
```

アプリのディレクトリから、生成したファイルを指定してインストールします / From your application directory, install the generated tarball:

```sh
npm install /path/to/bnl-catapult-pqc/sdk/javascript/symbol-sdk-3.3.2.tgz
```

パッケージ名は `symbol-sdk`、モジュール形式はESMです。通常のSymbol SDKを使うプロジェクトとは分けてください。[単体のv3リポジトリ](https://github.com/bootarou/pqc-catapult-sdk-v3)もありますが、RC1の検証を再現する場合は上記コミットを使用してください。

## ローカル接続と署名を確認 / Check connection and signing

[RC1 Launcher](https://github.com/bootarou/blockchain-network-launcher/tree/release/pqc-test-rc1)で新規テストチェーンを起動します。以下をアプリ内の `check-pqc.mjs` に保存して `node check-pqc.mjs` で実行してください。RESTからチェーン情報を読み、一時鍵でトランザクションに署名・検証します。**送信はしません。**

Start a fresh RC1 test chain first. Save the example as `check-pqc.mjs` and run it with Node. It reads the local chain settings and signs and verifies a transaction with an ephemeral account. It does not announce the transaction.

```js
import assert from 'node:assert/strict';
import { Hash256, PrivateKey } from 'symbol-sdk';
import { Network, SymbolFacade, SymbolTransactionFactory } from 'symbol-sdk/symbol';

const rest = process.env.BNL_REST_URL ?? 'http://127.0.0.1:3000';
async function get(path) {
  const response = await fetch(new URL(path, rest), { signal: AbortSignal.timeout(5_000) });
  assert(response.ok, `${path}: HTTP ${response.status}`);
  return response.json();
}

const [node, properties] = await Promise.all([get('/node/info'), get('/network/properties')]);
const epochSeconds = Number.parseInt(String(properties.network.epochAdjustment).replaceAll("'", ''), 10);
assert(Number.isSafeInteger(epochSeconds) && epochSeconds > 0, 'Invalid network epoch');
assert(Number.isInteger(node.networkIdentifier), 'Invalid network identifier');
const network = new Network(
  'bnl-pqc-rc1',
  node.networkIdentifier,
  new Date(epochSeconds * 1_000),
  new Hash256(properties.network.generationHashSeed),
);
const facade = new SymbolFacade(network);
const signer = facade.createAccount(PrivateKey.random());
const tx = facade.createTransactionFromTypedDescriptor({
  toMap: () => ({ type: 'transfer_transaction_v1', recipientAddress: signer.address, mosaics: [] }),
}, signer.publicKey, 100, 300);
SymbolTransactionFactory.attachSignature(tx, signer.signTransaction(tx));
assert.equal(signer.publicKey.bytes.length, 1312);
assert.equal(tx.signature.bytes.length, 2420);
assert(facade.verifyTransaction(tx, tx.signature));
console.log('RC1 signature verified:', facade.hashTransaction(tx).toString());
```

実際に送信する場合は、**同じテストチェーンで残高のあるアカウント**で署名し、`SymbolTransactionFactory.toJson(tx)` をRESTの `PUT /transactions` にJSONとして送ります。HTTP `202` は受付のみです。確定は `GET /transactions/confirmed/{hash}` で確認します。

## 検証 / Validation

SDKのPQC回帰テストを実行する場合は `sdk/javascript` で `npm ci --ignore-scripts`、`npm run test:pqc` を実行します。RC1の[通し試験](https://github.com/bootarou/blockchain-network-launcher/actions/runs/49707271338)では、SDKで署名したiVRF予約トランザクションが新規チェーンで確定し、Explorerに表示されることを確認しました。
