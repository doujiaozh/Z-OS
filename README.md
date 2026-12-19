# Z-OS

![Z-OS banner](docs/assets/banner.svg)

[![CI](https://github.com/doujiaozh/Z-OS/actions/workflows/main.yml/badge.svg)](https://github.com/doujiaozh/Z-OS/actions/workflows/main.yml)
[![License](https://img.shields.io/badge/license-see%20LICENSE-green.svg)](LICENSE)
[![Version](https://img.shields.io/badge/version-1.6.0%20Isolation-blue.svg)](https://github.com/doujiaozh/Z-OS/releases)
[![Tests](https://img.shields.io/badge/kernel%20tests-513%20passed-brightgreen.svg)](tools/verify.py)
[![Platform](https://img.shields.io/badge/platform-x86__64%20BIOS-lightgrey.svg)]()
[![QEMU](https://img.shields.io/badge/QEMU-ready-00b4d8.svg)]()

**从零手写的 x86_64 64 位操作系统 | A from-scratch 64-bit OS in C and x86_64 assembly.**

Z-OS 不依赖 Linux/Windows/GRUB，自带两阶段 BIOS 引导、长期驻留内核、抢占式调度、独立用户进程地址空间、VFS/ATA 持久存储、e1000 完整网络栈、VGA 桌面环境、Shell 以及 513 项内核自测。它可以在一台只有 QEMU 的机器上从零构建并启动。

---

## Demo

- Bilibili video: https://www.bilibili.com/video/BV1nBUYzKEkd
- Bilibili collection: https://space.bilibili.com/488508104/channel/collectiondetail?sid=9841542
- Bilibili column: https://www.bilibili.com/opus/1283361774529150992
- Juejin article: https://juejin.cn/post/7720503508433535016

## 30 秒上手

```bash
git clone https://github.com/doujiaozh/Z-OS.git
cd Z-OS
python3 tools/build.py
python3 tools/verify.py smoke --skip-build
```

或直接用 QEMU 启动：

```bash
qemu-system-x86_64 -m 256M -drive format=raw,file=build/z-os.img,if=floppy -boot a
```

**预编译镜像与校验和**：见 [Releases](https://github.com/doujiaozh/Z-OS/releases)。当前 `v1.6.0` 提供 `z-os.img` 与 `manifest.json`。

---

![Z-OS GUI](docs/gui.png)

![Z-OS console](docs/console.png)

**视频演示**：[B站：从零手搓 64 位操作系统（513 项内核测试全过）](https://www.bilibili.com/video/BV1nBUYzKEkd)

## 为什么值得关注

- **真正的裸机内核**：BIOS 两阶段加载器进入 Long Mode，GDT/TSS/IDT/PIC/LAPIC、PML4 页表全部手写。
- **完整隔离模型**：每进程 PML4、内核高半区共享映射、SMEP/SMAP/NX 硬化、KPTI 实验路径。
- **可用桌面**：VGA framebuffer、窗口管理器、合成器、鼠标光标、8x16/中文点阵字体与桌面 Shell。
- **完整网络栈**：e1000、ARP、IPv4、ICMP、UDP、TCP、DHCP、缓存 DNS、HTTP GET 与 select/socket 系统调用。
- **不是玩具验证**：513 项内核自测 + QEMU 自动化 boot/storage/network/desktop 验证，CI 每次推送全量跑。
- **可复现构建**：`tools/build.py` 生成 `build/manifest.json`，记录 kernel/image/user ELF 的 SHA-256。

![Z-OS Architecture](docs/assets/architecture.svg)

---

## 当前状态（v1.6.0 "Isolation"）

| 模块 | 状态 |
| --- | --- |
| BIOS 引导 | 两阶段 loader，A20、E820、Long Mode、identity map |
| CPU/中断 | GDT、TSS、IDT、异常诊断、Double Fault IST、PIT 100 Hz |
| 内存 | E820 位图、4 级页表、每进程 PML4、高半区 direct map、边界标记内核堆 |
| 进程 | PID 表、就绪队列、独立地址空间、fork/wait/signal、ring-3 ELF64 |
| 存储 | ATA PIO、持久化 ZFS 镜像、/disk VFS 挂载、ramfs |
| 网络 | e1000、ARP、IPv4、ICMP、UDP、TCP、DHCP、DNS cache、HTTP GET |
| 图形 | VGA framebuffer、compositor、桌面窗口、PS/2 鼠标、点阵字体 |
| Shell | 目录/文件命令、系统信息、ELF 进程启动器 |
| 验证 | 513 in-kernel tests + boot/storage/network/tcp/internet/platform/hardening/desktop |

详细路线见 [docs/ROADMAP.md](docs/ROADMAP.md)。

---

## 验证与证据

本地冒烟通过输出：

```text
Boot complete. Starting shell.
z-os:/#
boot smoke PASS
VERIFICATION PASS
```

CI 在 Ubuntu 上安装 `nasm/clang/lld/qemu-system-x86`，执行：

```bash
python3 tools/build.py
python3 tools/verify.py all --skip-build
```

并上传 `build/z-os.img`、`build/manifest.json`、`selftest.log`、`smoke.log`。

---

## 生态矩阵（Z Universe）

- **[Z-Lang](https://github.com/doujiaozh/Z-Lang)**：自举编译器、固定点 SHA-256 验证、RISC-V M 扩展
- **[GhostGPU](https://github.com/doujiaozh/GhostGPU)**：纯 Verilog 手搓 GPU、64 并发 MAC、光栅化、VCD 波形回归
- **[RISC-V-Emu](https://github.com/doujiaozh/RISC-V-Emu)**：RV32 解释器 + JIT 模拟器，支撑 Z-Lang 自举闭环
- **[gpu-portability-kit](https://github.com/doujiaozh/gpu-portability-kit)**：GPU 可移植性静态扫描与 SARIF 报告
- **[win-disk-reclaim](https://github.com/doujiaozh/win-disk-reclaim)**：白名单式 Windows 磁盘清理扫描器

欢迎 Star / Fork / Issue。

---

## 已实现功能

- BIOS 软盘启动：32-sector 第二阶段、固定 320 KiB 内核槽位
- Long-mode 内核位于 1 MiB，自有 GDT/TSS/IDT/page tables
- Loader 入口由 CPUID、CR4.PAE、EFER.LME 与 64-bit 内二次检查验证
- 内核高半区 direct map 0xFFFFFFFF80000000
- VGA 文本控制台 + COM1 串口镜像
- PIT 100 Hz 中断与抢占式 round-robin 调度
- E820 物理内存管理，1 GiB identity map 上限
- 4 级虚拟内存、2 MiB 页拆分、地址空间对象
- 每进程 PML4、用户页隔离、clone/switch/destroy
- 边界标记内核堆，分散物理页 + supervisor 映射
- PS/2 scan-code 键盘、RTC 时间
- VFS 与 ramfs（/README、/etc、/home、/tmp、/dev/*）
- 静态 ELF64 loader 与 W^X 校验
- 用户进程表、PID、父子关系、退出与回收
- 抢占式时间片用户调度与独立内核栈
- fork 继续执行、阻塞 wait、信号递送
- ring-3 静态 C 程序与系统调用
- Framebuffer 驱动、compositor、窗口管理
- PS/2 鼠标与光标保存/恢复
- e1000 网络、ARP、IPv4、ICMP、UDP、TCP、DHCP、DNS cache、HTTP GET
- select/socket 系统调用、非阻塞 socket
- 513 项内核自测与 QEMU 自动化验证
- 详见 [docs/ROADMAP.md](docs/ROADMAP.md)

---

## 许可证

见 `LICENSE`。


Bilibili column: https://www.bilibili.com/opus/1283361774529150992


Bilibili collection: https://space.bilibili.com/488508104/channel/collectiondetail?sid=9841542


Juejin article: https://juejin.cn/post/7720503508433535016
