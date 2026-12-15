/**
*** Copyright (c) 2016-2019, Jaguar0625, gimre, BloodyRookie, Tech Bureau, Corp.
*** Copyright (c) 2020-present, Jaguar0625, gimre, BloodyRookie.
*** All rights reserved.
***
*** This file is part of Catapult.
***
*** Catapult is free software: you can redistribute it and/or modify
*** it under the terms of the GNU Lesser General Public License as published by
*** the Free Software Foundation, either version 3 of the License, or
*** (at your option) any later version.
***
*** Catapult is distributed in the hope that it will be useful,
*** but WITHOUT ANY WARRANTY; without even the implied warranty of
*** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
*** GNU Lesser General Public License for more details.
***
*** You should have received a copy of the GNU Lesser General Public License
*** along with Catapult. If not, see <http://www.gnu.org/licenses/>.
**/

#include "UnlockedFileQueueConsumer.h"
#include "catapult/config/CatapultDataDirectory.h"
#include "catapult/crypto/AesDecrypt.h"
#include "catapult/io/FileQueue.h"
#include "catapult/io/RawFile.h"
#include "catapult/utils/Logging.h"

namespace catapult { namespace harvesting {

	namespace {
		size_t ExpectedSerializedHarvestRequestSize() {
			return 1 + sizeof(Height) + Key::Size + HarvestRequest::EncryptedPayloadSize();
		}
	}

	std::pair<BlockGeneratorAccountDescriptor, bool> TryDecryptBlockGeneratorAccountDescriptor(
			const RawBuffer& publicKeyPrefixedEncryptedPayload,
			const crypto::MlKemKeyPair& encryptionKeyPair,
			uint8_t iVrfTreeDepth) {
		std::vector<uint8_t> decrypted;
		auto isDecryptSuccessful = crypto::TryDecryptMlKemBlockCipher(publicKeyPrefixedEncryptedPayload, encryptionKeyPair, decrypted);
		const auto hasNextKey = HarvestRequest::DecryptedPayloadSize() + crypto::PrivateKey::Size == decrypted.size();
		if (!isDecryptSuccessful || (!hasNextKey && HarvestRequest::DecryptedPayloadSize() != decrypted.size()))
			return std::make_pair(BlockGeneratorAccountDescriptor(), false);

		auto iter = decrypted.begin();
		auto extractPrivateKey = [&iter]() {
			return crypto::PrivateKey::Generate([&iter]() mutable { return *iter++; });
		};

		auto signingKeyPair = crypto::KeyPair::FromPrivate(extractPrivateKey());
		auto vrfKeyPair = crypto::VrfKeyPair::FromPrivate(extractPrivateKey(), iVrfTreeDepth);
		std::optional<crypto::VrfKeyPair> nextKeyPair;
		if (hasNextKey)
			nextKeyPair.emplace(crypto::VrfKeyPair::FromPrivate(extractPrivateKey(), iVrfTreeDepth));
		return std::make_pair(BlockGeneratorAccountDescriptor(std::move(signingKeyPair), std::move(vrfKeyPair), std::move(nextKeyPair)), true);
	}

	void UnlockedFileQueueConsumer(
			const config::CatapultDirectory& directory,
			Height maxHeight,
			const crypto::MlKemKeyPair& encryptionKeyPair,
			const consumer<const HarvestRequest&, BlockGeneratorAccountDescriptor&&>& processDescriptor,
			uint8_t iVrfTreeDepth) {
		io::FileQueueReader reader(directory.str());
		auto appendMessage = [maxHeight, &encryptionKeyPair, &processDescriptor, iVrfTreeDepth](const auto& buffer) {
			// filter out invalid requests
			if (ExpectedSerializedHarvestRequestSize() != buffer.size()
					&& ExpectedSerializedHarvestRequestSize() + crypto::PrivateKey::Size != buffer.size()) {
				CATAPULT_LOG(warning) << "rejecting buffer with wrong size: " << buffer.size();
				return true;
			}

			auto harvestRequest = DeserializeHarvestRequest(buffer);
			if (maxHeight < harvestRequest.Height) {
				CATAPULT_LOG(debug) << "skipping request with height " << harvestRequest.Height << " given max height " << maxHeight;
				return false; // not fully processed
			}

			auto decryptedPair = TryDecryptBlockGeneratorAccountDescriptor(harvestRequest.EncryptedPayload, encryptionKeyPair, iVrfTreeDepth);
			if (!decryptedPair.second) {
				CATAPULT_LOG(warning) << "rejecting request with encrypted payload that could not be decrypted";
				return true;
			}

			processDescriptor(harvestRequest, std::move(decryptedPair.first));
			return true;
		};

		while (reader.tryReadNextMessageConditional(appendMessage))
		{}
	}
}}
