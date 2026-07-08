# oslab

A 32-bit x86 operating system kernel written in C and assembly, booting from a custom MBR bootloader into a protected-mode kernel with virtual memory, processes, a file system, and inter-process communication. The kernel exposes 44 system calls and ships a Unix-like userland (shell + core utilities).

## Features

- **Boot**: BIOS -> MBR bootloader (real mode -> protected mode) -> kernel ELF loader
- **Memory**: two-level x86 paging, copy-on-write `fork`, `mmap`/`munmap`
- **Process & Thread**: `fork`/`exec`/`exit`/`wait`, `clone`-based kernel threads
- **Synchronization**: semaphores, condition variables, spinlocks
- **Signals**: `sigaction`, `sigprocmask`, signal delivery and masking
- **File system**: inode-based FS on a virtual disk, hard links and symbolic links
- **IPC**: anonymous pipes and named pipes (FIFOs)
- **Userland**: shell plus `cat`, `echo`, `grep`, `ln`, `ls`, `mkdir`, `mkfifo`, `pwd`, `rm`, `sort`, `wc`, `xargs`

## Project Layout

```
boot/     MBR bootloader (real-mode -> protected-mode, loads kernel ELF)
kernel/   Kernel core: GDT/IDT, paging, scheduler, syscall, FS, drivers
lib/      Kernel support library (klib) and user syscall wrappers (ulib)
user/     User programs (shell and core utilities)
utils/    Build helpers (boot image generator, etc.)
Makefile  Top-level build system
```

## Build & Run

Requires `gcc`, `ld` (binutils), `qemu-system-i386`, and `perl`.

```bash
make            # build build/os.img
make qemu       # boot the image in QEMU (serial console on stdio)
```

The build is driven by the `STAGE` variable (default `week11`). To build a different stage:

```bash
STAGE=week11 make clean && make qemu
```

Useful targets:

```bash
make qemu-gdb   # start QEMU waiting for gdb on port 1234
make gdb        # attach gdb to the running QEMU
make clean      # remove build artifacts
```
