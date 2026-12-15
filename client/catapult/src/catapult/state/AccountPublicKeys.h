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

#pragma once
#include "catapult/model/PinnedVotingKey.h"
#include "catapult/utils/BitwiseEnum.h"
#include "catapult/types.h"
#include <memory>
#include <utility>

namespace catapult { namespace state {

	/// Container holding supplemental account public key information.
	class AccountPublicKeys {
	public:
		// region KeyType

		/// Types of account public keys.
		enum class KeyType : uint8_t {
			/// Unset key.
			Unset = 0x00,

			/// Linked account public key.
			/// \note This can be either a remote or main account public key depending on context.
			Linked = 0x01,

			/// Node public key on which remote is allowed to harvest.
			Node = 0x02,

			/// VRF public key.
			VRF = 0x04,

			/// All valid keys.
			All = Linked | Node | VRF
		};

		// endregion

		// region PublicKeyAccessor

		/// Accessor for a single public key.
		template<typename TAccountPublicKey>
		class PublicKeyAccessor {
		public:
			/// Creates unset key.
			PublicKeyAccessor();

			/// Copy constructor that makes a deep copy of \a accessor.
			PublicKeyAccessor(const PublicKeyAccessor& accessor);

			/// Move constructor that move constructs a key accessor from \a accessor.
			PublicKeyAccessor(PublicKeyAccessor&& accessor);

		public:
			/// Assignment operator that makes a deep copy of \a accessor.
			PublicKeyAccessor& operator=(const PublicKeyAccessor& accessor);

			/// Move assignment operator that assigns \a accessor.
			PublicKeyAccessor& operator=(PublicKeyAccessor&& accessor);

		public:
			/// Returns \c true if the underlying public key is set.
			explicit operator bool() const;

			/// Gets the underlying public key or a zero key if unset.
			TAccountPublicKey get() const;

		public:
			/// Sets the underlying public key to \a key.
			void set(const TAccountPublicKey& key);

			/// Unsets the underlying public key.
			void unset();

		private:
			std::shared_ptr<TAccountPublicKey> m_pKey;
		};

		// endregion

		// region PublicKeysAccessor

		/// Accessor for multiple (pinned) public keys.
		template<typename TPinnedAccountPublicKey>
		class PublicKeysAccessor {
		private:
			using const_iterator = typename std::vector<TPinnedAccountPublicKey>::const_iterator;

		public:
			/// Creates unset key.
			PublicKeysAccessor();

			/// Copy constructor that makes a deep copy of \a accessor.
			PublicKeysAccessor(const PublicKeysAccessor& accessor);

			/// Move constructor that move constructs a key accessor from \a accessor.
			PublicKeysAccessor(PublicKeysAccessor&& accessor);

		public:
			/// Assignment operator that makes a deep copy of \a accessor.
			PublicKeysAccessor& operator=(const PublicKeysAccessor& accessor);

			/// Move assignment operator that assigns \a accessor.
			PublicKeysAccessor& operator=(PublicKeysAccessor&& accessor);

		public:
			/// Gets the number of public keys
			size_t size() const;

			/// Gets the largest finalization epoch for which a public key is associated.
			FinalizationEpoch upperBound() const;

			/// Returns \c true if a public key is associated with \a epoch.
			std::pair<size_t, bool> contains(FinalizationEpoch epoch) const;

			/// Returns \c true if the specified public \a key is exactly contained.
			bool containsExact(const TPinnedAccountPublicKey& key) const;

			/// Gets the public key at \a index.
			const TPinnedAccountPublicKey& get(size_t index) const;

			/// Gets all public keys.
			std::vector<TPinnedAccountPublicKey> getAll() const;

		public:
			/// Adds the specified public \a key to the container.
			void add(const TPinnedAccountPublicKey& key);

			/// Removes the underlying public key matching \a key.
			bool remove(const TPinnedAccountPublicKey& key);

		private:
			const_iterator findExact(const TPinnedAccountPublicKey& key) const;

		private:
			std::shared_ptr<std::vector<TPinnedAccountPublicKey>> m_pKeys;
		};

		// endregion

	public:
		/// Gets the mask of set (non-voting) public keys.
		KeyType mask() const;

		/// Gets the (const) linked public key accessor.
		const PublicKeyAccessor<Key>& linked() const;

		/// Gets the linked public key accessor.
		PublicKeyAccessor<Key>& linked();

		/// Gets the (const) node public key accessor.
		const PublicKeyAccessor<Key>& node() const;

		/// Gets the node public key accessor.
		PublicKeyAccessor<Key>& node();

		/// Gets the (const) vrf public key accessor.
		/// \note For the post-quantum iVRF this holds the registered Merkle tree root.
		const PublicKeyAccessor<VrfPublicKey>& vrf() const;

		/// Gets the vrf public key accessor.
		PublicKeyAccessor<VrfPublicKey>& vrf();

		/// Gets the activation height of the current iVRF root registration.
		/// The block-lottery leaf index is (blockHeight - vrfRegistrationHeight); a value of \c Height(0)
		/// means the root is active from the height at which it was linked.
		Height vrfRegistrationHeight() const;

		/// Sets the activation \a height of the current iVRF root registration.
		void setVrfRegistrationHeight(Height height);

		/// Returns the reserved iVRF root and activation height. An unset root has an activation height of zero.
		const VrfPublicKey& nextVrfRoot() const;
		Height nextVrfActivationHeight() const;

		/// Updates the reserved iVRF registration.
		void setNextVrfRegistration(const VrfPublicKey& root, Height activationHeight);

		/// Returns the root and its activation height selected for the candidate block.
		std::pair<VrfPublicKey, Height> vrfRegistrationAt(Height blockHeight) const;

		/// Gets the (const) voting public keys accessor.
		const PublicKeysAccessor<model::PinnedVotingKey>& voting() const;

		/// Gets the voting public keys accessor.
		PublicKeysAccessor<model::PinnedVotingKey>& voting();

	private:
		PublicKeyAccessor<Key> m_linkedPublicKeyAccessor;
		PublicKeyAccessor<Key> m_nodePublicKeyAccessor;
		PublicKeyAccessor<VrfPublicKey> m_vrfPublicKeyAccessor;
		Height m_vrfRegistrationHeight = Height(0);
		VrfPublicKey m_nextVrfRoot{};
		Height m_nextVrfActivationHeight = Height(0);
		PublicKeysAccessor<model::PinnedVotingKey> m_votingPublicKeysAccessor;
	};

	MAKE_BITWISE_ENUM(AccountPublicKeys::KeyType)

	extern template class AccountPublicKeys::PublicKeyAccessor<Key>;
	extern template class AccountPublicKeys::PublicKeysAccessor<model::PinnedVotingKey>;
}}
