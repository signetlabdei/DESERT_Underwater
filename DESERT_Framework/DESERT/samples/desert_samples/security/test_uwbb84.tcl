# ----------------------------------------------------------------------------------
# This script depicts a simple stack in which two nodes exchange underwater quantum states
# to generate symmetric encryption keys for the acoustic channel using a BB84 protocol.
#
# BB84 test: classical channel = acoustic stack, quantum channel = optical UW/QUANTUM
# Node 0 = Alice, Node 1 = Bob
# ----------------------------------------------------------------------------------
# Author: Davide Costa <costadavid@dei.unipd.it>
# Version: 1.0.0
#
# Stack
#             Alice                                                          Bob
#   +--------------------------+                                  +--------------------------+
#   |  8. UW/APPLICATION       |                                  |  8. UW/APPLICATION       |
#   +--------------------------+   +--------------------------+   +--------------------------+
#   |  7. UW/BB84              | - |        UW/QUANTUM        | - |  7. UW/BB84              |
#   +--------------------------+   +--------------------------+   +--------------------------+
#   |  6. UW/UDP               |                                  |  6. UW/UDP               |
#   +--------------------------+                                  +--------------------------+
#   |  5. UW/STATICROUTING     |                                  |  5. UW/STATICROUTING     |
#   +--------------------------+                                  +--------------------------+
#   |  4. UW/IP                |                                  |  4. UW/IP                |
#   +--------------------------+                                  +--------------------------+
#   |  3. UW/MLL               |                                  |  3. UW/MLL               |
#   +--------------------------+                                  +--------------------------+
#   |  2. UW/CSMA_ALOHA        |                                  |  2. UW/CSMA_ALOHA        |
#   +--------------------------+                                  +--------------------------+
#   |  1. UW/PHYSICAL          |                                  |  1. UW/PHYSICAL          |
#   +--------------------------+                                  +--------------------------+
#            |         |                                                  |         |
#   +----------------------------------------------------------------------------------------+
#   |                                     UnderwaterChannel                                  |
#   +----------------------------------------------------------------------------------------+

######################################
# Flags to enable or disable options #
######################################
set opt(trace_files)        1
set opt(bash_parameters)    0

#####################
# Library Loading   #
#####################
load libMiracle.so
load libMiracleBasicMovement.so
load libUwmStd.so
load libuwip.so
load libuwstaticrouting.so
load libmphy.so
load libmmac.so
load libuwcsmaaloha.so
load libuwmll.so
load libuwudp.so
load libuwcbr.so
load libuwoptical_propagation.so
load libuwem_channel.so
load libuwoptical_channel.so
load libuwoptical_phy.so
load libuwopticalbeampattern.so
load libuwquantum.so
load libuwbb84.so
load libuwphysical.so
load libuwapplication.so

#############################
# NS-Miracle initialization #
#############################
set ns [new Simulator]
$ns use-Miracle

##################
# Tcl variables  #
##################
set opt(nn)                 2
set opt(bb84_start)         2
set opt(starttime)          10
set opt(stoptime)           200

# Acoustic (classical channel)
set opt(ac_freq)            25000.0
set opt(ac_bw)              5000.0
set opt(ac_bitrate)         48000.0
set opt(ac_txpower)         180.0
set opt(propagation_speed)  1400
set opt(maxinterval_)       20.0
set opt(ack_mode)           "setNoAckMode"

# Optical (quantum channel)
set opt(op_freq)            10000000
set opt(op_bw)              100000
set opt(op_bitrate)         1000000
set opt(op_txpower)         50
set opt(opt_acq_db)         10
set opt(temperatura)        293.15
set opt(txArea)             0.000010
set opt(rxArea)             0.0000011
set opt(c)                  0.043
set opt(theta)              1
set opt(id)                 [expr 1.0e-9]
set opt(il)                 [expr 1.0e-6]
set opt(shuntRes)           [expr 1.49e9]
set opt(sensitivity)        0.26
set opt(op_maxinterval_)    10.0
set opt(LUTpath)            "../dbs/optical_noise/LUT.txt"
set opt(atten_LUT)          "../dbs/optical_attenuation/lut_532nm/lut_532nm_CTD025.csv"
set opt(beam_lut_path)      "../dbs/bluecomm/beam_pattern/beam5mbps.csv"
set opt(range_lut_path)     "../dbs/bluecomm/max_range/max_range5mbps.csv"

# Application
set opt(pktsize)            125
set opt(cbr_period)         0.2
set opt(socket_comm)        1
set opt(rngstream)          1

if {$opt(bash_parameters)} {
    if {$argc != 4} {
        puts "The script requires: pktsize, period, socket_comm, rngstream"
        return
    } else {
        set opt(pktsize)       [lindex $argv 0]
        set opt(cbr_period)    [lindex $argv 1]
        set opt(socket_comm)   [lindex $argv 2]
        set opt(rngstream)     [lindex $argv 3]
    }
}

global defaultRNG
for {set k 0} {$k < $opt(rngstream)} {incr k} {
    $defaultRNG next-substream
}

if {$opt(trace_files)} {
    set opt(tracefilename) "./test_uwbb84.tr"
    set opt(tracefile) [open $opt(tracefilename) w]
    set opt(cltracefilename) "./test_uwbb84.cltr"
    set opt(cltracefile) [open $opt(cltracefilename) w]
} else {
    set opt(tracefilename) "/dev/null"
    set opt(tracefile) [open $opt(tracefilename) w]
    set opt(cltracefilename) "/dev/null"
    set opt(cltracefile) [open $opt(cltracefilename) w]
}

#########################
# Module Configuration  #
#########################
# Application
Module/UW/APPLICATION set debug_                  0
Module/UW/APPLICATION set period_                 $opt(cbr_period)
Module/UW/APPLICATION set PoissonTraffic_         0
Module/UW/APPLICATION set Payload_size_           $opt(pktsize)
Module/UW/APPLICATION set drop_out_of_order_      1
Module/UW/APPLICATION set EXP_ID_                 1
Module/UW/APPLICATION set destAddr_               0
Module/UW/APPLICATION set destPort_               0
Module/UW/APPLICATION set sea_trial_              0

# BB84 (n_ = useful bits, 4n states are sent; 4n <= 256)
Module/UW/BB84 set n_                             512
Module/UW/BB84 set debug_                         0
Module/UW/BB84 set destAddr_                      0
Module/UW/BB84 set destPort_                      0
Module/UW/BB84 set retransmit_timeout_            5.0
Module/UW/BB84 set max_retransmissions_           5

# Acoustic physical
Module/UW/PHYSICAL set BitRate_                   $opt(ac_bitrate)
Module/UW/PHYSICAL set AcquisitionThreshold_dB_   4.0
Module/UW/PHYSICAL set RxSnrPenalty_dB_           0
Module/UW/PHYSICAL set TxSPLMargin_dB_            0
Module/UW/PHYSICAL set TxPower_                   0
Module/UW/PHYSICAL set MaxTxSPL_dB_               $opt(ac_txpower)
Module/UW/PHYSICAL set MinTxSPL_dB_               10
Module/UW/PHYSICAL set MaxTxRange_                200
Module/UW/PHYSICAL set PER_target_                0
Module/UW/PHYSICAL set CentralFreqOptimization_   0
Module/UW/PHYSICAL set BandwidthOptimization_     0
Module/UW/PHYSICAL set SPLOptimization_           0
Module/UW/PHYSICAL set ConsumedEnergy_            0
Module/UW/PHYSICAL set NoiseSPD_                  0
Module/UW/PHYSICAL set debug_                     0

Module/UW/INTERFERENCE set debug_                 0
Module/UW/INTERFERENCE set use_maxinterval_       1
Module/UW/INTERFERENCE set maxinterval_           $opt(maxinterval_)

# Acoustic propagation and channel
MPropagation/Underwater set debug_                0
MPropagation/Underwater set windspeed_            10
MPropagation/Underwater set shipping_             0
Module/UnderwaterChannel set propSpeed_           $opt(propagation_speed)

# Quantum / optical physical
Module/UW/QUANTUM set TxPower_                    $opt(op_txpower)
Module/UW/QUANTUM set BitRate_                    $opt(op_bitrate)
Module/UW/QUANTUM set AcquisitionThreshold_dB_    $opt(opt_acq_db)
Module/UW/QUANTUM set Id_                         $opt(id)
Module/UW/QUANTUM set Il_                         $opt(il)
Module/UW/QUANTUM set R_                          $opt(shuntRes)
Module/UW/QUANTUM set S_                          $opt(sensitivity)
Module/UW/QUANTUM set T_                          $opt(temperatura)
Module/UW/QUANTUM set Ar_                         $opt(rxArea)
Module/UW/QUANTUM set debug_                      0
Module/UW/QUANTUM set NoiseSPD_                   0
Module/UW/QUANTUM set noise_threshold             0
Module/UW/QUANTUM set inclination_angle_          0
Module/UW/QUANTUM set phi_                        0.002

Module/UW/OPTICAL/Propagation set Ar_             $opt(rxArea)
Module/UW/OPTICAL/Propagation set At_             $opt(txArea)
Module/UW/OPTICAL/Propagation set c_              $opt(c)
Module/UW/OPTICAL/Propagation set theta_          $opt(theta)
Module/UW/OPTICAL/Propagation set debug_          0

Module/UW/Optical/Channel set debug_              0

Module/UW/CSMA_ALOHA set listen_time_             [expr 1.0e-12]
Module/UW/CSMA_ALOHA set wait_costant_            [expr 1.0e-12]

# Scheduler (necessario per i socket di UW/APPLICATION)
Scheduler/RealTime set maxinterval_               0
Scheduler/RealTime set slop_warning               0
Scheduler/RealTime set min_bin_width_             0
Scheduler/RealTime set adjust_new_width_interval_ 0
$ns use-scheduler RealTime

#################################
# Channels, propagation, masks  #
#################################
# Acoustic (classical)
set ac_channel     [new Module/UnderwaterChannel]
set ac_propagation [new MPropagation/Underwater]
set ac_mask [new MSpectralMask/Rect]
$ac_mask setFreq              $opt(ac_freq)
$ac_mask setBandwidth         $opt(ac_bw)
$ac_mask setPropagationSpeed  $opt(propagation_speed)

# Optical (quantum)
set op_propagation [new Module/UW/OPTICAL/Propagation]
$op_propagation setLUTFileName $opt(atten_LUT)
$op_propagation setLUT
$op_propagation setFixedC
set op_channel [new Module/UW/Optical/Channel]
set op_mask [new MSpectralMask/Rect]
$op_mask setFreq       $opt(op_freq)
$op_mask setBandwidth  $opt(op_bw)

################################
# Procedure(s) to create nodes #
################################
proc createNode { id } {
    global ns opt node position posdb
    global app bb84 udp ipr ipif mll mac phy qphy portnum
    global ac_channel ac_propagation ac_mask
    global op_channel op_propagation op_mask

    set node($id) [$ns create-M_Node $opt(tracefile) $opt(cltracefile)]

    set app($id)  [new Module/UW/APPLICATION]
    set bb84($id) [new Module/UW/BB84]
    set udp($id)  [new Module/UW/UDP]
    set ipr($id)  [new Module/UW/StaticRouting]
    set ipif($id) [new Module/UW/IP]
    set mll($id)  [new Module/UW/MLL]
    set mac($id)  [new Module/UW/CSMA_ALOHA]
    set phy($id)  [new Module/UW/PHYSICAL]
    set qphy($id) [new Module/UW/QUANTUM]

    $node($id) addModule 8 $app($id)   0 "APP"
    $node($id) addModule 7 $bb84($id)  0 "BB84"
    $node($id) addModule 6 $udp($id)   0 "UDP"
    $node($id) addModule 5 $ipr($id)   0 "IPR"
    $node($id) addModule 4 $ipif($id)  0 "IPF"
    $node($id) addModule 3 $mll($id)   0 "MLL"
    $node($id) addModule 2 $mac($id)   0 "MAC"
    $node($id) addModule 1 $phy($id)   0 "PHY"
    $node($id) addModule 1 $qphy($id)  0 "QPHY"

    # Classical branch
    $node($id) setConnection $app($id)   $bb84($id)  0
    $node($id) setConnection $bb84($id)  $udp($id)   0
    $node($id) setConnection $udp($id)   $ipr($id)   0
    $node($id) setConnection $ipr($id)   $ipif($id)  0
    $node($id) setConnection $ipif($id)  $mll($id)   0
    $node($id) setConnection $mll($id)   $mac($id)   0
    $node($id) setConnection $mac($id)   $phy($id)   0
    $node($id) addToChannel  $ac_channel $phy($id)   0

    # Quantum branch: BB84 directly on UW/QUANTUM, no modules in between
    $node($id) setConnection $bb84($id)  $qphy($id)  0
    $node($id) addToChannel  $op_channel $qphy($id)  0

    set portnum($id) [$udp($id) assignPort $bb84($id)]
    $ipif($id) addr [expr $id + 1]

    # Position
    set position($id) [new "Position/BM"]
    $node($id) addPosition $position($id)
    set posdb($id) [new "PlugIn/PositionDB"]
    $node($id) addPlugin $posdb($id) 20 "PDB"
    $posdb($id) addpos [$ipif($id) addr] $position($id)

    # Application sockets
    set prt_ [expr $id + 4000]
    $app($id) set Socket_Port_ $prt_
    $app($id) setSocketProtocol "TCP"
    $app($id) set node_ID_ [expr $id + 1]

    # MAC
    $mac($id) $opt(ack_mode)
    $mac($id) initialize

    # Acoustic PHY
    set interf_ac($id) [new "Module/UW/INTERFERENCE"]
    $phy($id) setPropagation $ac_propagation
    $phy($id) setSpectralMask $ac_mask
    $phy($id) setInterference $interf_ac($id)
    $phy($id) setInterferenceModel "MEANPOWER"

    # Quantum / optical PHY
    set interf_op($id) [new "MInterference/MIV"]
    $interf_op($id) set maxinterval_ $opt(op_maxinterval_)
    $interf_op($id) set debug_       0
    $qphy($id) setInterference $interf_op($id)
    $qphy($id) setPropagation $op_propagation
    $qphy($id) setSpectralMask $op_mask
    $qphy($id) setLUTFileName "$opt(LUTpath)"
    $qphy($id) setLUTSeparator " "
    $qphy($id) setBeamPatternPath "$opt(beam_lut_path)"
    $qphy($id) setMaxRangePath "$opt(range_lut_path)"
    $qphy($id) useLUT
    $qphy($id) setVariableTemperature
    if {$id == 0} {
        $qphy($id) setInclinationAngle [expr -3.14 / 2]
    } else {
        $qphy($id) setInclinationAngle [expr 3.14 / 2]
    }

    # BB84 wiring
    $bb84($id) setQuantumModule $qphy($id)
    $bb84($id) addClassicalLayer [$udp($id) Id_]
    # addQuantumLayer: vedi nota sul C++ (Id_ del quantum e' sovrascritto)
    $bb84($id) addQuantumLayer [$qphy($id) Id_]
    if {$id == 0} {
        $bb84($id) setRole "Alice"
    } else {
        $bb84($id) setRole "Bob"
    }
    $bb84($id) setAuthKey 00112233445566778899aabbccddeeff
    $bb84($id) setLogLevel 2
}

#################
# Node Creation #
#################
for {set id 0} {$id < $opt(nn)} {incr id} {
    createNode $id
}

################################
# Inter-node module connection #
################################
for {set id1 0} {$id1 < $opt(nn)} {incr id1} {
    set id2 [expr 1 - $id1]
    $app($id1)  set destAddr_ [$ipif($id2) addr]
    $app($id1)  set destPort_ $portnum($id2)
    $bb84($id1) set destAddr_ [$ipif($id2) addr]
    $bb84($id1) set destPort_ $portnum($id2)
}

# ARP tables
for {set id1 0} {$id1 < $opt(nn)} {incr id1} {
    for {set id2 0} {$id2 < $opt(nn)} {incr id2} {
        $mll($id1) addentry [$ipif($id2) addr] [$mac($id2) addr]
    }
}

# Routing tables
for {set id1 0} {$id1 < $opt(nn)} {incr id1} {
    for {set id2 0} {$id2 < $opt(nn)} {incr id2} {
        if {$id1 != $id2} {
            $ipr($id1) addRoute [$ipif($id2) addr] [$ipif($id2) addr]
        }
    }
}

# Positions (verticali, come nel test ottico)
for {set id 0} {$id < $opt(nn)} {incr id} {
    $position($id) setX_ 0
    $position($id) setY_ 0
    $position($id) setZ_ [expr -5 - $id*100]
}

###################
# Final Procedure #
###################
proc finish {} {
    global ns opt app
    puts "---------------------------------------------------------------------"
    puts "BB84 simulation summary"
    puts "packet size : $opt(pktsize) byte"
    puts "app period  : $opt(cbr_period) s"
    puts "---------------------------------------------------------------------"
    for {set i 0} {$i < $opt(nn)} {incr i} {
        puts "App $i: sent [$app($i) getsentpkts], received [$app($i) getrecvpkts], thr [$app($i) getthr]"
    }
    $ns flush-trace
    close $opt(tracefile)
}

###################
# start simulation
###################
# Bob prepara il ricevitore prima che Alice inizi a inviare gli stati
$ns at [expr $opt(bb84_start) - 1] "$bb84(1) prepareReceiver"
$ns at $opt(bb84_start)            "$bb84(0) startProtocol"

# Il traffico parte dopo lo scambio della chiave
for {set id 0} {$id < $opt(nn)} {incr id} {
    $ns at $opt(starttime) "$app($id) start"
    $ns at $opt(stoptime)  "$app($id) stop"
}

$ns at [expr $opt(stoptime) + 30.0] "finish; $ns halt"
$ns run
