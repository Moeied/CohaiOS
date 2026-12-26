# CohaiOS — 64-Bit Graphical Operating System

**CohaiOS** is an experimental, from-scratch 64-bit graphical operating system featuring a custom preemptive kernel, a multi-layered Virtual File System (VFS), hardware storage and audio drivers, a multimedia codec engine, and a native 32-bit RGB windowing and GUI widget toolkit with Ring 3 userland support.

> **Looking for Contributors!** CohaiOS has grown into a full-featured kernel and desktop environment. Whether you enjoy kernel development, filesystem drivers, graphics/GUI toolkits, networking, or userland utilities, contributions and pull requests are warmly welcomed.

---

## 1. Core Architecture & Features

### Storage & Three-Layer VFS (`Kernel/Disk/`)
* **Storage Drivers (`Kernel/Disk/Drivers/`):** PCI storage auto-scanner (`pci_storage.c`), legacy IDE/ATA (`ata.c`), SATA AHCI (`ahci.c`), and NVMe (`nvme.c`).
* **VFS Manager (`disk_manager.c`):** Filesystem-agnostic driver interface (`fs_driver_t`).
* **Supported Filesystems:**
  * **FAT32** (`fat32.c`)
  * **ext2 / ext3 / ext4** (`ext2.c`) with 64-bit extent tree support
  * **NTFS** (`ntfs.c`) with BPB, `$MFT` USA fixup, variable-length data runs, `$INDEX_ROOT`, and UTF-16LE support

### Memory, Processes & System Calls (`Kernel/Memory/`, `Kernel/Process/`)
* **64-Bit Virtual Memory Manager (`vmm.c`) & Kernel Heap (`heap.c`):** Dedicated virtual address spaces and IRQ-safe atomic locking (`cli`/`popfl`).
* **Ring 3 Userland Isolation (`syscalls.c`):** Full syscall bridge supporting window management, GUI widgets, filesystem I/O, and multimedia playback from user space.

### Graphics, Window Manager & Widget Engine (`Kernel/Graphics/`, `Library/`)
* **Windowing System (`window.c`, `window_lifecycle.c`):** Composited windows, mouse event routing, focus management, and clean child widget destruction.
* **Kernel Component Engine (`component.c`, `component.h`, `widget.h`):**
  * 3D-shaded `Button`, `CheckBox`, `RadioButton` (with mutual-exclusion groups), `Label` (multi-line & transparent), and `ProgressBar`.
  * Modal `MessageBox` (`MB_OK`, `MB_OKCANCEL`, `MB_YESNO`) and custom `Dialog` containers.
  * Dynamic, arbitrary-depth `TreeView` and `List` controls with virtual scrolling, `[+]`/`[-]` folder expansion, and direct VFS directory population (`component_tree_populate_from_dir`).
* **Userland Widget Library (`libwidget.a`):** Ring 3 wrapper library (`Include/libwidget.h`, `Library/libwidget.c`) exposing GUI controls to userland applications.

### Multimedia & Audio (`Kernel/Media/`, `Kernel/Audio/`)
* **AC'97 Audio Driver (`ac97.c`):** Hardware audio playback with `GLOB_STA` IRQ acknowledgment and `PO_CIV` synchronization.
* **Unified Media Subsystem (`media_manager.c`, `libumedia.a`):** Program-agnostic video/audio decoding framework supporting **AVI** (`avi_decoder.c`), **MPEG** (`mpeg_decoder.c`), and **MP4** (`mp4_decoder.c`).

### Userland Applications (`Programs/` & `LibSys/`)
* **`DESKTOP.ELF`:** Graphical desktop shell and wallpaper/status environment.
* **`FLINT.ELF`:** Graphical file explorer and integrated media player.
* **`SHELL.ELF`:** Interactive command-line terminal.
* **Dynamic System Modules (`LibSys/`):** Modular libraries for audio (`LIBAUDIO.ELF`), codecs (`CODEC_WAV.ELF`, `CODEC_MP3.ELF`), networking (`LIBNET.ELF`), and imaging (`LIBIMG.ELF`).

---

## 2. Building and Running

### Prerequisites (Linux)
Install the required build tools, cross-compiler (or GCC/Binutils), `mtools` (for rootless FAT32 disk image injection), and QEMU or VirtualBox:

* **Arch Linux / Manjaro:**
  ```bash
  sudo pacman -S --needed base-devel nasm mtools qemu-full
  ```
* **Ubuntu / Debian:**
  ```bash
  sudo apt update
  sudo apt install build-essential nasm mtools qemu-system-x86
  ```

### Compile and Build Disk Image
```bash
make
```
This compiles the 64-bit kernel (`kernel.bin`), system libraries (`LibSys/`), and Ring 3 programs (`Programs/`), and injects them directly into `disk.img` using `mcopy` (no `sudo mount` required).

### Run in QEMU
```bash
qemu-system-x86_64 -m 512M -drive format=raw,file=disk.img -soundhw ac97
```
*(Or convert `disk.img` to `disk.vdi` via `VBoxManage convertfromraw` to boot in VirtualBox.)*

---

## 3. Roadmap & Areas Where You Can Help

If you would like to contribute, here are active areas on the roadmap:
1. **Ring 3 TreeView & List Syscalls:** Exposing `WIDGET_TYPE_TREE` and `WIDGET_TYPE_LIST` to `libwidget.a` and integrating them into the `Flint` file explorer (`Programs/flint/flint.c`).
2. **Networking Stack (`LIBNET.ELF`):** Expanding NIC drivers (e.g., RTL8139 / Intel e1000) and TCP/IP sockets.
3. **USB & HID Input:** Adding xHCI/EHCI USB keyboard and mouse drivers alongside PS/2.
4. **Userland Applications:** Text editors, system monitors, and developer tools for Ring 3.

---

## 4. License

This project is open source. See the `LICENSE` file in the repository for details.
