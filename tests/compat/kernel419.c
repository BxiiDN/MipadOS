// SPDX-License-Identifier: GPL-3.0-or-later

// Runs a program as it would run on a Linux 4.19 kernel's system-call table (the Xiaomi Pad 6's
// msm-4.19): every arm64 system call numbered 424 or above — pidfd_send_signal and io_uring
// (5.1), the new mount API (5.2), pidfd_open and clone3 (5.3), openat2 and pidfd_getfd (5.6),
// close_range, faccessat2, process_madvise, epoll_pwait2, landlock, memfd_secret, futex_waitv and
// later — answers ENOSYS, as a kernel without it does. For CI (.github/workflows/ipad-boot.yml):
// the fallbacks ikernel has for those calls are then the paths taken.
//
// Filters stack: one ikernel installs after it (seccomp TRAP for the guest's svc #0x80) takes
// precedence over this one's ERRNO, so the guest's calls still reach ikernel; ikernel's own
// calls to the host meet this filter.
//
// usage: kernel419 PROGRAM [ARG...]
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#define FIRST_AFTER_4_19 424

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: kernel419 PROGRAM [ARG...]\n");
    return 2;
  }
  struct sock_filter f[] = {
      BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch)),
      BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_AARCH64, 1, 0),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
      BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
      BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, FIRST_AFTER_4_19, 0, 1),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (ENOSYS & SECCOMP_RET_DATA)),
      BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
  };
  struct sock_fprog prog = {sizeof f / sizeof f[0], f};
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 ||
      syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog) != 0) {
    perror("kernel419: seccomp");
    return 1;
  }
  fprintf(stderr, "kernel419: system calls %d and above answer ENOSYS\n", FIRST_AFTER_4_19);
  execv(argv[1], argv + 1);
  perror("kernel419: exec");
  return 127;
}
