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

/**
 * @file   uwdflooding.cpp
 * @author Mikhail Kuznetsov
 * @version 1.0.0
 *
 * \brief Implements UwDflooding class: DFlood (Rules 1-8).
 *
 * DFlood: R. Otnes, S. Haavik, "Duplicate reduction with adaptive backoff for a
 * flooding-based underwater network protocol", OCEANS 2013 MTS/IEEE Bergen.
 *
 */

#ifndef UWDFLOODING_H
#define UWDFLOODING_H

#include "uwdflooding-hdr.h"

#include <timer-handler.h>
#include <uwcbr-module.h>
#include <uwip-clmsg.h>
#include <uwip-module.h>

#include "mphy.h"
#include "packet.h"
#include <module.h>
#include <tclcl.h>

#include <map>
#include <rng.h>
#include <stdint.h>

class UwdfloodingHandler;

/**
 * UwDflooding class is used to represent the routing layer of a node.
 */
class UwDflooding : public Module
{

public:
	friend class UwdfloodingHandler;

	/**
	 * Constructor of UwDflooding class.
	 */
	UwDflooding();

	/**
	 * Destructor of UwDflooding class.
	 */
	virtual ~UwDflooding();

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
	 * Forward a packet after timer expiration.
	 *
	 * @param p Packet to forward.
	 */
	void doForward(Packet *p);

	/**
	 * Schedules, delays or cancels the relay of a received copy.
	 *
	 * @param p Received copy; it is freed.
	 */
	void processCopy(Packet *p);

private:
	/**
	 * State of one packet on this node. A packet is identified by the pair
	 * (source address, uid).
	 */
	struct packet_state {
		uint8_t hop = 0; /**< Smallest hop counter received. */
		double nd = 0; /**< Number of duplicates received with a higher hop
						  counter. */
		double timestamp = 0.0; /**< Time of the first copy: duplicates are
								   counted within t_dupl_ from it. */
		bool notified = false; /**< True if this node is the destination and
								  has already sent the notification and
								  delivered the packet to the upper
								  layers; later copies are discarded. */
		UwdfloodingHandler *timer = nullptr; /**< Relay timer; after the first
												copy nullptr means the
												packet is already relayed or
												the relay cancelled. */
	};

	typedef std::map<uint16_t, packet_state>
			map_packet_states; /**< Typedef for the states of the packets of
								  one source (uid, packet_state). */
	typedef std::map<uint8_t, map_packet_states>
			map_source_states; /**< Typedef for the states of the packets of
								  all sources (saddr, map_packet_states). */

	uint8_t ipAddr_; /**< IP address of this node. */
	long packets_forwarded_; /**< Number of packets relayed by this node. */
	double t_max_; /**< Maximum delay before a relay [s]. */
	double t_min_; /**< Minimum delay before a relay [s]. */
	double n_dupl_; /**< Threshold on the number of duplicates */
	double t_dupl_; /**< Active time window after the first copy for counting
						 duplicates [s]. */
	map_source_states packet_states_; /**< States of all the packets received
										 by this node. */

	/**
	 * Not copyable
	 */
	UwDflooding(const UwDflooding &) = delete;
	UwDflooding &operator=(const UwDflooding &) = delete;
};

class UwdfloodingHandler : public TimerHandler
{
public:
	UwdfloodingHandler(UwDflooding *m, Packet *p);
	virtual ~UwdfloodingHandler();
	Packet *pkt() const;

protected:
	void expire(Event *e);

private:
	UwDflooding *module_;
	Packet *pkt_;
};

#endif // UWDFLOODING_H