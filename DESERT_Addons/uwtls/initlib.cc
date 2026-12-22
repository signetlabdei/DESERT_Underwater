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
 * @file  initlib.cc
 * @author Davide Costa
 * @version 1.0.0
 *
 * \brief  Provides the initialization of uwbb84 libraries.
 */

#include <module.h>
#include <tclcl.h>

#include "changecipherspec-header.h"
#include "clienthello-header.h"
#include "clientkeyexchange-header.h"
#include "handshake-header.h"
#include "serverhello-header.h"
#include "tls-record-header.h"

int hdr_tls_record::offset_;
int hdr_handshake::offset_;
int hdr_changecipherspec::offset_;
int hdr_clienthello::offset_;
int hdr_serverhello::offset_;
int hdr_clientkeyexchange::offset_;

packet_t PT_TLS_RECORD;
packet_t PT_HANDSHAKE;
packet_t PT_CLIENTHELLO;
packet_t PT_SERVERHELLO;
packet_t PT_CLIENTKEYEXCHANGE;
packet_t PT_CHANGECIPHERSPEC;

extern EmbeddedTcl UwTlsTclCode;

extern "C" int
Uwtls_Init()
{
	PT_TLS_RECORD = p_info::addPacket("TLSRecord");
	PT_HANDSHAKE = p_info::addPacket("TLSHandshake");
	PT_CLIENTHELLO = p_info::addPacket("TLSClienthello");
	PT_SERVERHELLO = p_info::addPacket("TLSServerhello");
	PT_CLIENTKEYEXCHANGE = p_info::addPacket("TLSClientKeyExchange");
	PT_CHANGECIPHERSPEC = p_info::addPacket("TLSChangeCipherSpec");
	UwTlsTclCode.load();
	return 0;
}
