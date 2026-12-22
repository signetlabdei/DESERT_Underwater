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
 * @file  initlib.cpp
 * @author Davide Costa
 * @version 1.0.0
 *
 * \brief  Provides the initialization of uwbb84 libraries.
 */

#include "uwquantum-hdr.h"

#include <tclcl.h>

extern EmbeddedTcl UwQuantumTclCode;

int hdr_uwquantum::offset_ = 0;

packet_t PT_UWQUANTUM;

/**
 * Adds the header for <i>hdr_uwquantum</i> packets in ns2.
 */
static class UwquantumPktClass : public PacketHeaderClass
{
public:
	UwquantumPktClass()
		: PacketHeaderClass("PacketHeader/UWQUANTUM", sizeof(hdr_uwquantum))
	{
		this->bind();
		bind_offset(&hdr_uwquantum::offset_);
	}
} class_uwquantum_pkt;

extern "C" int
Uwquantum_Init()
{
	PT_UWQUANTUM = p_info::addPacket("UWQUANTUM");

	UwQuantumTclCode.load();
	return 0;
}
