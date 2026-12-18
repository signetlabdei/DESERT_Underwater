# Copyright (c) 2026 Regents of the SIGNET lab, University of Padova.
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
# 3. Neither the name of the University of Padova (SIGNET lab) nor the
#    names of its contributors may be used to endorse or promote products
#    derived from this software without specific prior written permission.
#
# Author: Kuznetsov Mikhail <kuznetsovm@dei.unipd.it>
# Version: 1.0.0
#
# One test for the four flooding protocols, all-to-all CBR traffic.
#
# Usage:  [ENV=value ...] ns test_uwflooding_all.tcl [seed]
#
# Configuration (environment variables, all optional):
#   PROTO       flooding | dflooding | cpflooding | cpdflooding   (default cpdflooding)
#   TOPO        ring | grid                                       (default ring)
#     ring:     NN nodes (default 8) on a circle of radius RADIUS [m] (default 500)
#     grid:     ROWS x COLS nodes (default 4 x 4), SPACING [m] between neighbours
#               (default 382.7, the neighbour distance of the ring)
#   TUNED=1     DFlood / CP+DFlood with T_MIN=10 T_MAX=130 T_DUPL=40 N_DUPL=1
#   CBR_PERIOD, START_SPREAD, STOPTIME, DRAIN, PKTSIZE    traffic [s] / [bytes]
#   TXPOWER, ACQ_THR    transmit power [dB re uPa], acquisition threshold [dB]
#   T_MIN, T_MAX, T_DUPL, N_DUPL    DFlood and CP+DFlood timers (override TUNED)
#   ALPHA       coverage threshold (default 0.8 for CP-Flood, 0.1 for CP+DFlood)
#   BACKOFF, MIN_KNOWN    CP-Flood back-off base T_b [s], minimum known neighbours
#   TTL, CACHE_TIME       Flooding TTL (default 6 ring, 15 grid), cache time [s]
#   DIST        old name, still accepted for RADIUS (ring) or SPACING (grid)
#   LOGLEVEL    0 = quiet
#
# Examples:
#   # CP+DFlood, ring, 120 s period, 124 dB, seed 1
#   PROTO=cpdflooding CBR_PERIOD=120 START_SPREAD=120 STOPTIME=3000 DRAIN=3000 \
#   TXPOWER=124 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 1
#
#   # DFlood with the tuned timers, same scenario
#   PROTO=dflooding TUNED=1 CBR_PERIOD=120 START_SPREAD=120 STOPTIME=3000 DRAIN=3000 \
#   TXPOWER=124 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 1
#
#   # CP-Flood, dense 4x4 grid (farthest pair 1000 m), 514 s period
#   PROTO=cpflooding TOPO=grid ROWS=4 COLS=4 SPACING=235.7 CBR_PERIOD=514 START_SPREAD=514 STOPTIME=2056 DRAIN=3000 \
#   TXPOWER=124 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 1
#
#   # Flooding, sparse 4x4 grid (TTL 15 by default)
#   PROTO=flooding TOPO=grid ROWS=4 COLS=4 SPACING=382.7 CBR_PERIOD=1286 START_SPREAD=1286 STOPTIME=5144 DRAIN=3000 \
#   TXPOWER=124 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 1
#
#   # DFlood, ring of 12 nodes with radius 700 m
#   PROTO=dflooding TOPO=ring NN=12 RADIUS=700 CBR_PERIOD=300 START_SPREAD=300 STOPTIME=3000 \
#   DRAIN=3000 TXPOWER=126 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 2
#
#   # CP+DFlood with alpha = 0.3 and a 32-byte payload
#   PROTO=cpdflooding ALPHA=0.3 PKTSIZE=32 CBR_PERIOD=60 START_SPREAD=60 \
#   TXPOWER=126 ACQ_THR=1 LOGLEVEL=0 ns test_uwflooding_all.tcl 3
#
# The last line of the output is
#   RESULT sent=... recv=... relays=... txpower=... acq=... llhdr=... delay=...

######################################
# Flags to enable or disable options #
######################################
set opt(verbose)            1

#####################
# Library Loading   #
#####################
load libMiracle.so
load libMiracleBasicMovement.so
load libmphy.so
load libUwmStd.so
load libuwinterference.so
load libuwphy_clmsgs.so
load libuwstats_utilities.so
load libuwphysical.so
load libuwcsmaaloha.so
load libuwip.so
load libuwmll.so
load libuwudp.so
load libuwcbr.so

set opt(proto) [expr {[info exists ::env(PROTO)] ? $::env(PROTO) : "cpdflooding"}]   ;# env PROTO
array set proto_class {flooding FLOODING dflooding DFLOODING cpflooding CPFLOODING cpdflooding CPDFLOODING}
array set proto_name  {flooding "Flooding" dflooding "DFlood" cpflooding "CP-Flood" cpdflooding "CP+DFlood"}
if {![info exists proto_class($opt(proto))]} {
    puts stderr "Unknown PROTO=$opt(proto); use flooding, dflooding, cpflooding or cpdflooding"
    exit 1
}
set opt(ipr_class) "Module/UW/$proto_class($opt(proto))"
load libuw$opt(proto).so

#############################
# NS-Miracle initialization #
#############################
set opt(llhdr) [expr {([info exists ::env(LLHDR)] && $::env(LLHDR) == 0) ? 0 : 1}]
# FIX: PacketHeader/LL (the ns link-layer header) is not registered in this ns build, so its offset stays 0 and
# it overwrites the FIRST bytes of the first allocated header (the flooding header: TTL / hop / prev_prev_hop).
# Registering it gives it its own space. Must be done before "new Simulator". env LLHDR=0 switches the fix off.
if {![info exists ::env(LLHDR)] || $::env(LLHDR) != 0} {
    PacketHeaderManager set tab_(PacketHeader/LL) 1
}

set ns [new Simulator]
$ns use-Miracle

##################
# Tcl variables  #
##################
set opt(start_clock) [clock seconds]

# --- Parameters imported from DESERT TDMA configuration ---
set opt(topo) [expr {[info exists ::env(TOPO)] ? $::env(TOPO) : "ring"}]   ;# env TOPO: ring | grid
proc envor {name def} { expr {[info exists ::env($name)] ? $::env($name) : $def} }
switch -- $opt(topo) {
    ring {
        set opt(nn)     [envor NN 8]                         ;# env NN: number of nodes
        set opt(radius) [envor RADIUS [envor DIST 500]]      ;# env RADIUS: ring radius [m]
        set opt(dist)   $opt(radius)
    }
    grid {
        set opt(rows)    [envor ROWS 4]                      ;# env ROWS: nodes per column
        set opt(cols)    [envor COLS 4]                      ;# env COLS: nodes per row
        set opt(spacing) [envor SPACING [envor DIST [expr {2 * 500 * sin(3.141592653589793 / 8)}]]]   ;# env SPACING: distance between neighbours [m]; default = ring neighbour distance, 382.7 m
        set opt(nn)      [expr {$opt(rows) * $opt(cols)}]
        set opt(dist)    $opt(spacing)
    }
    default { puts stderr "Unknown TOPO=$opt(topo); use ring or grid"; exit 1 }
}

set opt(starttime)          1
set opt(stoptime)           [expr {[info exists ::env(STOPTIME)] ? $::env(STOPTIME) : 1000}]
set opt(txduration)         [expr {$opt(stoptime) - $opt(starttime)}]
set opt(seedcbr)            1
set opt(maxinterval_)       50.0
set opt(freq)               25000.0
set opt(bw)                 5000.0
set opt(bitrate)            2400.0   ;# TDMA Standard Bitrate

set opt(txpower)            [expr {[info exists ::env(TXPOWER)] ? $::env(TXPOWER) : 180.0}]   ;# Transmit power, dB re uPa; env TXPOWER overrides
set opt(acq_thr)             [expr {[info exists ::env(ACQ_THR)] ? $::env(ACQ_THR) : 10.0}]   ;# PHY acquisition threshold, dB; env ACQ_THR overrides
set opt(per_tgt)            0.01
set opt(rx_snr_penalty_db)  0.0
set opt(tx_margin_db)       10.0

if {$argc > 0} { set opt(seedcbr) [lindex $argv 0] }   ;# ns test.tcl <seed>
set opt(loglevel) [expr {[info exists ::env(LOGLEVEL)] ? $::env(LOGLEVEL) : 3}]   ;# env LOGLEVEL (0 = quiet)
set opt(maclog)   [expr {[info exists ::env(COUNTTX)] ? 3 : $opt(loglevel)}]   ;# env COUNTTX=1: MAC logs stateTxData() so the runner can count frames on air
set opt(iprlog)   [expr {[info exists ::env(IPRLOG)] ? $::env(IPRLOG) : $opt(loglevel)}]   ;# env IPRLOG: log level of the flooding module only
set rng [new RNG]
$rng seed $opt(seedcbr)
$rng default            ;# module delays use RNG::defaultrng(): without this every run is identical

set opt(pktsize) [expr {[info exists ::env(PKTSIZE)] ? $::env(PKTSIZE) : 64}]      ;# TDMA standard packet size (bytes)
set opt(cbr_period) [expr {[info exists ::env(CBR_PERIOD)] ? $::env(CBR_PERIOD) : 20}]   ;# CBR interval (s), env CBR_PERIOD

# no trace files: create-M_Node needs two channels, so both go to /dev/null
set opt(tracefile)   [open /dev/null w]
set opt(cltracefile) [open /dev/null w]

set channel [new Module/UnderwaterChannel]
set propagation [new MPropagation/Underwater]
set data_mask [new MSpectralMask/Rect]
$data_mask setFreq       $opt(freq)
$data_mask setBandwidth  $opt(bw)

#########################
# Module Configuration  #
#########################
Module/UW/CBR set packetSize_          $opt(pktsize)
Module/UW/CBR set period_              $opt(cbr_period)
Module/UW/CBR set PoissonTraffic_      0
Module/UW/CBR set drop_out_of_order_   0

# Protocol parameters (env variables override the defaults)
set tuned [expr {[info exists ::env(TUNED)] && $::env(TUNED) != 0}]   ;# env TUNED=1: tuned DFlood / CP+DFlood timers
switch -- $opt(proto) {
    flooding {
        Module/UW/FLOODING set ttl_                [envor TTL [expr {$opt(topo) eq "grid" ? 15 : 6}]]
        # stock UW/FLOODING relays a packet again after maximum_cache_time_; the other protocols never do
        Module/UW/FLOODING set maximum_cache_time_ [envor CACHE_TIME 1000000]
        Module/UW/FLOODING set optimize_           1
    }
    dflooding - cpdflooding {
        $opt(ipr_class) set t_min_  [envor T_MIN  [expr {$tuned ? 10  : 5}]]    ;# [s]
        $opt(ipr_class) set t_max_  [envor T_MAX  [expr {$tuned ? 130 : 65}]]   ;# [s]
        $opt(ipr_class) set t_dupl_ [envor T_DUPL [expr {$tuned ? 40  : 20}]]   ;# [s]
        $opt(ipr_class) set n_dupl_ [envor N_DUPL [expr {$tuned ? 1   : 2.5}]]
        if {$opt(proto) eq "cpdflooding"} {
            Module/UW/CPDFLOODING set alpha_ [envor ALPHA 0.1]
        }
    }
    cpflooding {
        Module/UW/CPFLOODING set backoff_   [envor BACKOFF 100]   ;# T_b [s]
        Module/UW/CPFLOODING set alpha_     [envor ALPHA 0.8]
        Module/UW/CPFLOODING set min_known_ [envor MIN_KNOWN 3]
    }
}

Module/UW/CSMA_ALOHA set buffer_pkts_    100
Module/UW/CSMA_ALOHA set max_tx_tries_   3

Module/UW/PHYSICAL set debug_                    0
Module/UW/PHYSICAL set BitRate_                  $opt(bitrate)
Module/UW/PHYSICAL set AcquisitionThreshold_dB_  $opt(acq_thr)
Module/UW/PHYSICAL set RxSnrPenalty_dB_          $opt(rx_snr_penalty_db)
Module/UW/PHYSICAL set TxSPLMargin_dB_            $opt(tx_margin_db)
Module/UW/PHYSICAL set MaxTxSPL_dB_              $opt(txpower)
Module/UW/PHYSICAL set MinTxSPL_dB_              10
Module/UW/PHYSICAL set MaxTxRange_                40000
Module/UW/PHYSICAL set PER_target_                $opt(per_tgt)
Module/UW/PHYSICAL set CentralFreqOptimization_  0
Module/UW/PHYSICAL set BandwidthOptimization_    0
Module/UW/PHYSICAL set SPLOptimization_          1

################################
# Procedure to create Mesh Node#
################################
proc createNode { id } {
    global channel propagation data_mask ns cbr position node udp portnum ipr ipif
    global phy posdb opt mll mac interf_data

    set node($id) [$ns create-M_Node $opt(tracefile) $opt(cltracefile)]

    # Dynamic allocation: Create CBR instances for (nn - 1) peers
    for {set target 0} {$target < $opt(nn)} {incr target} {
        if {$id != $target} {
            set cbr($id,$target) [new Module/UW/CBR]
        }
    }

    set udp($id)  [new Module/UW/UDP]
    set ipr($id)  [new $opt(ipr_class)]
    set ipif($id) [new Module/UW/IP]
    set mll($id)  [new Module/UW/MLL]
    set mac($id)  [new Module/UW/CSMA_ALOHA]
    set phy($id)  [new Module/UW/PHYSICAL]

    # Attach layer 7 applications
    for {set target 0} {$target < $opt(nn)} {incr target} {
        if {$id != $target} {
            $node($id) addModule 7 $cbr($id,$target) 0 "CBR"
        }
    }

    $node($id) addModule 6 $udp($id)   0 "UDP"
    $node($id) addModule 5 $ipr($id)   0 "IPR"
    $node($id) addModule 4 $ipif($id)  0 "IPF"
    $node($id) addModule 3 $mll($id)   0 "MLL"
    $node($id) addModule 2 $mac($id)   0 "MAC"
    $node($id) addModule 1 $phy($id)   0 "PHY"

    # Configure logging
    $udp($id)  enableLog
    $ipr($id)  enableLog
    $ipif($id) enableLog
    $mll($id)  enableLog
    $mac($id)  enableLog
    $phy($id)  enableLog

    $udp($id)  setLogLevel $opt(loglevel)
    $ipr($id)  setLogLevel $opt(iprlog)
    $ipif($id) setLogLevel $opt(loglevel)
    $mll($id)  setLogLevel $opt(loglevel)
    $mac($id)  setLogLevel $opt(maclog)
    $phy($id)  setLogLevel $opt(loglevel)


    # Connect L7 -> L6
    for {set target 0} {$target < $opt(nn)} {incr target} {
        if {$id != $target} {
            $node($id) setConnection $cbr($id,$target) $udp($id) 0
        }
    }

    $node($id) setConnection $udp($id)   $ipr($id)  0
    $node($id) setConnection $ipr($id)   $ipif($id) 0
    $node($id) setConnection $ipif($id)  $mll($id)  0
    $node($id) setConnection $mll($id)   $mac($id)  0
    $node($id) setConnection $mac($id)   $phy($id)  0
    $node($id) addToChannel  $channel    $phy($id)  0

    # Assign dynamic listening sockets for mesh traffic
    for {set src 0} {$src < $opt(nn)} {incr src} {
        if {$id != $src} {
            set portnum($src,$id) [$udp($id) assignPort $cbr($id,$src)]
        }
    }

    set tmp_ [expr {$id + 1}]
    $ipif($id) addr $tmp_
    $ipr($id)  addr $tmp_
    $mac($id) setNoAckMode

    # Positioning setup
    set position($id) [new "Position/BM"]
    $node($id) addPosition $position($id)
    set posdb($id) [new "PlugIn/PositionDB"]
    $node($id) addPlugin $posdb($id) 20 "PDB"
    $posdb($id) addpos [$mac($id) addr] $position($id)

    set interf_data($id) [new "Module/UW/INTERFERENCE"]
    $interf_data($id) set maxinterval_ $opt(maxinterval_)
    $interf_data($id) set debug_       0

    $phy($id) setPropagation $propagation
    $phy($id) setSpectralMask $data_mask
    $phy($id) setInterference $interf_data($id)
    $mac($id) initialize
}

#################
# Node Creation #
#################
for {set id 0} {$id < $opt(nn)} {incr id} {
    createNode $id
}

################################
# All-to-All Dynamic Binding
################################
for {set src 0} {$src < $opt(nn)} {incr src} {
    for {set dst 0} {$dst < $opt(nn)} {incr dst} {
        if {$src != $dst} {
            $cbr($src,$dst) set destAddr_ [$ipif($dst) addr]
            $cbr($src,$dst) set destPort_ $portnum($src,$dst)
        }
    }
}

###################
# Populate Mesh ARP
###################
for {set id1 0} {$id1 < $opt(nn)} {incr id1} {
    for {set id2 0} {$id2 < $opt(nn)} {incr id2} {
        if {$id1 != $id2} {
            $mll($id1) addentry [$ipif($id2) addr] [$mac($id2) addr]
        }
    }
}

###############################################
# Node Placement: Geometry Setup
###############################################
set center_x 1000
set center_y 1000
set PI       3.141592653589793

if {$opt(topo) eq "grid"} {
    # rows x cols grid with spacing opt(spacing), centred on (center_x, center_y); node id = row * cols + col
    for {set id 0} {$id < $opt(nn)} {incr id} {
        set x [expr {$center_x + ($id % $opt(cols) - ($opt(cols) - 1) / 2.0) * $opt(spacing)}]
        set y [expr {$center_y + ($id / $opt(cols) - ($opt(rows) - 1) / 2.0) * $opt(spacing)}]
        $position($id) setX_ $x
        $position($id) setY_ $y
        $position($id) setZ_ -100
    }
} else {
    # ring of radius opt(radius)
    set angle_step [expr {2.0 * $PI / $opt(nn)}]
    for {set id 0} {$id < $opt(nn)} {incr id} {
        set current_angle [expr {$id * $angle_step}]
        $position($id) setX_ [expr {$center_x + $opt(radius) * cos($current_angle)}]
        $position($id) setY_ [expr {$center_y + $opt(radius) * sin($current_angle)}]
        $position($id) setZ_ -100
    }
}

#####################
# Start/Stop Timers #
#####################
set opt(start_spread) [expr {[info exists ::env(START_SPREAD)] ? $::env(START_SPREAD) : 0}]   ;# env START_SPREAD=s: CBR flows start at starttime + s*rand() (0 = all at once)
expr {srand($opt(seedcbr))}   ;# the start offsets depend on the seed argument only
for {set id 0} {$id < $opt(nn)} {incr id} {
    for {set target 0} {$target < $opt(nn)} {incr target} {
        if {$id != $target} {
            $ns at [expr {$opt(starttime) + $opt(start_spread) * rand()}] "$cbr($id,$target) start"
            $ns at $opt(stoptime)  "$cbr($id,$target) stop"
        }
    }
}

###################
# Final Procedure #
###################
proc get-app-per { tx_app rx_app } {
    set sent_packets [$tx_app getsentpkts]
    set received_packets [$rx_app getrecvpkts]

    if {$sent_packets == 0} { return 0.0 }
    return [expr {1.0 - (1.0 * $received_packets / $sent_packets)}]
}

proc finish {} {
    global ns opt cbr ipr proto_name tuned

    puts "---------------------------------------------------------------------"
    set variant ""
    if {$tuned && ($opt(proto) eq "dflooding" || $opt(proto) eq "cpdflooding")} { set variant ", tuned" }
    puts "All-to-All $proto_name($opt(proto)) Simulation$variant"
    if {$opt(topo) eq "grid"} {
        puts "Topology            : grid $opt(rows) x $opt(cols), spacing [format %.1f $opt(spacing)] m"
    } else {
        puts "Topology            : ring, radius [format %.1f $opt(radius)] m"
    }
    puts "Number of Nodes     : $opt(nn)"
    puts "Active Flows        : [expr {$opt(nn) * ($opt(nn) - 1)}]"
    puts "Packet Size         : $opt(pktsize) bytes"
    puts "CBR Period          : $opt(cbr_period) s"
    puts "Bitrate             : $opt(bitrate) bps"
    puts "Tx Power            : $opt(txpower) dB"
    puts "Acquisition thresh. : $opt(acq_thr) dB"
    puts "Simulation Duration : $opt(txduration) s (+ drain $opt(drain) s)"
    puts "---------------------------------------------------------------------"

    set total_throughput  0.0
    set total_sent_pkts   0.0
    set total_rcv_pkts    0.0
    set stream_count      0
    set ftt_sum 0.0

    for {set src 0} {$src < $opt(nn)} {incr src} {
        for {set dst 0} {$dst < $opt(nn)} {incr dst} {
            if {$src != $dst} {
                set stream_thr  [$cbr($dst,$src) getthr]
                set stream_sent [$cbr($src,$dst) getsentpkts]
                set stream_rcv  [$cbr($dst,$src) getrecvpkts]
                set ftt_sum [expr {$ftt_sum + [$cbr($dst,$src) getftt] * $stream_rcv}]
                set stream_per  [get-app-per $cbr($src,$dst) $cbr($dst,$src)]
                puts "FLOW $src $dst $stream_sent $stream_rcv"

                if {$opt(verbose)} {
                    puts "Node $src -> Node $dst | Thr: $stream_thr bps | PER: $stream_per | Sent: $stream_sent | Recv: $stream_rcv"
                }

                set total_throughput [expr {$total_throughput + $stream_thr}]
                set total_sent_pkts   [expr {$total_sent_pkts + $stream_sent}]
                set total_rcv_pkts    [expr {$total_rcv_pkts + $stream_rcv}]
                incr stream_count
            }
        }
    }

    set total_fwd 0
    for {set id 0} {$id < $opt(nn)} {incr id} {
        set total_fwd [expr {$total_fwd + [$ipr($id) getpacketsforwarded]}]
    }
    puts "---------------------------------------------------------------------"
    puts "Aggregate Network Performance Metrics:"
    puts "Mean Stream Throughput   : [expr {$total_throughput / $stream_count}] bps"
    puts "Total Sent Packets       : $total_sent_pkts"
    puts "Total Received Packets   : $total_rcv_pkts"
    if {$total_sent_pkts > 0} {
        puts "Network Packet Delivery Ratio : [format %.2f [expr {($total_rcv_pkts / $total_sent_pkts) * 100}]] %"
        puts "Delivered to destination (each original packet counted once, by any path): [expr {int($total_rcv_pkts)}] of [expr {int($total_sent_pkts)}]"
    }
    puts "Relays (packets forwarded by IPR, sum over nodes) : $total_fwd"
    if {$total_sent_pkts > 0} {
        puts "Relays per sent packet                            : [format %.2f [expr {double($total_fwd) / $total_sent_pkts}]]"
    }
    puts "---------------------------------------------------------------------"

    puts "RESULT sent=[expr {int($total_sent_pkts)}] recv=[expr {int($total_rcv_pkts)}] relays=$total_fwd txpower=$opt(txpower) acq=$opt(acq_thr) llhdr=$opt(llhdr) delay=[expr {$total_rcv_pkts > 0 ? $ftt_sum / $total_rcv_pkts : 0}]"
    $ns flush-trace
}

###################
# Start Simulation
###################
# time after the last CBR packet during which the network may still deliver (env DRAIN, default 250 s)
set opt(drain) [expr {[info exists ::env(DRAIN)] ? $::env(DRAIN) : 250.0}]
$ns at [expr {$opt(stoptime) + $opt(drain)}] "finish; $ns halt"
$ns run