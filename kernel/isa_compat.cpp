// SPDX-License-Identifier: GPL-3.0-or-later

#include "isa_compat.h"

#include <asm/sigcontext.h>
#include <fcntl.h>
#include <sys/auxv.h>
#include <sys/random.h>
#include <sys/uio.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <bit>
#include <cerrno>
#include <cstdint>
#include <cstring>

#include "loader.h"
#include "log.h"
#include "vm.h"

namespace idroid::isa_compat {
namespace {

bool g_jscvt, g_address_pac, g_generic_pac, g_rcpc, g_rcpc2;
std::array<uint64_t, 2> g_generic_key;

fpsimd_context* fp_context(mcontext_t& m) {
  auto* p = m.__reserved;
  auto* end = p + sizeof m.__reserved;
  while (static_cast<size_t>(end - p) >= sizeof(_aarch64_ctx)) {
    auto* header = reinterpret_cast<_aarch64_ctx*>(p);
    if (header->size < sizeof *header || (header->size & 15) || header->size > end - p)
      break;
    if (header->magic == FPSIMD_MAGIC && header->size == sizeof(fpsimd_context))
      return reinterpret_cast<fpsimd_context*>(p);
    p += header->size;
  }
  return nullptr;
}

// FJCVTZS truncates toward zero modulo 2^32. The Z flag records whether the
// signed conversion was exact, with negative zero treated as inexact.
bool jscvt(mcontext_t& m, uint32_t insn) {
  auto* fp = fp_context(m);
  if (!fp || (fp->fpcr & 3)) return false;  // Alternate FP modes (AH/FIZ).
  const uint64_t bits = fp->vregs[(insn >> 5) & 31];
  const unsigned exponent = (bits >> 52) & 0x7ff;
  const uint64_t fraction = bits & ((1ull << 52) - 1);
  const bool negative = bits >> 63;
  constexpr uint32_t kInvalid = 1u, kInexact = 1u << 4, kInputDenormal = 1u << 7;
  uint32_t result = 0, exception = 0;
  bool exact = bits == 0;

  if (exponent == 0x7ff) {
    exception = kInvalid;
  } else if (exponent < 1023) {
    if (exponent || fraction)
      exception = exponent == 0 && (fp->fpcr & (1u << 24)) ? kInputDenormal : kInexact;
  } else {
    const unsigned shift = exponent - 1023;
    const uint64_t significand = (1ull << 52) | fraction;
    uint64_t magnitude = 0;
    bool integral = true;
    if (shift < 52) {
      const unsigned right = 52 - shift;
      magnitude = significand >> right;
      integral = (significand & ((1ull << right) - 1)) == 0;
    } else if (shift < 84) {
      magnitude = significand << (shift - 52);
    }
    result = static_cast<uint32_t>(negative ? 0 - magnitude : magnitude);
    const bool in_range = shift <= 31 && magnitude <= (negative ? 0x80000000ull : 0x7fffffffull);
    exception = !in_range ? kInvalid : !integral ? kInexact : 0;
    exact = exception == 0;
  }
  if (fp->fpcr & (exception << 8)) return false;  // Trapping FP exceptions.
  fp->fpsr |= exception;
  if ((insn & 31) != 31) m.regs[insn & 31] = result;
  m.pstate = (m.pstate & ~0xf0000000ull) | (exact ? 1ull << 30 : 0);
  m.pc += 4;
  return true;
}

// Software PACGA yields a keyed 32-bit code in the upper half of the result.
// Keep the key across guest forks so related processes compute the same code.
uint64_t generic_code(uint64_t pointer, uint64_t modifier) {
  const auto [k0, k1] = g_generic_key;
  uint64_t v0 = 0x736f6d6570736575ull ^ k0;
  uint64_t v1 = 0x646f72616e646f6dull ^ k1;
  uint64_t v2 = 0x6c7967656e657261ull ^ k0;
  uint64_t v3 = 0x7465646279746573ull ^ k1;
  // SipHash-2-4 over the two 64-bit operands.
  const auto round = [&] {
    v0 += v1;
    v1 = std::rotl(v1, 13) ^ v0;
    v0 = std::rotl(v0, 32);
    v2 += v3;
    v3 = std::rotl(v3, 16) ^ v2;
    v0 += v3;
    v3 = std::rotl(v3, 21) ^ v0;
    v2 += v1;
    v1 = std::rotl(v1, 17) ^ v2;
    v2 = std::rotl(v2, 32);
  };
  for (const uint64_t word : {pointer, modifier, uint64_t{16} << 56}) {
    v3 ^= word;
    round();
    round();
    v0 ^= word;
  }
  v2 ^= 0xff;
  for (unsigned i = 0; i < 4; ++i) round();
  return (v0 ^ v1 ^ v2 ^ v3) & 0xffffffff00000000ull;
}

// The cache already contains unsigned addresses and ikernel disables guest
// address-authentication keys on hosts that implement them. The shared cache's
// authenticated branches, PAC/AUT, XPACD and most LDRAA are rewritten to plain forms when
// it is prepared, and XPACI and the stubs' BRAA where fwprep ran on a host without PAuth
// (tools/fwprep/cache.go: rewriteCode); what reaches here is the LDRAA whose offset no LDR
// takes, corecrypto, and code outside the cache (dyld, the programs).
// MipadOS: a site emulated once need not trap again where an instruction of the base ISA does
// exactly what the emulation does. PAC/AUT/XPAC are done as nothing (the keys are off: a host
// with PAuth runs them so too), so they become NOP; BRAA/BLRAA/RETAA and their B/Z forms branch
// to the register unchecked, so they become BR/BLR/RET of it. No check is dropped that was made:
// the emulation made none. The word is written through /proc/self/mem, which copies the page as a
// write to a private mapping does and leaves its protection as it was (an RX page stays RX, a JIT
// region is not touched by mprotect). Only outside the shared cache, whose file is never written
// (fwprep has turned its PAC sites into plain ones already where the host has no PAuth). Where
// the write is refused, the site keeps trapping and is emulated each time, as before.
std::atomic<int> g_self_mem{-2};  // -2 not opened yet, -1 refused
std::atomic<uint64_t> g_rewritten{0};
// The process that opened g_self_mem. /proc/self/mem names the opener's memory for good: a
// descriptor a child inherits across fork still writes into its parent. The Xiaomi Pad 6's
// launchd (0.2.0-alpha.4) spun at 0x100047408 forever, right after its first children ended:
// /sbin/mount, forked from it after launchd had opened the file, emulated a RETAB of its own
// dyld at that address and wrote the RET into launchd's code, so launchd's `b 0x100047408`
// came back to itself. Each process opens its own.
std::atomic<pid_t> g_self_mem_pid{0};

void rewrite_site(uint64_t pc, uint32_t plain) {
  if (pc >= loader::g_cache.base && pc < loader::g_cache.base + loader::g_cache.size) return;
  const pid_t me = getpid();
  if (g_self_mem_pid.load() != me) {
    // Inherited from the parent (or never opened): not ours to write through.
    int inherited = g_self_mem.exchange(-2);
    if (inherited >= 0) close(inherited);
    g_self_mem_pid.store(me);
  }
  int fd = g_self_mem.load(std::memory_order_relaxed);
  if (fd == -2) {
    const int saved = errno;
    int opened = open("/proc/self/mem", O_RDWR | O_CLOEXEC);
    errno = saved;
    // Above the guest's descriptors, where ikernel keeps its own.
    if (opened >= 0) {
      int high = fcntl(opened, F_DUPFD_CLOEXEC, 2000);
      if (high >= 0) {
        close(opened);
        opened = high;
      }
    }
    int expected = -2;
    if (!g_self_mem.compare_exchange_strong(expected, opened < 0 ? -1 : opened)) {
      if (opened >= 0) close(opened);
    }
    fd = g_self_mem.load(std::memory_order_relaxed);
  }
  if (fd < 0) return;
  const int saved = errno;
  if (pwrite(fd, &plain, sizeof plain, static_cast<off_t>(pc)) == sizeof plain) {
    __builtin___clear_cache(reinterpret_cast<char*>(pc), reinterpret_cast<char*>(pc + 4));
    g_rewritten.fetch_add(1, std::memory_order_relaxed);
  }
  errno = saved;
}

bool address_pac(mcontext_t& m, uint32_t insn) {
  const uint32_t op = insn & 0xffffe000u;
  const uint32_t unary = insn & 0xffffffe0u;
  if (op == 0xdac10000u || (op == 0xdac12000u && ((insn >> 5) & 31) == 31) ||
      unary == 0xdac143e0u || unary == 0xdac147e0u) {
    rewrite_site(m.pc, 0xd503201fu);  // NOP
    m.pc += 4;  // PAC/AUT, their zero-modifier variants, and XPAC.
    return true;
  }

  const uint32_t branch = insn & 0xffdff800u;
  const bool reg_branch = branch == 0xd71f0800u ||
      (branch == 0xd61f0800u && (insn & 31) == 31);
  const bool ret = insn == 0xd65f0bffu || insn == 0xd65f0fffu;
  if (reg_branch || ret) {
    const unsigned reg = ret ? 30 : (insn >> 5) & 31;
    if (reg == 31) return false;
    const uint64_t target = m.regs[reg];
    if ((target & 3) || !vm::range_in_guest(target, 4)) return false;
    const bool link = !ret && (insn & (1u << 21));
    // RET (x30), or BR/BLR of the same register.
    rewrite_site(m.pc, ret ? 0xd65f03c0u : (link ? 0xd63f0000u : 0xd61f0000u) | (reg << 5));
    if (link) m.regs[30] = m.pc + 4;
    m.pc = target;
    return true;
  }

  if ((insn & 0xff200400u) != 0xf8200400u) return false;  // LDRAA/LDRAB.
  const unsigned rn = (insn >> 5) & 31;
  const unsigned rt = insn & 31;
  const bool write_back = insn & (1u << 11);
  if (write_back && rn == rt && rn != 31) return false;
  if (rn == 31 && (m.sp & 15)) return false;
  const int imm = static_cast<int>((insn >> 12) & 0x1ff) - static_cast<int>((insn >> 13) & 0x200);
  const uint64_t addr = (rn == 31 ? m.sp : m.regs[rn]) + imm * 8;
  uint64_t value;
  if (!vm::range_in_guest(addr, sizeof value)) return false;
  iovec local{&value, sizeof value};
  iovec remote{reinterpret_cast<void*>(addr), sizeof value};
  // A bad guest operand should fail without faulting in the host signal handler.
  const int saved_errno = errno;
  const auto bytes = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
  errno = saved_errno;
  if (bytes != sizeof value) return false;
  if (rt != 31) m.regs[rt] = value;
  if (write_back) {
    if (rn == 31) m.sp = addr;
    else m.regs[rn] = addr;
  }
  m.pc += 4;
  return true;
}

// LDAPR{B,H}: a load-acquire, done as LDAR's stronger one. The shared cache's are LDAR
// already where fwprep ran on a host without RCpc (tools/fwprep/cache.go); this is for the
// rest (corecrypto, dyld, the programs).
bool ldapr(mcontext_t& m, uint32_t insn) {
  const unsigned size = 1u << (insn >> 30);
  const unsigned rn = (insn >> 5) & 31;
  const unsigned rt = insn & 31;
  const uint64_t addr = rn == 31 ? m.sp : m.regs[rn];
  // What the hardware would fault on faults here too: unaligned, or not readable (looked at
  // without touching it, so as not to fault in the signal handler).
  if ((addr & (size - 1)) || !vm::range_in_guest(addr, size)) return false;
  uint64_t probe;
  iovec local{&probe, size};
  iovec remote{reinterpret_cast<void*>(addr), size};
  const int saved_errno = errno;
  const auto bytes = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
  errno = saved_errno;
  if (bytes != static_cast<ssize_t>(size)) return false;
  uint64_t value;
  switch (size) {
    case 1: value = __atomic_load_n(reinterpret_cast<uint8_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 2: value = __atomic_load_n(reinterpret_cast<uint16_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 4: value = __atomic_load_n(reinterpret_cast<uint32_t*>(addr), __ATOMIC_ACQUIRE); break;
    default: value = __atomic_load_n(reinterpret_cast<uint64_t*>(addr), __ATOMIC_ACQUIRE); break;
  }
  if (rt != 31) m.regs[rt] = value;
  m.pc += 4;
  return true;
}

// MipadOS: FEAT_LRCPC2's unscaled-offset forms (size 011001 opc 0 imm9 00 Rn Rt): LDAPUR{,B,H},
// LDAPURS{B,H,W} and STLUR{,B,H}, which the Kryo 585 (LRCPC, no ILRCPC) traps on. The shared
// cache is built for arm64e's baseline (no LRCPC2: the iPad cache's census, testing.md §1, found
// matches of the bit pattern only); this is for code that is not, and it keeps such a process
// running where a stray one would have stopped it with SIGILL. A load is done as the acquire
// LDAPR does (here LDAR's stronger one), a store as a release; unaligned or unreadable takes the
// fault the hardware would.
bool rcpc2(mcontext_t& m, uint32_t insn) {
  const unsigned size = 1u << (insn >> 30), opc = (insn >> 22) & 3;
  const unsigned rn = (insn >> 5) & 31, rt = insn & 31;
  // Unallocated: a 64-bit load sign-extended (size 3, opc 2 or 3), a 32-bit one to 32 bits.
  if ((size == 8 && opc >= 2) || (size == 4 && opc == 3)) return false;
  int64_t imm = static_cast<int64_t>((insn >> 12) & 0x1ff);
  if (imm & 0x100) imm -= 0x200;
  const uint64_t addr = (rn == 31 ? m.sp : m.regs[rn]) + static_cast<uint64_t>(imm);
  if ((addr & (size - 1)) || !vm::range_in_guest(addr, size)) return false;
  const int saved_errno = errno;
  if (opc == 0) {  // STLUR: a release store
    uint64_t value = rt == 31 ? 0 : m.regs[rt];
    __atomic_thread_fence(__ATOMIC_RELEASE);
    iovec local{&value, size};
    iovec remote{reinterpret_cast<void*>(addr), size};
    const auto bytes = process_vm_writev(getpid(), &local, 1, &remote, 1, 0);
    errno = saved_errno;
    if (bytes != static_cast<ssize_t>(size)) return false;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    m.pc += 4;
    return true;
  }
  uint64_t probe;
  iovec local{&probe, size};
  iovec remote{reinterpret_cast<void*>(addr), size};
  const auto bytes = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
  errno = saved_errno;
  if (bytes != static_cast<ssize_t>(size)) return false;
  uint64_t value;
  switch (size) {
    case 1: value = __atomic_load_n(reinterpret_cast<uint8_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 2: value = __atomic_load_n(reinterpret_cast<uint16_t*>(addr), __ATOMIC_ACQUIRE); break;
    case 4: value = __atomic_load_n(reinterpret_cast<uint32_t*>(addr), __ATOMIC_ACQUIRE); break;
    default: value = __atomic_load_n(reinterpret_cast<uint64_t*>(addr), __ATOMIC_ACQUIRE); break;
  }
  if (opc >= 2) {  // sign-extended: to 64 bits (opc 2), or to 32 with the upper half zero (opc 3)
    const unsigned bits = size * 8;
    const int64_t wide = static_cast<int64_t>(value << (64 - bits)) >> (64 - bits);
    value = opc == 2 ? static_cast<uint64_t>(wide) : static_cast<uint32_t>(wide);
  }
  if (rt != 31) m.regs[rt] = value;
  m.pc += 4;
  return true;
}

}  // namespace

void set_software_rcpc2(bool on) { g_rcpc2 = on; }

void init() {
  const unsigned long hwcap = getauxval(AT_HWCAP);
  g_jscvt = !(hwcap & HWCAP_JSCVT);
  g_address_pac = !(hwcap & HWCAP_PACA);
  g_generic_pac = !(hwcap & HWCAP_PACG);
  g_rcpc = !(hwcap & HWCAP_LRCPC);
#ifndef HWCAP_ILRCPC
#define HWCAP_ILRCPC (1 << 26)
#endif
  g_rcpc2 = !(hwcap & HWCAP_ILRCPC);
  if (g_generic_pac && getrandom(g_generic_key.data(), sizeof g_generic_key, 0) != sizeof g_generic_key)
    fatal("cannot initialize software PACGA key");
  if (g_jscvt || g_address_pac || g_generic_pac || g_rcpc || g_rcpc2)
    ILOG(kLoad, "software ARM64 instructions:%s%s%s%s%s", g_jscvt ? " JSCVT" : "",
         g_address_pac ? " address PAuth" : "", g_generic_pac ? " PACGA" : "", g_rcpc ? " RCpc" : "",
         g_rcpc2 ? " LRCPC2" : "");
}

// The host lets a guest read these counters only where its kernel enables them at EL0 (CNTKCTL_EL1),
// and Android leaves the physical counter off: a guest that times its frames reads CNTPCT_EL0 and
// takes SIGILL. Both counters count the same ticks at the same rate, so the physical one answers
// with the virtual one's reading, and CNTFRQ_EL0 with the host's rate.
static uint64_t host_counter() {
  uint64_t v;
  asm volatile("isb; mrs %0, cntvct_el0" : "=r"(v));
  return v;
}

static uint64_t host_frequency() {
  uint64_t f;
  asm volatile("mrs %0, cntfrq_el0" : "=r"(f));
  return f;
}

void set_software(bool jscvt, bool address_pac, bool generic_pac, bool rcpc) {
  g_jscvt = jscvt, g_address_pac = address_pac, g_generic_pac = generic_pac, g_rcpc = rcpc;
}

uint64_t rewritten() { return g_rewritten.load(std::memory_order_relaxed); }

bool emulate(ucontext_t* uc) {
  auto& m = uc->uc_mcontext;
  uint32_t insn;
  memcpy(&insn, reinterpret_cast<void*>(m.pc), sizeof insn);
  // Before the feature flags: a host that has all of JSCVT, PAuth and RCpc still traps these.
  const uint32_t op = insn & 0xffffffe0u;
  if (op == 0xd53be000u ||  // mrs xN, CNTFRQ_EL0
      op == 0xd53be020u ||  // mrs xN, CNTPCT_EL0
      op == 0xd53be040u) {  // mrs xN, CNTVCT_EL0
    const unsigned rt = insn & 31;
    if (rt != 31) m.regs[rt] = op == 0xd53be000u ? host_frequency() : host_counter();
    m.pc += 4;
    return true;
  }
  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_rcpc2) return false;
  if (g_jscvt && (insn & 0xfffffc00u) == 0x1e7e0000u)
    return jscvt(m, insn);
  if (g_generic_pac && (insn & 0xffe0fc00u) == 0x9ac03000u) {
    const unsigned rd = insn & 31;
    const unsigned rn = (insn >> 5) & 31;
    const unsigned rm = (insn >> 16) & 31;
    if (rd != 31) m.regs[rd] = generic_code(rn == 31 ? 0 : m.regs[rn], rm == 31 ? m.sp : m.regs[rm]);
    m.pc += 4;
    return true;
  }
  if (g_rcpc && (insn & 0x3ffffc00u) == 0x38bfc000u)
    return ldapr(m, insn);
  if (g_rcpc2 && (insn & 0x3f200c00u) == 0x19000000u)
    return rcpc2(m, insn);
  return g_address_pac && address_pac(m, insn);
}

}  // namespace idroid::isa_compat
