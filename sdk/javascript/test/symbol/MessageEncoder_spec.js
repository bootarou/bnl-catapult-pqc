import { PrivateKey } from '../../src/CryptoTypes.js';
import { concatArrays } from '../../src/impl/CipherHelpers.js';
import { KeyPair } from '../../src/symbol/KeyPair.js';
import MessageEncoder from '../../src/symbol/MessageEncoder.js';
import { runMessageEncoderDecodeFailureTests } from '../test/messageEncoderTests.js';
import { sha256 } from '@noble/hashes/sha2.js';
import { expect } from 'chai';

describe('MessageEncoder (Symbol)', () => {
	const malformEncoded = encoded => {
		encoded[encoded.length - 1] ^= 0xFF;
	};

	const createEncoder = () => new MessageEncoder(new KeyPair(PrivateKey.random()));
	const plaintext = new TextEncoder().encode('hello world');

	const runRecipientTests = (encodeName, decodeName) => {
		it('only the recipient can decode the encoded message', () => {
			const sender = createEncoder();
			const recipient = createEncoder();
			const encoded = sender[encodeName](recipient.mlKemPublicKey, plaintext);

			expect(recipient[decodeName](sender.publicKey, encoded)).to.deep.equal({ isDecoded: true, message: plaintext });
			expect(sender[decodeName](recipient.publicKey, encoded)).to.deep.equal({ isDecoded: false, message: encoded });
		});

		it('does not decode an authenticated message after corruption', () => {
			const sender = createEncoder();
			const recipient = createEncoder();
			const encoded = sender[encodeName](recipient.mlKemPublicKey, plaintext);
			malformEncoded(encoded);

			expect(recipient[decodeName](sender.publicKey, encoded)).to.deep.equal({ isDecoded: false, message: encoded });
		});
	};

	describe('recommended', () => {
		runRecipientTests('encode', 'tryDecode');

		it('accepts an authenticated empty message', () => {
			const sender = createEncoder();
			const recipient = createEncoder();
			const message = new Uint8Array();
			const encoded = sender.encode(recipient.mlKemPublicKey, message);

			expect(recipient.tryDecode(sender.publicKey, encoded)).to.deep.equal({ isDecoded: true, message });
		});

		it('returns truncated ML-KEM and AES-GCM frames unchanged', () => {
			const sender = createEncoder();
			const recipient = createEncoder();
			const normal = sender.encode(recipient.mlKemPublicKey, new Uint8Array());
			const delegate = sender.encodePersistentHarvestingDelegation(
				recipient.mlKemPublicKey, new KeyPair(PrivateKey.random()), new KeyPair(PrivateKey.random())
			);

			for (const message of [normal.subarray(0, 1), normal.subarray(0, normal.length - 1), delegate.subarray(0, 8), delegate.subarray(0, 1100)])
				expect(recipient.tryDecode(sender.publicKey, message)).to.deep.equal({ isDecoded: false, message });
		});

		it('decode falls back to input when message has unknown type', () => {
			// Arrange:
			const encoder = new MessageEncoder(new KeyPair(PrivateKey.random()));
			const invalidEncoded = Uint8Array.from(Buffer.from('024A4A4A', 'hex'));

			// Act:
			const result = encoder.tryDecode(encoder.publicKey, invalidEncoded);

			// Assert:
			expect(result.isDecoded).to.equal(false);
			expect(result.message).to.deep.equal(invalidEncoded);
		});
	});

	describe('delegation', () => {
		it('derives the same ML-KEM public key as deployed nodes', () => {
			const encoder = new MessageEncoder(new KeyPair(new PrivateKey(new Uint8Array(32))));
			// SHA-256 of the OpenSSL ML-KEM-768 public key for this fixed input.
			const digest = Buffer.from(sha256(encoder.mlKemPublicKey)).toString('hex');
			expect(digest).to.equal('1e6adb9f8faf0c52d18d26db7484e9b12ebfb9b1d23b08ffcadc67d695ae2310');
		});

		runMessageEncoderDecodeFailureTests({
			KeyPair,
			MessageEncoder,
			encodeAccessor: encoder => () => {
				// simulate a delegation message where node and ephemeral key pairs are used
				// for these tests to work properly, the encoder key pair is used as the node key pair
				const remoteKeyPair = new KeyPair(new PrivateKey('11223344556677889900AABBCCDDEEFF11223344556677889900AABBCCDDEEFF'));
				const vrfKeyPair = new KeyPair(new PrivateKey('11223344556677889900AABBCCDDEEFF11223344556677889900AABBCCDDEEFF'));
				return encoder.encodePersistentHarvestingDelegation(encoder.mlKemPublicKey, remoteKeyPair, vrfKeyPair);
			},
			malformEncoded
		});

		// note: there's no sender decode test for persistent harvesting delegation, cause sender does not have ephemeral key pair

		it('recipient can decode encoded persistent harvesting delegation', () => {
			// Arrange:
			const keyPair = new KeyPair(PrivateKey.random());
			const nodeKeyPair = new KeyPair(PrivateKey.random());
			const remoteKeyPair = new KeyPair(new PrivateKey('11223344556677889900AABBCCDDEEFF11223344556677889900AABBCCDDEEFF'));
			const vrfKeyPair = new KeyPair(new PrivateKey('11223344556677889900AABBCCDDEEFF11223344556677889900AABBCCDDEEFF'));
			const encoder = new MessageEncoder(keyPair);
			const encoded = encoder.encodePersistentHarvestingDelegation(new MessageEncoder(nodeKeyPair).mlKemPublicKey, remoteKeyPair, vrfKeyPair);

			// Act:
			const decoder = new MessageEncoder(nodeKeyPair);
			const result = decoder.tryDecode(keyPair.publicKey, encoded);

			// Assert:
			expect(result.isDecoded).to.equal(true);
			expect(result.message).to.deep.equal(concatArrays(remoteKeyPair.privateKey.bytes, vrfKeyPair.privateKey.bytes));
		});

		it('recipient can decode a delegation with both iVRF secrets', () => {
			const sender = new MessageEncoder(new KeyPair(PrivateKey.random()));
			const recipient = new MessageEncoder(new KeyPair(PrivateKey.random()));
			const keys = Array.from({ length: 3 }, () => new KeyPair(PrivateKey.random()));
			const encoded = sender.encodePersistentHarvestingDelegation(recipient.mlKemPublicKey, ...keys);
			const decoded = recipient.tryDecode(sender.publicKey, encoded);

			expect(decoded.isDecoded).to.equal(true);
			expect(decoded.message).to.deep.equal(concatArrays(...keys.map(keyPair => keyPair.privateKey.bytes)));
		});

		it('decode falls back to input when the ML-KEM ciphertext is modified', () => {
			// Arrange: create valid persistent harvesting delegation request
			const keyPair = new KeyPair(PrivateKey.random());
			const nodeKeyPair = new KeyPair(PrivateKey.random());
			const remoteKeyPair = new KeyPair(PrivateKey.random());
			const vrfKeyPair = new KeyPair(PrivateKey.random());
			const encoder = new MessageEncoder(keyPair);
			const encoded = encoder.encodePersistentHarvestingDelegation(new MessageEncoder(nodeKeyPair).mlKemPublicKey, remoteKeyPair, vrfKeyPair);

			// Corrupt the beginning of the encapsulated ciphertext.
			for (let i = 8; i < 8 + 32; ++i)
				encoded[i] = 0;

			// Act:
			const decoder = new MessageEncoder(nodeKeyPair);
			const result = decoder.tryDecode(keyPair.publicKey, encoded);

			// Assert:
			expect(result.isDecoded).to.equal(false);
			expect(result.message).to.deep.equal(encoded);
		});
	});

	describe('deprecated', () => {
		runRecipientTests('encodeDeprecated', 'tryDecodeDeprecated');

		it('falls back to decode on failure', () => {
			// Arrange: encode using non-deprecated function
			const sender = createEncoder();
			const recipient = createEncoder();
			const encoded = sender.encode(recipient.mlKemPublicKey, plaintext);

			// Act: decode using deprecated function
			const result = recipient.tryDecodeDeprecated(sender.publicKey, encoded);

			// Assert: decode was successful
			expect(result.isDecoded).to.equal(true);
			expect(result.message).to.deep.equal(new TextEncoder().encode('hello world'));
		});
	});
});
