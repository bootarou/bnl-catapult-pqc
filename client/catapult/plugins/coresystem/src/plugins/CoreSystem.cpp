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

#include "CoreSystem.h"
#include "VotingKeyLinkTransactionPlugin.h"
#include "VrfKeyLinkTransactionPlugin.h"
#include "src/importance/StorageImportanceCalculatorFactory.h"
#include "src/observers/Observers.h"
#include "src/validators/KeyLinkValidators.h"
#include "src/validators/Validators.h"
#include "catapult/cache_core/AccountStateCache.h"
#include "catapult/cache_core/AccountStateCacheStorage.h"
#include "catapult/cache_core/AccountStateCacheSubCachePlugin.h"
#include "catapult/cache_core/BlockStatisticCacheStorage.h"
#include "catapult/cache_core/BlockStatisticCacheSubCachePlugin.h"
#include "catapult/crypto/iVrf.h"
#include "catapult/keylink/KeyLinkObserver.h"
#include "catapult/keylink/KeyLinkValidator.h"
#include "catapult/keylink/MultiKeyLinkObserver.h"
#include "catapult/keylink/MultiKeyLinkValidator.h"
#include "catapult/model/BlockchainConfiguration.h"
#include "catapult/plugins/CacheHandlers.h"
#include "catapult/plugins/PluginManager.h"
#include "catapult/validators/ValidatorContext.h"
#include <algorithm>
#include <limits>

namespace catapult { namespace plugins {

	namespace {
		// region caches

		cache::AccountStateCacheTypes::Options CreateAccountStateCacheOptions(const model::BlockchainConfiguration& config) {
			return {
				config.Network.Identifier,
				config.ImportanceGrouping,
				config.VotingSetGrouping,
				config.MinHarvesterBalance,
				config.MaxHarvesterBalance,
				config.MinVoterBalance,
				config.CurrencyMosaicId,
				config.HarvestingMosaicId
			};
		}

		void AddAccountStateCache(PluginManager& manager, const model::BlockchainConfiguration& config) {
			using namespace catapult::cache;

			auto cacheConfig = manager.cacheConfig(AccountStateCache::Name);
			auto cacheOptions = CreateAccountStateCacheOptions(config);
			manager.addCacheSupport(std::make_unique<AccountStateCacheSubCachePlugin>(cacheConfig, cacheOptions));

			using CacheHandlers = CacheHandlers<cache::AccountStateCacheDescriptor>;
			CacheHandlers::Register<model::FacilityCode::Core>(manager);

			manager.addDiagnosticCounterHook([](auto& counters, const CatapultCache& cache) {
				counters.emplace_back(utils::DiagnosticCounterId("ACNTST C"), [&cache]() {
					return cache.sub<AccountStateCache>().createView()->size();
				});
				counters.emplace_back(utils::DiagnosticCounterId("ACNTST C HVA"), [&cache]() {
					return cache.sub<AccountStateCache>().createView()->highValueAccounts().addresses().size();
				});
			});
		}

		void AddBlockStatisticCache(PluginManager& manager, const model::BlockchainConfiguration& config) {
			using namespace catapult::cache;

			manager.addCacheSupport(std::make_unique<BlockStatisticCacheSubCachePlugin>(config.MaxDifficultyBlocks));

			manager.addDiagnosticCounterHook([](auto& counters, const CatapultCache& cache) {
				counters.emplace_back(utils::DiagnosticCounterId("BLKDIF C"), [&cache]() {
					return cache.sub<BlockStatisticCache>().createView()->size();
				});
			});
		}

		// endregion

		// region observers

		auto CreateRecalculateImportancesObserver(
				const model::BlockchainConfiguration& config,
				const config::CatapultDirectory& directory) {
			auto pCommitCalculator = importance::CreateImportanceCalculator(config);
			auto pRollbackCalculator = importance::CreateRestoreImportanceCalculator();

			if (0 == config.MaxRollbackBlocks) {
				// enable deep rollbacks
				importance::StorageImportanceCalculatorFactory calculatorFactory(config);
				pCommitCalculator = calculatorFactory.createWriteCalculator(std::move(pCommitCalculator), directory.dir("wip"));
				pRollbackCalculator = calculatorFactory.createReadCalculator(std::move(pRollbackCalculator), directory);
			}

			return observers::CreateRecalculateImportancesObserver(std::move(pCommitCalculator), std::move(pRollbackCalculator));
		}

		// endregion

		// region key link registrations

		struct BasicKeyAccessor {
			static constexpr auto Failure_Link_Already_Exists = validators::Failure_Core_Link_Already_Exists;
			static constexpr auto Failure_Inconsistent_Unlink_Data = validators::Failure_Core_Inconsistent_Unlink_Data;
			static constexpr auto Failure_Too_Many_Links = validators::Failure_Core_Too_Many_Links;
		};

		struct VrfKeyAccessor : public BasicKeyAccessor {
			template<typename TAccountState>
			static auto& Get(TAccountState& accountState) {
				return accountState.SupplementalPublicKeys.vrf();
			}
		};

		struct VotingKeyAccessor : public BasicKeyAccessor {
			template<typename TAccountState>
			static auto& Get(TAccountState& accountState) {
				return accountState.SupplementalPublicKeys.voting();
			}
		};

		void RegisterVrfKeyLinkTransaction(PluginManager& manager) {
			auto iVrfActivationDelay = manager.config().IVrfActivationDelay;

			manager.addTransactionSupport(CreateVrfKeyLinkTransactionPlugin());

			manager.addStatefulValidatorHook([](auto& builder) {
				builder.add(keylink::CreateKeyLinkValidator<model::VrfKeyLinkNotification, VrfKeyAccessor>("Vrf"));
				using Guard = validators::stateful::FunctionalNotificationValidatorT<model::VrfKeyLinkNotification>;
				builder.template add<model::VrfKeyLinkNotification>(std::make_unique<Guard>("VrfReservedKeyLinkValidator", [](const auto& notification, const auto& context) {
					const auto& cache = context.Cache.template sub<cache::AccountStateCache>();
					const auto iter = cache.find(notification.MainAccountPublicKey);
					return iter.tryGet() && Height(0) != iter.get().SupplementalPublicKeys.nextVrfActivationHeight()
							? validators::Failure_Core_Invalid_Vrf_Reservation
							: validators::ValidationResult::Success;
				}));
			});

			manager.addObserverHook([iVrfActivationDelay](auto& builder) {
				builder.add(keylink::CreateKeyLinkObserver<model::VrfKeyLinkNotification, VrfKeyAccessor>("Vrf"));
				// record the iVRF registration activation height alongside the linked root
				builder.add(observers::CreateVrfRegistrationHeightObserver(iVrfActivationDelay));
			});
		}

		void RegisterVrfReservationTransaction(PluginManager& manager) {
			using Notification = model::VrfKeyReservationNotification;
			const auto depth = manager.config().IVrfTreeDepth;
			const auto delay = manager.config().IVrfActivationDelay;
			manager.addTransactionSupport(CreateVrfKeyReservationTransactionPlugin());

			manager.addStatefulValidatorHook([depth, delay](auto& builder) {
				using Validator = validators::stateful::FunctionalNotificationValidatorT<Notification>;
				builder.template add<Notification>(std::make_unique<Validator>("VrfKeyReservationValidator", [depth, delay](const auto& notification, const auto& context) {
					const auto failure = validators::Failure_Core_Invalid_Vrf_Reservation;
					const auto& cache = context.Cache.template sub<cache::AccountStateCache>();
					const auto iter = cache.find(notification.Signer);
					if (!iter.tryGet() || state::IsRemote(iter.get().AccountType))
						return failure;

					const auto& keys = iter.get().SupplementalPublicKeys;
					if (!keys.vrf() || keys.vrf().get() != notification.PreviousRoot
							|| keys.vrfRegistrationHeight() != notification.PreviousActivationHeight
							|| keys.nextVrfRoot() != notification.PreviousNextRoot
							|| keys.nextVrfActivationHeight() != notification.PreviousNextActivationHeight
							|| keys.nextVrfActivationHeight() > context.Height
							|| VrfPublicKey() == notification.NextRoot || notification.NextRoot == notification.PreviousRoot
							|| notification.NextRoot == notification.PreviousNextRoot)
						return failure;

					const auto activation = keys.vrfRegistrationAt(context.Height).second;
					if (!crypto::iVrfIsActiveAt(activation, context.Height, depth))
						return failure;

					const auto count = crypto::iVrfLeafCount(depth);
					if (activation.unwrap() > std::numeric_limits<uint64_t>::max() - count
							|| count - (context.Height - activation).unwrap() < std::max<uint64_t>(1, delay))
						return failure;

					return validators::ValidationResult::Success;
				}));
			});

			manager.addObserverHook([depth](auto& builder) {
				using Observer = observers::FunctionalNotificationObserverT<Notification>;
				builder.template add<Notification>(std::make_unique<Observer>("VrfKeyReservationObserver", [depth](const auto& notification, auto& context) {
					auto& cache = context.Cache.template sub<cache::AccountStateCache>();
					auto iter = cache.find(notification.Signer);
					auto& keys = iter.get().SupplementalPublicKeys;
					if (observers::NotifyMode::Rollback == context.Mode) {
						keys.vrf().unset();
						keys.vrf().set(notification.PreviousRoot);
						keys.setVrfRegistrationHeight(notification.PreviousActivationHeight);
						keys.setNextVrfRegistration(notification.PreviousNextRoot, notification.PreviousNextActivationHeight);
						return;
					}

					if (Height(0) != notification.PreviousNextActivationHeight) {
						keys.vrf().unset();
						keys.vrf().set(notification.PreviousNextRoot);
						keys.setVrfRegistrationHeight(notification.PreviousNextActivationHeight);
					}
					const auto activation = Height(keys.vrfRegistrationHeight().unwrap() + crypto::iVrfLeafCount(depth));
					keys.setNextVrfRegistration(notification.NextRoot, activation);
				}));
			});
		}

		void RegisterVotingKeyLinkTransaction(PluginManager& manager) {
			const auto& config = manager.config();

			manager.addTransactionSupport(CreateVotingKeyLinkTransactionPlugin());

			manager.addStatelessValidatorHook([&config](auto& builder) {
				builder.add(validators::CreateVotingKeyLinkRangeValidator(config.MinVotingKeyLifetime, config.MaxVotingKeyLifetime));
			});

			manager.addStatefulValidatorHook([&config](auto& builder) {
				builder.add(keylink::CreateMultiKeyLinkValidator<model::VotingKeyLinkNotification, VotingKeyAccessor>(
						"Voting",
						config.MaxVotingKeysPerAccount));
			});

			manager.addObserverHook([](auto& builder) {
				builder.add(keylink::CreateMultiKeyLinkObserver<model::VotingKeyLinkNotification, VotingKeyAccessor>("Voting"));
			});
		}

		// endregion
	}

	void RegisterCoreSystem(PluginManager& manager) {
		const auto& config = manager.config();

		AddAccountStateCache(manager, config);
		AddBlockStatisticCache(manager, config);

		manager.addStatelessValidatorHook([&config](auto& builder) {
			builder
				.add(validators::CreateZeroAddressValidator(config.Network.Identifier))
				.add(validators::CreateZeroPublicKeyValidator())
				.add(validators::CreateMaxTransactionsValidator(config.MaxTransactionsPerBlock))
				.add(validators::CreateNetworkValidator(config.Network.Identifier))
				.add(validators::CreateEntityVersionValidator())
				.add(validators::CreateTransactionFeeValidator())
				.add(validators::CreateKeyLinkActionValidator())
				.add(validators::CreateZeroInternalPaddingValidator())
				.add(validators::CreateBlockTypeValidator(config.ImportanceGrouping));
		});

		manager.addStatefulValidatorHook([&config](auto& builder) {
			builder
				.add(validators::CreateAddressValidator())
				.add(validators::CreatePublicKeyValidator())
				.add(validators::CreateDeadlineValidator(config.MaxTransactionLifetime))
				.add(validators::CreateNemesisSinkValidator(
						config.ForkHeights.TreasuryReissuance,
						config.TreasuryReissuanceTransactionSignatures))
				.add(validators::CreateEligibleHarvesterValidator())
				.add(validators::CreateChainFinalizationValidator(config.ChainFinalizationHeight))
				.add(validators::CreateBalanceDebitValidator())
				.add(validators::CreateBalanceTransferValidator())
				.add(validators::CreateImportanceBlockValidator(
						config.ForkHeights.TotalVotingBalanceCalculationFix,
						config.VotingSetGrouping));
		});

		auto harvestFeeOptions = observers::HarvestFeeOptions{
			config.CurrencyMosaicId,
			config.HarvestBeneficiaryPercentage,
			config.HarvestNetworkPercentage,
			model::GetHarvestNetworkFeeSinkAddress(config)
		};
		const auto& calculator = manager.inflationConfig().InflationCalculator;
		manager.addObserverHook([harvestFeeOptions, &calculator](auto& builder) {
			builder
				.add(observers::CreateSourceChangeObserver())
				.add(observers::CreateAccountAddressObserver())
				.add(observers::CreateAccountPublicKeyObserver())
				.add(observers::CreateBalanceDebitObserver())
				.add(observers::CreateBalanceTransferObserver())
				.add(observers::CreateBeneficiaryObserver())
				.add(observers::CreateTransactionFeeActivityObserver())
				.add(observers::CreateHarvestFeeObserver(harvestFeeOptions, calculator))
				.add(observers::CreateTotalTransactionsObserver());
		});

		auto dataDirectory = config::CatapultDataDirectory(manager.userConfig().DataDirectory);
		manager.addTransientObserverHook([&config, dataDirectory](auto& builder) {
			// important:
			// HighValueAccountObserver and RecalculateImportancesObserver are both triggered by BlockNotification and must execute
			// AFTER all state changes.
			// Since transient observers are guaranteed to not cause any state changes, the aforementioned observers can be safely
			// registered as transient observers independent of any transient observers registered by other plugins.
			builder
				.add(observers::CreateHighValueAccountObserver(observers::NotifyMode::Commit))
				.add(CreateRecalculateImportancesObserver(config, dataDirectory.dir("importance")))
				.add(observers::CreateHighValueAccountObserver(observers::NotifyMode::Rollback))
				.add(observers::CreateBlockStatisticObserver(config.MaxDifficultyBlocks, config.DefaultDynamicFeeMultiplier));
		});

		RegisterVrfKeyLinkTransaction(manager);
		RegisterVrfReservationTransaction(manager);
		RegisterVotingKeyLinkTransaction(manager);
	}
}}

extern "C" PLUGIN_API
void RegisterSubsystem(catapult::plugins::PluginManager& manager) {
	catapult::plugins::RegisterCoreSystem(manager);
}
