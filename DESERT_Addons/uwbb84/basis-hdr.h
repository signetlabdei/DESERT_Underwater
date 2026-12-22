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
 * @file basis-hdr.h
 * @author Davide Costa
 * \version 1.0.0
 * \brief Provides the header description for basis packets.
 */

#ifndef HDR_BASIS_H
#define HDR_BASIS_H

#include "uwquantum-hdr.h"

#include <packet.h>

#define HDR_BASIS(p) hdr_basis::access(p)

/** Maximum number of quantum states (4n) of a BB84 run. */
constexpr int BB84_MAX_STATES = 10240;
/** Length in bytes of the MAC that authenticates the classical messages. */
constexpr int BB84_MAC_LEN = 16;

extern packet_t PT_BASIS;

typedef struct hdr_basis {

	static int offset_; /**< Required by the PacketHeaderManager. */

	uint64_t session_id; /**< Random identifier chosen by Bob, it binds Alice's
							answer to this message. */
	uint8_t mac[BB84_MAC_LEN]; /**< Authentication tag of the message. */

	PolarizationBasis
			basis[BB84_MAX_STATES]; /**< Quantum polarization basis chosen. */

	/**
	 * Reference to the offset_ variable.
	 */
	inline static int &
	offset()
	{
		return offset_;
	}

	inline static struct hdr_basis *
	access(const Packet *p)
	{
		return (struct hdr_basis *) p->access(offset_);
	}

} hdr_basis;

#endif // HDR_BASIS_H
