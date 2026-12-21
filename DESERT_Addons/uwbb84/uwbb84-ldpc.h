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
 * @file uwbb84-ldpc.h
 * @author Davide Costa
 * \version 1.0.0
 * \brief Syndrome-based LDPC code and hash helpers used by the BB84 module.
 */

#ifndef UWBB84_LDPC_H
#define UWBB84_LDPC_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <set>
#include <vector>

#include <openssl/evp.h>

/**
 * Syndrome-based LDPC code used for one-way information reconciliation.
 * The parity-check matrix is generated from a fixed seed with a private
 * generator, so that Alice and Bob build exactly the same matrix.
 */
class SyndromeLdpc
{
public:
	/**
	 * Constructor of SyndromeLdpc class.
	 *
	 * @param k    Block length (number of key bits)
	 * @param m    Number of parity checks (syndrome length)
	 * @param dv   Number of checks each key bit takes part in
	 * @param seed Seed of the matrix generator (must be the same on both sides)
	 */
	SyndromeLdpc(int k, int m, int dv = 3, uint32_t seed = 0xB84B84)
		: k_(k)
		, m_(m)
		, chk_vars_(m)
		, var_edges_(k)
	{
		std::mt19937 rng(seed);
		for (int i = 0; i < k_; i++) {
			std::set<int> rows;
			while ((int) rows.size() < std::min(dv, m_)) {
				rows.insert((int) (rng() % m_));
			}
			for (int j : rows) {
				var_edges_[i].push_back({j, (int) chk_vars_[j].size()});
				chk_vars_[j].push_back(i);
			}
		}
	}

	/**
	 * Computes H * x (mod 2).
	 *
	 * @param x Key block
	 * @return Syndrome of the block
	 */
	std::vector<bool>
	syndrome(const std::vector<bool> &x) const
	{
		std::vector<bool> s(m_, false);
		for (int j = 0; j < m_; j++) {
			bool acc = false;
			for (int i : chk_vars_[j]) {
				acc ^= (bool) x[i];
			}
			s[j] = acc;
		}
		return s;
	}

	/**
	 * Finds the error pattern e such that H * e = syn, with the sum-product
	 * algorithm. syn is the XOR of Alice's and Bob's syndromes.
	 *
	 * @param syn        Syndrome difference
	 * @param p          Expected bit error probability
	 * @param e          Output error pattern
	 * @param iterations Number of belief propagation iterations
	 * @param max_iter   Maximum number of belief propagation iterations
	 * @return True if a pattern consistent with the syndrome was found
	 */
	bool
	decode(const std::vector<bool> &syn, double p, std::vector<bool> &e,
			int *iterations = nullptr, int max_iter = 100) const
	{
		p = std::min(std::max(p, 1e-4), 0.45);
		const double L0 = std::log((1.0 - p) / p); // Prior LLR of "no error"

		std::vector<std::vector<double>> v2c(m_), c2v(m_);
		for (int j = 0; j < m_; j++) {
			v2c[j].assign(chk_vars_[j].size(), L0);
			c2v[j].assign(chk_vars_[j].size(), 0.0);
		}
		e.assign(k_, false);

		for (int it = 0; it < max_iter; it++) {
			// Check node update
			for (int j = 0; j < m_; j++) {
				const int d = (int) chk_vars_[j].size();
				for (int a = 0; a < d; a++) {
					double prod = 1.0;
					for (int b = 0; b < d; b++) {
						if (b != a) {
							prod *= std::tanh(v2c[j][b] / 2.0);
						}
					}
					prod = std::min(std::max(prod, -0.999999), 0.999999);
					const double msg = 2.0 * std::atanh(prod);
					c2v[j][a] = syn[j] ? -msg : msg;
				}
			}
			// Variable node update and hard decision
			for (int i = 0; i < k_; i++) {
				double total = L0;
				for (const Edge &ed : var_edges_[i]) {
					total += c2v[ed.check][ed.pos];
				}
				e[i] = (total < 0);
				for (const Edge &ed : var_edges_[i]) {
					v2c[ed.check][ed.pos] = total - c2v[ed.check][ed.pos];
				}
			}
			if (syndrome(e) == syn) {
				if (iterations) {
					*iterations = it + 1;
				}
				return true;
			}
		}
		if (iterations) {
			*iterations = max_iter;
		}
		return false;
	}

private:
	struct Edge {
		int check; /**< Index of the check node */
		int pos; /**< Position of the variable inside the check node */
	};

	int k_; /**< Block length */
	int m_; /**< Number of checks */
	std::vector<std::vector<int>>
			chk_vars_; /**< Variables connected to each check */
	std::vector<std::vector<Edge>>
			var_edges_; /**< Checks connected to each variable */
};

/**
 * SHA-256 of a label followed by the bits (one byte per bit).
 * Different labels give independent outputs.
 *
 * @param label Domain separation label
 * @param bits  Bits to hash
 * @param out   Output digest
 */
inline void
hashLabeled(const char *label, const std::vector<bool> &bits, uint8_t out[32])
{
	std::vector<uint8_t> buf(label, label + strlen(label));
	for (bool b : bits) {
		buf.push_back(b ? 1 : 0);
	}
	unsigned int len = 0;
	EVP_Digest(buf.data(), buf.size(), out, &len, EVP_sha256(), nullptr);
}

#endif // UWBB84_LDPC_H
