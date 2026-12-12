// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of MipadOS's rewrite of emulated pointer-authentication sites (kernel/isa_compat.cpp):
// on a host without PAuth (the Snapdragon 870) a RETAB, BLRAA or AUTIA traps and is emulated;
// the site is then written as RET, BLR or NOP, which do what the emulation did, and the page's
// protection stays as it was. Run on any arm64 Linux: the software path is forced
// (isa_compat::set_software), the trap is played by calling emulate with the context it would
// have had. Built for Android with the NDK, run by scripts/test-host.sh.
#include <sys/mman.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../kernel/isa_compat.h"
#include "../../kernel/loader.h"

namespace idroid {
uint32_t g_log_mask = 0;
void logf(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
}
[[noreturn]] void fatal(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  abort();
}
namespace loader {
SharedCache g_cache;  // none: every site is outside it
}
}  // namespace idroid

using namespace idroid;

static int failures;
static void expect(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}

static bool page_is_rx(uint64_t addr) {
  FILE* f = fopen("/proc/self/maps", "r");
  char line[512];
  bool rx = false;
  while (f && fgets(line, sizeof line, f)) {
    unsigned long lo, hi;
    char perms[8];
    if (sscanf(line, "%lx-%lx %7s", &lo, &hi, perms) == 3 && addr >= lo && addr < hi)
      rx = strncmp(perms, "r-x", 3) == 0;
  }
  if (f) fclose(f);
  return rx;
}

int main() {
  const uint64_t base = 0x300000000ull;
  void* p = mmap(reinterpret_cast<void*>(base), 0x4000, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (p != reinterpret_cast<void*>(base)) {
    perror("mmap");
    return 1;
  }
  uint32_t* code = static_cast<uint32_t*>(p);
  code[0] = 0xd65f0fffu;  // retab
  code[1] = 0xd73f0822u;  // blraa x1, x2
  code[2] = 0xdac11020u;  // autia x0, x1
  code[3] = 0xd61f0a7fu;  // braaz x19
  mprotect(p, 0x4000, PROT_READ | PROT_EXEC);
  isa_compat::set_software(false, true, false, false);

  ucontext_t uc;
  memset(&uc, 0, sizeof uc);
  auto& m = uc.uc_mcontext;
  const uint64_t target = base + 0x100;

  m.pc = base;
  m.regs[30] = target;
  expect(isa_compat::emulate(&uc) && m.pc == target, "retab emulated: to x30");
  expect(code[0] == 0xd65f03c0u, "retab rewritten as ret");

  m.pc = base + 4;
  m.regs[1] = target;
  expect(isa_compat::emulate(&uc) && m.pc == target && m.regs[30] == base + 8, "blraa emulated: to x1, x30 linked");
  expect(code[1] == 0xd63f0020u, "blraa x1 rewritten as blr x1");

  m.pc = base + 8;
  m.regs[0] = 0x1234;
  expect(isa_compat::emulate(&uc) && m.pc == base + 12 && m.regs[0] == 0x1234, "autia emulated: x0 unchanged");
  expect(code[2] == 0xd503201fu, "autia rewritten as nop");

  m.pc = base + 12;
  m.regs[19] = target;
  expect(isa_compat::emulate(&uc) && m.pc == target, "braaz emulated: to x19");
  expect(code[3] == 0xd61f0260u, "braaz x19 rewritten as br x19");

  expect(page_is_rx(base), "the page is still r-x");

  // MipadOS: a child's rewrite stays in the child. The parent has /proc/self/mem open (the
  // rewrites above); a forked child that emulates a RETAB at an address writes the RET into its
  // own memory, not the parent's (the tablet's launchd, overwritten by /sbin/mount's dyld).
  {
    mprotect(p, 0x4000, PROT_READ | PROT_WRITE);
    code[12] = 0xd503201fu;  // nop, in the parent
    mprotect(p, 0x4000, PROT_READ | PROT_EXEC);
    pid_t child = fork();
    if (child == 0) {
      mprotect(p, 0x4000, PROT_READ | PROT_WRITE);
      code[12] = 0xd65f0fffu;  // retab, in the child
      mprotect(p, 0x4000, PROT_READ | PROT_EXEC);
      ucontext_t cu;
      memset(&cu, 0, sizeof cu);
      cu.uc_mcontext.pc = base + 48;
      cu.uc_mcontext.regs[30] = base + 0x100;
      bool ok = isa_compat::emulate(&cu) && code[12] == 0xd65f03c0u;
      _exit(ok ? 0 : 1);
    }
    int status = 0;
    waitpid(child, &status, 0);
    expect(WIFEXITED(status) && WEXITSTATUS(status) == 0, "the child's retab rewritten in the child");
    expect(code[12] == 0xd503201fu, "the parent's code untouched by the child's rewrite");
  }

  // MipadOS: LRCPC2 (the Kryo 585 has LRCPC, not ILRCPC): LDAPUR, LDAPURSB, STLUR, emulated.
  const uint64_t data = base + 0x10000;
  void* d = mmap(reinterpret_cast<void*>(data), 0x4000, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  expect(d == reinterpret_cast<void*>(data), "data page mapped");
  uint64_t* words = static_cast<uint64_t*>(d);
  words[2] = 0x1122334455667788ull;  // at data + 16
  static_cast<uint8_t*>(d)[24] = 0xf0;
  isa_compat::set_software(false, false, false, false);
  isa_compat::set_software_rcpc2(true);
  // The instruction is read from pc: a small RW page of its own for these.
  void* c2 = mmap(reinterpret_cast<void*>(base + 0x20000), 0x4000, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  uint32_t* insns = static_cast<uint32_t*>(c2);
  // ldapur x0, [x1, #-8]: size 3, opc 1, imm9 -8 (0x1f8), Rn 1, Rt 0
  insns[0] = 0xd9400000u | (0x1f8u << 12) | (1u << 5) | 0u;
  // ldapursb x2, [x1]: size 0, opc 2, imm 0, Rn 1, Rt 2 (sign-extended to 64 bits)
  insns[1] = 0x19800000u | (1u << 5) | 2u;
  // stlur w3, [x1, #8]: size 2, opc 0, imm 8, Rn 1, Rt 3
  insns[2] = 0x99000000u | (8u << 12) | (1u << 5) | 3u;
  memset(&uc, 0, sizeof uc);
  m.pc = base + 0x20000;
  m.regs[1] = data + 24;
  expect(isa_compat::emulate(&uc) && m.regs[0] == 0x1122334455667788ull && m.pc == base + 0x20004,
         "ldapur x0, [x1, #-8] emulated");
  expect(isa_compat::emulate(&uc) && m.regs[2] == 0xfffffffffffffff0ull, "ldapursb x2, [x1] sign-extends");
  m.regs[3] = 0xdeadbeefcafef00dull;
  expect(isa_compat::emulate(&uc) && *reinterpret_cast<uint32_t*>(data + 32) == 0xcafef00du &&
             m.pc == base + 0x2000c,
         "stlur w3, [x1, #8] stores the low word");
  isa_compat::set_software_rcpc2(false);
  expect(isa_compat::rewritten() == 4, "four sites rewritten in this process");
  printf("isatest: %s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
