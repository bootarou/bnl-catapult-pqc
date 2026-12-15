import { PrivateKey, PublicKey, Signature } from '../../src/CryptoTypes.js';
import { KeyPair, Verifier } from '../../src/symbol/KeyPair.js';
import { expect } from 'chai';
import { createHash } from 'node:crypto';

describe('ML-DSA-44 KeyPair (Symbol)', () => {
	const seed = new PrivateKey(Uint8Array.from({ length: 32 }, (_, index) => index));

	it('matches the OpenSSL public key for the same 32-byte seed', () => {
		const keyPair = new KeyPair(seed);
		expect(keyPair.publicKey.bytes.length).to.equal(1312);
		expect(keyPair.privateKey).to.deep.equal(seed);
		expect(createHash('sha256').update(keyPair.publicKey.bytes).digest('hex'))
			.to.equal('9f107644c1084526af3bc8098680b05499a2325a644e388fb4f970e058d19d46');
	});

	it('verifies signatures from the same seed and rejects changed data, changed signatures and other keys', () => {
		const keyPair = new KeyPair(seed);
		const verifier = new Verifier(new KeyPair(seed).publicKey);
		const message = new TextEncoder().encode('BNL ML-DSA-44');
		const signature = keyPair.sign(message);

		expect(signature.bytes.length).to.equal(2420);
		expect(verifier.verify(message, signature)).to.equal(true);
		expect(verifier.verify(Uint8Array.of(...message, 1), signature)).to.equal(false);
		const altered = signature.bytes.slice();
		altered[0] ^= 1;
		expect(verifier.verify(message, new Signature(altered))).to.equal(false);
		expect(new Verifier(new KeyPair(PrivateKey.random()).publicKey).verify(message, signature)).to.equal(false);
	});

	it('rejects an all-zero verification key', () => {
		expect(() => new Verifier(new PublicKey(new Uint8Array(PublicKey.SIZE)))).to.throw('public key cannot be zero');
	});
});
