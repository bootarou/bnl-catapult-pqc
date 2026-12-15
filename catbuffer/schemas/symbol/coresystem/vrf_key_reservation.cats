import "transaction.cats"

# Reservation includes the expected prior state for deterministic validation and rollback.
inline struct VrfKeyReservationTransactionBody
	# Root to activate at the end of the current effective registration's window.
	next_root = VrfPublicKey

	# Current base registration.
	previous_root = VrfPublicKey
	previous_activation_height = Height

	# Previously reserved registration, or zero root and height if absent.
	previous_next_root = VrfPublicKey
	previous_next_activation_height = Height

struct VrfKeyReservationTransactionV1
	TRANSACTION_VERSION = make_const(uint8, 1)
	TRANSACTION_TYPE = make_const(TransactionType, VRF_KEY_RESERVATION)

	inline Transaction
	inline VrfKeyReservationTransactionBody

struct EmbeddedVrfKeyReservationTransactionV1
	TRANSACTION_VERSION = make_const(uint8, 1)
	TRANSACTION_TYPE = make_const(TransactionType, VRF_KEY_RESERVATION)

	inline EmbeddedTransaction
	inline VrfKeyReservationTransactionBody
