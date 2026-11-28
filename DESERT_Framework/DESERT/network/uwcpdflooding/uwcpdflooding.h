//
// Copyright (c) 2017 Regents of the SIGNET lab, University of Padova.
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
//

#ifndef UWCPDFLOODING_H
#define UWCPDFLOODING_H

#include "uwcpdflooding-hdr.h"

#include <module.h>
#include <packet.h>
#include <rng.h>
#include <timer-handler.h>
#include <uwip-module.h>

#include <map>
#include <stdint.h>

class UwcpdfloodingHandler;

/**
 * UwCPDflooding class is used to represent the routing layer of a node.
 * It combines DFlood+ (hop counter, duplicate counting, notification from
 * the destination) with Collective Flooding (Zhu et al., NSDI'10: coverage
 * probability CP_u(k), TE(u), U(u)); the link correlation is learned from
 * reception records carried by the data frames instead of hello messages.
 */
class UwCPDflooding : public Module
{

public:
	friend class UwcpdfloodingHandler;

	/**
	 * Constructor of UwCPDflooding class.
	 */
	UwCPDflooding();

	/**
	 * Destructor of UwCPDflooding class.
	 */
	virtual ~UwCPDflooding();

protected:
	/**
	 * TCL command interpreter.
	 *
	 * @param argc Number of arguments in <i>argv</i>.
	 * @param argv Array of strings which are the command parameters (Note that
	 * <i>argv[0]</i> is the name of the object).
	 * @return TCL_OK or TCL_ERROR whether the command has been dispatched
	 * successfully or not.
	 */
	virtual int command(int, const char *const *);

	/**
	 * Performs the reception of packets from upper and lower layers.
	 *
	 * @param Packet* Pointer to the packet will be received.
	 */
	virtual void recv(Packet *);

	/**
	 * Cross-Layer messages asynchronous interpreter. Used to get the linear
	 * SINR of the last received packet from the PHY (CLMSG_UWPHY_NEW).
	 *
	 * @param ClMessage* an instance of ClMessage that represent the message
	 * received and used for the answer.
	 * @return <i>0</i> if successful.
	 */
	virtual int recvAsyncClMsg(ClMessage *);

private:
	/**
	 * State of one packet on this node. A packet is identified by the pair
	 * (source address, uid).
	 */
	struct packet_state {
		uint8_t hop = 0; /**< Smallest hop counter received. */
		uint16_t nd = 0; /**< Number of duplicates received with a higher
							hop counter. */
		double timestamp = 0.0; /**< Time of the first copy: duplicates are
								   counted within t_dupl_ from it, and the
								   relay delay is counted from it. */
		double base = 0.0; /**< Base delay uniform(t_min_, t_max_), drawn
							  once at the first copy [s]. */
		bool notified = false; /**< True if this node is the destination and
								  has already sent the notification. */
		UwcpdfloodingHandler *timer = nullptr; /**< Relay timer; after the first
												  copy nullptr means the
												  packet is already relayed or
												  the relay cancelled. */
		std::map<uint8_t, double> coverage; /**< Coverage probability
											   CP_u(k) of this packet for
											   every neighbour k. */
	};

	typedef std::map<uint16_t, packet_state>
			map_packet_states; /**< Typedef for the states of the packets of
								  one source (uid, packet_state). */
	typedef std::map<uint8_t, map_packet_states>
			map_source_states; /**< Typedef for the states of the packets of
								  all sources (saddr, map_packet_states). */

	/**
	 * Reception record of the transmissions of one node: a bitmap and the
	 * transmission number its bit 0 refers to.
	 */
	struct rx_record {
		uint16_t last = 0; /**< Number of the newest transmission received:
							  bit 0 of bits refers to it. */
		uint64_t bits = 0; /**< Bit i is 1 if transmission last - i was
							  received. */
	};

	typedef std::map<uint8_t, rx_record>
			map_rx_records; /**< Typedef for the reception records of the
							   neighbours (v, rx_record). */

	uint8_t ipAddr_; /**< IP address of this node. */
	long packets_forwarded_; /**< Number of packets relayed by this node. */
	double t_min_; /**< Minimum base delay before a relay [s]. */
	double t_max_; /**< Maximum base delay before a relay [s]. */
	double n_dupl_; /**< Threshold on the number of duplicates, may be
					   non-integer. */
	double t_dupl_; /**< Time after the first copy within which duplicates
					   are counted [s]. */
	double alpha_; /**< Neighbour k is covered if CP_u(k) >= alpha_. */
	int min_known_; /**< m: a first copy is not relayed because all
					   neighbours are covered only if at least m neighbours
					   are known. */
	uint16_t tx_count_; /**< Number of data transmissions of this node so
							 far; the n-th transmission carries tx_seq_ = n. */
	double sinr_; /**< Linear SINR of the last received packet. */

	map_source_states packet_states_; /**< States of all the packets received
										 by this node. */
	std::map<uint8_t, double> link_quality_; /**< Link quality L(u,v) of
												every neighbour v; its keys
												are the neighbour set N(u). */
	map_rx_records my_records_; /**< Which transmissions of every neighbour
								   v this node received. */
	std::map<uint8_t, map_rx_records>
			reported_records_; /**< Records reported by every neighbour k:
								  which transmissions of v node k
								  received. */
	map_rx_records::const_iterator
			next_report_; /**< Neighbour whose record is attached to the next
							 transmission; it goes round my_records_. */

	/**
	 * Forward a packet after timer expiration.
	 *
	 * @param p Packet to forward.
	 */
	void doForward(Packet *p);

	/**
	 * Not copyable: packet_states_ holds raw pointers to the timers and to
	 * the stored packets, a copy would free them twice.
	 */
	UwCPDflooding(const UwCPDflooding &) = delete;
	UwCPDflooding &operator=(const UwCPDflooding &) = delete;
};

class UwcpdfloodingHandler : public TimerHandler
{
public:
	UwcpdfloodingHandler(UwCPDflooding *m, Packet *p);
	virtual ~UwcpdfloodingHandler();
	Packet *pkt() const;

protected:
	void expire(Event *e);

private:
	UwCPDflooding *module_;
	Packet *pkt_;
};

#endif // UWCPDFLOODING_H