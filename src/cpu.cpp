// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpu.h"

#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

namespace cpu
{

#if defined(_MSC_VER) || defined(__x86_64__) || defined(__i386__)
static void cpuid(unsigned leaf, unsigned sub, unsigned r[4])
{
#if defined(_MSC_VER)
	int out[4];
	__cpuidex(out, (int)leaf, (int)sub);
	for (int i = 0; i < 4; i++)
		r[i] = (unsigned)out[i];
#else
	__cpuid_count(leaf, sub, r[0], r[1], r[2], r[3]);
#endif
}

static unsigned long long xgetbv0()
{
#if defined(_MSC_VER)
	return _xgetbv(0);
#else
	unsigned lo, hi;
	__asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
	return ((unsigned long long)hi << 32) | lo;
#endif
}

static bool detect()
{
	unsigned r[4];
	cpuid(0, 0, r);
	if (r[0] < 7)
		return false;
	cpuid(1, 0, r);
	const bool osxsave = (r[2] >> 27) & 1;  // ECX: OS uses XSAVE/XGETBV
	const bool avx = (r[2] >> 28) & 1;      // ECX: AVX
	if (!osxsave || !avx)
		return false;
	// XCR0 bits 1 and 2: the OS saves SSE and AVX register state.
	if ((xgetbv0() & 6) != 6)
		return false;
	cpuid(7, 0, r);
	return (r[1] >> 5) & 1;                 // EBX: AVX2
}

bool hasAvx2()
{
	static const bool result = detect();
	return result;
}
#else
bool hasAvx2()
{
	return false;
}
#endif

}
