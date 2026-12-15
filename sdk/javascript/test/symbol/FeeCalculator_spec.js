import { calculateTransactionFee } from '../../src/symbol/FeeCalculator.js';
import { Network } from '../../src/symbol/Network.js';
import TransactionFactory from '../../src/symbol/TransactionFactory.js';
import { expect } from 'chai';

describe('FeeCalculator', () => {
	describe('calculateTransactionFee', () => {
		it('can calculate fee for transaction without cosignatures', () => {
			// Arrange:
			const factory = new TransactionFactory(Network.TESTNET);
			const transaction = factory.create({
				type: 'transfer_transaction_v1'
			});

			// Act + Assert: a PQC transfer without mosaics or message is 3796 bytes.
			expect(calculateTransactionFee(transaction, 100)).to.equal(3796n * 100n);
			expect(calculateTransactionFee(transaction, 150)).to.equal(3796n * 150n);
			expect(calculateTransactionFee(transaction, 200)).to.equal(3796n * 200n);
		});

		it('can calculate fee for transaction with cosignatures', () => {
			// Arrange:
			const factory = new TransactionFactory(Network.TESTNET);
			const transaction = factory.create({
				type: 'transfer_transaction_v1'
			});

			// Act + Assert: each 3740-byte PQC cosignature is subject to the fee multiplier.
			expect(calculateTransactionFee(transaction, 100, 3)).to.equal((3796n + 3n * 3740n) * 100n);
			expect(calculateTransactionFee(transaction, 150, 4)).to.equal((3796n + 4n * 3740n) * 150n);
			expect(calculateTransactionFee(transaction, 200, 5)).to.equal((3796n + 5n * 3740n) * 200n);
		});
	});
});
