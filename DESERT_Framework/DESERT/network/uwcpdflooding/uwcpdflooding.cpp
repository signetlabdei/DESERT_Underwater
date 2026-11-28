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
// UwCPDflooding - DFlood+ (uwdflooding.cpp) combined with Collective Flooding
// (Zhu et al., NSDI'10, uwcpflooding.cpp).
//   - u is this node, v the node that transmitted the received copy, k the
//     node from which v received it (prev_prev_hop_), N(u) the known
//     neighbours of u.
//   - From DFlood+: the hop counter, the duplicates counted within t_dupl_
//     and the cancel rule nd > n_dupl_ - r, the notification of the
//     destination that cancels pending relays, the base delay
//     uniform(t_min_, t_max_).
//   - From Collective Flooding: CP_u(k) per packet, TE(u), the cancel rule
//     "U(u) is empty", L(u,v) from the SINR, P_v(k|u) from the reception
//     records carried by the data frames instead of hello messages.
//   - First copy: if U(u) is empty and at least min_known_ neighbours are
//     known, the packet is not relayed; otherwise the relay waits
//     base / (1 + TE).
//   - Duplicate: first the DFlood+ rules, then, if the relay is still
//     pending, U(u) empty -> cancel, otherwise the timer is moved to
//     first copy time + base / (1 + TE), never earlier than now.
//

#include "uwcpdflooding.h"
#include "uwcpdflooding-hdr.h"
#include "uwphy-clmsg.h"

#include <algorithm>
#include <cmath>

#define uniform(a, b) ((RNG::defaultrng()->uniform_double() * ((b) - (a)) + (a)))

int hdr_uwcpdflooding::offset_ = 0; /**< Offset used to access in
										 <i>hdr_uwcpdflooding</i> packets header. */
const int hdr_uwcpdflooding::bytes_;

/**
 * Adds the module for UwCPDflooding in ns2.
 */
static class UwCPDfloodingModuleClass : public TclClass
{
public:
	UwCPDfloodingModuleClass()
		: TclClass("Module/UW/CPDFLOODING")
	{
	}

	TclObject *
	create(int, const char *const *)
	{
		return (new UwCPDflooding());
	}
} class_mod_uwcpdflooding;

/**
 * Adds the header for <i>hdr_uwcpdflooding</i> packets in ns2.
 */
static class UwCPDfloodingPktClass : public PacketHeaderClass
{
public:
	UwCPDfloodingPktClass()
		: PacketHeaderClass("PacketHeader/CPDFLOODING", sizeof(hdr_uwcpdflooding))
	{
		this->bind();
		bind_offset(&hdr_uwcpdflooding::offset_);
	}
} class_uwcpdflooding_pkt;

UwcpdfloodingHandler::UwcpdfloodingHandler(UwCPDflooding *m, Packet *p)
	: TimerHandler()
	, module_(m)
	, pkt_(p)
{
}

UwcpdfloodingHandler::~UwcpdfloodingHandler()
{
}

void
UwcpdfloodingHandler::expire(Event *e)
{
	module_->doForward(pkt_);
}

Packet *
UwcpdfloodingHandler::pkt() const
{
	return pkt_;
}

UwCPDflooding::UwCPDflooding()
	: ipAddr_(0)
	, packets_forwarded_(0)
	, t_min_(5.0)
	, t_max_(65.0)
	, n_dupl_(2.5)
	, t_dupl_(20.0)
	, alpha_(0.1)
	, min_known_(3)
	, tx_count_(0)
	, sinr_(0.0)
	, next_report_(my_records_.end())
{ // Binding to TCL variables.
	bind("t_min_", &t_min_);
	bind("t_max_", &t_max_);
	bind("n_dupl_", &n_dupl_);
	bind("t_dupl_", &t_dupl_);
	bind("alpha_", &alpha_);
	bind("min_known_", &min_known_);
} /* UwCPDflooding::UwCPDflooding */

UwCPDflooding::~UwCPDflooding()
{
} /* UwCPDflooding::~UwCPDflooding */

int
UwCPDflooding::recvAsyncClMsg(ClMessage *m)
{
	if (m->type() == CLMSG_UWPHY_NEW) {
		ClMsgNew *msg = dynamic_cast<ClMsgNew *>(m);
		if (msg) {
			sinr_ = msg->getSinr();
			printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
					"recvAsyncClMsg(ClMessage *)::SINR " + std::to_string(sinr_) + " (linear).");
		}
	}
	return Module::recvAsyncClMsg(m);
} /* UwCPDflooding::recvAsyncClMsg */

void
UwCPDflooding::doForward(Packet *p)
{
	hdr_uwip *iph = HDR_UWIP(p);
	hdr_cmn *ch = HDR_CMN(p);
	hdr_uwcpdflooding *fh = HDR_UWCPDFLOODING(p);

	// my transmission number and the record of the neighbour whose turn it is; they overwrite
	// the header of the previous sender, which has the same size, so ch->size() does not change.
	// my_records_ is not empty: it holds the node I received this packet from.
	fh->tx_seq_ = ++tx_count_;
	if (next_report_ == my_records_.end())
		next_report_ = my_records_.begin(); // std::map does not wrap around: back to the first neighbour
	fh->rec_node_ = next_report_->first;
	fh->rec_last_ = next_report_->second.last;
	fh->rec_map_ = static_cast<uint32_t>(next_report_->second.bits & 0xFFFFFFFFull);
	++next_report_;

	// the state exists: it was created at the first copy, when the timer was set
	packet_state &state = packet_states_[iph->saddr()][ch->uid()];
	fh->hop() = state.hop + 1;
	state.timer = nullptr; // relayed; the handler is still inside expire(): do not delete it here

	packets_forwarded_++;
	printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
			"doForward(Packet *)::Relay timer expired: packet " + std::to_string(ch->uid()) +
			" from " + std::to_string(iph->saddr()) + " sent down with hop " + std::to_string(fh->hop()) + ".");
	sendDown(p);
} /* UwCPDflooding::doForward */

int
UwCPDflooding::command(int argc, const char *const *argv)
{
	Tcl &tcl = Tcl::instance();

	if (argc == 2) {
		if (strcasecmp(argv[1], "getpacketsforwarded") == 0) {
			tcl.resultf("%lu", packets_forwarded_);
			return TCL_OK;
		} else if (strcasecmp(argv[1], "getfloodingheadersize") == 0) {
			tcl.resultf("%d", hdr_uwcpdflooding::bytes_);
			return TCL_OK;
		}
	} else if (argc == 3) {
		if (strcasecmp(argv[1], "addr") == 0) {
			ipAddr_ = static_cast<uint8_t>(atoi(argv[2]));
			if (ipAddr_ == 0) {
				std::cerr << "0 is not a valid IP address" << std::endl;
				return TCL_ERROR;
			}
			return TCL_OK;
		}
	}
	return Module::command(argc, argv);
} /* UwCPDflooding::command */

void
UwCPDflooding::recv(Packet *p)
{
	hdr_cmn *ch = HDR_CMN(p);
	hdr_uwip *iph = HDR_UWIP(p);
	hdr_uwcpdflooding *flh = HDR_UWCPDFLOODING(p);

	if (ch->error()) {
		Packet::free(p);
		return;
	}

	if (ch->direction() == hdr_cmn::UP) {
		const uint8_t v = ch->prev_hop_; // node that transmitted this copy
		const uint8_t k = flh->prev_prev_hop_; // node from which v received it, 0 if v is the source

		// ---- notification from the destination: discard my pending relay of that packet ----
		if (ch->ptype() == PT_UWCPDFLOODING_NOTIFICATION) {
			// the SINR of a notification says nothing about L(u,v) for data frames: not used,
			// but v is a neighbour (L = 0.5 if it is a new one)
			link_quality_.insert(std::make_pair(v, 0.5)); // no effect if v is already known
			map_source_states::iterator it_src = packet_states_.find(iph->saddr());
			if (it_src != packet_states_.end()) {
				map_packet_states::iterator it_pkt = it_src->second.find(ch->uid());
				if (it_pkt != it_src->second.end() && it_pkt->second.timer != nullptr) {
					it_pkt->second.timer->force_cancel();
					Packet::free(it_pkt->second.timer->pkt()); // cancel first, then free the stored copy
					delete it_pkt->second.timer;
					it_pkt->second.timer = nullptr;
					printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
							"recv(Packet *)::Notification received: relay of packet " + std::to_string(ch->uid()) +
							" from " + std::to_string(iph->saddr()) + " cancelled.");
				}
			}
			Packet::free(p);
			return;
		}

		// L(u,v) = (1 - BER)^bits from the SINR of this packet, BER = 1/2 erfc(sqrt(SINR));
		// the PHY sends the SINR (CLMSG_UWPHY_NEW) before passing the packet up
		const double bits = static_cast<double>(ch->size()) * 8.0;
		const double ber = 0.5 * std::erfc(std::sqrt(std::max(0.0, sinr_)));
		link_quality_[v] = std::exp(bits * std::log1p(-ber)); // in (0, 1]: BER is at most 0.5

		/*
		 * My record of v: which of the last 64 transmissions of v this node received.
		 * Bit 0 is transmission rec.last (the newest received), bit i is transmission rec.last - i.
		 * Example: last = 15, bits = ...0011 (15 and 14 received); a frame with tx_seq_ = 18 arrives:
		 * diff = 3, bits << 3 = ...0011000, bits |= 1 = ...0011001 (18 yes, 17 no, 16 no, 15 yes, 14 yes), last = 18.
		 */
		map_rx_records::iterator it_rec = my_records_.find(v);
		if (it_rec == my_records_.end()) {
			// first frame heard from v: v becomes a neighbour, only this transmission is known
			my_records_[v].last = flh->tx_seq_; // bit 0 refers to this transmission
			my_records_[v].bits = 1ull;          // ...0001: bit 0 set, this transmission received
		} else {
			rx_record &rec = it_rec->second; // reference: the changes go straight into my_records_
			// how many transmissions newer this frame is than the newest received; computed in int16_t,
			// so it stays right when the 16-bit numbers wrap around (65535 -> 0 gives 1)
			const int16_t diff = static_cast<int16_t>(flh->tx_seq_ - rec.last);
			if (diff > 0) {
				// a newer transmission (the normal case): shift the record left by diff, so that bit 0 is free
				// for this transmission and the diff - 1 transmissions in between stay 0 (not received);
				// a shift by 64 or more is undefined in C++, and would push every bit out anyway: then 0
				rec.bits = (diff >= 64) ? 0ull : (rec.bits << diff);
				rec.bits |= 1ull;        // set bit 0: this transmission received
				rec.last = flh->tx_seq_; // bit 0 now refers to it
			}
			// diff <= 0 (a frame not newer than the last one) is ignored: it does not occur here,
			// a node's frames reach a neighbour in the order they were sent
		}

		// the record attached by v: which transmissions of rec_node_ v received
		if (flh->rec_node_ != 0) {
			rx_record &reported = reported_records_[v][flh->rec_node_];
			reported.last = flh->rec_last_;
			reported.bits = flh->rec_map_;
		}

		if (iph->daddr() == 0) {
			printOnLog(Logger::LogLevel::ERROR, "UWCPDFLOODING",
					"recv(Packet *)::Destination address not set.");
			Packet::free(p);
			return;
		}

		// ---- packet for me: one notification per packet, then deliver ----
		if (iph->daddr() == ipAddr_) {
			packet_state &state = packet_states_[iph->saddr()][ch->uid()];
			if (!state.notified) {
				state.notified = true;

				Packet *notif = Packet::alloc(); // all the headers are zeroed

				hdr_cmn *ch_ = HDR_CMN(notif);
				ch_->ptype() = PT_UWCPDFLOODING_NOTIFICATION;
				ch_->uid() = ch->uid();
				ch_->direction() = hdr_cmn::DOWN;
				ch_->prev_hop_ = ipAddr_;
				ch_->next_hop() = UWIP_BROADCAST;

				hdr_uwip *iph_ = HDR_UWIP(notif);
				iph_->saddr() = iph->saddr();
				iph_->daddr() = UWIP_BROADCAST;

				printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
						"recv(Packet *)::I am the destination of packet " + std::to_string(ch->uid()) +
						" from " + std::to_string(iph->saddr()) + ": notification sent.");
				sendDown(notif);
			}
			sendUp(p);
			return;
		}

		if (iph->saddr() == ipAddr_) {
			printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
					"recv(Packet *)::I am the source: free.");
			Packet::free(p);
			return;
		}

		// a broadcast is also for me: deliver a copy to my upper layers
		if (iph->daddr() == UWIP_BROADCAST) {
			ch->size() -= hdr_uwcpdflooding::bytes_;
			sendUp(p->copy());
			ch->size() += hdr_uwcpdflooding::bytes_;
		}

		// ---- flooding: decide whether to relay the packet (for another node or broadcast) ----
		map_packet_states &src_states = packet_states_[iph->saddr()];
		map_packet_states::iterator it_pkt = src_states.find(ch->uid());
		const bool first = (it_pkt == src_states.end());
		packet_state &state = first ? src_states[ch->uid()] : it_pkt->second;

		if (!first && state.timer == nullptr) {
			// already relayed, or the relay cancelled: nothing left to decide, the duplicate is discarded
			Packet::free(p);
			return;
		}

		// ---- CP_u(.) of this packet and TE(u) ----
		std::map<uint8_t, double> &cp = state.coverage;
		cp[v] = 1.0; // v has the packet
		cp[iph->saddr()] = 1.0; // so does the source
		if (k != 0)
			cp[k] = 1.0; // and k, from which v received it

		const rx_record &mine = my_records_[v];
		double te = 0.0;
		bool uncovered = false; // true if U(u) is not empty
		for (std::map<uint8_t, double>::const_iterator it_nb = link_quality_.begin();
				it_nb != link_quality_.end(); ++it_nb) {
			const uint8_t j = it_nb->first;
			double &cp_j = cp[j];
			// Zhu et al., Formulas (1) and (2): CP_u(j) = 1 - (1 - CP_u(j)) * (1 - P_v(j|u)),
			// P_v(j|u) = sum_i (B_vj(i) & B_vu(i)) / sum_i B_vu(i) from my record of v and j's report on v
			if (j != v && cp_j < 1.0) {
				std::map<uint8_t, map_rx_records>::const_iterator it_j = reported_records_.find(j);
				if (it_j != reported_records_.end()) {
					map_rx_records::const_iterator it_rep = it_j->second.find(v);
					if (it_rep != it_j->second.end()) {
						const rx_record &rep = it_rep->second;
						// the window is the one of j's report, its 32 bits: transmissions rep.last, ..., rep.last - 31;
						// my record keeps 64 transmissions, so it covers the window even if j's report is older
						const int lag = static_cast<int16_t>(static_cast<uint16_t>(mine.last - rep.last));
						int den = 0;
						int num = 0;
						for (int i = 0; i < 32; ++i) {
							const int idx = lag + i; // bit of transmission rep.last - i in my record
							const int bu = (idx >= 0 && idx < 64) ? static_cast<int>((mine.bits >> idx) & 1ull) : 0;
							const int bj = static_cast<int>((rep.bits >> i) & 1ull);
							den += bu;
							num += bu & bj;
						}
						if (num > 0) // P_v(j|u) > 0
							cp_j = 1.0 - (1.0 - cp_j) * (1.0 - static_cast<double>(num) / den);
					}
				}
			}
			if (cp_j < alpha_) {
				te += it_nb->second * (1.0 - cp_j); // L(u,j) * (1 - CP_u(j))
				uncovered = true;
			}
		}

		if (first && !uncovered &&
				static_cast<int>(link_quality_.size()) >= min_known_) {
			// Zhu et al., Protocol 1: every known neighbour is already covered, no relay;
			// no timer is created: the next copies are discarded
			printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
					"recv(Packet *)::First copy of packet " + std::to_string(ch->uid()) +
					" from " + std::to_string(iph->saddr()) + ": all neighbours covered, no relay.");
		} else if (first) {
			// DFlood+: first copy, remember hop and time, draw the base delay
			state.hop = flh->hop();
			state.timestamp = Scheduler::instance().clock();
			state.base = uniform(t_min_, t_max_);

			// copy that will be sent when the timer fires (hop is set in doForward)
			Packet *relay = p->copy();
			hdr_cmn *rch = HDR_CMN(relay);
			rch->direction() = hdr_cmn::DOWN;
			rch->prev_hop_ = ipAddr_;
			rch->next_hop() = UWIP_BROADCAST;
			HDR_UWCPDFLOODING(relay)->prev_prev_hop_ = v;

			// the more uncovered neighbours I can reach, the earlier I transmit
			const double delay = state.base / (1.0 + te);
			state.timer = new UwcpdfloodingHandler(this, relay);
			state.timer->sched(delay);
			printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
					"recv(Packet *)::First copy of packet " + std::to_string(ch->uid()) +
					" from " + std::to_string(iph->saddr()) + ": TE " + std::to_string(te) +
					", relay scheduled in " + std::to_string(delay) + " s.");
		} else {
			bool cancel_now = false;

			// DFlood+ on the duplicate
			if (flh->hop() < state.hop) {
				state.hop = flh->hop(); // it travelled fewer hops: update
			} else if (flh->hop() > state.hop &&
					Scheduler::instance().clock() - state.timestamp <= t_dupl_) {
				state.nd++; // counted duplicate
				if (state.nd > n_dupl_ - uniform(0.0, 1.0)) // nd > NDupl - r: discard the forwarding
					cancel_now = true;
			}

			// Collective Flooding: U(u) is empty, every known neighbour is covered
			if (!uncovered)
				cancel_now = true;

			if (cancel_now) {
				state.timer->force_cancel();
				Packet::free(state.timer->pkt()); // cancel first, then free the stored copy
				delete state.timer;
				state.timer = nullptr;
				printOnLog(Logger::LogLevel::DEBUG, "UWCPDFLOODING",
						"recv(Packet *)::Duplicate of packet " + std::to_string(ch->uid()) +
						" from " + std::to_string(iph->saddr()) + ": relay cancelled (nd " +
						std::to_string(state.nd) + ", U(u) " + (uncovered ? "not empty" : "empty") + ").");
			} else {
				// keep the base delay, divided by (1 + TE) of the new situation; the countdown
				// started at the first copy, so never earlier than now
				const double delay = std::max(0.001,
						state.timestamp + state.base / (1.0 + te) - Scheduler::instance().clock());
				state.timer->resched(delay);
			}
		}

		Packet::free(p);
		return;
	}

	if (ch->direction() == hdr_cmn::DOWN) {
		if (iph->daddr() == 0) {
			printOnLog(Logger::LogLevel::ERROR, "UWCPDFLOODING",
					"recv(Packet *)::Destination address equals to 0.");
			Packet::free(p);
			return;
		}

		if (iph->daddr() == ipAddr_) {
			sendUp(p);
			return;
		}

		// new packet from the application: sent immediately with hop counter 1 (DFlood+)
		ch->prev_hop_ = ipAddr_;
		ch->next_hop() = UWIP_BROADCAST;
		flh->prev_prev_hop_ = 0;
		flh->hop() = 1;

		// my transmission number and the record of the neighbour whose turn it is;
		// if nobody has been heard yet there is no record: rec_node_ stays 0 (Packet::alloc() zeroes the headers)
		flh->tx_seq_ = ++tx_count_;
		if (!my_records_.empty()) {
			if (next_report_ == my_records_.end())
				next_report_ = my_records_.begin(); // std::map does not wrap around: back to the first neighbour
			flh->rec_node_ = next_report_->first;
			flh->rec_last_ = next_report_->second.last;
			flh->rec_map_ = static_cast<uint32_t>(next_report_->second.bits & 0xFFFFFFFFull);
			++next_report_;
		}
		ch->size() += hdr_uwcpdflooding::bytes_;
		sendDown(p);
		return;
	}

	printOnLog(Logger::LogLevel::ERROR, "UWCPDFLOODING",
			"recv(Packet *)::Direction different from UP or DOWN.");
	Packet::free(p);
} /* UwCPDflooding::recv */