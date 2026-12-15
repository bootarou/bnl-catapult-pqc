import { PrivateKey } from '../../src/CryptoTypes.js';
import { SymbolFacade } from '../../src/facade/SymbolFacade.js';
import { MlKemCiphertextSize, MlKemPublicKeySize } from '../../src/symbol/SharedKey.js';
import { expect } from 'chai';

describe('ML-KEM-768 shared key (Symbol)', () => {
	const recipient = new PrivateKey(Uint8Array.from({ length: 32 }, () => 1));

	it('encapsulates a fresh key that only the intended recipient can derive', () => {
		const publicKey = SymbolFacade.deriveMlKemPublicKey(recipient);
		const { cipherText, sharedKey } = SymbolFacade.encapsulateSharedKey(publicKey);
		expect(publicKey.length).to.equal(MlKemPublicKeySize);
		expect(cipherText.length).to.equal(MlKemCiphertextSize);
		expect(SymbolFacade.decapsulateSharedKey(recipient, cipherText)).to.deep.equal(sharedKey);

		const other = new PrivateKey(new Uint8Array(32).fill(2));
		expect(SymbolFacade.decapsulateSharedKey(other, cipherText)).not.to.deep.equal(sharedKey);
		const newer = SymbolFacade.encapsulateSharedKey(publicKey);
		expect(newer.sharedKey).not.to.deep.equal(sharedKey);
		expect(SymbolFacade.decapsulateSharedKey(recipient, newer.cipherText)).to.deep.equal(newer.sharedKey);
	});

	it('does not recover the same key from modified ciphertext', () => {
		const { cipherText, sharedKey } = SymbolFacade.encapsulateSharedKey(SymbolFacade.deriveMlKemPublicKey(recipient));
		const altered = cipherText.slice();
		altered[0] ^= 1;
		expect(SymbolFacade.decapsulateSharedKey(recipient, altered)).not.to.deep.equal(sharedKey);
	});
});
