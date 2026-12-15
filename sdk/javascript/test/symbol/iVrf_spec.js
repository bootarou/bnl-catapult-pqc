import { accountRegistrationStatus, generationHash, iVrfKeyTree, registrationStatus, verify } from '../../src/symbol/iVrf.js';
import { expect } from 'chai';
import { createHash } from 'node:crypto';

describe('iVRF (Symbol)', () => {
	const seed = new Uint8Array(32).fill(0xA5);
	const tree = new iVrfKeyTree(seed, 5);
	const hash = (...parts) => new Uint8Array(createHash('sha3-256').update(Buffer.concat(parts)).digest());

	it('matches the leaf, path and root computed with Node SHA3', () => {
		const index = 19;
		const indexBytes = Buffer.alloc(8);
		indexBytes.writeBigUInt64LE(BigInt(index));
		const { leaf, path } = tree.prove(index);
		expect(leaf).to.deep.equal(hash(Buffer.from('catapult-ivrf-leaf'), seed, indexBytes));

		const expectedRoot = path.reduce(
			(current, sibling, level) => (index & (1 << level) ? hash(sibling, current) : hash(current, sibling)),
			leaf
		);
		expect(tree.root).to.deep.equal(expectedRoot);
		const alpha = new Uint8Array(32).fill(0x17);
		expect(generationHash({ leaf, path }, alpha)).to.deep.equal(hash(leaf, alpha));
	});

	it('verifies SDK paths and fixed-width paths from the node', () => {
		for (const index of [0, 1, 31]) {
			const proof = tree.prove(index);
			const padded = { ...proof, path: [...proof.path, ...Array.from({ length: 27 }, () => new Uint8Array(32))] };
			expect(verify(tree.root, index, proof, 5)).to.equal(true);
			expect(verify(tree.root, index, padded, 5)).to.equal(true);
			expect(verify(tree.root, index ^ 1, proof, 5)).to.equal(false);
		}
	});

	it('rejects malformed or incomplete proofs without throwing', () => {
		const proof = tree.prove(0);
		expect(verify(tree.root, 0, undefined, 5)).to.equal(false);
		expect(verify(tree.root, 0, { ...proof, path: proof.path.slice(1) }, 5)).to.equal(false);
		expect(verify(tree.root, 0, { ...proof, leaf: new Uint8Array(31) }, 5)).to.equal(false);
		expect(verify(tree.root, 0, { ...proof, path: [undefined, ...proof.path.slice(1)] }, 5)).to.equal(false);
		expect(verify(tree.root, -1, proof, 5)).to.equal(false);
		expect(verify(tree.root, 0.5, proof, 5)).to.equal(false);
		expect(verify(tree.root, 0, proof, 5.5)).to.equal(false);
		expect(() => tree.prove(-1)).to.throw(RangeError);
		expect(() => new iVrfKeyTree(seed, -1)).to.throw(RangeError);
		expect(() => new iVrfKeyTree(new Uint8Array(31), 5)).to.throw(RangeError);
	});

	it('calculates expiry in terms of the next block, not the latest block', () => {
		expect(registrationStatus(30n, 1n, 5, 2n)).to.deep.equal({
			status: 'renewal_due', lastEligibleHeight: 32n, remainingBlocks: 2n
		});
		expect(registrationStatus(32n, 1n, 5, 2n)).to.deep.equal({
			status: 'expired', lastEligibleHeight: 32n, remainingBlocks: 0n
		});
	});

	it('uses the scheduled successor only from the boundary and reflects its removal on reorg', () => {
		const keys = { vrf: { publicKey: 'original' }, vrfActivationHeight: '1' };
		const withReservation = { ...keys, nextVrf: { publicKey: 'successor' }, nextVrfActivationHeight: '33' };
		expect(accountRegistrationStatus(31n, withReservation, 5, 2n)).to.include({ status: 'renewal_due', needsRenewal: false });
		expect(accountRegistrationStatus(32n, withReservation, 5, 2n).active.publicKey).to.equal('successor');
		expect(accountRegistrationStatus(32n, keys, 5, 2n)).to.include({ status: 'expired', needsRenewal: true });
	});
});
