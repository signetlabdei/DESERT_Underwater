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
 * @file   uwcpdflooding.cpp
 * @author Kuznetsov Mikhail
 * @version 1.0.0
 *
 * \brief Implements UwCPDflooding class: DFlood + Collective Flooding.
 *
 */

#include "uwcpdflooding.h"
#include "uwcpdflooding-hdr.h"
#include "uwphysical.h"

#define uniform(a, b)                                                          \
	((RNG::defaultrng()->uniform_double() * ((b) - (a)) + (a)))

int hdr_uwcpdflooding::offset_
	= 0; /**< Offset used to access in
			  <i>hdr_uwcpdflooding</i> packets header. */
const int hdr_uwcpdflooding::bytes_;

/**
 * Adds the module for UwCPDflooding in ns2.
 */
static class UwCPDfloodingModuleClass : public TclClass {
public:
	UwCPDfloodingModuleClass()
		: TclClass("Module/UW/CPDFLOODING")
	{
	}

	TclObject* create(int, const char* const*) { return (new UwCPDflooding()); }
} class_module_uwcpdflooding;

/**
 * Adds the header for <i>hdr_uwcpdflooding</i> packets in ns2.
 */
static class UwCPDfloodingPktClass : public PacketHeaderClass {
public:
	UwCPDfloodingPktClass()
		: PacketHeaderClass(
			  "PacketHeader/CPDFLOODING", sizeof(hdr_uwcpdflooding))
	{
		this->bind();
		bind_offset(&hdr_uwcpdflooding::offset_);
	}
} class_uwcpdflooding_pkt;

UwcpdfloodingHandler::UwcpdfloodingHandler(UwCPDflooding* m, Packet* p)
	: TimerHandler()
	, module_(m)
	, pkt_(p)
{
} /* UwcpdfloodingHandler::UwcpdfloodingHandler */

UwcpdfloodingHandler::~UwcpdfloodingHandler() {
} /* UwcpdfloodingHandler::~UwcpdfloodingHandler */

void UwcpdfloodingHandler::expire(Event* e)
{
	module_->doForward(pkt_);
} /* UwcpdfloodingHandler::expire */

Packet* UwcpdfloodingHandler::pkt() const
{
	return pkt_;
} /* UwcpdfloodingHandler::pkt */

UwCPDflooding::UwCPDflooding()
	: ipAddr_(0)
	, packets_forwarded_(0)
	, t_min_(5.0)
	, t_max_(65.0)
	, n_dupl_(2.5)
	, t_dupl_(20.0)
	, alpha_(0.1)
	, tx_count_(0)
	, next_report_(my_records_.end())
{ // Binding to TCL variables.
	bind("t_min_", &t_min_);
	bind("t_max_", &t_max_);
	bind("n_dupl_", &n_dupl_);
	bind("t_dupl_", &t_dupl_);
	bind("alpha_", &alpha_);
} /* UwCPDflooding::UwCPDflooding */

UwCPDflooding::~UwCPDflooding() { } /* UwCPDflooding::~UwCPDflooding */

int UwCPDflooding::recvAsyncClMsg(ClMessage* m)
{
	return Module::recvAsyncClMsg(m);
} /* UwCPDflooding::recvAsyncClMsg */

int UwCPDflooding::command(int argc, const char* const* argv)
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
} /* UwCPDflooding::command */

void UwCPDflooding::recv(Packet* p)
{
	hdr_cmn* ch = HDR_CMN(p);
	hdr_uwip* iph = HDR_UWIP(p);
	hdr_uwcpdflooding* flh = HDR_UWCPDFLOODING(p);

	if (!ch->error()) {
		if (ch->direction() == hdr_cmn::UP) {
			const uint8_t v = ch->prev_hop_; // node that transmitted this copy

			// Notification from the destination: discard my pending relay of
			// that packet.
			if (ch->ptype() == PT_UWCPDFLOODING_NOTIFICATION) {
				// the PER of a notification (a 2-byte frame) says nothing about
				// L(u,v) for data frames: not used, but v is a neighbour (L =
				// 0.5 if it is a new one)
				link_quality_.insert(
					std::make_pair(v, 0.5)); // no effect if v is already known
				map_source_states::iterator it_src
					= packet_states_.find(iph->saddr());
				if (it_src != packet_states_.end()) {
					map_packet_states::iterator it_pkt
						= it_src->second.find(ch->uid());
					if (it_pkt != it_src->second.end()
						&& it_pkt->second.timer != nullptr) {
						it_pkt->second.timer->force_cancel();
						Packet::free(it_pkt->second.timer
								->pkt()); // cancel first, then free the stored
										  // copy
						delete it_pkt->second.timer;
						it_pkt->second.timer = nullptr;
					}
				}
				Packet::free(p);
				return;
			}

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
				// one notification per packet, then deliver
				packet_state& state = packet_states_[iph->saddr()][ch->uid()];
				if (!state.notified) {
					state.notified = true;
					Packet* notif
						= Packet::alloc(); // all the headers are zeroed
					hdr_cmn* ch_ = HDR_CMN(notif);
					ch_->ptype() = PT_UWCPDFLOODING_NOTIFICATION;
					ch_->uid() = ch->uid();
					ch_->direction() = hdr_cmn::DOWN;
					ch_->prev_hop_ = ipAddr_;
					ch_->next_hop() = UWIP_BROADCAST;
					hdr_uwip* iph_ = HDR_UWIP(notif);
					iph_->saddr() = iph->saddr();
					iph_->daddr() = UWIP_BROADCAST;
					sendDown(notif);
				}
				sendUp(p);
				return;
			} else if (iph->saddr() == ipAddr_) {
				// I am the source: free.
				Packet::free(p);
				return;
			} else if (iph->daddr() == UWIP_BROADCAST) {
				// sendUp always: the destination is in broadcast.
				ch->size() -= hdr_uwcpdflooding::bytes_;
				sendUp(p->copy());
				ch->size() += hdr_uwcpdflooding::bytes_;

				// SendDown: relay, cancel or move the timer
				processCopy(p);
				return;
			} else if (iph->daddr() != ipAddr_) {
				// SendDown: relay, cancel or move the timer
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
				// new packet from the application: sent immediately with hop
				// counter 1 (DFlood+)
				ch->prev_hop_ = ipAddr_;
				ch->next_hop() = UWIP_BROADCAST;
				ch->size() += hdr_uwcpdflooding::bytes_;
				flh->prev_prev_hop_ = 0;
				flh->hop() = 1;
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
} /* UwCPDflooding::recv */

void UwCPDflooding::processCopy(Packet* p)
{
	hdr_cmn* ch = HDR_CMN(p);
	hdr_uwip* iph = HDR_UWIP(p);
	hdr_uwcpdflooding* flh = HDR_UWCPDFLOODING(p);
	const uint8_t v = ch->prev_hop_; // node that transmitted this copy
	const uint8_t k = flh->prev_prev_hop_; // node from which v received it, 0
										   // if v is the source

	map_packet_states& src_states = packet_states_[iph->saddr()];
	const bool first = (src_states.find(ch->uid()) == src_states.end());
	packet_state& state = src_states[ch->uid()];
	if (!first && state.timer == nullptr) {
		// already relayed, or the relay cancelled: the duplicate is discarded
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

	if (first) {
		// DFlood+: first copy, remember hop and time, draw the base delay
		state.hop = flh->hop();
		state.timestamp = Scheduler::instance().clock();
		state.base = uniform(t_min_, t_max_);
		// copy that will be sent when the timer fires (hop is set in doForward)
		Packet* relay = p->copy();
		hdr_cmn* rch = HDR_CMN(relay);
		rch->direction() = hdr_cmn::DOWN;
		rch->prev_hop_ = ipAddr_;
		rch->next_hop() = UWIP_BROADCAST;
		HDR_UWCPDFLOODING(relay)->prev_prev_hop_ = v;
		// the more uncovered neighbours I can reach, the earlier I transmit
		state.timer = new UwcpdfloodingHandler(this, relay);
		state.timer->sched(state.base / (1.0 + te));
	} else {
		bool cancel_now = false;
		// DFlood+ on the duplicate
		if (flh->hop() < state.hop) {
			state.hop = flh->hop(); // it travelled fewer hops: update
		} else if (flh->hop() > state.hop
			&& Scheduler::instance().clock() - state.timestamp <= t_dupl_) {
			state.nd++; // counted duplicate
			if (state.nd > n_dupl_
					- uniform(
						0.0, 1.0)) // nd > NDupl - r: discard the forwarding
				cancel_now = true;
		}
		// Collective Flooding: U(u) is empty, every known neighbour is covered
		if (!uncovered)
			cancel_now = true;

		if (cancel_now) {
			state.timer->force_cancel();
			Packet::free(
				state.timer->pkt()); // cancel first, then free the stored copy
			delete state.timer;
			state.timer = nullptr;
		} else {
			// keep the base delay, divided by (1 + TE) of the new situation;
			// the countdown started at the first copy, so never earlier than
			// now
			state.timer->resched(std::max(0.001,
				state.timestamp + state.base / (1.0 + te)
					- Scheduler::instance().clock()));
		}
	}
	Packet::free(p);
} /* UwCPDflooding::processCopy */

void UwCPDflooding::stampHeader(hdr_uwcpdflooding* fh)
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
} /* UwCPDflooding::stampHeader */

void UwCPDflooding::doForward(Packet* p)
{
	hdr_uwcpdflooding* fh = HDR_UWCPDFLOODING(p);
	// same header size as the previous sender's: ch->size() does not change
	stampHeader(fh);
	// the state exists: it was created at the first copy, when the timer was
	// set
	packet_state& state
		= packet_states_[HDR_UWIP(p)->saddr()][HDR_CMN(p)->uid()];
	fh->hop() = state.hop + 1;
	state.timer = nullptr; // relayed; the handler is still inside expire(): do
						   // not delete it here
	packets_forwarded_++;
	sendDown(p);
} /* UwCPDflooding::doForward */