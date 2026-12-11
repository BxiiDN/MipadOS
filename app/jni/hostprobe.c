// SPDX-License-Identifier: GPL-3.0-or-later

// libmipadosprobe.so: what this device's kernel and processor let ikernel do, tried for real, as
// the app runs it (an executable packaged as a native library: the app's own sandbox, its own
// seccomp policy, its own user). MipadOS's device check runs it in place of a version number,
// and the diagnostic archive keeps what it printed (files/host-probe.txt).
//
// Each check runs in a child of its own (a crash, a seccomp filter or a mapping stays there) and
// prints one line:   CHECK <name> <PASS|FAIL|INFO> <detail>
// REQUIRED checks decide the verdict, the last line:   VERDICT <PASS|FAIL> <failed checks>
//
// What it tries is what ikernel does (kernel/): seccomp trapping by instruction pointer, the
// guest's fixed address ranges, a shared arena across fork with shared futexes, a descriptor
// handed between processes (pidfd_getfd, or SCM_RIGHTS where there is none: bsd_misc.cpp),
// process_vm_readv, and the instructions iOS's code uses (missing ones are emulated: not
// required). Derived from spikes/p0probe.c.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/filter.h>
#include <linux/futex.h>
#include <linux/seccomp.h>
#include <setjmp.h>
#include <stdarg.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif
#ifndef SYS_pidfd_getfd
#define SYS_pidfd_getfd 438
#endif

static char failed[512];

static void report(const char* name, int required, const char* status, const char* detail) {
  printf("CHECK %s %s %s%s\n", name, status, detail, required ? "" : " (not required)");
  fflush(stdout);
  if (required && strcmp(status, "PASS") != 0) {
    if (failed[0]) strncat(failed, ",", sizeof failed - strlen(failed) - 1);
    strncat(failed, name, sizeof failed - strlen(failed) - 1);
  }
}

// Runs fn in a child; its exit code is the result: 0 PASS, 1 FAIL; the child writes its detail
// to the pipe. A signal or a timeout is a FAIL with that said.
static void check(const char* name, int required, int (*fn)(int out)) {
  int p[2];
  if (pipe(p) != 0) {
    report(name, required, "FAIL", "no pipe");
    return;
  }
  pid_t pid = fork();
  if (pid == 0) {
    close(p[0]);
    alarm(10);
    _exit(fn(p[1]));
  }
  close(p[1]);
  char detail[400] = {0};
  ssize_t n = 0, got;
  while ((got = read(p[0], detail + n, sizeof detail - 1 - (size_t)n)) > 0) n += got;
  close(p[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  for (char* c = detail; *c; ++c) if (*c == '\n') *c = ' ';
  if (WIFSIGNALED(st)) {
    char d[460];
    snprintf(d, sizeof d, "killed by signal %d %s", WTERMSIG(st), detail);
    report(name, required, "FAIL", d);
  } else {
    report(name, required, WEXITSTATUS(st) == 0 ? "PASS" : WEXITSTATUS(st) == 2 ? "INFO" : "FAIL", detail);
  }
}

static void say(int out, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void say(int out, const char* fmt, ...) {
  char b[400];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  if (n > 0) write(out, b, (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1));
}

// ---- instructions ----

static sigjmp_buf jb;
static void on_ill(int sig) { siglongjmp(jb, sig); }

static int try_insn(void (*f)(void)) {
  struct sigaction sa = {0}, old;
  sa.sa_handler = on_ill;
  sigaction(SIGILL, &sa, &old);
  int ok = sigsetjmp(jb, 1) == 0;
  if (ok) f();
  sigaction(SIGILL, &old, NULL);
  return ok;
}

static void lse(void) {
  uint64_t w = 1, v = 0;
  __asm__ volatile(".arch_extension lse\n cas %0, %1, [%2]" : "+r"(v) : "r"(w), "r"(&w) : "memory");
}
static void ldapr(void) {
  uint64_t w = 1, v;
  __asm__ volatile(".arch_extension rcpc\n ldapr %0, [%1]" : "=r"(v) : "r"(&w) : "memory");
}
static void ldapur(void) {
  uint64_t w = 1, v;
  __asm__ volatile(".arch armv8.4-a\n ldapur %0, [%1]" : "=r"(v) : "r"(&w) : "memory");
}
static void pacia(void) {
  uint64_t w = 0x1234, v = 1;
  __asm__ volatile(".arch armv8.3-a\n pacia %0, %1" : "+r"(w) : "r"(v));
}
static void pacga(void) {
  uint64_t w, v = 1;
  __asm__ volatile(".arch armv8.3-a\n pacga %0, %1, %1" : "=r"(w) : "r"(v));
}
static void fjcvtzs(void) {
  __asm__ volatile(".arch armv8.3-a\n fmov d0, #1.0\n fjcvtzs w9, d0" ::: "d0", "x9");
}
static void cntvct(void) {
  uint64_t w;
  __asm__ volatile("mrs %0, cntvct_el0" : "=r"(w));
}

static int isa_lse(int out) { int ok = try_insn(lse); say(out, ok ? "cas runs" : "SIGILL: no LSE atomics"); return !ok; }
static int isa_ldapr(int out) { int ok = try_insn(ldapr); say(out, ok ? "native" : "SIGILL: rewritten to ldar / emulated"); return ok ? 0 : 2; }
static int isa_ldapur(int out) { int ok = try_insn(ldapur); say(out, ok ? "native" : "SIGILL: no LRCPC2; any reached in iOS code stops that process"); return ok ? 0 : 2; }
static int isa_pac(int out) { int ok = try_insn(pacia); say(out, ok ? "native" : "SIGILL: stripped from the shared cache (fwprep -nopauth), emulated elsewhere"); return ok ? 0 : 2; }
static int isa_pacga(int out) { int ok = try_insn(pacga); say(out, ok ? "native" : "SIGILL: emulated"); return ok ? 0 : 2; }
static int isa_jscvt(int out) { int ok = try_insn(fjcvtzs); say(out, ok ? "native" : "SIGILL: emulated (isa_compat.cpp)"); return ok ? 0 : 2; }
static int isa_counter(int out) { int ok = try_insn(cntvct); say(out, ok ? "readable at EL0" : "trapped"); return !ok; }

// ---- seccomp by instruction pointer ----

static volatile int sigsys_seen;
static void on_sys(int sig, siginfo_t* si, void* uc) {
  (void)sig;
  (void)si;
  sigsys_seen = 1;
  ((ucontext_t*)uc)->uc_mcontext.regs[0] = 42;
}

static int seccomp_ip(int out) {
  void* code = mmap((void*)0x100000000ul, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (code != (void*)0x100000000ul) {
    say(out, "guest code page: %s", strerror(errno));
    return 1;
  }
  uint32_t* c = code;
  c[0] = 0xd2800030;  // mov x16, #1
  c[1] = 0xd4001001;  // svc #0x80
  c[2] = 0xd65f03c0;  // ret
  __builtin___clear_cache((char*)c, (char*)(c + 3));
  uint64_t lo = 0x100000000ul, hi = 0x1000000000ul;
  struct sock_filter f[] = {
      BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, instruction_pointer) + 4),
      BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, (uint32_t)(lo >> 32), 0, 2),
      BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, (uint32_t)(hi >> 32), 1, 0),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRAP),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
  };
  struct sock_fprog prog = {sizeof f / sizeof f[0], f};
  struct sigaction sa = {0};
  sa.sa_sigaction = on_sys;
  sa.sa_flags = SA_SIGINFO;
  sigaction(SIGSYS, &sa, NULL);
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 ||
      syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &prog) != 0) {
    say(out, "install (TSYNC): %s", strerror(errno));
    return 1;
  }
  long r = ((long (*)(void))code)();
  int host = getpid() > 0;
  say(out, "guest svc trapped=%d answer=%ld host calls pass=%d", sigsys_seen, r, host);
  return sigsys_seen && r == 42 && host ? 0 : 1;
}

// ---- memory ----

static int reserve_ranges(int out) {
  void* r = mmap((void*)0x200000000ul, 0xE00000000ul, PROT_NONE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
  void* sc = mmap((void*)0x180000000ul, 0x40000000ul, PROT_NONE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
  say(out, "8..64 GiB %s, shared cache 0x180000000 %s", r == (void*)0x200000000ul ? "ok" : strerror(errno),
      sc == (void*)0x180000000ul ? "ok" : strerror(errno));
  return r == (void*)0x200000000ul && sc == (void*)0x180000000ul ? 0 : 1;
}

static int fixed_noreplace(int out) {
  void* want = (void*)0x7100000000ul;
  void* a = mmap(want, 0x4000, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  void* b = mmap(want, 0x4000, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  int ok = a == want && b == MAP_FAILED && errno == EEXIST;
  say(out, "first %s, second %s", a == want ? "at the address" : "elsewhere",
      b == MAP_FAILED ? (errno == EEXIST ? "refused EEXIST" : strerror(errno)) : "mapped (flag ignored)");
  return !ok;
}

static int arena_futex(int out) {
  int fd = (int)syscall(SYS_memfd_create, "probe-arena", 0);
  if (fd < 0) {
    say(out, "memfd_create: %s", strerror(errno));
    return 1;
  }
  if (ftruncate(fd, 1 << 20) != 0) return 1;
  volatile uint32_t* a = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  a[0] = 0;
  pid_t pid = fork();
  if (pid == 0) {
    a[1] = 0xC0FFEE;
    __atomic_store_n(&a[0], 1, __ATOMIC_RELEASE);
    syscall(SYS_futex, a, FUTEX_WAKE, 1, 0, 0, 0);
    _exit(0);
  }
  while (__atomic_load_n(&a[0], __ATOMIC_ACQUIRE) == 0) syscall(SYS_futex, a, FUTEX_WAIT, 0, 0, 0, 0);
  int st;
  waitpid(pid, &st, 0);
  say(out, "memfd shared across fork, shared futex: %s", a[1] == 0xC0FFEE ? "ok" : "lost");
  return a[1] == 0xC0FFEE ? 0 : 1;
}

static int madv_free(int out) {
  char* p = mmap(0, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  p[0] = 1;
  int r = madvise(p, 0x10000, 8 /* MADV_FREE */);
  say(out, r == 0 ? "ok" : "%s", strerror(errno));
  return r == 0 ? 0 : 2;
}

static int vm_readv(int out) {
  uint64_t src = 0x1122334455667788ull, dst = 0;
  struct iovec l = {&dst, 8}, r = {&src, 8};
  ssize_t n = process_vm_readv(getpid(), &l, 1, &r, 1, 0);
  say(out, n == 8 && dst == src ? "ok" : "%s", strerror(errno));
  return n == 8 && dst == src ? 0 : 1;
}

// ---- a descriptor from one process to another ----

static int pidfd(int out) {
  int pfd = (int)syscall(SYS_pidfd_open, getppid(), 0);
  if (pfd < 0) {
    say(out, "pidfd_open: %s (Linux < 5.3): fileports go over SCM_RIGHTS", strerror(errno));
    return 2;
  }
  int fd = (int)syscall(SYS_pidfd_getfd, pfd, 1, 0);
  say(out, "pidfd_getfd: %s", fd >= 0 ? "ok" : strerror(errno));
  return fd >= 0 ? 0 : 2;
}

// The fallback ikernel takes without pidfd_getfd (kernel/bsd_misc.cpp): a pipe's read end from a
// child to its parent over an abstract socket, the peer's user checked, and data through it.
static int scm_rights(int out) {
  struct sockaddr_un a = {0};
  a.sun_family = AF_UNIX;
  int n = snprintf(a.sun_path + 1, sizeof a.sun_path - 1, "mipados-probe-%d", getpid());
  socklen_t len = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + n);
  int ls = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  if (ls < 0 || bind(ls, (struct sockaddr*)&a, len) != 0 || listen(ls, 1) != 0) {
    say(out, "abstract socket: %s", strerror(errno));
    return 1;
  }
  int pp[2];
  if (pipe(pp) != 0) return 1;
  pid_t pid = fork();
  if (pid == 0) {  // the keeper: serves its pipe's read end
    int c = accept(ls, NULL, NULL);
    struct ucred who;
    socklen_t wl = sizeof who;
    if (c < 0 || getsockopt(c, SOL_SOCKET, SO_PEERCRED, &who, &wl) != 0 || who.uid != getuid()) _exit(3);
    char control[CMSG_SPACE(sizeof(int))] = {0}, byte = 1;
    struct iovec io = {&byte, 1};
    struct msghdr m = {0};
    m.msg_iov = &io;
    m.msg_iovlen = 1;
    m.msg_control = control;
    m.msg_controllen = sizeof control;
    struct cmsghdr* cm = CMSG_FIRSTHDR(&m);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &pp[0], sizeof(int));
    if (sendmsg(c, &m, 0) != 1) _exit(4);
    write(pp[1], "MIPADOS", 7);
    _exit(0);
  }
  close(pp[0]);
  int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  int got = -1;
  if (s >= 0 && connect(s, (struct sockaddr*)&a, len) == 0) {
    char control[CMSG_SPACE(sizeof(int))] = {0}, byte;
    struct iovec io = {&byte, 1};
    struct msghdr m = {0};
    m.msg_iov = &io;
    m.msg_iovlen = 1;
    m.msg_control = control;
    m.msg_controllen = sizeof control;
    if (recvmsg(s, &m, 0) > 0)
      for (struct cmsghdr* cm = CMSG_FIRSTHDR(&m); cm; cm = CMSG_NXTHDR(&m, cm))
        if (cm->cmsg_type == SCM_RIGHTS) memcpy(&got, CMSG_DATA(cm), sizeof got);
  }
  char buf[8] = {0};
  ssize_t r = got >= 0 ? read(got, buf, 7) : -1;
  int st;
  waitpid(pid, &st, 0);
  int ok = r == 7 && memcmp(buf, "MIPADOS", 7) == 0;
  say(out, "pipe end handed over: %s", ok ? "ok, data read" : got < 0 ? "no descriptor" : "no data");
  return !ok;
}

static int proc_reopen_pipe(int out) {
  int pp[2];
  if (pipe(pp) != 0) return 1;
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/fd/%d", getpid(), pp[0]);
  int fd = open(path, O_RDONLY);
  say(out, "reopen of a pipe through /proc: %s", fd >= 0 ? "works" : strerror(errno));
  return fd >= 0 ? 0 : 2;
}

// ---- processes ----

static int fork_many(int out) {
  // 16: Android 12+ ends "phantom" processes past 32 across the whole system unless that limit
  // is lifted (the guide's second step); 16 children at once is what the probe asks of it.
  int made = 0;
  pid_t kids[16];
  for (int i = 0; i < 16; ++i) {
    pid_t p = fork();
    if (p == 0) {
      pause();
      _exit(0);
    }
    if (p < 0) break;
    kids[made++] = p;
  }
  for (int i = 0; i < made; ++i) kill(kids[i], SIGKILL);
  for (int i = 0; i < made; ++i) waitpid(kids[i], NULL, 0);
  say(out, "%d of 16 children at once", made);
  return made == 16 ? 0 : 1;
}

static int name(int out) {
  int r = prctl(PR_SET_NAME, "SpringBoard", 0, 0, 0);
  char n[17] = {0};
  prctl(PR_GET_NAME, n, 0, 0, 0);
  say(out, "%s", r == 0 && strcmp(n, "SpringBoard") == 0 ? "ok" : strerror(errno));
  return r == 0 ? 0 : 1;
}

int main(void) {
  struct utsname u;
  uname(&u);
  unsigned long hw = getauxval(AT_HWCAP), hw2 = getauxval(AT_HWCAP2);
  printf("KERNEL %s %s\n", u.release, u.version);
  printf("HWCAP %#lx HWCAP2 %#lx atomics=%d lrcpc=%d ilrcpc=%d jscvt=%d paca=%d pacg=%d asimddp=%d\n", hw, hw2,
         !!(hw & (1ul << 8)), !!(hw & (1ul << 15)), !!(hw & (1ul << 26)), !!(hw & (1ul << 13)),
         !!(hw & (1ul << 30)), !!(hw & (1ul << 31)), !!(hw & (1ul << 20)));
  fflush(stdout);
  check("isa.lse", 1, isa_lse);
  check("isa.counter", 1, isa_counter);
  check("isa.ldapr", 0, isa_ldapr);
  check("isa.ldapur", 0, isa_ldapur);
  check("isa.pac", 0, isa_pac);
  check("isa.pacga", 0, isa_pacga);
  check("isa.jscvt", 0, isa_jscvt);
  check("seccomp.trap_by_ip", 1, seccomp_ip);
  check("mm.reserve_guest_ranges", 1, reserve_ranges);
  check("mm.fixed_noreplace", 1, fixed_noreplace);
  check("mm.memfd_fork_futex", 1, arena_futex);
  check("mm.madv_free", 0, madv_free);
  check("mm.process_vm_readv", 1, vm_readv);
  check("fd.pidfd_getfd", 0, pidfd);
  check("fd.scm_rights_abstract", 1, scm_rights);
  check("fd.proc_reopen_pipe", 0, proc_reopen_pipe);
  check("proc.fork_16", 1, fork_many);
  check("proc.set_name", 1, name);
  printf("VERDICT %s %s\n", failed[0] ? "FAIL" : "PASS", failed[0] ? failed : "-");
  return failed[0] ? 1 : 0;
}
