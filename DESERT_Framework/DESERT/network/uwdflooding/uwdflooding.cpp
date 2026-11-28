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
// UwDflooding - DFlood+ (Rules 1-8).
//   Rule 1  : a packet from the application is sent down at once with hop = 1
//   Rule 2  : first copy of somebody else's packet -> relay after uniform(t_min_, t_max_)
//   Rule 3  : a duplicate with a LOWER hop counter updates the hop counter of the packet to relay
//   Rule 4-6: a duplicate with a HIGHER hop counter, received within t_dupl_ of the first copy, is counted (nd);
//             if nd > n_dupl_ - r (r uniform in (0,1)) the relay is discarded
//   Rule 7  : the destination broadcasts ONE "Receive Notification" per packet
//   Rule 8  : a node receiving the notification discards its pending relay of that packet
//
#include "uwdflooding.h"
#include "uwdflooding-hdr.h"

#define uniform(a, b)  ((RNG::defaultrng()->uniform_double() * ((b) - (a)) + (a)))

extern packet_t PT_UWDFLOODING;
extern packet_t PT_UWDFLOODING_NOTIFICATION;

int hdr_uwdflooding::offset_ = 0; /**< Offset used to access in
                                     <i>hdr_uwdflooding</i> packets header. */

/**
 * Adds the module for UwDflooding in ns2.
 */
static class UwDfloodingModuleClass : public TclClass
{
public:
    UwDfloodingModuleClass()
        : TclClass("Module/UW/DFLOODING")
    {
    }

    TclObject*
    create(int, const char *const *)
    {
        return (new UwDflooding());
    }
} class_mod_uwdflooding;

/**
 * Adds the header for <i>hdr_uwdflooding</i> packets in ns2.
 */
static class UwDfloodingPktClass : public PacketHeaderClass
{
public:
    UwDfloodingPktClass()
        : PacketHeaderClass("PacketHeader/DFLOODING", sizeof(hdr_uwdflooding))
    {
        this->bind();
        bind_offset(&hdr_uwdflooding::offset_);
    }
} class_uwdflooding_pkt;

UwdfloodingHandler::UwdfloodingHandler(UwDflooding *m, Packet* p)
    : TimerHandler()
    , module_(m)
    , pkt_(p)
{
}

UwdfloodingHandler::~UwdfloodingHandler()
{
}

void
UwdfloodingHandler::expire(Event *e)
{
    module_->doForward(pkt_);
}

Packet*
UwdfloodingHandler::pkt() const
{
    return pkt_;
}

UwDflooding::UwDflooding()
    : ipAddr_(0)
    , packets_forwarded_(0)
    , t_max_(0)
    , t_min_(0)
    , n_dupl_(0)
    , t_dupl_(0)
{ // Binding to TCL variables.
    bind("t_max_", &t_max_);
    bind("t_min_", &t_min_);
    bind("n_dupl_", &n_dupl_);
    bind("t_dupl_", &t_dupl_);
} /* UwDflooding::UwDflooding */

UwDflooding::~UwDflooding()
{
} /* UwDflooding::~UwDflooding */

void
UwDflooding::doForward(Packet *p)
{
    hdr_uwdflooding *fh = HDR_UWDFLOODING(p);
    hdr_uwip *iph = HDR_UWIP(p);
    hdr_cmn *ch = HDR_CMN(p);

    // the state exists: it was created at the first copy, when the timer was set
    packet_state &state = packet_states_[iph->saddr()][ch->uid()];
    fh->hop() = state.hop + 1;
    state.timer = nullptr;   // relayed; the handler is still inside expire(): do not delete it here

    packets_forwarded_++;
    printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
            "doForward(Packet *)::Relay timer expired: packet " + std::to_string(ch->uid()) +
            " from " + std::to_string(iph->saddr()) + " sent down with hop " + std::to_string(fh->hop()) + ".");
    sendDown(p);
} /* UwDflooding::doForward */

int
UwDflooding::command(int argc, const char *const *argv)
{
    Tcl &tcl = Tcl::instance();

    if (argc == 2) {
        if (strcasecmp(argv[1], "getpacketsforwarded") == 0) {
            tcl.resultf("%lu", packets_forwarded_);
            return TCL_OK;
        } else if (strcasecmp(argv[1], "getfloodingheadersize") == 0) {
            tcl.resultf("%d", sizeof(hdr_uwdflooding));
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
} /* UwDflooding::command */

void
UwDflooding::recv(Packet *p)
{
    hdr_cmn *ch = HDR_CMN(p);
    hdr_uwip *iph = HDR_UWIP(p);
    hdr_uwdflooding *flh = HDR_UWDFLOODING(p);

    if (ch->error()) {
        Packet::free(p);
        return;
    }

    if (ch->direction() == hdr_cmn::UP) {
        // ---- Rule 8: "Receive Notification" - discard my pending relay of that packet ----
        if (ch->ptype() == PT_UWDFLOODING_NOTIFICATION) {
            map_source_states::iterator it_src = packet_states_.find(iph->saddr());
            if (it_src != packet_states_.end()) {
                map_packet_states::iterator it_pkt = it_src->second.find(ch->uid());
                if (it_pkt != it_src->second.end() && it_pkt->second.timer != nullptr) {
                    it_pkt->second.timer->force_cancel();
                    Packet::free(it_pkt->second.timer->pkt());    // cancel first, then free the stored copy
                    delete it_pkt->second.timer;
                    it_pkt->second.timer = nullptr;
                    printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                            "recv(Packet *)::Notification received: relay of packet " + std::to_string(ch->uid()) +
                            " from " + std::to_string(iph->saddr()) + " cancelled.");
                }
            }
            Packet::free(p);
            return;
        }

        if (iph->daddr() == 0) {
            printOnLog(Logger::LogLevel::ERROR, "UWDFLOODING",
                    "recv(Packet *)::Destination address not set.");
            Packet::free(p);
            return;
        }

        // ---- Rule 7: packet for me - ONE notification and ONE delivery per packet ----
        if (iph->daddr() == ipAddr_) {
            packet_state &state = packet_states_[iph->saddr()][ch->uid()];
            if (!state.notified) {
                state.notified = true;

                Packet *notif = Packet::alloc(); // all the headers are zeroed

                hdr_cmn *ch_ = HDR_CMN(notif);
                ch_->ptype() = PT_UWDFLOODING_NOTIFICATION;
                ch_->uid() = ch->uid();
                ch_->direction() = hdr_cmn::DOWN;
                ch_->prev_hop_ = ipAddr_;
                ch_->next_hop() = UWIP_BROADCAST;

                hdr_uwip *iph_ = HDR_UWIP(notif);
                iph_->saddr() = iph->saddr();
                iph_->daddr() = UWIP_BROADCAST;

                printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                        "recv(Packet *)::I am the destination of packet " + std::to_string(ch->uid()) +
                        " from " + std::to_string(iph->saddr()) + ": notification sent.");
                sendDown(notif);
                sendUp(p); // first copy: deliver
            } else {
                Packet::free(p); // duplicate: already delivered
            }
            return;
        }

        if (iph->saddr() == ipAddr_) {
            printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                    "recv(Packet *)::I am the source: free.");
            Packet::free(p);
            return;
        }

        // a broadcast is also for me: deliver a copy to my upper layers
        if (iph->daddr() == UWIP_BROADCAST) {
            ch->size() -= sizeof(hdr_uwdflooding);
            sendUp(p->copy());
            ch->size() += sizeof(hdr_uwdflooding);
        }

        // ---- flooding: decide whether to relay the packet (for another node or broadcast) ----
        map_packet_states &src_states = packet_states_[iph->saddr()];
        map_packet_states::iterator it_pkt = src_states.find(ch->uid());
        const bool first = (it_pkt == src_states.end());
        packet_state &state = first ? src_states[ch->uid()] : it_pkt->second;

        if (first) {
            /*
             * Rule 2: first time a given packet from and to other nodes is encountered,
             * schedule for forwarding after a delay drawn uniformly from [Tmin, Tmax].
             */
            state.hop = flh->hop();
            state.timestamp = Scheduler::instance().clock();

            // copy that will be sent when the timer fires (hop is set in doForward)
            Packet *relay = p->copy();
            hdr_cmn *rch = HDR_CMN(relay);
            rch->direction() = hdr_cmn::DOWN;
            rch->prev_hop_ = ipAddr_;
            rch->next_hop() = UWIP_BROADCAST;

            const double delay = uniform(t_min_, t_max_);
            state.timer = new UwdfloodingHandler(this, relay);
            state.timer->sched(delay);

            printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                    "recv(Packet *)::First copy of packet " + std::to_string(ch->uid()) +
                    " from " + std::to_string(iph->saddr()) + ": relay scheduled in " +
                    std::to_string(delay) + " s.");
        }
        else if (state.timer == nullptr) {
            // already relayed or the relay cancelled: nothing left to decide, the duplicate is discarded
            printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                    "recv(Packet *)::Packet " + std::to_string(ch->uid()) +
                    " from " + std::to_string(iph->saddr()) + " already relayed or cancelled: free.");
        }
        else if (flh->hop() < state.hop) {
            /*
             * Rule 3: a duplicate with a lower hop counter (having travelled fewer hops)
             * updates the hop counter of the packet to be forwarded.
             */
            state.hop = flh->hop();

            printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                    "recv(Packet *)::Duplicate of packet " + std::to_string(ch->uid()) +
                    " from " + std::to_string(iph->saddr()) + " with lower hop: hop set to " +
                    std::to_string(state.hop) + ".");
        }
        else if (flh->hop() > state.hop &&
                Scheduler::instance().clock() - state.timestamp <= t_dupl_) {
            /*
             * Rules 4-6: a duplicate with a higher hop counter received within t_dupl_ is counted.
             * If nd > NDupl - r (r in (0,1)) the forwarding is discarded. NDupl may be non-integer:
             * for nd = floor(NDupl) the forwarding is discarded with probability = fractional part.
             */
            state.nd++;
            if (state.nd > n_dupl_ - uniform(0.0, 1.0)) { // the timer is pending: checked above
                state.timer->force_cancel();
                Packet::free(state.timer->pkt());     // cancel first, then free the stored copy
                delete state.timer;
                state.timer = nullptr;

                printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                        "recv(Packet *)::Duplicate threshold reached for packet " + std::to_string(ch->uid()) +
                        " from " + std::to_string(iph->saddr()) + ": relay cancelled.");
            }
        }
        // else: same hop counter (or a late higher one) - not covered by the rules -> free

        Packet::free(p);
        return;
    }

    if (ch->direction() == hdr_cmn::DOWN) {
        if (iph->daddr() == 0) {
            printOnLog(Logger::LogLevel::ERROR, "UWDFLOODING",
                    "recv(Packet *)::Destination address equals to 0.");
            Packet::free(p);
            return;
        }

        if (iph->daddr() == ipAddr_) {
            sendUp(p);
            return;
        }

        /*
         * Rule 1: when a new packet is received from the application layer,
         * send down to MAC layer immediately with hop counter set to 1.
         */
        ch->prev_hop_ = ipAddr_;
        ch->next_hop() = UWIP_BROADCAST;
        ch->size() += sizeof(hdr_uwdflooding);
        flh->hop() = 1;

        printOnLog(Logger::LogLevel::DEBUG, "UWDFLOODING",
                "recv(Packet *)::New packet " + std::to_string(ch->uid()) +
                " from the application: sent down with hop 1.");
        sendDown(p);
        return;
    }

    printOnLog(Logger::LogLevel::ERROR, "UWDFLOODING",
            "recv(Packet *)::Direction different from UP or DOWN.");
    Packet::free(p);
} /* UwDflooding::recv */