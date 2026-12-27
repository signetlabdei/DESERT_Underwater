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

/**
 * @file   uwdflooding.cpp
 * @author Mikhail Kuznetsov
 * @version 1.0.0
 *
 * \brief Implements UwDflooding class: DFlood.
 *
 * DFlood: R. Otnes, S. Haavik, "Duplicate reduction with adaptive backoff for a
 * flooding-based underwater network protocol", OCEANS 2013 MTS/IEEE Bergen.
 *
 */

#ifndef UWDFLOODING_HDR_H
#define UWDFLOODING_HDR_H

#include <packet.h>

#define HDR_UWDFLOODING(p) (hdr_uwdflooding::access(p))
#define HDR_UWDFLOODING_NOTIFICATION(p) \
	(hdr_uwdflooding_notification::access(p))

extern packet_t PT_UWDFLOODING;
extern packet_t PT_UWDFLOODING_NOTIFICATION;

/**
 * <i>hdr_uwdflooding</i> describes packets used by <i>UWDFLOODING</i>.
 */
typedef struct hdr_uwdflooding {

	uint8_t hop_; /**< Count-up of hops. */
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

	inline static struct hdr_uwdflooding *
	access(const Packet *p)
	{
		return (struct hdr_uwdflooding *) p->access(offset_);
	}
} hdr_uwdflooding;

/**
 * <i>hdr_uwdflooding_notification</i> describes packets used by
 * <i>UWDFLOODING</i>.
 */
typedef struct hdr_uwdflooding_notification {

	static int offset_; /**< Required by the PacketHeaderManager. */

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
	inline static struct hdr_uwdflooding_notification *
	access(const Packet *p)
	{
		return (struct hdr_uwdflooding_notification *) p->access(offset_);
	}
} hdr_uwdflooding_notification;

#endif
