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
#include "catapult/model/KeyLinkSharedTransaction.h"

namespace catapult { namespace model {

#pragma pack(push, 1)

	/// Binary layout for a vrf key link transaction body.
	template<typename THeader>
	struct VrfKeyLinkTransactionBody : public BasicKeyLinkTransactionBody<THeader, VrfPublicKey, Entity_Type_Vrf_Key_Link> {};

	DEFINE_EMBEDDABLE_TRANSACTION(VrfKeyLink)

	/// Binary layout shared by standalone and embedded iVRF reservations.
	template<typename THeader>
	struct VrfKeyReservationTransactionBody : public THeader {
		DEFINE_TRANSACTION_CONSTANTS(Entity_Type_Vrf_Key_Reservation, 1)

		VrfPublicKey NextRoot;
		VrfPublicKey PreviousRoot;
		Height PreviousActivationHeight;
		VrfPublicKey PreviousNextRoot;
		Height PreviousNextActivationHeight;

		static constexpr uint64_t CalculateRealSize(const VrfKeyReservationTransactionBody&) noexcept {
			return sizeof(VrfKeyReservationTransactionBody);
		}
	};

	DEFINE_EMBEDDABLE_TRANSACTION(VrfKeyReservation)

#pragma pack(pop)
}}
