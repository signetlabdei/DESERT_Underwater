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
 * @file uwbb84.h
 * @author Davide Costa
 * \version 1.0.0
 * \brief  Header of the class responsible for the BB84 protocol.
 */

#ifndef UWBB84_MODULE_H
#define UWBB84_MODULE_H

#include "uwApplication_module.h"
#include "uwip-module.h"
#include "uwquantum.h"
#include "uwudp-module.h"

#include "basis-hdr.h"
#include "reconc-hdr.h"
#include "uwbb84-ldpc.h"

#include <module.h>
#include <timer-handler.h>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <cctype>
#include <memory>
#include <queue>
#include <sstream>
#include <vector>

/**
 * Alice: Chooses 4n random bases and 4n random polarization states
 * Bob:   Chooses 4n random bases
 * Alice: Sends the 4n polarization states through the quantum channel,
 *        one every quantum_interval_
 * Bob:   Measures the states; the lost ones are marked UNKNOWN in his bases
 * Bob:   Sends his bases through the classical channel
 *        (retransmitted until Alice answers)
 * Alice: Sends a single reconciliation message:
 *        match mask, LDPC syndrome and verification tag
 * Bob:   Sifts the key, corrects it with the syndrome and verifies the tag
 * Both:  Derive the symmetric keys from the reconciled key
 *        (privacy amplification)
 */

enum class ProtocolState {
	NOT_INITIALIZED,
	WAIT_POLARIZATIONS, /**< Bob: receiving the quantum states */
	WAIT_BASIS, /**< Alice: waiting for Bob's bases */
	WAIT_RECONC, /**< Bob: waiting for Alice's reconciliation message */
	ESTABLISHED,
	ERROR
};

enum class Role { UNKNOWN, ALICE, BOB };

class UwBB84;

/**
 * Timer that invokes a member function of UwBB84 when it expires.
 */
class UwBB84Timer : public TimerHandler
{
public:
	explicit UwBB84Timer(UwBB84 *m, void (UwBB84::*callback)())
		: TimerHandler()
		, module_(m)
		, callback_(callback)
	{
	}

protected:
	void expire(Event *e) override;

private:
	UwBB84 *module_;
	void (UwBB84::*callback_)();
};

class UwBB84 : public Module
{
public:
	/**
	 * Constructor of UwBB84 class.
	 */
	UwBB84();

	/**
	 * Destructor of UwBB84 class.
	 */
	virtual ~UwBB84();

	/**
	 * TCL command interpreter. It implements the following OTCL methods:
	 *
	 * @param argc Number of arguments in <i>argv</i>.
	 * @param argv Array of strings which are the command parameters
	 * @return TCL_OK or TCL_ERROR whether the command has been dispatched
	 *successfully or not.
	 *
	 **/
	virtual int command(int argc, const char *const *argv) override;

	/**
	 * Performs the reception of packets from upper and lower layers.
	 *
	 * @param Packet* Pointer to the packet will be received.
	 */
	virtual void recv(Packet *) override;

	/**
	 * Performs the reception of packets from upper and lower layers.
	 *
	 * @param Packet* Pointer to the packet will be received.
	 * @param int Identifier of the module that sent the packet.
	 */
	virtual void recv(Packet *, int) override;

	/**
	 * Sends the current message loaded in the module instance
	 */
	void sendCurrentMessage();

	/**
	 * Quantum timer callback:
	 * Alice sends the next state, Bob closes the quantum phase
	 */
	void onQuantumTimer();

protected:
	/**
	 * Fills the basis vector with 4n random bases
	 */
	void chooseRandomBasis();

	/**
	 * Alice:
	 * chooses the 4n polarization states and starts sending them
	 */
	void sendPolarizations();

	/**
	 * Alice:
	 * sends the next quantum state, then waits for Bob's bases
	 */
	void sendNextPolarization();

	/**
	 * Bob:
	 * sends his bases through the classical channel
	 */
	void sendBasis();

	/**
	 * Alice:
	 * sends the reconciliation message (match mask, syndrome, tag)
	 */
	void sendReconc();

	/**
	 * Alice:
	 * sifts the key with Bob's bases and answers with the reconciliation
	 *
	 * @param Packet* Pointer to the packet to analyze.
	 */
	void handleBasis(Packet *p);

	/**
	 * Bob:
	 * sifts the key, corrects it with Alice's syndrome and verifies the tag
	 *
	 * @param Packet* Pointer to the packet to analyze.
	 */
	void handleReconc(Packet *p);

	/**
	 * Bob:
	 * stores the polarization state carried by a quantum packet
	 *
	 * @param Packet* Pointer to the packet to analyze.
	 */
	void handleQuantumState(Packet *p);

	/**
	 * Bob:
	 * closes the quantum phase, marks the lost states and sends his bases
	 */
	void finalizeQuantumPhase();

	/**
	 * Checks that the reconciliation parameters fit
	 * in the headers and leave enough key bits
	 *
	 * @return True if the parameters are valid
	 */
	bool checkReconcParams();

	/**
	 * Privacy amplification: derives distilled_key from
	 * reconciled_key and establishes the protocol
	 */
	void distillKey();

	/**
	 * Encrypts the application payload of a message
	 *
	 * @param Packet* Pointer to the packet to encrypt.
	 */
	void symmetricEncrypt(Packet *p);

	/**
	 * Decrypts the application payload of a message
	 *
	 * @param Packet* Pointer to the packet to decrypt.
	 * @return True if the payload has been authenticated and decrypted
	 */
	bool symmetricDecrypt(Packet *p);

	/**
	 * Sends a periodic generic message
	 *
	 * @param func Function to invoke.
	 */
	void sendRepeatedMessage(void (UwBB84::*func)());

	/**
	 * Stops the periodic message loaded in the module instance
	 */
	void stopRepeatedMessage();

	/**
	 * Sends the packets generated before the key establishment
	 */
	void sendBufferedPackets();

	/**
	 * Logs the reconciliation metrics of this node
	 *
	 * @param decoded True if the LDPC decoder converged (always true for Alice)
	 * @param tag_ok True if the tag matched (always true for Alice)
	 */
	void logReconcMetrics(bool decoded, bool tag_ok);

private:
	/**
	 * Computes the authentication tag of Bob's message
	 *
	 * @param sid Session identifier
	 * @param bases Bob's bases, 4n elements
	 * @param mac Output tag of BB84_MAC_LEN bytes
	 */
	void basisMac(uint64_t sid, const PolarizationBasis *bases,
			uint8_t mac[BB84_MAC_LEN]) const;

	/**
	 * Computes the authentication tag of Alice's message. It also covers Bob's
	 * bases, so the answer is bound to the request it replies to.
	 *
	 * @param sid Session identifier
	 * @param bob_bases Bob's bases, 4n elements
	 * @param mask Match mask
	 * @param syn Syndrome
	 * @param tag Verification tag of the key block
	 * @param mac Output tag of BB84_MAC_LEN bytes
	 */
	void reconcMac(uint64_t sid, const PolarizationBasis *bob_bases,
			const std::vector<bool> &mask, const std::vector<bool> &syn,
			uint32_t tag, uint8_t mac[BB84_MAC_LEN]) const;

	// Layout of distilled_key: [bob key | alice key | bob iv | alice iv]
	enum : size_t {
		KEY_LEN = 16,
		IV_LEN = 4,
		DISTILLED_KEY_LEN = 2 * KEY_LEN + 2 * IV_LEN
	};

	const uint8_t *
	bobWriteKey() const
	{
		return distilled_key.data();
	}
	const uint8_t *
	aliceWriteKey() const
	{
		return distilled_key.data() + KEY_LEN;
	}
	const uint8_t *
	bobWriteIv() const
	{
		return distilled_key.data() + 2 * KEY_LEN;
	}
	const uint8_t *
	aliceWriteIv() const
	{
		return distilled_key.data() + 2 * KEY_LEN + IV_LEN;
	}

	SyndromeLdpc &
	ldpc()
	{
		if (!ldpc_) {
			ldpc_.reset(new SyndromeLdpc(reconc_block, syndrome_bits));
		}
		return *ldpc_;
	}

	UwQuantum *quantum_module; /**< Pointer to the quantum layer */

	int quantum_layer_id; /**< Identifier of the quantum layer */
	int classical_layer_id; /**< Identifier of the classical layer */

	int n; /**< Number of quantum states for BB84 is 4n */
	ProtocolState state; /**< Current progression state of the BB84 */
	Role role; /**< Role of the current node (Alice or Bob) */

	std::vector<bool> polarizations; /**< Chosen (Alice) or measured (Bob)
										quantum polarizations */
	std::vector<bool> received; /**< Bob: true if the i-th quantum state has
								   been received */
	std::vector<PolarizationBasis>
			basis; /**< Chosen basis for quantum preparation or measurement */

	std::vector<bool> sifted_key; /**< Bits where Alice's preparation basis
									 matched Bob's measurement basis */
	std::vector<bool> reconciled_key; /**< Sifted key after error correction
										 (first reconc_block bits) */
	std::vector<uint8_t> distilled_key; /**< Key material produced after privacy
										   amplification */

	std::queue<Packet *> waiting_queue; /**< Packets waiting to be sent until
										   the key is established */

	// Authentication
	uint64_t session_id; /**< Identifier of the current run, chosen by Bob */
	std::vector<uint8_t> auth_key; /**< Pre-shared key that authenticates the
									  classical messages */
	uint8_t reconc_mac[BB84_MAC_LEN]; /**< Alice: authentication tag of the
										 reconciliation message */

	// Reconciliation
	int reconc_block; /**< Number of key bits of the reconciled block */
	int syndrome_bits; /**< Number of syndrome bits */
	double reconc_qber; /**< Expected QBER, used by the LDPC decoder */
	bool reconc_ready; /**< Alice: reconciliation message already computed */
	std::vector<bool>
			reconc_mask; /**< Alice: positions where the bases match */
	std::vector<bool> reconc_syndrome; /**< Alice: syndrome of the key block */
	uint32_t reconc_tag; /**< Alice: verification tag of the key block */
	std::unique_ptr<SyndromeLdpc> ldpc_; /**< LDPC code, built on first use */

	// Info to resend the classical packet
	int port_num; /**< UDP destination port of the classical packet */
	int dst_addr; /**< IP destination address of the classical packet */
	double retransmit_timeout; /**< Retransmission timeout in seconds */
	int max_retransmissions; /**< Number of retransmissions before failing */
	int retransmissions_done; /**< Current number of retransmissions done */
	void (UwBB84::*sender_func)(); /**< Function to send the classical packet */
	double current_timeout; /**< Current retransmission timeout for the timer */
	bool sender_active; /**< True while a message is being retransmitted */
	UwBB84Timer retransmission_timer_; /**< Timer used to retransmit the
										  classical packet */

	// Quantum phase
	double quantum_interval; /**< Seconds between consecutive quantum states */
	double quantum_timeout; /**< Bob: Silence that ends the quantum phase. */
	int next_state_idx; /**< Alice: index of the next quantum state to send */
	std::string
			tx_debug_stream; /**< Alice: quantum states sent so far (logging) */
	UwBB84Timer quantum_timer_; /**< Timer used in the quantum phase */

	int matched_total; /**< Positions where the bases matched */
	int errors_corrected; /**< Bob: bit errors found in the reconciled block */
	int decoder_iterations; /**< Bob: belief propagation iterations used */
	double t_first_pol_rx; /**< Bob: time of his first received state */
};

#endif // UWBB84_MODULE_H
