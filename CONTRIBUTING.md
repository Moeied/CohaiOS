# Contributing to CohaiOS

Thank you for your interest in contributing to **CohaiOS**! Whether you are fixing a bug, adding a hardware driver, expanding the Virtual File System, or building Ring 3 userland tools, your help is greatly appreciated.

---

## 1. Getting Started

1. **Fork the repository** on GitHub and clone your fork locally:
   ```bash
   git clone https://github.com
   cd CohaiOS
   ```
2. **Install build dependencies** (on Linux):
   * **Arch Linux / Manjaro:** `sudo pacman -S --needed base-devel nasm mtools qemu-full`
   * **Ubuntu / Debian:** `sudo apt install build-essential nasm mtools qemu-system-x86`
3. **Verify that the current codebase builds and boots:**
   ```bash
   make
   qemu-system-x86_64 -m 512M -drive format=raw,file=disk.img -soundhw ac97
   ```

---

## 2. Project Layout & Guidelines

When making changes, please follow the existing modular architecture:

* **`Kernel/Disk/` & `Kernel/Disk/Drivers/`:** Storage drivers (`ata.c`, `ahci.c`, `nvme.c`) and VFS plugins (`fat32.c`, `ext2.c`, `ntfs.c`). All filesystem drivers should implement the `fs_driver_t` contract in `disk_internal.h`.
* **`Kernel/Memory/` & `Kernel/Process/`:** 64-bit paging (`vmm.c`), IRQ-safe heap allocation (`heap.c`), and Ring 3 syscalls (`syscalls.c`).
* **`Kernel/Graphics/`:** Window manager (`window.c`) and widget engine (`component.c`). Ensure every dynamically allocated widget implements a clean `destroy` method.
* **`Kernel/Media/` & `Kernel/Audio/`:** Hardware audio (`ac97.c`) and video decoders (`avi_decoder.c`, `mpeg_decoder.c`, `mp4_decoder.c`).
* **`Include/` & `Library/`:** Ring 3 userland headers and wrapper libraries (`libwidget.a`, `libumedia.a`).
* **`Programs/`:** Standalone Ring 3 ELF applications (`desktop`, `flint`, `shell`).

### Coding Standards
* Keep kernel code free of standard hosted C library dependencies (`libc`).
* Protect shared kernel data structures against interrupts (`cli`/`popfl` or spinlocks) where needed.
* Avoid compiler warnings (`-Wall -Wextra`) and ensure `make` builds cleanly without errors.
* Do **not** commit generated binaries (`.o`, `.elf`, `.bin`), disk images (`disk.img`, `disk.vdi`), or archives.

---

## 3. Submitting a Pull Request

1. Create a descriptive branch for your feature or fix:
   ```bash
   git checkout -b feature/your-feature-name
   ```
2. Test your changes thoroughly in **QEMU** or **VirtualBox**.
3. Commit your changes with a clear commit message and push to your fork:
   ```bash
   git add .
   git commit -m "Add: short description of your change"
   git push origin feature/your-feature-name
   ```
4. Open a **Pull Request** against the `main` branch on GitHub and describe what your change does and how you tested it.

---

## 4. License

By contributing to CohaiOS, you agree that your contributions will be licensed under the **GNU General Public License v3.0 (GPLv3)**.
