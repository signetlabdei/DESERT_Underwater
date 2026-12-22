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
 * @file uwquantum.h
 * @author Davide Costa
 * \version 1.0.0
 * \brief  Header of the class which emulates the quantum channel.
 */

#ifndef UWQUANTUM_H
#define UWQUANTUM_H

#include <cmath>
#include <rng.h>

#include <uwopticalbeampattern.h>

#include "uwquantum-hdr.h"

constexpr double h = 6.62607015e-34; /**< Planck's costant */
constexpr double c = 2.99792458e8; /**< Speed of light */
constexpr double omega_sun = 6.67e-5; /**< Solid angle of the solar disk
					observed from the surface of the water */

class UwQuantum : public UwOpticalBeamPattern
{

public:
	/**
	 * Constructor of UwQuantum class.
	 */
	UwQuantum();

	virtual void startRx(Packet *p);

	/**
	 * Set the basis in which you want to read the incoming polarization states
	 *
	 * @param list List of basis to set the detector
	 */
	void setReceiverBasisList(const std::vector<PolarizationBasis> *list);

protected:
	/**
	 * Gets the attenuation coefficient linked to the water from the LUT
	 *
	 * @param p Packet being received
	 * @return Attenuation coefficient linked to the water
	 */
	double getVarAttenuation(Packet *p);

private:
	// Laser parameters
	double mu; /**< Mean photon number per pulse */
	double phi; /**< Beamwidth */
	int lambda; /**< Wavelength */

	// Detector parameters
	double Ar; /**< Receiver aperture (inherited from UwOpticalPhy) */
	double eta; /**< Detector quantum efficiency (detection probability) */
	double D; /**< Dark counts */
	double delta_lambda; /**< Filter spectral width */
	double delta_t; /**< Bit period (blind time) */
	double delta_t_prime; /**< Receiver gate time */

	// Environmental parameters
	double k_infinite; /**< Irradiance diffuse attenuation coefficient */
	double E; /**< Solar spectral irradiance accounting for wavelength and
				 atmospheric conditions */

	const std::vector<PolarizationBasis> *receiver_basis_list;
};

#endif /* UWQUANTUM_H */
