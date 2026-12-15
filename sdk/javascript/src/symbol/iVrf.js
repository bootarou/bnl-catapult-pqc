import { sha3_256 } from '@noble/hashes/sha3.js';
import { concatBytes, utf8ToBytes } from '@noble/hashes/utils.js';

/**
 * Post-quantum, hash-based indexed VRF (iVRF) for the block-generation lottery.
 * @note Mirrors the C++ node (crypto/iVrf). Security rests only on SHA3-256.
 *       A harvester derives a fixed-depth Merkle tree of secret leaves from a 32-byte seed and
 *       registers the root on chain; for a block index it reveals the leaf plus its authentication path.
 */

/**
 * Maximum supported iVRF Merkle tree depth (bounds the fixed on-wire proof size).
 * @type {number}
 */
export const IVRF_MAX_TREE_DEPTH = 32;

/**
 * Number of leaves (block indices) covered by a single registration at a given depth.
 * @param {number} depth Tree depth.
 * @returns {bigint} Leaf count.
 */
export const iVrfLeafCount = depth => 1n << BigInt(depth);

const isValidDepth = depth => Number.isInteger(depth) && 1 <= depth && depth <= IVRF_MAX_TREE_DEPTH;
const isValidIndex = (index, depth) => Number.isSafeInteger(index) && 0 <= index && BigInt(index) < iVrfLeafCount(depth);
const isHash = bytes => bytes instanceof Uint8Array && 32 === bytes.length;

/**
 * Calculates the current registration's height window and renewal status.
 * @param {bigint} chainHeight Height of the latest accepted block.
 * @param {bigint|null} activationHeight Height at which the registration becomes active, or null for no registration.
 * @param {number} depth Network iVRF tree depth.
 * @param {bigint} warningThreshold Number of remaining eligible blocks at which to warn.
 * @returns {{status: string, lastEligibleHeight: bigint|null, remainingBlocks: bigint}} Registration status.
 */
export const registrationStatus = (chainHeight, activationHeight, depth, warningThreshold) => {
	const heights = null === activationHeight ? [chainHeight, warningThreshold] : [chainHeight, activationHeight, warningThreshold];
	if (heights.some(height => 'bigint' !== typeof height || 0n > height))
		throw new RangeError('iVRF heights and warning threshold must be nonnegative bigints');

	if (!isValidDepth(depth))
		throw new RangeError(`iVRF tree depth ${depth} out of range`);

	if (null === activationHeight)
		return { status: 'unregistered', lastEligibleHeight: null, remainingBlocks: 0n };

	const leafCount = iVrfLeafCount(depth);
	const lastEligibleHeight = activationHeight + leafCount - 1n;
	const nextHeight = chainHeight + 1n;
	if (nextHeight < activationHeight)
		return { status: 'pending', lastEligibleHeight, remainingBlocks: leafCount };

	if (nextHeight > lastEligibleHeight)
		return { status: 'expired', lastEligibleHeight, remainingBlocks: 0n };

	const remainingBlocks = lastEligibleHeight - chainHeight;
	const status = remainingBlocks <= warningThreshold ? 'renewal_due' : 'active';
	return { status, lastEligibleHeight, remainingBlocks };
};

/**
 * Reads iVRF renewal status from the REST account supplemental public keys.
 * @param {bigint} chainHeight Latest accepted block height.
 * @param {object} supplementalPublicKeys Supplemental public keys from REST.
 * @param {number} depth Network iVRF tree depth.
 * @param {bigint} warningThreshold Number of remaining eligible blocks at which to warn.
 * @returns {object} Current registration status and the scheduled successor, if any.
 */
export const accountRegistrationStatus = (chainHeight, supplementalPublicKeys, depth, warningThreshold) => {
	const { vrf, vrfActivationHeight, nextVrf, nextVrfActivationHeight } = supplementalPublicKeys;
	const next = nextVrf ? { publicKey: nextVrf.publicKey, activationHeight: BigInt(nextVrfActivationHeight) } : null;
	const successorIsActive = next && chainHeight >= next.activationHeight - 1n;
	const scheduled = successorIsActive ? null : next;
	const current = vrf ? { publicKey: vrf.publicKey, activationHeight: null == vrfActivationHeight ? null : BigInt(vrfActivationHeight) } : null;
	const active = successorIsActive ? next : current;
	if (active && null === active.activationHeight)
		return { status: 'unknown', lastEligibleHeight: null, remainingBlocks: null, active, scheduled, needsRenewal: null };

	const state = registrationStatus(chainHeight, active?.activationHeight ?? null, depth, warningThreshold);
	return { ...state, active, scheduled, needsRenewal: !scheduled && ['renewal_due', 'expired'].includes(state.status) };
};

const LEAF_LABEL = utf8ToBytes('catapult-ivrf-leaf');

const indexToLe64 = index => {
	const buffer = new Uint8Array(8);
	new DataView(buffer.buffer).setBigUint64(0, BigInt(index), true);
	return buffer;
};

/**
 * Computes the iVRF leaf for an index derived from a seed.
 * @param {Uint8Array} seed 32-byte iVRF seed.
 * @param {number|bigint} index Leaf index.
 * @returns {Uint8Array} 32-byte leaf.
 */
export const computeLeaf = (seed, index) => sha3_256(concatBytes(LEAF_LABEL, seed, indexToLe64(index)));

const hashPair = (left, right) => sha3_256(concatBytes(left, right));

/**
 * In-memory iVRF Merkle tree built from a seed; provides the root and per-index proofs.
 */
export class iVrfKeyTree {
	/**
	 * Builds a tree of the specified depth from a seed.
	 * @param {Uint8Array} seed 32-byte iVRF seed.
	 * @param {number} depth Tree depth (1..IVRF_MAX_TREE_DEPTH).
	 */
	constructor(seed, depth) {
		if (!isValidDepth(depth))
			throw new RangeError(`iVrf tree depth ${depth} out of range`);

		if (!isHash(seed))
			throw new RangeError('iVRF seed must contain 32 bytes');

		const leafCount = Number(iVrfLeafCount(depth));
		const levels = [];

		const leaves = new Array(leafCount);
		for (let i = 0; i < leafCount; ++i)
			leaves[i] = computeLeaf(seed, i);
		levels.push(leaves);

		for (let level = 0; level < depth; ++level) {
			const lower = levels[level];
			const upper = new Array(lower.length / 2);
			for (let i = 0; i < lower.length; i += 2)
				upper[i / 2] = hashPair(lower[i], lower[i + 1]);
			levels.push(upper);
		}

		/**
		 * @private
		 */
		this._depth = depth;

		/**
		 * @private
		 */
		this._levels = levels;
	}

	/**
	 * Gets the tree depth.
	 * @returns {number} Tree depth.
	 */
	get depth() {
		return this._depth;
	}

	/**
	 * Gets the tree root (the registrable public value).
	 * @returns {Uint8Array} 32-byte root.
	 */
	get root() {
		return this._levels[this._depth][0];
	}

	/**
	 * Generates a proof for an index.
	 * @param {number} index Leaf index (must be less than 2^depth).
	 * @returns {{ leaf: Uint8Array, path: Array<Uint8Array> }} Proof (path has depth entries).
	 */
	prove(index) {
		if (!isValidIndex(index, this._depth))
			throw new RangeError(`iVrf index ${index} out of range`);

		const path = new Array(this._depth);
		let nodeIndex = index;
		for (let level = 0; level < this._depth; ++level) {
			path[level] = this._levels[level][nodeIndex ^ 1];
			nodeIndex >>>= 1;
		}

		return { leaf: this._levels[0][index], path };
	}
}

/**
 * Recomputes the Merkle root implied by a proof for an index and compares it to a root.
 * @param {Uint8Array} root 32-byte registered root.
 * @param {number} index Leaf index.
 * @param {{ leaf: Uint8Array, path: Array<Uint8Array> }} proof Proof.
 * @param {number} depth Tree depth used for the registration.
 * @returns {boolean} true if the proof is valid for the root.
 */
export const verify = (root, index, proof, depth) => {
	if (!isValidDepth(depth) || !isValidIndex(index, depth) || !isHash(root) || !isHash(proof?.leaf) || !Array.isArray(proof.path)
		|| (proof.path.length !== depth && proof.path.length !== IVRF_MAX_TREE_DEPTH))
		return false;

	// The SDK produces a compact path; nodes serialize a fixed-width path. Verify only the configured path.
	for (let level = 0; level < depth; ++level) {
		if (!isHash(proof.path[level]))
			return false;
	}

	let current = proof.leaf;
	let nodeIndex = index;
	for (let level = 0; level < depth; ++level) {
		current = 0 === (nodeIndex & 1)
			? hashPair(current, proof.path[level])
			: hashPair(proof.path[level], current);
		nodeIndex >>>= 1;
	}

	return Buffer.from(current).equals(Buffer.from(root));
};

/**
 * Computes the iVRF output (block generation hash) binding a proof's leaf to input alpha.
 * @param {{ leaf: Uint8Array, path: Array<Uint8Array> }} proof Proof.
 * @param {Uint8Array} alpha Input (parent generation hash).
 * @returns {Uint8Array} 32-byte generation hash.
 */
export const generationHash = (proof, alpha) => sha3_256(concatBytes(proof.leaf, alpha));
