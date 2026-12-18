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
//

#ifndef UWCPDFLOODING_HDR_H
#define UWCPDFLOODING_HDR_H

#include <packet.h>

#define HDR_UWCPDFLOODING(p) (hdr_uwcpdflooding::access(p))

extern packet_t PT_UWCPDFLOODING;
extern packet_t PT_UWCPDFLOODING_NOTIFICATION;

/**
 * <i>hdr_uwcpdflooding</i> describes packets used by <i>UWCPDFLOODING</i>.
 * Every data frame carries the hop counter, the transmission number of its
 * sender and one reception record: which of the last 8 transmissions of
 * the neighbour rec_node_ the sender received. rec_node_ = 0 means no
 * record. Transmission numbers are sent mod 256.
 */
typedef struct hdr_uwcpdflooding {

	static const int bytes_ = 6; /**< Bytes added to ch->size(): hop_ (1) +
									prev_prev_hop_ (1) + tx_seq_ (1) +
									rec_node_ (1) + rec_last_ (1) +
									rec_map_ (1). */

	uint8_t hop_; /**< Count-up of hops. */
	uint8_t prev_prev_hop_; /**< Node from which the sender received the
							   packet, 0 if the sender is the source. */
	uint8_t tx_seq_; /**< Transmission number of the sender mod 256: the n-th
						transmission of a node carries n mod 256. */
	uint8_t rec_node_; /**< Node the record is about, 0 if there is no
						  record. */
	uint8_t rec_last_; /**< Newest transmission number (mod 256) of rec_node_
						  received by the sender: bit 0 of rec_map_ refers
						  to it. */
	uint8_t rec_map_; /**< Bit i is 1 if the sender received transmission
						 rec_last_ - i of rec_node_. */
	static int offset_; /**< Required by the PacketHeaderManager. */

	/**
	 * Reference to the hop_ variable.
	 */
	inline uint8_t &
	hop()
	{
		return hop_;
	}

	/**
	 * Reference to the offset_ variable.
	 */
	inline static int &
	offset()
	{
		return offset_;
	}

	/**
	 * Returns the <i>hdr_uwcpdflooding</i> header of a packet.
	 *
	 * @param p Packet.
	 * @return Pointer to the header.
	 */
	inline static struct hdr_uwcpdflooding *
	access(const Packet *p)
	{
		return (struct hdr_uwcpdflooding *) p->access(offset_);
	}
} hdr_uwcpdflooding;

#endif // UWCPDFLOODING_HDR_H