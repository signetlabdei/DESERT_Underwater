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
 * @file uwquantum.cpp
 * @author Davide Costa
 * \version 1.0.0
 * \brief  Implementation of the class which emulates the quantum channel.
 */

#include "uwquantum.h"
#include "uwoptical-mpropagation.h"

static class UwQuantumClass : public TclClass
{
public:
	UwQuantumClass()
		: TclClass("Module/UW/QUANTUM")
	{
	}
	TclObject *
	create(int, const char *const *)
	{
		return (new UwQuantum);
	}
} class_module_quantum;

UwQuantum::UwQuantum()
	: UwOpticalBeamPattern()
	, receiver_basis_list(nullptr)
{
	bind("mu_", &mu);
	bind("phi_", &phi);
	bind("lambda_", &lambda);
	bind("Ar_", &Ar);
	bind("eta_", &eta);
	bind("D_", &D);
	bind("delta_lambda_", &delta_lambda);
	bind("delta_t_", &delta_t);
	bind("delta_t_prime_", &delta_t_prime);
	bind("E_", &E);
	bind("k_infinite_", &k_infinite);
}

double
UwQuantum::getVarAttenuation(Packet *p)
{
	return ((UwOpticalMPropagation *) propagation_)->getC(p);
}

void
UwQuantum::startRx(Packet *p)
{
	hdr_MPhy *ph = HDR_MPHY(p);
	hdr_uwquantum *q = HDR_UWQUANTUM(p);
	const double pi = acos(-1.0);
	Position *src = ph->srcPosition;
	Position *dst = ph->dstPosition;
	assert(src);
	assert(dst);

	PolarizationBasis rb;
	if (receiver_basis_list) {
		int uid = HDR_CMN(p)->uid();
		if (uid >= 0 && uid < (int) receiver_basis_list->size()) {
			rb = receiver_basis_list->at(uid);
		}
	}

	double qber;

	if (q->basis == rb) {
		// If the basis match then compute QBER with the formula

		/* Attenuation coefficient linked to the water */
		double chi_c = getVarAttenuation(p);
		/* Depth of the communication */
		double z = use_woss_ ? -dst->getAltitude() : -dst->getZ();

		/* Incident spectral radiance */
		double Id0 = E / omega_sun;
		/* Spectral radiance */
		double Id = Id0 * exp(-k_infinite * z);
		/* Field of view of the detector */
		double omega = 2 * pi * (1 - cos(phi * 2 * pi / 360));
		/* Node distance */
		double r = src->getDist(dst);

		double noise_photons =
				(Id * Ar * delta_t_prime * lambda * delta_lambda * omega) /
				(4 * h * c * delta_t);
		double water_transmission =
				exp(-chi_c * r) * (mu * eta) / (2 * delta_t);

		qber = (D + noise_photons) /
				(water_transmission + 2 * D + 2 * noise_photons);
	} else {
		// Otherwise you will get a random outcome of the polarization state
		qber = 0.5;
	}

	// Hide the basis selected by the transmitter since
	// this information can not be inferred by the receiver
	q->basis = rb;

	printOnLog(Logger::LogLevel::DEBUG,
			"UWQUANTUM",
			"startRx::received a polarization state with QBER = " +
					std::to_string(qber));

	double random = RNG::defaultrng()->uniform_double();
	if (random < qber) {
		q->polarization_state = !q->polarization_state;
		printOnLog(Logger::LogLevel::DEBUG,
				"UWQUANTUM",
				"startRx::quantum state altered");
	}

	UwOpticalBeamPattern::startRx(p);
}

void
UwQuantum::setReceiverBasisList(const std::vector<PolarizationBasis> *list)
{
	receiver_basis_list = list;
}
