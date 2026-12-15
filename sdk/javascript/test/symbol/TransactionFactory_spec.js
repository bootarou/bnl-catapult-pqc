import { Hash256, PrivateKey, PublicKey } from '../../src/CryptoTypes.js';
import { SymbolFacade } from '../../src/facade/SymbolFacade.js';
import { KeyPair } from '../../src/symbol/KeyPair.js';
import MessageEncoder from '../../src/symbol/MessageEncoder.js';
import { Address, Network } from '../../src/symbol/Network.js';
import TransactionFactory from '../../src/symbol/TransactionFactory.js';
import { generateMosaicId, generateNamespaceId } from '../../src/symbol/idGenerator.js';
import { iVrfKeyTree } from '../../src/symbol/iVrf.js';
import * as sc from '../../src/symbol/models.js';
import { VrfKeyLinkTransactionV1Descriptor } from '../../src/symbol/models_ts.js';
import { uint8ToHex } from '../../src/utils/converter.js';
import { runBasicTransactionFactoryTests } from '../test/basicTransactionFactoryTests.js';
import { expect } from 'chai';
import crypto from 'crypto';
import { readFileSync } from 'node:fs';

describe('transaction factory (Symbol)', () => {
	const TEST_SIGNER_PUBLIC_KEY = new PublicKey(crypto.randomBytes(PublicKey.SIZE));

	const assertTransfer = transaction => {
		expect(transaction.type).to.equal(sc.TransactionType.TRANSFER);
		expect(transaction.version).to.equal(1);
		expect(transaction.network).to.deep.equal(sc.NetworkType.TESTNET);
	};

	// region constants + rules

	it('has correct static accessor', () => {
		// Arrange:
		const factory = new TransactionFactory(Network.TESTNET);

		// Assert:
		expect(TransactionFactory).to.deep.equal(factory.static);
	});

	it('has rules with expected hints', () => {
		// Act:
		const factory = new TransactionFactory(Network.TESTNET);

		// Assert:
		const expectedRuleNames = new Set([
			'Amount', 'BlockDuration', 'BlockFeeMultiplier', 'Difficulty', 'FinalizationEpoch', 'FinalizationPoint', 'Height', 'Importance',
			'ImportanceHeight', 'MosaicId', 'MosaicNonce', 'MosaicRestrictionKey', 'NamespaceId', 'Timestamp',
			'UnresolvedMosaicId',

			'MosaicFlags', 'AccountRestrictionFlags',

			'AliasAction', 'LinkAction', 'LockHashAlgorithm',
			'MosaicRestrictionType', 'MosaicSupplyChangeAction',
			'NamespaceRegistrationType', 'NetworkType', 'TransactionType',

			'struct:UnresolvedMosaic',

			'UnresolvedAddress', 'Address', 'Hash256', 'PublicKey', 'VotingPublicKey', 'VrfPublicKey',

			'array[UnresolvedMosaicId]', 'array[TransactionType]', 'array[UnresolvedAddress]', 'array[UnresolvedMosaic]'
		]);
		const ruleNames = new Set(factory.ruleNames);
		expect(ruleNames).to.deep.equal(expectedRuleNames);
	});

	// endregion

	it('serializes iVRF roots in standalone and embedded key links', () => {
		const factory = new TransactionFactory(Network.TESTNET);
		const root = new Uint8Array(sc.VrfPublicKey.SIZE).fill(7);
		const descriptor = {
			type: 'vrf_key_link_transaction_v1',
			signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
			linkAction: 'link'
		};
		const standalone = factory.create({ ...descriptor, linkedPublicKey: root });
		const embedded = factory.createEmbedded({ ...descriptor, linkedPublicKey: uint8ToHex(root) });

		expect(sc.VrfKeyLinkTransactionV1.deserialize(standalone.serialize()).linkedPublicKey.bytes).to.deep.equal(root);
		expect(sc.EmbeddedVrfKeyLinkTransactionV1.deserialize(embedded.serialize()).linkedPublicKey.bytes).to.deep.equal(root);
		expect(() => factory.create({ ...descriptor, linkedPublicKey: TEST_SIGNER_PUBLIC_KEY.bytes })).to.throw(RangeError);
	});

	it('creates and signs an iVRF registration through the public facade', () => {
		const facade = new SymbolFacade('testnet');
		const account = facade.createAccount(new PrivateKey(new Uint8Array(PrivateKey.SIZE).fill(1)));
		const tree = new iVrfKeyTree(new Uint8Array(PrivateKey.SIZE).fill(2), 3);
		const descriptor = new VrfKeyLinkTransactionV1Descriptor(tree.root, sc.LinkAction.LINK);
		const transaction = facade.createTransactionFromTypedDescriptor(descriptor, account.publicKey, 100, 60);
		const signature = account.signTransaction(transaction);
		TransactionFactory.attachSignature(transaction, signature);
		const decoded = sc.VrfKeyLinkTransactionV1.deserialize(transaction.serialize());

		expect(decoded.linkedPublicKey.bytes).to.deep.equal(tree.root);
		expect(facade.verifyTransaction(decoded, signature)).to.equal(true);
	});

	it('serializes ML-DSA voting keys in standalone and embedded key links', () => {
		const factory = new TransactionFactory(Network.TESTNET);
		const linkedPublicKey = new PublicKey(new Uint8Array(1312).fill(7));
		const descriptor = {
			type: 'voting_key_link_transaction_v1',
			signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
			linkedPublicKey,
			startEpoch: 2,
			endEpoch: 361,
			linkAction: 'link'
		};
		const standalone = factory.create(descriptor);
		const embedded = factory.createEmbedded(descriptor);
		const decoded = sc.VotingKeyLinkTransactionV1.deserialize(standalone.serialize());
		const decodedEmbedded = sc.EmbeddedVotingKeyLinkTransactionV1.deserialize(embedded.serialize());

		for (const transaction of [decoded, decodedEmbedded]) {
			expect(transaction.linkedPublicKey.bytes).to.deep.equal(linkedPublicKey.bytes);
			expect(transaction.startEpoch.value).to.equal(2);
			expect(transaction.endEpoch.value).to.equal(361);
			expect(transaction.linkAction).to.equal(sc.LinkAction.LINK);
		}
	});

	it('fits a 1024-byte encrypted transfer message in the bundled network configuration', () => {
		const config = readFileSync(new URL('../../../../client/catapult/resources/config-network.properties', import.meta.url), 'utf8');
		const maxMessageSize = Number(/^maxMessageSize\s*=\s*(\d+)/m.exec(config)[1]);
		const sender = new MessageEncoder(new KeyPair(new PrivateKey(new Uint8Array(PrivateKey.SIZE).fill(1))));
		const recipient = new MessageEncoder(new KeyPair(new PrivateKey(new Uint8Array(PrivateKey.SIZE).fill(2))));
		const plaintext = new Uint8Array(1024).fill(3);
		const message = sender.encode(recipient.mlKemPublicKey, plaintext);
		const transaction = new TransactionFactory(Network.TESTNET).create({ type: 'transfer_transaction_v1', message });
		const decoded = sc.TransferTransactionV1.deserialize(transaction.serialize());

		expect(decoded.message.length).to.be.at.most(maxMessageSize);
		expect(recipient.tryDecode(sender.publicKey, decoded.message)).to.deep.equal({ isDecoded: true, message: plaintext });
	});

	// region lookupTransactionName

	describe('lookupTransactionName', () => {
		it('can lookup known transaction', () => {
			expect(TransactionFactory.lookupTransactionName(sc.TransactionType.TRANSFER, 1)).to.equal('transfer_transaction_v1');
			expect(TransactionFactory.lookupTransactionName(sc.TransactionType.TRANSFER, 2)).to.equal('transfer_transaction_v2');
			expect(TransactionFactory.lookupTransactionName(sc.TransactionType.HASH_LOCK, 1)).to.equal('hash_lock_transaction_v1');
		});

		it('cannot lookup unknown transaction', () => {
			expect(() => TransactionFactory.lookupTransactionName(new sc.TransactionType(123), 1)).to.throw('invalid enum value 123');
		});
	});

	// endregion

	const runSymbolTransactionFactoryTests = testDescriptor => {
		// region create

		it('can create known transaction with multiple overrides', () => {
			// Arrange:
			const typeRuleOverrides = new Map();
			typeRuleOverrides.set(Hash256, x => `${x} a hash`);
			typeRuleOverrides.set(sc.BlockDuration, () => 654321);
			typeRuleOverrides.set(PublicKey, x => `${x} PUBLICKEY`);
			const factory = testDescriptor.createFactory(typeRuleOverrides);

			// Act:
			const transaction = testDescriptor.createTransaction(factory)({
				type: 'hash_lock_transaction_v1',
				signerPublicKey: 'signerName',
				hash: 'not really',
				duration: 'fake duration',
				mosaic: { mosaicId: 0x12345678ABCDEFn, amount: 12345n }
			});

			// Assert:
			expect(transaction.type).to.equal(sc.TransactionType.HASH_LOCK);
			expect(transaction.version).to.equal(1);
			expect(transaction.network).to.deep.equal(sc.NetworkType.TESTNET);

			const stringToBytes = value => new TextEncoder().encode(value);
			expect(transaction.signerPublicKey).to.deep.equal(stringToBytes('signerName PUBLICKEY'));
			expect(transaction.duration).to.equal(654321);
			expect(transaction.hash).to.deep.equal(stringToBytes('not really a hash'));
			expect(transaction.mosaic.mosaicId).to.deep.equal(new sc.UnresolvedMosaicId(0x12345678ABCDEFn));
			expect(transaction.mosaic.amount).to.deep.equal(new sc.Amount(12345n));
		});

		// endregion

		// region address type conversion

		it('can create transaction with address', () => {
			// Arrange: this tests the custom type converter
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)({
				type: 'account_address_restriction_transaction_v1',
				signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
				restrictionAdditions: [
					new Address('AEBAGBAFAYDQQCIKBMGA2DQPCAIREEYUCULBOGA'),
					new Address('DINRYHI6D4QCCIRDEQSSMJZIFEVCWLBNFYXTAMI')
				]
			});

			// Assert:
			const range = (start, end) => new Uint8Array(end - start).map((_, i) => start + i);
			expect(transaction.restrictionAdditions).to.deep.equal([
				new sc.UnresolvedAddress(range(1, 25)), new sc.UnresolvedAddress(range(26, 50))
			]);
		});

		// endregion

		// region sorting

		const createUnorderedDescriptor = () => ({
			type: 'transfer_transaction_v1',
			signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
			mosaics: [
				{
					mosaicId: 15358872602548358953n,
					amount: 1n
				},
				{
					mosaicId: 95442763262823n,
					amount: 100n
				}
			]
		});

		it('can create transaction with out of order array when autosort is enabled', () => {
			// Arrange:
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)(createUnorderedDescriptor());

			// Assert: mosaics were reordered
			expect(transaction.mosaics[0].mosaicId).to.deep.equal(new sc.UnresolvedMosaicId(95442763262823n));
			expect(transaction.mosaics[1].mosaicId).to.deep.equal(new sc.UnresolvedMosaicId(15358872602548358953n));
		});

		it('cannot create transaction with out of order array when autosort is disabled', () => {
			// Arrange:
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)(createUnorderedDescriptor(), false);

			// Assert: mosaics were NOT reordered (serialization will fail)
			expect(transaction.mosaics[0].mosaicId).to.deep.equal(new sc.UnresolvedMosaicId(15358872602548358953n));
			expect(transaction.mosaics[1].mosaicId).to.deep.equal(new sc.UnresolvedMosaicId(95442763262823n));

			expect(() => transaction.serialize()).to.throw(RangeError);
		});

		// endregion

		// region id autogeneration

		it('can autogenerate namespace registration root id', () => {
			// Arrange:
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)({
				type: 'namespace_registration_transaction_v1',
				signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
				registrationType: 'root',
				duration: 123n,
				name: 'roger'
			});

			// Assert:
			const expectedId = generateNamespaceId('roger');
			expect(transaction.id.value).to.equal(expectedId);
		});

		it('can autogenerate namespace registration child id', () => {
			// Arrange:
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)({
				type: 'namespace_registration_transaction_v1',
				signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
				registrationType: 'child',
				parentId: generateNamespaceId('roger'),
				name: 'charlie'
			});

			// Assert:
			const expectedId = generateNamespaceId('charlie', generateNamespaceId('roger'));
			expect(transaction.id.value).to.equal(expectedId);
		});

		it('can autogenerate mosaic definition id', () => {
			// Arrange:
			const factory = testDescriptor.createFactory();

			// Act:
			const transaction = testDescriptor.createTransaction(factory)({
				type: 'mosaic_definition_transaction_v1',
				signerPublicKey: TEST_SIGNER_PUBLIC_KEY,
				nonce: 123
			});

			// Assert:
			const expectedId = generateMosaicId(Network.TESTNET.publicKeyToAddress(new PublicKey(TEST_SIGNER_PUBLIC_KEY)), 123);
			expect(transaction.id.value).to.equal(expectedId);
		});

		// endregion
	};

	describe('transaction', () => {
		const testDescriptor = {
			name: 'Transaction',
			createFactory: typeRuleOverrides => new TransactionFactory(Network.TESTNET, typeRuleOverrides),
			createTransaction: factory => ((descriptor, autosort = true) => factory.create(descriptor, autosort)),
			deserializeTransaction: TransactionFactory.deserialize,
			assertTransaction: assertTransfer,
			assertSignature: (transaction, signature, signedTransactionPayload) => {
				const transactionHex = uint8ToHex(transaction.serialize());
				const expectedJsonString = `{"payload": "${transactionHex}"}`;
				expect(signedTransactionPayload).to.equal(expectedJsonString);
			}
		};
		runBasicTransactionFactoryTests(testDescriptor);
		runSymbolTransactionFactoryTests(testDescriptor);
	});

	describe('embedded transaction', () => {
		const testDescriptor = {
			name: 'EmbeddedTransaction',
			createFactory: typeRuleOverrides => new TransactionFactory(Network.TESTNET, typeRuleOverrides),
			createTransaction: factory => ((descriptor, autosort = true) => factory.createEmbedded(descriptor, autosort)),
			deserializeTransaction: TransactionFactory.deserializeEmbedded,
			assertTransaction: assertTransfer
		};
		runBasicTransactionFactoryTests(testDescriptor, false);
		runSymbolTransactionFactoryTests(testDescriptor);
	});
});
