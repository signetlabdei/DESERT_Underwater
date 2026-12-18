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
 * @file   uwcpflooding.cpp
 * @author Mikhail Kuznetsov
 * @version 1.0.0
 *
 * \brief Implements UwCPFlooding class: Collective Flooding (Zhu et al.,
 * NSDI'10).
 *
 */

#include "uwcpflooding.h"
#include "uwcpflooding-hdr.h"
#include "uwphysical.h"

int hdr_uwcpflooding::offset_ =
		0; /**< Offset used to access in
				<i>hdr_uwcpflooding</i> packets header. */
const int hdr_uwcpflooding::bytes_;

/**
 * Adds the module for UwCPFlooding in ns2.
 */
static class UwCPFloodingModuleClass : public TclClass
{
public:
	UwCPFloodingModuleClass()
		: TclClass("Module/UW/CPFLOODING")
	{
	}

	TclObject *
	create(int, const char *const *)
	{
		return (new UwCPFlooding());
	}
} class_module_uwcpflooding;

/**
 * Adds the header for <i>hdr_uwcpflooding</i> packets in ns2.
 */
static class UwCPFloodingPktClass : public PacketHeaderClass
{
public:
	UwCPFloodingPktClass()
		: PacketHeaderClass("PacketHeader/CPFLOODING", sizeof(hdr_uwcpflooding))
	{
		this->bind();
		bind_offset(&hdr_uwcpflooding::offset_);
	}
} class_uwcpflooding_pkt;

UwCPFloodingHandler::UwCPFloodingHandler(UwCPFlooding *m, Packet *p)
	: TimerHandler()
	, module_(m)
	, pkt_(p)
{
} /* UwCPFloodingHandler::UwCPFloodingHandler */

void
UwCPFloodingHandler::expire(Event *e)
{
	module_->doForward(pkt_);
} /* UwCPFloodingHandler::expire */

Packet *
UwCPFloodingHandler::pkt() const
{
	return pkt_;
} /* UwCPFloodingHandler::pkt */

UwCPFlooding::UwCPFlooding()
	: ip_addr_(0)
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

UwCPFlooding::~UwCPFlooding()
{
} /* UwCPFlooding::~UwCPFlooding */

int
UwCPFlooding::recvAsyncClMsg(ClMessage *m)
{
	return Module::recvAsyncClMsg(m);
} /* UwCPFlooding::recvAsyncClMsg */

int
UwCPFlooding::command(int argc, const char *const *argv)
{
	Tcl &tcl = Tcl::instance();

	if (argc == 2) {
		if (strcasecmp(argv[1], "getpacketsforwarded") == 0) {
			tcl.resultf("%lu", packets_forwarded_);
			return TCL_OK;
		}
	} else if (argc == 3) {
		if (strcasecmp(argv[1], "addr") == 0) {
			ip_addr_ = static_cast<uint8_t>(atoi(argv[2]));
			if (ip_addr_ == 0) {
				fprintf(stderr, "0 is not a valid IP address");
				return TCL_ERROR;
			}
			return TCL_OK;
		}
	}
	return Module::command(argc, argv);
} /* UwCPFlooding::command */

void
UwCPFlooding::recv(Packet *p)
{
	hdr_cmn *ch = HDR_CMN(p);
	hdr_uwip *iph = HDR_UWIP(p);
	hdr_uwcpflooding *flh = HDR_UWCPFLOODING(p);

	if (!ch->error()) {
		if (ch->direction() == hdr_cmn::UP) {
			const uint8_t v = ch->prev_hop_; // node that transmitted this copy

			// L(u,v) = 1 - PER of this frame, computed by the PHY in endRx()
			ClMsgStats stats_msg(1, BROADCAST); // layer 1 = PHY
			sendSyncClMsg(&stats_msg);
			const UwPhysicalStats *phy_stats =
					dynamic_cast<const UwPhysicalStats *>(stats_msg.getStats());
			if (phy_stats != nullptr)
				link_quality_[v] = 1.0 - phy_stats->last_per;

			// My record of v: bit i = transmission (last_ - i) of v received,
			// 64 kept.
			RxRecordMap::iterator it_rec = my_records_.find(v);
			if (it_rec == my_records_.end()) { // first frame heard from v
				my_records_[v].last_ = flh->tx_seq_;
				my_records_[v].bits_ = 1ull;
			} else {
				// newer by diff transmissions, mod 256 (right while v's frames
				// are < 128 apart)
				const int diff = static_cast<int8_t>(static_cast<uint8_t>(
						flh->tx_seq_ - it_rec->second.last_));
				if (diff > 0) {
					it_rec->second.bits_ =
							((diff >= 64) ? 0ull
										  : (it_rec->second.bits_ << diff)) |
							1ull;
					it_rec->second.last_ = flh->tx_seq_;
				}
			}
			// The record attached by v: which transmissions of rec_node_ v
			// received.
			if (flh->rec_node_ != 0) {
				RxRecord &reported = reported_records_[v][flh->rec_node_];
				reported.last_ = flh->rec_last_;
				reported.bits_ = flh->rec_map_;
			}

			if (iph->daddr() == 0) {
				std::cerr << "Destination address not set." << std::endl;
				Packet::free(p);
				return;
			} else if (iph->daddr() == ip_addr_) {
				sendUp(p);
				return;
			} else if (iph->saddr() == ip_addr_) {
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
			} else if (iph->daddr() != ip_addr_) {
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
			if (iph->daddr() == ip_addr_) {
				sendUp(p);
				return;
			} else { // iph->daddr() != ip_addr_
				ch->prev_hop_ = ip_addr_;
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

void
UwCPFlooding::processCopy(Packet *p)
{
	hdr_cmn *ch = HDR_CMN(p);
	hdr_uwip *iph = HDR_UWIP(p);
	const uint8_t v = ch->prev_hop_; // node that transmitted this copy
	// node from which v received it, 0 if v is the source
	const uint8_t k = HDR_UWCPFLOODING(p)->prev_prev_hop_;

	PacketStateMap &src_states = packet_states_[iph->saddr()];
	const bool first = (src_states.find(ch->uid()) == src_states.end());
	PacketState &state = src_states[ch->uid()];
	if (!first && state.timer_ == nullptr) {
		// already relayed, or decided not to relay: the duplicate is discarded
		Packet::free(p);
		return;
	}

	// CP_u(.) of this packet and TE(u)
	std::map<uint8_t, double> &cp = state.coverage_;
	cp[v] = 1.0; // v has the packet
	cp[iph->saddr()] = 1.0; // so does the source
	if (k != 0)
		cp[k] = 1.0; // and k, from which v received it

	const RxRecord &mine = my_records_[v];
	double te = 0.0;
	bool uncovered = false; // true if U(u) is not empty
	for (const std::pair<const uint8_t, double> &nb : link_quality_) {
		const uint8_t j = nb.first;
		double &cp_j = cp[j];
		if (j != v && cp_j < 1.0 && (reported_records_.count(j) > 0) &&
				(reported_records_[j].count(v) > 0)) {
			// Zhu et al., (1)-(2): CP_u(j) = 1 - (1 - CP_u(j)) * (1 -
			// P_v(j|u)), P_v(j|u) over the 8 transmissions of v in j's report
			const RxRecord &rep = reported_records_[j][v];
			const int lag = static_cast<int8_t>(
					static_cast<uint8_t>(mine.last_ - rep.last_)); // mod 256
			// which of them u received; none if j's report is older than the
			// 64 transmissions in my record (lag >= 64) or all 8 are newer
			// than my latest one (lag <= -8)
			uint8_t b_vu = 0;
			if (lag >= 0 && lag < 64)
				b_vu = static_cast<uint8_t>(mine.bits_ >> lag);
			else if (lag < 0 && lag > -8)
				b_vu = static_cast<uint8_t>(mine.bits_ << -lag);
			const uint8_t b_vj = static_cast<uint8_t>(rep.bits_); // which j got
			const int den = __builtin_popcount(b_vu);
			const int num = __builtin_popcount(b_vu & b_vj);
			if (num > 0) // P_v(j|u) > 0
				cp_j = 1.0 -
						(1.0 - cp_j) * (1.0 - static_cast<double>(num) / den);
		}
		if (cp_j < alpha_) {
			te += nb.second * (1.0 - cp_j); // L(u,j) * (1 - CP_u(j))
			uncovered = true;
		}
	}

	if (first && !uncovered &&
			link_quality_.size() >= static_cast<size_t>(min_known_)) {
		// all neighbors covered: no timer, the next copies are discarded
	} else if (first) {
		// copy that will be sent when the timer fires
		Packet *relay = p->copy();
		hdr_cmn *rch = HDR_CMN(relay);
		rch->direction() = hdr_cmn::DOWN;
		rch->prev_hop_ = ip_addr_;
		rch->next_hop() = UWIP_BROADCAST;
		HDR_UWCPFLOODING(relay)->prev_prev_hop_ = v;
		state.timer_ = new UwCPFloodingHandler(this, relay);
		state.timer_->sched(backoff_ / (1.0 + te));
	} else if (!uncovered) {
		// all neighbors covered: relay cancelled
		state.timer_->force_cancel();
		// cancel first, then free the stored copy
		Packet::free(state.timer_->pkt());
		delete state.timer_;
		state.timer_ = nullptr;
	} else {
		// the timer restarts from now
		state.timer_->resched(backoff_ / (1.0 + te));
	}
	Packet::free(p);
} /* UwCPFlooding::processCopy */

void
UwCPFlooding::stampHeader(hdr_uwcpflooding *fh)
{
	// Stamp my transmission number and the record of the next neighbor in
	// turn; rec_node_ = 0 (no record) if no neighbor has been heard yet
	fh->tx_seq_ = static_cast<uint8_t>(++tx_count_);
	if (my_records_.empty())
		return;
	if (next_report_ == my_records_.end())
		next_report_ = my_records_.begin(); // std::map does not wrap around
	fh->rec_node_ = next_report_->first;
	fh->rec_last_ = static_cast<uint8_t>(next_report_->second.last_);
	// the 8 newest transmissions
	fh->rec_map_ = static_cast<uint8_t>(next_report_->second.bits_);
	++next_report_;
} /* UwCPFlooding::stampHeader */

void
UwCPFlooding::doForward(Packet *p)
{
	stampHeader(HDR_UWCPFLOODING(p));
	// relayed; the handler is still inside expire(): do not delete it here
	packet_states_[HDR_UWIP(p)->saddr()][HDR_CMN(p)->uid()].timer_ = nullptr;
	packets_forwarded_++;
	sendDown(p);
} /* UwCPFlooding::doForward */