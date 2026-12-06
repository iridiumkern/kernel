#include <sec/memory.hpp>
#include <sec/hashes.hpp>
#include <sec/random.hpp>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

using namespace security::memory;
using namespace security::crypto;

static uint64_t state[8] = {0};
static bool init = false;

static inline void secure_zero(void *p, size_t n) {
	volatile uint8_t *v = (volatile uint8_t *)p;
	while (n--) *v++ = 0;
}

namespace security {
	namespace crypto {
		bool csprng_init(void) {
			if (init) return false;

			// Quick and dirty entropy
			// CSPRNG assumes that random_u64 is perfect, whilst on real systems it is not, it is often good enough.
			uint64_t dirtystuff[8] = {0};

			for (uint8_t i = 0; i < 8; i++) {
				if (!random_u64(&dirtystuff[i])) {
					secure_zero(dirtystuff, sizeof(dirtystuff));
					// State is assumed to be zero, but this is a just in case.
					secure_zero(state, sizeof(state));
					return false;
				}
			}

			sha512_bytes((void*)dirtystuff, sizeof(dirtystuff), (void*)state);

			secure_zero(dirtystuff, sizeof(dirtystuff));
			init = true;
			return true;
		}

		bool csprng_addentropy(void *data, uint64_t size) {
			if (!init) return false;
			if (!range_is_mapped((uintptr_t)data, size)) return false;

			uint64_t hasheddata[8] = {0};
			uint64_t newstate[8] = {0};
			uint64_t flashstate[8] = {0};

			sha512_bytes(data, size, (void*)hasheddata);

			// Mix the hashed data with the current state
			for (int i = 0; i < 8; i++) {
				uint64_t extra_entropy = 0;

				if (!random_u64(&extra_entropy)) {
					secure_zero(&extra_entropy, sizeof(extra_entropy));
					secure_zero(newstate, sizeof(newstate));
					secure_zero(hasheddata, sizeof(hasheddata));
					secure_zero(flashstate, sizeof(flashstate));
					return false;
				}

				newstate[i] = state[i] ^ hasheddata[i] ^ extra_entropy;
				secure_zero(&extra_entropy, sizeof(extra_entropy));
			}

			sha512_bytes((void*)newstate, sizeof(newstate), (void*)flashstate);

			memcpy(state, flashstate, sizeof(state));

			secure_zero(flashstate, sizeof(flashstate));
			secure_zero(newstate, sizeof(newstate));
			secure_zero(hasheddata, sizeof(hasheddata));
			return true;
		}

		bool csprng_getrand(uint8_t *out) {
			uint64_t output[8] = {0};
			uint64_t newstate[8] = {0};
			uint64_t oldstate[8] = {0};
			uint64_t tmpbuf = 0;
			uint8_t in[65] = {0};

			if (!init) return false;
			if (!range_is_mapped((uintptr_t)out, 64)) return false;

			// Domain separation: output and next state come from different
			// hash inputs, so seeing the output tells you nothing about newstate.
			memcpy(in + 1, state, sizeof(state));
			in[0] = 0x00; sha512_bytes((void*)in, sizeof(in), (void*)output);
			in[0] = 0x01; sha512_bytes((void*)in, sizeof(in), (void*)newstate);
			secure_zero(in, sizeof(in));

			// Add some extra entropy
			if (!random_u64(&tmpbuf)) {
				secure_zero(&tmpbuf, sizeof(tmpbuf));
				secure_zero(output, sizeof(output));
				secure_zero(newstate, sizeof(newstate));
				return false;
			}

			// Copy the new state and then add in entropy
			memcpy(oldstate, state, sizeof(state));
			memcpy(state, newstate, sizeof(state));

			if (!csprng_addentropy(&tmpbuf, sizeof(tmpbuf))) {
				memcpy(state, oldstate, sizeof(state));
				secure_zero(oldstate, sizeof(oldstate));
				secure_zero(&tmpbuf, sizeof(tmpbuf));
				secure_zero(output, sizeof(output));
				secure_zero(newstate, sizeof(newstate));
				return false;
			}

			memcpy(out, output, sizeof(output));

			// Zero the secrets from the stack
			secure_zero(oldstate, sizeof(oldstate));
			secure_zero(&tmpbuf, sizeof(tmpbuf));
			secure_zero(output, sizeof(output));
			secure_zero(newstate, sizeof(newstate));
			return true;
		}
	}
}