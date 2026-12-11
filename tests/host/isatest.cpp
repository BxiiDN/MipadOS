// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of MipadOS's rewrite of emulated pointer-authentication sites (kernel/isa_compat.cpp):
// on a host without PAuth (the Snapdragon 870) a RETAB, BLRAA or AUTIA traps and is emulated;
// the site is then written as RET, BLR or NOP, which do what the emulation did, and the page's
// protection stays as it was. Run on any arm64 Linux: the software path is forced
// (isa_compat::set_software), the trap is played by calling emulate with the context it would
// have had. Built for Android with the NDK, run by scripts/test-host.sh.
#include <sys/mman.h>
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
  expect(isa_compat::rewritten() == 4, "four sites rewritten");
  printf("isatest: %s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
