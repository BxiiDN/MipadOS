// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <sys/ucontext.h>

#include <cstdint>

namespace idroid::isa_compat {

void init();
bool emulate(ucontext_t* uc);
// Tests (tests/host/isatest.cpp): which instructions are done in software, whatever the host has.
void set_software(bool jscvt, bool address_pac, bool generic_pac, bool rcpc);
// MipadOS: LRCPC2's LDAPUR/STLUR family in software (tests; init sets it from the host).
void set_software_rcpc2(bool on);
// How many emulated sites were rewritten to their plain form (MipadOS).
uint64_t rewritten();

}  // namespace idroid::isa_compat
