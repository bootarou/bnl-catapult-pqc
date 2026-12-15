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

#include "UnlockedAccountsStorage.h"
#include "UnlockedFileQueueConsumer.h"
#include "catapult/io/RawFile.h"
#include "catapult/exceptions.h"
#include <algorithm>
#include <filesystem>

namespace catapult { namespace harvesting {

	namespace {
		auto GetTempFilename(const std::string& filename) {
			return filename + ".tmp";
		}

		void Append(const std::string& filename, const RawBuffer& encryptedPayload) {
			io::RawFile output(filename, io::OpenMode::Read_Append);
			output.seek(output.size());
			output.write(encryptedPayload);
		}

		void SafeAppend(const std::string& filename, const RawBuffer& encryptedPayload) {
			auto tempFilename = GetTempFilename(filename);
			if (std::filesystem::exists(filename))
				std::filesystem::copy_file(filename, tempFilename, std::filesystem::copy_options::overwrite_existing);

			Append(tempFilename, encryptedPayload);
			std::filesystem::rename(tempFilename, filename);
		}

		std::string GetPayloadFilename(const std::string& filename, size_t size) {
			return HarvestRequest::ExtendedEncryptedPayloadSize() == size ? filename + ".ivrf" : filename;
		}

		size_t ReadLastRequestIdentifier(const std::string& filename, size_t encryptedPayloadSize, HarvestRequestIdentifier& requestIdentifier) {
			io::RawFile input(filename, io::OpenMode::Read_Only);
			if (0 != input.size() % encryptedPayloadSize) {
				CATAPULT_LOG(warning) << filename << " is corrupt with size (" << input.size() << ")";
				CATAPULT_THROW_RUNTIME_ERROR_1("file contains incomplete encrypted payloads", filename);
			}

			// the beginning of the encrypted payload doubles as the request identifier
			auto encryptedPayloadStartPosition = input.size() - encryptedPayloadSize;
			input.seek(encryptedPayloadStartPosition);
			input.read(requestIdentifier);
			return encryptedPayloadStartPosition;
		}

		void TryRemoveLastRequest(const std::string& filename, size_t encryptedPayloadSize, const HarvestRequestIdentifier& expectedRequestIdentifier) {
			if (!std::filesystem::exists(filename)) {
				CATAPULT_LOG(warning) << filename << " does not exist";
				return;
			}

			if (0 == std::filesystem::file_size(filename)) {
				CATAPULT_LOG(debug) << filename << " is empty";
				return;
			}

			HarvestRequestIdentifier requestIdentifier;
			auto encryptedPayloadStartPosition = ReadLastRequestIdentifier(filename, encryptedPayloadSize, requestIdentifier);
			if (expectedRequestIdentifier != requestIdentifier) {
				CATAPULT_LOG(warning)
						<< "last request identifier (" << requestIdentifier << ") "
						<< "does not match expected request identifier (" << expectedRequestIdentifier << ")";
				return;
			}

			std::filesystem::resize_file(filename, encryptedPayloadStartPosition);
		}
	}

	UnlockedAccountsStorage::UnlockedAccountsStorage(const std::string& filename) : m_filename(filename)
	{}

	bool UnlockedAccountsStorage::contains(const HarvestRequestIdentifier& requestIdentifier) {
		return m_identityToEncryptedPayloadMap.cend() != m_identityToEncryptedPayloadMap.find(requestIdentifier);
	}

	bool UnlockedAccountsStorage::containsExtended(const Key& harvesterPublicKey) const {
		for (const auto& pair : m_requestToHarvesterMap) {
			if (pair.second == harvesterPublicKey && HarvestRequest::ExtendedEncryptedPayloadSize() == pair.first.second.size())
				return true;
		}
		return false;
	}

	void UnlockedAccountsStorage::add(
			const HarvestRequestIdentifier& requestIdentifier,
			const RawBuffer& encryptedPayload,
			const Key& harvesterPublicKey) {
		if (HarvestRequest::EncryptedPayloadSize() != encryptedPayload.Size && HarvestRequest::ExtendedEncryptedPayloadSize() != encryptedPayload.Size)
			CATAPULT_THROW_INVALID_ARGUMENT_1("encrypted payload has invalid size", encryptedPayload.Size);

		if (contains(requestIdentifier))
			CATAPULT_THROW_INVALID_ARGUMENT_1("cannot add same request identifier to storage multiple times", requestIdentifier);

		SafeAppend(GetPayloadFilename(m_filename, encryptedPayload.Size), encryptedPayload);

		std::vector<uint8_t> encryptedPayloadCopy(encryptedPayload.pData, encryptedPayload.pData + encryptedPayload.Size);
		addRequest(requestIdentifier, encryptedPayloadCopy, harvesterPublicKey);
	}

	void UnlockedAccountsStorage::remove(const HarvestRequestIdentifier& requestIdentifier) {
		const auto iter = m_identityToEncryptedPayloadMap.find(requestIdentifier);
		if (m_identityToEncryptedPayloadMap.end() != iter) {
			const auto size = iter->second.size();
			TryRemoveLastRequest(GetPayloadFilename(m_filename, size), size, requestIdentifier);
		} else {
			TryRemoveLastRequest(m_filename, HarvestRequest::EncryptedPayloadSize(), requestIdentifier);
		}

		if (!tryRemoveRequest(requestIdentifier)) {
			CATAPULT_LOG(debug) << "cannot remove request identifier " << requestIdentifier << " because it is not in map";
			return;
		}
	}

	void UnlockedAccountsStorage::findRecent(
			const Key& harvesterPublicKey,
			const crypto::MlKemKeyPair& encryptionKeyPair,
			uint8_t iVrfTreeDepth,
			const predicate<BlockGeneratorAccountDescriptor&&>& accept) const {
		for (auto iter = m_requestOrder.crbegin(); m_requestOrder.crend() != iter; ++iter) {
			const auto& request = *m_identityToEncryptedPayloadMap.find(*iter);
			if (harvesterPublicKey != m_requestToHarvesterMap.find(request)->second)
				continue;

			auto decrypted = TryDecryptBlockGeneratorAccountDescriptor(request.second, encryptionKeyPair, iVrfTreeDepth);
			if (decrypted.second && accept(std::move(decrypted.first)))
				return;
		}
	}

	void UnlockedAccountsStorage::save(const predicate<const Key&>& filter) const {
		for (auto size : { HarvestRequest::EncryptedPayloadSize(), HarvestRequest::ExtendedEncryptedPayloadSize() })
			saveFile(GetPayloadFilename(m_filename, size), size, filter);
	}

	void UnlockedAccountsStorage::saveFile(const std::string& filename, size_t size, const predicate<const Key&>& filter) const {
		std::unique_ptr<io::RawFile> pRawFile;
		for (const auto& identifier : m_requestOrder) {
			const auto& request = *m_identityToEncryptedPayloadMap.find(identifier);
			const auto& harvesterPublicKey = m_requestToHarvesterMap.find(request)->second;
			if (size != request.second.size() || !filter(harvesterPublicKey))
				continue;

			// delay file creation, to create file only if needed
			if (!pRawFile)
				pRawFile = std::make_unique<io::RawFile>(GetTempFilename(filename), io::OpenMode::Read_Write);

			pRawFile->write(request.second);
		}

		// if all requests have been filtered out, remove file
		if (!pRawFile && std::filesystem::exists(filename))
			std::filesystem::remove(filename);

		if (pRawFile) {
			// force file close before doing rename
			pRawFile.reset();
			std::filesystem::rename(GetTempFilename(filename), filename);
		}
	}

	void UnlockedAccountsStorage::load(
			const crypto::MlKemKeyPair& encryptionKeyPair,
			const consumer<BlockGeneratorAccountDescriptor&&>& processDescriptor,
			uint8_t iVrfTreeDepth) {
		for (auto size : { HarvestRequest::EncryptedPayloadSize(), HarvestRequest::ExtendedEncryptedPayloadSize() })
			loadFile(GetPayloadFilename(m_filename, size), size, encryptionKeyPair, processDescriptor, iVrfTreeDepth);
	}

	void UnlockedAccountsStorage::loadFile(
			const std::string& filename,
			size_t size,
			const crypto::MlKemKeyPair& encryptionKeyPair,
			const consumer<BlockGeneratorAccountDescriptor&&>& processDescriptor,
			uint8_t iVrfTreeDepth) {
		if (!std::filesystem::exists(filename))
			return;

		// read requests
		io::RawFile inputFile(filename, io::OpenMode::Read_Only);
		std::vector<uint8_t> encryptedPayload(size);
		while (inputFile.position() != inputFile.size()) {
			inputFile.read(encryptedPayload);

			auto decryptedPair = TryDecryptBlockGeneratorAccountDescriptor(encryptedPayload, encryptionKeyPair, iVrfTreeDepth);
			if (!decryptedPair.second)
				CATAPULT_THROW_RUNTIME_ERROR("malformed harvesters file");

			HarvestRequest request;
			request.EncryptedPayload = RawBuffer(encryptedPayload);

			auto& descriptor = decryptedPair.first;
			addRequest(GetRequestIdentifier(request), encryptedPayload, descriptor.signingKeyPair().publicKey());
			processDescriptor(std::move(descriptor));
		}

		CATAPULT_LOG(info) << "loading done, closing file";
	}

	void UnlockedAccountsStorage::addRequest(
			const HarvestRequestIdentifier& requestIdentifier,
			const std::vector<uint8_t>& encryptedPayload,
			const Key& harvesterPublicKey) {
		// Keep prior encrypted requests so that a rollback can restore the previous delegation.
		const auto [iter, inserted] = m_identityToEncryptedPayloadMap.emplace(requestIdentifier, encryptedPayload);
		if (inserted) {
			m_requestToHarvesterMap.emplace(*iter, harvesterPublicKey);
			m_requestOrder.push_back(requestIdentifier);
		}
	}

	bool UnlockedAccountsStorage::tryRemoveRequest(const HarvestRequestIdentifier& requestIdentifier) {
		auto iter = m_identityToEncryptedPayloadMap.find(requestIdentifier);
		if (m_identityToEncryptedPayloadMap.cend() == iter)
			return false;

		m_requestToHarvesterMap.erase(*iter); // note, in this case *iter is a key for requestToHarvesterMap
		m_identityToEncryptedPayloadMap.erase(iter);
		m_requestOrder.erase(std::remove(m_requestOrder.begin(), m_requestOrder.end(), requestIdentifier), m_requestOrder.end());
		return true;
	}
}}
