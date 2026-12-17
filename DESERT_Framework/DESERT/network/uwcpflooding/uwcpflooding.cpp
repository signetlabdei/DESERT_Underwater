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
 * @file   uwcpflooding.cpp
 * @author Kuznetsov Mikhail
 * @version 1.0.0
 *
 * \brief Implements UwCPFlooding class: Collective Flooding (Zhu et al.,
 * NSDI'10).
 *
 */

#include "uwcpflooding.h"
#include "uwcpflooding-hdr.h"
#include "uwphysical.h"

int hdr_uwcpflooding::offset_
	= 0; /**< Offset used to access in
			  <i>hdr_uwcpflooding</i> packets header. */
const int hdr_uwcpflooding::bytes_;

/**
 * Adds the module for UwCPFlooding in ns2.
 */
static class UwCPFloodingModuleClass : public TclClass {
public:
	UwCPFloodingModuleClass()
		: TclClass("Module/UW/CPFLOODING")
	{
	}

	TclObject* create(int, const char* const*) { return (new UwCPFlooding()); }
} class_module_uwcpflooding;

/**
 * Adds the header for <i>hdr_uwcpflooding</i> packets in ns2.
 */
static class UwCPFloodingPktClass : public PacketHeaderClass {
public:
	UwCPFloodingPktClass()
		: PacketHeaderClass("PacketHeader/CPFLOODING", sizeof(hdr_uwcpflooding))
	{
		this->bind();
		bind_offset(&hdr_uwcpflooding::offset_);
	}
} class_uwcpflooding_pkt;

UwCPFloodingHandler::UwCPFloodingHandler(UwCPFlooding* m, Packet* p)
	: TimerHandler()
	, module_(m)
	, pkt_(p)
{
} /* UwCPFloodingHandler::UwCPFloodingHandler */

UwCPFloodingHandler::~UwCPFloodingHandler() {
} /* UwCPFloodingHandler::~UwCPFloodingHandler */

void UwCPFloodingHandler::expire(Event* e)
{
	module_->doForward(pkt_);
} /* UwCPFloodingHandler::expire */

Packet* UwCPFloodingHandler::pkt() const
{
	return pkt_;
} /* UwCPFloodingHandler::pkt */

UwCPFlooding::UwCPFlooding()
	: ipAddr_(0)
	, packets_forwarded_(0)
	, backoff_(100.0)
	, alpha_(0.8)
	, min_known_(3)
	, tx_count_(0)
	, next_report_(my_records_.end())
{ // Binding to TCL variables.
	bind("backoff_", &backoff_);
	bind("alpha_", &alpha_);
	bind("min_known_", &min_known_);
} /* UwCPFlooding::UwCPFlooding */

UwCPFlooding::~UwCPFlooding() { } /* UwCPFlooding::~UwCPFlooding */

int UwCPFlooding::recvAsyncClMsg(ClMessage* m)
{
	return Module::recvAsyncClMsg(m);
} /* UwCPFlooding::recvAsyncClMsg */

int UwCPFlooding::command(int argc, const char* const* argv)
{
	Tcl& tcl = Tcl::instance();

	if (argc == 2) {
		if (strcasecmp(argv[1], "getpacketsforwarded") == 0) {
			tcl.resultf("%lu", packets_forwarded_);
			return TCL_OK;
		}
	} else if (argc == 3) {
		if (strcasecmp(argv[1], "addr") == 0) {
			ipAddr_ = static_cast<uint8_t>(atoi(argv[2]));
			if (ipAddr_ == 0) {
				fprintf(stderr, "0 is not a valid IP address");
				return TCL_ERROR;
			}
			return TCL_OK;
		}
	}
	return Module::command(argc, argv);
} /* UwCPFlooding::command */

void UwCPFlooding::recv(Packet* p)
{
	hdr_cmn* ch = HDR_CMN(p);
	hdr_uwip* iph = HDR_UWIP(p);
	hdr_uwcpflooding* flh = HDR_UWCPFLOODING(p);

	if (!ch->error()) {
		if (ch->direction() == hdr_cmn::UP) {
			const uint8_t v = ch->prev_hop_; // node that transmitted this copy

			// L(u,v) = 1 - PER of this frame, computed by the PHY in endRx()
			ClMsgStats stats_msg(1, BROADCAST); // layer 1 = PHY
			sendSyncClMsg(&stats_msg);
			const UwPhysicalStats* phy_stats
				= dynamic_cast<const UwPhysicalStats*>(stats_msg.getStats());
			if (phy_stats != nullptr)
				link_quality_[v] = 1.0 - phy_stats->last_per;

			// My record of v: bit i = transmission (last - i) of v received, 64
			// kept.
			map_rx_records::iterator it_rec = my_records_.find(v);
			if (it_rec == my_records_.end()) { // first frame heard from v
				my_records_[v].last = flh->tx_seq_;
				my_records_[v].bits = 1ull;
			} else {
				// newer by diff transmissions, mod 256 (right while v's frames
				// are < 128 apart)
				const int diff = static_cast<int8_t>(
					static_cast<uint8_t>(flh->tx_seq_ - it_rec->second.last));
				if (diff > 0) {
					it_rec->second.bits
						= ((diff >= 64) ? 0ull : (it_rec->second.bits << diff))
						| 1ull;
					it_rec->second.last = flh->tx_seq_;
				}
			}
			// The record attached by v: which transmissions of rec_node_ v
			// received.
			if (flh->rec_node_ != 0) {
				rx_record& reported = reported_records_[v][flh->rec_node_];
				reported.last = flh->rec_last_;
				reported.bits = flh->rec_map_;
			}

			if (iph->daddr() == 0) {
				std::cerr << "Destination address not set." << std::endl;
				Packet::free(p);
				return;
			} else if (iph->daddr() == ipAddr_) {
				sendUp(p);
				return;
			} else if (iph->saddr() == ipAddr_) {
				// I am the source: free.
				Packet::free(p);
				return;
			} else if (iph->daddr() == UWIP_BROADCAST) {
				// sendUp always: the destination is in broadcast.
				ch->size() -= hdr_uwcpflooding::bytes_;
				sendUp(p->copy());
				ch->size() += hdr_uwcpflooding::bytes_;

				// SendDown: relay, cancel or restart the timer
				processCopy(p);
				return;
			} else if (iph->daddr() != ipAddr_) {
				// SendDown: relay, cancel or restart the timer
				processCopy(p);
				return;
			} else {
				cerr << "State machine ERROR." << endl;
				Packet::free(p);
				return;
			}
		} else if (ch->direction() == hdr_cmn::DOWN) {
			if (iph->daddr() == 0) {
				std::cerr << "Destination address equals to 0." << std::endl;
				Packet::free(p);
				return;
			}
			if (iph->daddr() == ipAddr_) {
				sendUp(p);
				return;
			} else { // iph->daddr() != ipAddr_
				ch->prev_hop_ = ipAddr_;
				ch->next_hop() = UWIP_BROADCAST;
				ch->size() += hdr_uwcpflooding::bytes_;
				flh->prev_prev_hop_ = 0;
				stampHeader(flh);
				sendDown(p);
				return;
			}
		} else {
			cerr << "Direction different from UP or DOWN." << endl;
			Packet::free(p);
			return;
		}
	} else {
		Packet::free(p);
		return;
	}
} /* UwCPFlooding::recv */

void UwCPFlooding::processCopy(Packet* p)
{
	hdr_cmn* ch = HDR_CMN(p);
	hdr_uwip* iph = HDR_UWIP(p);
	const uint8_t v = ch->prev_hop_; // node that transmitted this copy
	const uint8_t k
		= HDR_UWCPFLOODING(p)->prev_prev_hop_; // node from which v received it,
											   // 0 if v is the source

	map_packet_states& src_states = packet_states_[iph->saddr()];
	const bool first = (src_states.find(ch->uid()) == src_states.end());
	packet_state& state = src_states[ch->uid()];
	if (!first && state.timer == nullptr) {
		// already relayed, or decided not to relay: the duplicate is discarded
		Packet::free(p);
		return;
	}

	// CP_u(.) of this packet and TE(u)
	std::map<uint8_t, double>& cp = state.coverage;
	cp[v] = 1.0; // v has the packet
	cp[iph->saddr()] = 1.0; // so does the source
	if (k != 0)
		cp[k] = 1.0; // and k, from which v received it

	const rx_record& mine = my_records_[v];
	double te = 0.0;
	bool uncovered = false; // true if U(u) is not empty
	for (std::map<uint8_t, double>::const_iterator it_nb
		= link_quality_.begin();

		it_nb != link_quality_.end(); ++it_nb) {
		const uint8_t j = it_nb->first;
		double& cp_j = cp[j];
		// Zhu et al., Formulas (1) and (2): CP_u(j) = 1 - (1 - CP_u(j)) * (1 -
		// P_v(j|u)), P_v(j|u) = sum_i (B_vj(i) & B_vu(i)) / sum_i B_vu(i) over
		// the 8 bits of j's report on v
		if (j != v && cp_j < 1.0 && reported_records_.count(j)
			&& reported_records_[j].count(v)) {
			const rx_record& rep = reported_records_[j][v];
			const int lag = static_cast<int8_t>(
				static_cast<uint8_t>(mine.last - rep.last)); // mod 256
			int den = 0;
			int num = 0;
			for (int i = 0; i < 8; ++i) {
				const int idx
					= lag + i; // bit of transmission rep.last - i in my record
				const int b_vu = (idx >= 0 && idx < 64)
					? static_cast<int>((mine.bits >> idx) & 1ull)
					: 0; // u received v's transmission rep.last - i
				const int b_vj
					= static_cast<int>((rep.bits >> i) & 1ull); // j received it
				den += b_vu;
				num += b_vu & b_vj;
			}
			if (num > 0) // P_v(j|u) > 0
				cp_j = 1.0
					- (1.0 - cp_j) * (1.0 - static_cast<double>(num) / den);
		}
		if (cp_j < alpha_) {
			te += it_nb->second * (1.0 - cp_j); // L(u,j) * (1 - CP_u(j))
			uncovered = true;
		}
	}

	if (first && !uncovered
		&& link_quality_.size() >= static_cast<size_t>(min_known_)) {
		// all neighbours covered: no timer, the next copies are discarded
	} else if (first) {
		// copy that will be sent when the timer fires
		Packet* relay = p->copy();
		hdr_cmn* rch = HDR_CMN(relay);
		rch->direction() = hdr_cmn::DOWN;
		rch->prev_hop_ = ipAddr_;
		rch->next_hop() = UWIP_BROADCAST;
		HDR_UWCPFLOODING(relay)->prev_prev_hop_ = v;
		state.timer = new UwCPFloodingHandler(this, relay);
		state.timer->sched(backoff_ / (1.0 + te));
	} else if (!uncovered) {
		// all neighbours covered: relay cancelled
		state.timer->force_cancel();
		Packet::free(
			state.timer->pkt()); // cancel first, then free the stored copy
		delete state.timer;
		state.timer = nullptr;
	} else {
		state.timer->resched(
			backoff_ / (1.0 + te)); // the timer restarts from now
	}
	Packet::free(p);
} /* UwCPFlooding::processCopy */

void UwCPFlooding::stampHeader(hdr_uwcpflooding* fh)
{
	// my transmission number (mod 256) and the record of the neighbour whose
	// turn it is; nobody heard yet: no record, rec_node_ stays 0
	// (Packet::alloc() zeroes the headers)
	fh->tx_seq_ = static_cast<uint8_t>(++tx_count_);
	if (my_records_.empty())
		return;
	if (next_report_ == my_records_.end())
		next_report_ = my_records_.begin(); // std::map does not wrap around
	fh->rec_node_ = next_report_->first;
	fh->rec_last_ = static_cast<uint8_t>(next_report_->second.last);
	fh->rec_map_ = static_cast<uint8_t>(
		next_report_->second.bits); // the 8 newest transmissions
	++next_report_;
} /* UwCPFlooding::stampHeader */

void UwCPFlooding::doForward(Packet* p)
{
	// same header size as the previous sender's: ch->size() does not change
	stampHeader(HDR_UWCPFLOODING(p));
	// relayed; the handler is still inside expire(): do not delete it here
	packet_states_[HDR_UWIP(p)->saddr()][HDR_CMN(p)->uid()].timer = nullptr;
	packets_forwarded_++;
	sendDown(p);
} /* UwCPFlooding::doForward */