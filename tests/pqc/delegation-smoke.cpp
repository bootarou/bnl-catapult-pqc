#include "harvesting/src/BlockGeneratorAccountDescriptor.h"
#include "harvesting/src/UnlockedAccountsStorage.h"
#include "harvesting/src/UnlockedAccounts.h"
#include "harvesting/src/UnlockedAccountsUpdater.h"
#include "catapult/cache/CatapultCache.h"
#include "catapult/cache/SubCachePluginAdapter.h"
#include "catapult/cache_core/AccountStateCacheStorage.h"
#include "catapult/io/FileQueue.h"
#include <cassert>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace catapult;
using namespace catapult::harvesting;

namespace {
	std::filesystem::path fixtures, work;
	auto seed(uint8_t value) {
		return crypto::PrivateKey::Generate([value] { return value; });
	}

	auto read(const char* name) {
		std::ifstream file(fixtures / (std::string(name) + ".bin"), std::ios::binary);
		assert(file.good());
		return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {});
	}
}

namespace {
	void verifyUpdater(const Key& signer, const VrfPublicKey& oldRoot, const VrfPublicKey& nextRoot) {
		constexpr auto mosaic = MosaicId(42);
		cache::AccountStateCacheTypes::Options options{
			model::NetworkIdentifier::Testnet, 100, 100, Amount(1), Amount(10000), Amount(1), mosaic, mosaic
		};
		std::vector<std::unique_ptr<cache::SubCachePlugin>> subCaches(cache::AccountStateCache::Id + 1);
		subCaches[cache::AccountStateCache::Id] =
			std::make_unique<cache::SubCachePluginAdapter<cache::AccountStateCache, cache::AccountStateCacheStorage>>(
				std::make_unique<cache::AccountStateCache>(cache::CacheConfiguration(), options));
		cache::CatapultCache accountCache(std::move(subCaches));

		const auto node = crypto::KeyPair::FromPrivate(seed(1));
		const auto main = crypto::KeyPair::FromPrivate(seed(8)).publicKey();
		const auto changeReservation = [&](bool reserve) {
			auto delta = accountCache.createDelta();
			auto& accounts = delta.sub<cache::AccountStateCache>();
			auto& keys = accounts.find(main).get().SupplementalPublicKeys;
			keys.setNextVrfRegistration(reserve ? nextRoot : VrfPublicKey{}, Height(reserve ? 101 : 0));
			accountCache.commit(Height(100));
		};
		{
			auto delta = accountCache.createDelta();
			auto& accounts = delta.sub<cache::AccountStateCache>();
			accounts.addAccount(main, Height(1));
			accounts.addAccount(signer, Height(1));
			auto& mainState = accounts.find(main).get();
			mainState.AccountType = state::AccountType::Main;
			mainState.SupplementalPublicKeys.linked().set(signer);
			mainState.SupplementalPublicKeys.node().set(node.publicKey());
			mainState.SupplementalPublicKeys.vrf().set(oldRoot);
			mainState.SupplementalPublicKeys.setVrfRegistrationHeight(Height(69));
			mainState.Balances.credit(mosaic, Amount(123));
			mainState.ImportanceSnapshots.set(Importance(7), model::ImportanceHeight(100));
			auto& remote = accounts.find(signer).get();
			remote.AccountType = state::AccountType::Remote;
			remote.SupplementalPublicKeys.linked().set(main);
			accountCache.commit(Height(100));
		}

		const config::CatapultDataDirectory directory(work / "updater");
		directory.dir("transfer_message").createAll();
		const auto queue = [&](HarvestRequestOperation operation, const char* name) {
			const auto payload = read(name);
			const HarvestRequest request{operation, Height(100), main, RawBuffer(payload)};
			io::FileQueueWriter writer(directory.dir("transfer_message").str());
			writer.write(SerializeHarvestRequest(request));
			writer.flush();
		};
		const auto expect = [&](const UnlockedAccounts& unlocked, bool hasNext) {
			assert(unlocked.view().contains(signer));
			unlocked.view().forEach([&](const auto& descriptor) {
				assert(descriptor.vrfKeyPair().publicKey() == oldRoot);
				assert(hasNext == !!descriptor.findVrfKeyPair(nextRoot));
				return true;
			});
		};
		{
			UnlockedAccounts unlocked(4, [](const auto&) { return 0; });
			UnlockedAccountsUpdater updater(accountCache, unlocked, node.publicKey(), node, directory, 5);
			queue(HarvestRequestOperation::Add, "base");
			updater.update();
			expect(unlocked, false);
			changeReservation(true);
			queue(HarvestRequestOperation::Add, "first");
			updater.update();
			expect(unlocked, true);
		}

		// Process the rollback notification after restarting the delegate and reverting account state.
		{
			changeReservation(false);
			queue(HarvestRequestOperation::Remove, "first");
			UnlockedAccounts unlocked(4, [](const auto&) { return 0; });
			UnlockedAccountsUpdater updater(accountCache, unlocked, node.publicKey(), node, directory, 5);
			updater.load();
			updater.update();
			expect(unlocked, false);
		}
		{
			UnlockedAccounts unlocked(4, [](const auto&) { return 0; });
			UnlockedAccountsUpdater updater(accountCache, unlocked, node.publicKey(), node, directory, 5);
			updater.load();
			updater.update();
			expect(unlocked, false);
		}
		std::cout << "Public delegation updater: rollback notification restored the original eligible keys after restart\n";
	}
}

int main(int argc, const char** argv) {
	assert(3 == argc);
	fixtures = argv[1];
	work = argv[2];
	const auto encrypt = crypto::MlKemKeyPair::FromPrivate(seed(1));
	const auto signer = crypto::KeyPair::FromPrivate(seed(2)).publicKey();
	const auto old = crypto::VrfKeyPair::FromPrivate(seed(3), 5).publicKey();
	const auto next = crypto::VrfKeyPair::FromPrivate(seed(4), 5).publicKey();
	const auto newer = crypto::VrfKeyPair::FromPrivate(seed(5), 5).publicKey();
	verifyUpdater(signer, old, next);
	const auto data = (work / "harvesters.dat").string();
	std::filesystem::create_directories(work);
	std::array<HarvestRequestIdentifier, 3> ids;
	{
		UnlockedAccountsStorage storage(data);
		std::array<const char*, 3> names{"base", "first", "second"};
		for (size_t i = 0; i < names.size(); ++i) {
			const auto payload = read(names[i]);
			HarvestRequest request;
			request.EncryptedPayload = RawBuffer(payload);
			ids[i] = GetRequestIdentifier(request);
			storage.add(ids[i], request.EncryptedPayload, signer);
		}
		storage.save([](const auto&) { return true; });
	}

	const auto expectRoot = [&](UnlockedAccountsStorage& storage, const auto& root, const auto& secondary) {
		bool observed = false;
		storage.findRecent(signer, encrypt, 5, [&](auto&& descriptor) {
			assert(descriptor.vrfKeyPair().publicKey() == root);
			assert(descriptor.findVrfKeyPair(secondary));
			observed = true;
			return true;
		});
		assert(observed);
	};
	{
		UnlockedAccountsStorage storage(data);
		storage.load(encrypt, [](auto&&) {}, 5);
		expectRoot(storage, next, newer);
		storage.remove(ids[2]);
		expectRoot(storage, old, next);
		storage.save([](const auto&) { return true; });
	}
	{
		UnlockedAccountsStorage storage(data);
		storage.load(encrypt, [](auto&&) {}, 5);
		expectRoot(storage, old, next);
		storage.remove(ids[1]);
		expectRoot(storage, old, old);
		storage.save([](const auto&) { return true; });
	}
	{
		UnlockedAccountsStorage storage(data);
		storage.load(encrypt, [](auto&&) {}, 5);
		assert(storage.contains(ids[0]));
		assert(!storage.contains(ids[1]));
		assert(!storage.contains(ids[2]));
		assert(!storage.containsExtended(signer));
		expectRoot(storage, old, old);
	}

	std::cout << "Public delegation storage: old -> dual -> replacement -> rollback -> restart -> rollback -> restart passed\n";
}
