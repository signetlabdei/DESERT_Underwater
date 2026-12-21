//
// Copyright (c) 2026 Regents of the SIGNET lab, University of Padova.
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
// 3. Neither the name of the University of Padova (SIGNET lab) nor the
//    names of its contributors may be used to endorse or promote products
//    derived from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
// TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
// OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
// OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
// ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

/**
 * @file uwbb84.cpp
 * @author Davide Costa
 * \version 1.0.0
 * \brief  Implementation of the class responsible for the BB84 protocol.
 */

#include "uwbb84.h"

static class UwBB84Class : public TclClass
{
public:
	UwBB84Class()
		: TclClass("Module/UW/BB84")
	{
	}

	TclObject *
	create(int, const char *const *)
	{
		return (new UwBB84());
	}
} class_module_uwbb84;

/**
 * Symbol of a quantum state in the logs: H/V in the computational basis,
 * D/A in the Hadamard basis.
 *
 * @param basis Basis in which the state is prepared or measured
 * @param polarization Polarization state of the photon
 * @return 'H' or 'V' in computational, 'D' or 'A' in Hadamard
 */
static char
stateSymbol(PolarizationBasis basis, bool polarization)
{
	if (basis == PolarizationBasis::COMPUTATIONAL) {
		return polarization ? 'H' : 'V';
	}
	return polarization ? 'D' : 'A';
}

/**
 * Symbol of a basis in the logs.
 *
 * @param basis Basis to represent
 * @return 'C' for computational, 'H' for Hadamard, '-' for a lost state
 */
static char
basisSymbol(PolarizationBasis basis)
{
	switch (basis) {
		case PolarizationBasis::COMPUTATIONAL:
			return 'C';
		case PolarizationBasis::HADAMARD:
			return 'H';
		default:
			return '-';
	}
}

/**
 * Writes a 64-bit unsigned integer in big-endian byte order, to prevent
 * endianness mismatches between nodes.
 *
 * @param out Output buffer of 8 bytes
 * @param v Value to write
 */
static void
writeUint64BE(uint8_t out[8], uint64_t v)
{
	for (int i = 0; i < 8; i++) {
		out[i] = (v >> (56 - 8 * i)) & 0xFF;
	}
}

/**
 * Builds the inputs of the AES-GCM encryption and decryption.
 * The nonce is made of the 4 bytes of salt followed by the sequence number.
 * The additional authenticated data is made of the sequence number followed by
 * the payload length.
 *
 * @param salt Salt of the sender, 4 bytes
 * @param seq_num Sequence number of the packet
 * @param payload_len Length of the payload in bytes, without the GCM tag
 * @param nonce Output nonce of 12 bytes
 * @param aad Output additional authenticated data of 10 bytes
 */
static void
buildGcmInputs(const uint8_t *salt, uint64_t seq_num, int payload_len,
		uint8_t nonce[12], uint8_t aad[10])
{
	uint8_t seq[8];
	writeUint64BE(seq, seq_num);

	memcpy(nonce, salt, 4);
	memcpy(nonce + 4, seq, 8);

	memcpy(aad, seq, 8);
	aad[8] = (payload_len >> 8) & 0xFF;
	aad[9] = payload_len & 0xFF;
}

/**
 * Appends a 64-bit unsigned integer to a buffer in big-endian byte order.
 *
 * @param buf Buffer to extend
 * @param v Value to append
 */
static void
appendUint64BE(std::vector<uint8_t> &buf, uint64_t v)
{
	uint8_t tmp[8];
	writeUint64BE(tmp, v);
	buf.insert(buf.end(), tmp, tmp + 8);
}

/**
 * Parses a pre-shared key written in hexadecimal.
 *
 * @param hex Key as a string of hexadecimal digits
 * @param key Output key
 * @return True if the string has an even length, at least 16 bytes, and only
 *         hexadecimal digits
 */
static bool
parseHexKey(const char *hex, std::vector<uint8_t> &key)
{
	const size_t len = strlen(hex);
	if (len % 2 != 0 || len < 2 * 16) {
		return false;
	}

	key.clear();
	for (size_t i = 0; i < len; i += 2) {
		if (!isxdigit((unsigned char) hex[i]) ||
				!isxdigit((unsigned char) hex[i + 1])) {
			key.clear();
			return false;
		}
		char byte[3] = {hex[i], hex[i + 1], '\0'};
		key.push_back((uint8_t) strtol(byte, nullptr, 16));
	}
	return true;
}

/**
 * Computes HMAC-SHA256 truncated to BB84_MAC_LEN bytes.
 *
 * @param key Pre-shared key
 * @param data Data to authenticate
 * @param mac Output tag
 */
static void
computeMac(const std::vector<uint8_t> &key, const std::vector<uint8_t> &data,
		uint8_t mac[BB84_MAC_LEN])
{
	uint8_t full[EVP_MAX_MD_SIZE];
	unsigned int len = 0;
	HMAC(EVP_sha256(),
			key.data(),
			(int) key.size(),
			data.data(),
			data.size(),
			full,
			&len);
	memcpy(mac, full, BB84_MAC_LEN);
}

/**
 * Binary entropy function \f$h(x) = -x \log_2 x - (1 - x) \log_2 (1 - x)\f$.
 *
 * @param x Probability, in the range [0, 1]
 * @return Entropy in bits, 0 if x is outside the open interval (0, 1)
 */
static double
binaryEntropy(double x)
{
	if (x <= 0.0 || x >= 1.0) {
		return 0.0;
	}
	return -x * std::log2(x) - (1.0 - x) * std::log2(1.0 - x);
}

void
UwBB84Timer::expire(Event *e)
{
	(module_->*callback_)();
}

UwBB84::UwBB84()
	: quantum_module(nullptr)
	, quantum_layer_id(-1)
	, classical_layer_id(-1)
	, n(0)
	, state(ProtocolState::NOT_INITIALIZED)
	, role(Role::UNKNOWN)
	, session_id(0)
	, reconc_block(0)
	, syndrome_bits(0)
	, reconc_qber(0.02)
	, reconc_ready(false)
	, reconc_tag(0)
	, port_num(0)
	, dst_addr(0)
	, retransmit_timeout(0)
	, max_retransmissions(0)
	, retransmissions_done(0)
	, sender_func(nullptr)
	, current_timeout(0)
	, sender_active(false)
	, retransmission_timer_(this, &UwBB84::sendCurrentMessage)
	, quantum_interval(0)
	, quantum_timeout(0)
	, next_state_idx(0)
	, quantum_timer_(this, &UwBB84::onQuantumTimer)
	, matched_total(0)
	, errors_corrected(0)
	, decoder_iterations(0)
	, t_first_pol_rx(0)
{
	memset(reconc_mac, 0, sizeof(reconc_mac));

	bind("n_", &n);
	bind("destAddr_", &dst_addr);
	bind("destPort_", &port_num);
	bind("retransmit_timeout_", &retransmit_timeout);
	bind("max_retransmissions_", &max_retransmissions);
	bind("quantum_interval_", &quantum_interval);
	bind("quantum_timeout_", &quantum_timeout);
	bind("reconc_block_", &reconc_block);
	bind("reconc_syndrome_bits_", &syndrome_bits);
	bind("reconc_qber_", &reconc_qber);
}

UwBB84::~UwBB84()
{
}

int
UwBB84::command(int argc, const char *const *argv)
{
	Tcl &tcl = Tcl::instance();

	if (argc == 2) {
		if (strcasecmp(argv[1], "startProtocol") == 0) {
			if (role == Role::UNKNOWN) {
				tcl.result(
						"You must set the roles before starting the protocol");
				return TCL_ERROR;
			} else if (role == Role::BOB) {
				tcl.result("Only Alice can start the protocol");
				return TCL_ERROR;
			}
			if (auth_key.empty()) {
				tcl.result(
						"You must call setAuthKey before "
						"starting the protocol");
				return TCL_ERROR;
			}
			if (!checkReconcParams()) {
				tcl.result(
						"Invalid reconciliation parameters: check n_, "
						"reconc_block_ and reconc_syndrome_bits_");
				return TCL_ERROR;
			}
			chooseRandomBasis();
			sendPolarizations();
			return TCL_OK;
		} else if (strcasecmp(argv[1], "prepareReceiver") == 0) {
			if (role != Role::BOB) {
				tcl.result("Only Bob can prepare the receiver");
				return TCL_ERROR;
			}
			if (quantum_module == nullptr) {
				tcl.result(
						"You must call setQuantumModule "
						"before prepareReceiver");
				return TCL_ERROR;
			}
			if (auth_key.empty()) {
				tcl.result(
						"You must call setAuthKey before "
						"starting the protocol");
				return TCL_ERROR;
			}
			if (!checkReconcParams()) {
				tcl.result(
						"Invalid reconciliation parameters: check n_, "
						"reconc_block_ and reconc_syndrome_bits_");
				return TCL_ERROR;
			}
			chooseRandomBasis();
			quantum_module->setReceiverBasisList(&basis);
			return TCL_OK;
		}

	} else if (argc == 3) {
		if (strcasecmp(argv[1], "setQuantumModule") == 0) {
			quantum_module =
					dynamic_cast<UwQuantum *>(TclObject::lookup(argv[2]));
			if (quantum_module == nullptr) {
				tcl.result(
						"setQuantumModule: object is not a UwQuantum module");
				return TCL_ERROR;
			}
			return TCL_OK;
		} else if (strcasecmp(argv[1], "addQuantumLayer") == 0) {
			quantum_layer_id = atoi(argv[2]);
			return TCL_OK;
		} else if (strcasecmp(argv[1], "addClassicalLayer") == 0) {
			classical_layer_id = atoi(argv[2]);
			return TCL_OK;
		} else if (strcasecmp(argv[1], "setAuthKey") == 0) {
			if (!parseHexKey(argv[2], auth_key)) {
				tcl.result(
						"setAuthKey: the key must be at least "
						"16 bytes written in hexadecimal");
				return TCL_ERROR;
			}
			return TCL_OK;
		} else if (strcasecmp(argv[1], "setRole") == 0) {
			if (strcasecmp(argv[2], "Alice") == 0) {
				role = Role::ALICE;
				return TCL_OK;
			} else if (strcasecmp(argv[2], "Bob") == 0) {
				role = Role::BOB;
				return TCL_OK;
			}
			tcl.result("Role can only be \"Alice\" or \"Bob\"");
			return TCL_ERROR;
		}
	}

	return Module::command(argc, argv);
}

void
UwBB84::recv(Packet *p)
{
	printOnLog(Logger::LogLevel::ERROR,
			"UWBB84",
			"recv::packet sent without source module");
	Packet::free(p);
}

void
UwBB84::recv(Packet *p, int idSrc)
{
	hdr_cmn *cmn = HDR_CMN(p);

	if (cmn->error()) {
		Packet::free(p);
		return;
	}

	if (cmn->direction() == hdr_cmn::UP) {
		if (cmn->ptype() == PT_UWQUANTUM && idSrc == quantum_layer_id) {
			if (role == Role::BOB) {
				handleQuantumState(p);
			}
			Packet::free(p);
		} else if (cmn->ptype() == PT_BASIS && idSrc == classical_layer_id) {
			// Only Alice receives Bob's bases
			if (role == Role::ALICE) {
				handleBasis(p);
			}
			Packet::free(p);
		} else if (cmn->ptype() == PT_RECONC && idSrc == classical_layer_id) {
			// Only Bob receives the reconciliation message
			if (role == Role::BOB && state == ProtocolState::WAIT_RECONC) {
				handleReconc(p);
			}
			Packet::free(p);
		} else if (state == ProtocolState::ESTABLISHED &&
				idSrc == classical_layer_id) {
			if (symmetricDecrypt(p)) {
				sendUp(p);
			} else {
				Packet::free(p);
			}
		} else {
			// Application data received before the key is established
			Packet::free(p);
		}
	} else {
		if (state == ProtocolState::ESTABLISHED) {
			symmetricEncrypt(p);
			sendDown(classical_layer_id, p);
		} else {
			// Enqueue the packet until the key is established
			waiting_queue.push(p);
		}
	}
}

void
UwBB84::chooseRandomBasis()
{
	basis.clear();
	for (int i = 0; i < 4 * n; i++) {
		double random = RNG::defaultrng()->uniform_double();
		basis.push_back(random < 0.5 ? PolarizationBasis::COMPUTATIONAL
									 : PolarizationBasis::HADAMARD);
	}
}

void
UwBB84::sendPolarizations()
{
	if (quantum_timer_.status() == TimerHandler::TIMER_PENDING) {
		quantum_timer_.cancel();
	}

	polarizations.clear();
	for (int i = 0; i < 4 * n; i++) {
		double random = RNG::defaultrng()->uniform_double();
		polarizations.push_back(random < 0.5);
	}

	next_state_idx = 0;
	tx_debug_stream.clear();
	reconc_ready = false;
	state = ProtocolState::WAIT_BASIS;

	sendNextPolarization();
}

void
UwBB84::sendNextPolarization()
{
	const int i = next_state_idx;

	tx_debug_stream += stateSymbol(basis.at(i), polarizations.at(i));

	Packet *p = Packet::alloc();

	hdr_cmn *cmn = HDR_CMN(p);
	hdr_uwquantum *qnt = HDR_UWQUANTUM(p);

	cmn->uid() = i;
	cmn->ptype() = PT_UWQUANTUM;
	cmn->direction() = hdr_cmn::DOWN;
	cmn->timestamp() = NOW;
	cmn->size() = 1;

	qnt->basis = basis.at(i);
	qnt->polarization_state = polarizations.at(i);

	sendDown(quantum_layer_id, p);

	next_state_idx++;
	if (next_state_idx < 4 * n) {
		// States are sent one at a time:
		// simultaneous states would overlap on the optical channel
		quantum_timer_.resched(quantum_interval);
	} else {
		printOnLog(Logger::LogLevel::INFO,
				"UWBB84",
				"sendNextPolarization::sent " + std::to_string(4 * n) +
						" quantum states");

		printOnLog(Logger::LogLevel::DEBUG,
				"UWBB84",
				"sendNextPolarization::quantum states sent: " +
						tx_debug_stream);
	}
}

void
UwBB84::sendBasis()
{
	Packet *p = Packet::alloc();

	hdr_cmn *cmn = HDR_CMN(p);
	hdr_uwudp *uwudp = HDR_UWUDP(p);
	hdr_uwip *uwiph = HDR_UWIP(p);
	hdr_basis *bas = HDR_BASIS(p);

	cmn->uid() = 1;
	cmn->ptype() = PT_BASIS;
	cmn->direction() = hdr_cmn::DOWN;
	cmn->timestamp() = NOW;
	// Nominal size: 2 bits per basis (C, H, UNKNOWN), session id and MAC
	cmn->size() = (2 * 4 * n + 7) / 8 + sizeof(bas->session_id) + BB84_MAC_LEN;

	uwudp->dport() = port_num;
	uwiph->daddr() = static_cast<uint8_t>(dst_addr);

	std::string debug_stream;
	for (int i = 0; i < 4 * n; i++) {
		debug_stream += basisSymbol(basis.at(i));
	}
	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"sendBasis::finished with a packet size of " +
					std::to_string(cmn->size()) + " bytes");

	printOnLog(Logger::LogLevel::DEBUG,
			"UWBB84",
			"sendBasis::basis sent: " + debug_stream);

	std::copy(basis.begin(), basis.end(), bas->basis);

	bas->session_id = session_id;
	basisMac(session_id, basis.data(), bas->mac);

	sendDown(classical_layer_id, p);
}

void
UwBB84::sendReconc()
{
	Packet *p = Packet::alloc();

	hdr_cmn *cmn = HDR_CMN(p);
	hdr_uwudp *uwudp = HDR_UWUDP(p);
	hdr_uwip *uwiph = HDR_UWIP(p);
	hdr_reconc *rec = HDR_RECONC(p);

	cmn->uid() = 2;
	cmn->ptype() = PT_RECONC;
	cmn->direction() = hdr_cmn::DOWN;
	cmn->timestamp() = NOW;
	// Nominal size: mask, syndrome and tag in bits, session id and MAC
	cmn->size() = (4 * n + syndrome_bits + 32 + 7) / 8 +
			sizeof(rec->session_id) + BB84_MAC_LEN;

	uwudp->dport() = port_num;
	uwiph->daddr() = static_cast<uint8_t>(dst_addr);

	memset(rec, 0, sizeof(hdr_reconc));
	for (int i = 0; i < 4 * n; i++) {
		rec->match_mask[i] = reconc_mask[i];
	}
	for (int j = 0; j < syndrome_bits; j++) {
		rec->syndrome[j] = reconc_syndrome[j];
	}
	rec->tag = reconc_tag;
	rec->session_id = session_id;
	memcpy(rec->mac, reconc_mac, BB84_MAC_LEN);

	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"sendReconc::reconciliation sent with a packet size of " +
					std::to_string(cmn->size()) + " bytes");

	sendDown(classical_layer_id, p);
}

void
UwBB84::handleBasis(Packet *p)
{
	hdr_basis *bas = HDR_BASIS(p);

	// Authenticate Bob's message before looking at its content
	uint8_t expected[BB84_MAC_LEN];
	basisMac(bas->session_id, bas->basis, expected);
	if (CRYPTO_memcmp(expected, bas->mac, BB84_MAC_LEN) != 0) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"handleBasis::authentication failed, packet dropped");
		return;
	}

	// Bob retransmitted his bases: my answer was lost, send it again unchanged
	if (state == ProtocolState::ESTABLISHED && reconc_ready) {
		if (bas->session_id == session_id) {
			sendReconc();
		}
		return;
	}
	if (state != ProtocolState::WAIT_BASIS || next_state_idx < 4 * n) {
		return;
	}

	session_id = bas->session_id;

	reconc_mask.assign(4 * n, false);
	sifted_key.clear();

	int matching = 0;
	int non_matching = 0;
	std::string debug_stream;
	for (int i = 0; i < 4 * n; i++) {
		// Bob's UNKNOWN (lost state) never matches Alice's basis
		if (bas->basis[i] == basis.at(i)) {
			matching++;
			debug_stream += "y";
			reconc_mask[i] = true;
			sifted_key.push_back(polarizations.at(i));
		} else {
			non_matching++;
			debug_stream += "n";
		}
	}
	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"handleBasis::"
			"received a total of " +
					std::to_string(matching) +
					" matching basis "
					"and " +
					std::to_string(non_matching) + " non-matching ones");

	printOnLog(Logger::LogLevel::DEBUG,
			"UWBB84",
			"handleBasis::basis matching: " + debug_stream);

	if ((int) sifted_key.size() < reconc_block) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"handleBasis::"
				"sifted key shorter than reconc_block_, increase n_");
		state = ProtocolState::ERROR;
		return;
	}

	// Alice's reconciled key is the first reconc_block bits of her sifted key
	reconciled_key.assign(
			sifted_key.begin(), sifted_key.begin() + reconc_block);

	reconc_syndrome = ldpc().syndrome(reconciled_key);

	uint8_t digest[32];
	hashLabeled("TAG", reconciled_key, digest);
	memcpy(&reconc_tag, digest, sizeof(reconc_tag));

	reconcMac(session_id,
			bas->basis,
			reconc_mask,
			reconc_syndrome,
			reconc_tag,
			reconc_mac);

	reconc_ready = true;

	// The answer is sent before the key is used,
	// so it precedes the encrypted traffic
	sendReconc();
	matched_total = (int) sifted_key.size();
	logReconcMetrics(true, true);
	distillKey();
}

void
UwBB84::handleReconc(Packet *p)
{
	hdr_reconc *rec = HDR_RECONC(p);

	// Authenticate Alice's message: a forged packet must not stop the
	// retransmissions
	std::vector<bool> mask(rec->match_mask, rec->match_mask + 4 * n);
	std::vector<bool> syn_a(rec->syndrome, rec->syndrome + syndrome_bits);

	uint8_t expected[BB84_MAC_LEN];
	reconcMac(session_id, basis.data(), mask, syn_a, rec->tag, expected);
	if (rec->session_id != session_id ||
			CRYPTO_memcmp(expected, rec->mac, BB84_MAC_LEN) != 0) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"handleReconc::authentication failed, packet dropped");
		return;
	}

	// Alice answered: Bob does not need to retransmit his bases anymore
	stopRepeatedMessage();

	matched_total =
			(int) std::count(rec->match_mask, rec->match_mask + 4 * n, true);

	// Bob's sifted key: his bits where the bases match
	// (the mask is the same as Alice's)
	sifted_key.clear();
	for (int i = 0; i < 4 * n && (int) sifted_key.size() < reconc_block; i++) {
		if (rec->match_mask[i]) {
			sifted_key.push_back(polarizations.at(i));
		}
	}
	if ((int) sifted_key.size() < reconc_block) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"handleReconc::not enough matching bits");
		state = ProtocolState::ERROR;
		return;
	}

	// H * (x_A xor x_B) = syndrome_A xor syndrome_B: decode the error pattern
	std::vector<bool> syn_b = ldpc().syndrome(sifted_key);
	std::vector<bool> diff(syndrome_bits);
	for (int j = 0; j < syndrome_bits; j++) {
		diff[j] = (syn_a[j] != syn_b[j]);
	}

	std::vector<bool> err;
	bool decoded = ldpc().decode(diff, reconc_qber, err, &decoder_iterations);

	// Reconciled key: Bob's sifted key with the errors corrected
	errors_corrected = 0;
	reconciled_key = sifted_key;
	if (decoded) {
		for (int i = 0; i < reconc_block; i++) {
			errors_corrected += err[i] ? 1 : 0;
			reconciled_key[i] = (reconciled_key[i] != err[i]);
		}
	}

	// The tag confirms that Bob's key is now identical to Alice's
	uint8_t digest[32];
	hashLabeled("TAG", reconciled_key, digest);
	uint32_t tag;
	memcpy(&tag, digest, sizeof(tag));
	const bool tag_ok = (tag == rec->tag);

	logReconcMetrics(decoded, tag_ok);

	if (!decoded || tag != rec->tag) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"handleReconc::reconciliation failed");
		state = ProtocolState::ERROR;
		return;
	}

	distillKey();
}

void
UwBB84::handleQuantumState(Packet *p)
{
	if (state == ProtocolState::NOT_INITIALIZED) {
		t_first_pol_rx = NOW;
		polarizations.assign(4 * n, false);
		received.assign(4 * n, false);
		state = ProtocolState::WAIT_POLARIZATIONS;
	} else if (state != ProtocolState::WAIT_POLARIZATIONS) {
		return;
	}

	const int uid = HDR_CMN(p)->uid();
	if (uid < 0 || uid >= 4 * n) {
		return;
	}

	polarizations[uid] = HDR_UWQUANTUM(p)->polarization_state;
	received[uid] = true;

	if (uid == 4 * n - 1) {
		finalizeQuantumPhase();
	} else {
		// If the last states are lost, the timeout closes the quantum phase
		quantum_timer_.resched(quantum_timeout);
	}
}

void
UwBB84::finalizeQuantumPhase()
{
	if (state != ProtocolState::WAIT_POLARIZATIONS) {
		return;
	}
	if (quantum_timer_.status() == TimerHandler::TIMER_PENDING) {
		quantum_timer_.cancel();
	}

	int handled_states = 0;
	std::string debug_stream;
	for (int i = 0; i < 4 * n; i++) {
		if (received[i]) {
			handled_states++;
			debug_stream += stateSymbol(basis.at(i), polarizations[i]);
		} else {
			// A lost state never matches Alice's basis
			basis[i] = PolarizationBasis::UNKNOWN;
			debug_stream += '-';
		}
	}
	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"finalizeQuantumPhase::handled a total of " +
					std::to_string(handled_states) + " states");

	printOnLog(Logger::LogLevel::DEBUG,
			"UWBB84",
			"finalizeQuantumPhase::quantum states received: " + debug_stream);

	// Bob sends his bases and retransmits them until
	// Alice's reconciliation message arrives

	// Random identifier of this run, it binds Alice's answer to Bob's request
	const uint64_t high =
			(uint64_t) (RNG::defaultrng()->uniform_double() * 4294967296.0);
	const uint64_t low =
			(uint64_t) (RNG::defaultrng()->uniform_double() * 4294967296.0);
	session_id = (high << 32) | low;

	state = ProtocolState::WAIT_RECONC;
	sendRepeatedMessage(&UwBB84::sendBasis);
}

void
UwBB84::basisMac(uint64_t sid, const PolarizationBasis *bases,
		uint8_t mac[BB84_MAC_LEN]) const
{
	// The direction label prevents a message from being reflected to its sender
	std::vector<uint8_t> data = {'B', '2', 'A'};
	appendUint64BE(data, sid);
	for (int i = 0; i < 4 * n; i++) {
		data.push_back((uint8_t) bases[i]);
	}
	computeMac(auth_key, data, mac);
}

void
UwBB84::reconcMac(uint64_t sid, const PolarizationBasis *bob_bases,
		const std::vector<bool> &mask, const std::vector<bool> &syn,
		uint32_t tag, uint8_t mac[BB84_MAC_LEN]) const
{
	std::vector<uint8_t> data = {'A', '2', 'B'};
	appendUint64BE(data, sid);
	for (int i = 0; i < 4 * n; i++) {
		data.push_back((uint8_t) bob_bases[i]);
	}
	for (bool b : mask) {
		data.push_back(b ? 1 : 0);
	}
	for (bool b : syn) {
		data.push_back(b ? 1 : 0);
	}
	appendUint64BE(data, tag);
	computeMac(auth_key, data, mac);
}

bool
UwBB84::checkReconcParams()
{
	const int tag_bits = 32;

	if (reconc_block <= 0 || syndrome_bits <= 0 || 4 * n > BB84_MAX_STATES ||
			syndrome_bits > MAX_SYNDROME_BITS) {
		return false;
	}

	// The syndrome and the tag are public:
	// their bits must be removed from the key
	return reconc_block - syndrome_bits - tag_bits >=
			(int) (8 * DISTILLED_KEY_LEN);
}

void
UwBB84::distillKey()
{
	// Privacy amplification:
	// two labeled SHA-256 digests, the first DISTILLED_KEY_LEN bytes are used
	uint8_t digest[64];
	hashLabeled("KEY0", reconciled_key, digest);
	hashLabeled("KEY1", reconciled_key, digest + 32);
	distilled_key.assign(digest, digest + DISTILLED_KEY_LEN);

	state = ProtocolState::ESTABLISHED;
	sendBufferedPackets();
}

void
UwBB84::symmetricEncrypt(Packet *p)
{
	hdr_DATA_APPLICATION *app = HDR_DATA_APPLICATION(p);

	const int plaintext_len = app->payload_size();
	if (plaintext_len < 0) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricEncrypt::Invalid plaintext length");
		return;
	}

	// Each node writes with its own key
	const uint8_t *key =
			(role == Role::ALICE) ? aliceWriteKey() : bobWriteKey();
	const uint8_t *salt = (role == Role::ALICE) ? aliceWriteIv() : bobWriteIv();

	uint8_t nonce[12];
	uint8_t aad[10];
	uint8_t tag[16];
	buildGcmInputs(salt, app->sn(), plaintext_len, nonce, aad);

	std::vector<uint8_t> ciphertext(plaintext_len);

	EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
	if (!ctx) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricEncrypt::EVP_CIPHER_CTX_new failed");
		return;
	}

	int len = 0;
	int ciphertext_len = 0;
	bool ok = true;

	ok = ok &&
			(EVP_EncryptInit_ex(
					 ctx, EVP_aes_128_gcm(), nullptr, nullptr, nullptr) == 1);
	ok = ok &&
			(EVP_CIPHER_CTX_ctrl(
					 ctx, EVP_CTRL_GCM_SET_IVLEN, sizeof(nonce), nullptr) == 1);
	ok = ok && (EVP_EncryptInit_ex(ctx, nullptr, nullptr, key, nonce) == 1);
	ok = ok && (EVP_EncryptUpdate(ctx, nullptr, &len, aad, sizeof(aad)) == 1);
	ok = ok &&
			(EVP_EncryptUpdate(ctx,
					 ciphertext.data(),
					 &len,
					 reinterpret_cast<const uint8_t *>(app->payload_msg),
					 plaintext_len) == 1);
	ciphertext_len = len;
	ok = ok &&
			(EVP_EncryptFinal_ex(
					 ctx, ciphertext.data() + ciphertext_len, &len) == 1);
	ciphertext_len += len;
	ok = ok &&
			(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, sizeof(tag), tag) ==
					1);

	EVP_CIPHER_CTX_free(ctx);

	if (!ok || ciphertext_len != plaintext_len) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricEncrypt::AES-128-GCM encryption failed");
		return;
	}

	const int protected_len = plaintext_len + sizeof(tag);

	memcpy(app->payload_msg, ciphertext.data(), ciphertext_len);
	memcpy(app->payload_msg + ciphertext_len, tag, sizeof(tag));

	app->payload_size_ = protected_len;

	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"symmetricEncrypt::Protected payload size updated from " +
					std::to_string(plaintext_len) + " to " +
					std::to_string(protected_len));
}

bool
UwBB84::symmetricDecrypt(Packet *p)
{
	hdr_DATA_APPLICATION *app = HDR_DATA_APPLICATION(p);

	const int protected_len = app->payload_size();
	if (protected_len < 16) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricDecrypt::Protected payload too short");
		return false;
	}
	const int ciphertext_len = protected_len - 16;

	// The sender's key is the opposite one
	const uint8_t *key =
			(role == Role::ALICE) ? bobWriteKey() : aliceWriteKey();
	const uint8_t *salt = (role == Role::ALICE) ? bobWriteIv() : aliceWriteIv();

	uint8_t nonce[12];
	uint8_t aad[10];
	uint8_t tag[16];
	buildGcmInputs(salt, app->sn(), ciphertext_len, nonce, aad);

	std::vector<uint8_t> plaintext(ciphertext_len);
	memcpy(tag, app->payload_msg + ciphertext_len, sizeof(tag));

	EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
	if (!ctx) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricDecrypt::EVP_CIPHER_CTX_new failed");
		return false;
	}

	int len = 0;
	int plaintext_len = 0;
	bool ok = true;

	ok = ok &&
			(EVP_DecryptInit_ex(
					 ctx, EVP_aes_128_gcm(), nullptr, nullptr, nullptr) == 1);
	ok = ok &&
			(EVP_CIPHER_CTX_ctrl(
					 ctx, EVP_CTRL_GCM_SET_IVLEN, sizeof(nonce), nullptr) == 1);
	ok = ok && (EVP_DecryptInit_ex(ctx, nullptr, nullptr, key, nonce) == 1);
	ok = ok && (EVP_DecryptUpdate(ctx, nullptr, &len, aad, sizeof(aad)) == 1);
	ok = ok &&
			(EVP_DecryptUpdate(ctx,
					 plaintext.data(),
					 &len,
					 reinterpret_cast<const uint8_t *>(app->payload_msg),
					 ciphertext_len) == 1);
	plaintext_len = len;
	ok = ok &&
			(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, sizeof(tag), tag) ==
					1);
	ok = ok &&
			(EVP_DecryptFinal_ex(ctx, plaintext.data() + plaintext_len, &len) >
					0);
	plaintext_len += len;

	EVP_CIPHER_CTX_free(ctx);

	if (!ok || plaintext_len != ciphertext_len) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"symmetricDecrypt::AES-128-GCM authentication failed");
		return false;
	}

	memcpy(app->payload_msg, plaintext.data(), plaintext_len);
	app->payload_size_ = plaintext_len;

	printOnLog(Logger::LogLevel::INFO,
			"UWBB84",
			"symmetricDecrypt::"
			"Recovered plaintext size updated "
			"from " +
					std::to_string(protected_len) + " to " +
					std::to_string(plaintext_len));
	return true;
}

void
UwBB84::sendRepeatedMessage(void (UwBB84::*func)())
{
	sender_func = func;
	retransmissions_done = 0;
	current_timeout = retransmit_timeout;
	sender_active = true;

	if (retransmission_timer_.status() == TimerHandler::TIMER_PENDING) {
		retransmission_timer_.cancel();
	}
	sendCurrentMessage();
}

void
UwBB84::sendCurrentMessage()
{
	if (!sender_active || sender_func == nullptr) {
		return;
	}

	if (retransmissions_done > max_retransmissions) {
		printOnLog(Logger::LogLevel::ERROR,
				"UWBB84",
				"sendCurrentMessage::"
				"classical packet max retransmissions reached, aborting");
		state = ProtocolState::ERROR;
		sender_active = false;
		return;
	}

	(this->*sender_func)();
	retransmissions_done++;

	// Exponential backoff
	retransmission_timer_.resched(current_timeout);
	current_timeout *= 2.0;
}

void
UwBB84::onQuantumTimer()
{
	if (role == Role::ALICE) {
		sendNextPolarization();
	} else if (role == Role::BOB) {
		// No more states arrived:
		// close the quantum phase with what was received
		finalizeQuantumPhase();
	}
}

void
UwBB84::stopRepeatedMessage()
{
	sender_active = false;
	if (retransmission_timer_.status() == TimerHandler::TIMER_PENDING) {
		retransmission_timer_.cancel();
	}
}

void
UwBB84::sendBufferedPackets()
{
	while (!waiting_queue.empty()) {
		Packet *p = waiting_queue.front();
		waiting_queue.pop();

		symmetricEncrypt(p);
		sendDown(classical_layer_id, p);
	}
}

void
UwBB84::logReconcMetrics(bool decoded, bool tag_ok)
{
	const int tag_bits = 32;
	const int leaked_bits = syndrome_bits + tag_bits;
	const int secret_bits = 8 * DISTILLED_KEY_LEN;

	std::ostringstream os;
	os << "RECONC role=" << (role == Role::ALICE ? "Alice" : "Bob")
	   << " sent=" << 4 * n << " matched=" << matched_total
	   << " block=" << reconc_block << " syndrome_bits=" << syndrome_bits
	   << " leaked_bits=" << leaked_bits << " secret_bits=" << secret_bits
	   << " secret_per_state=" << (double) secret_bits / (4 * n);

	if (role == Role::BOB) {
		const int received_count =
				(int) std::count(received.begin(), received.end(), true);
		os << " received=" << received_count
		   << " lost=" << 4 * n - received_count << " sifting_ratio="
		   << (received_count > 0 ? (double) matched_total / received_count
								  : 0.0)
		   << " decoded=" << decoded << " tag_ok=" << tag_ok
		   << " iterations=" << decoder_iterations
		   << " basis_tx=" << retransmissions_done
		   << " latency=" << NOW - t_first_pol_rx;

		if (decoded) {
			const double qber = (double) errors_corrected / reconc_block;
			const double min_leak = reconc_block * binaryEntropy(qber);
			os << " errors=" << errors_corrected << " qber=" << qber;
			if (min_leak > 0.0) {
				os << " f_syndrome=" << syndrome_bits / min_leak
				   << " f_total=" << leaked_bits / min_leak;
			}
		}
	}

	printOnLog(Logger::LogLevel::INFO, "UWBB84", os.str());
}
