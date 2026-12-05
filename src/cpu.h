// SPDX-License-Identifier: GPL-2.0-or-later
// What the processor Arcadia runs on can do.
#pragma once

namespace cpu
{
// True when the processor has AVX2 and the operating system saves the AVX
// registers, so a program built for AVX2 can run.
bool hasAvx2();
}
