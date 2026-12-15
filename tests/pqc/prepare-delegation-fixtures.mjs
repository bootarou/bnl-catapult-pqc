import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { PrivateKey } from '../../sdk/javascript/src/CryptoTypes.js';
import { KeyPair } from '../../sdk/javascript/src/symbol/KeyPair.js';
import MessageEncoder from '../../sdk/javascript/src/symbol/MessageEncoder.js';

const key = value => new KeyPair(new PrivateKey(new Uint8Array(32).fill(value)));
const node = new MessageEncoder(key(1));
if (!process.argv[2])
	throw new Error('Pass a directory for the synthetic fixtures');
const out = resolve(process.argv[2]);
mkdirSync(out, { recursive: true });
for (const [name, keys] of [
	['base', [key(2), key(3)]],
	['first', [key(2), key(3), key(4)]],
	['second', [key(2), key(4), key(5)]]
]) {
	const payload = node.encodePersistentHarvestingDelegation(node.mlKemPublicKey, ...keys);
	writeFileSync(join(out, name + '.bin'), payload.subarray(8), { flag: 'wx' });
}
