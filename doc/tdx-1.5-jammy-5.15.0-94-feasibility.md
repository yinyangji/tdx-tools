# Ubuntu 22.04 Guest 内核 5.15.0-94 支持 Intel TDX 1.5 的可行性报告

初评日期 2026-12-02，实机复测日期 2026-12-03。

## 结论

**基于 Ubuntu 22.04 amd64 `linux` 源包 `5.15.0-94.104` 回移并重编后，原型已在 Ubuntu 26.04.1 LTS Host 的真实 TDX 1.5 上运行。** Canonical Jammy Minimal Cloud 镜像已启动到 systemd 多用户模式，并通过多 vCPU、virtio 根盘与网络、Secure Boot 及本地 TDREPORT 验证。端到端远程证明尚未验收，QGS 的 socket 权限阻塞了真实 Quote 签发。 [补丁与构建步骤](../build/ubuntu-22.04/tdx-guest-5.15/README.md)

## 实机验证结果

Host 使用 Xeon Platinum 8568Y+、Ubuntu `7.0.0-38-generic`、QEMU `10.2.1` 和 Ubuntu TDVF `2025.11-3ubuntu7.3`。Guest 通过 `TDG.SYS.RD` 读到 Module 主次版本 `1.5`。该平台未向 Guest 返回可读取的更新版本号。实验使用 QEMU 直载内核和已登记测试证书的 TDVF 副本。

| 检查 | 实测结果 |
| --- | --- |
| 补丁与构建 | 两个补丁按顺序在原始 Jammy 源码上通过应用和空白检查。GCC 11.5.0 生成 `5.15.0-94-tdx-poc`。未签名 `bzImage` SHA-256 为 `a6fefec0916054d1969e71dd8cde61c0b3c8d52a4f2772c27bbc5661a0a34450`，实机运行的签名副本为 `be14afe565bbd30dfac85e1c0ed2847efd616db98a17aae57699e457f4b41829`。 |
| Secure Boot | 已登记证书的签名镜像启动，EFI stub 和内核均报告 Secure Boot 开启。同一镜像未签名时，TDVF 报 `Secure boot image verification failed`，未进入 Linux。 |
| Canonical Jammy 云镜像 | 校验发布清单的签名与 QCOW2 镜像的 SHA-256 后，用可写覆盖层启动 `20261130.1` 的 amd64 Minimal Cloud 镜像。4 vCPU／2 GiB，以 `/dev/vda1` 为 ext4 根盘。systemd 249 到达多用户模式，cloud-init NoCloud 运行测试，systemd 临时单元完成 Python 哈希工作负载，系统正常关机。 [Canonical Jammy Minimal Cloud](https://cloud-images.ubuntu.com/minimal/releases/jammy/release/) |
| virtio-blk 和冷启动 | 独立 Jammy 测试根盘运行 `dash` 和 glibc 2.35。确认 SWIOTLB 初始化，16 MiB 文件经 `fsync`、清页缓存回读后 SHA-256 一致。关闭虚拟机并重建 TD 后，同一根盘文件仍通过校验。 |
| virtio-net | 独立测试根盘通过网关 ICMP。Canonical 云镜像通过 DHCP 获得地址和默认路由，并从 Host 回环上的实验 HTTP 服务取回预期内容。 |
| SMP 和私有内存 | 真实 TD 验证 4 vCPU／2 GiB 与 8 vCPU／4 GiB 两种配置。8 个线程并发实际写入、复核并释放合计 768 MiB 匿名用户内存，每个 4 KiB 页至少写入并校验一个字节。 |
| 本地证明与 ABI | `/dev/tdx_guest` 的 `TDX_CMD_GET_REPORT0` 返回 1024 字节硬件报告，两个 64 字节挑战分别出现在各自的 `REPORTDATA`。原生 64 位程序和 i386 兼容模式调用均通过，非法命令返回 `ENOTTY`，空用户指针返回 `EFAULT`。Canonical 云镜像内还验证了参考仓库 `pytdxmeasure` 的设备接口以及 ACPI CCEL 表可读。 [Intel TDX 1.5 Module ABI](https://cdrdv2-public.intel.com/817877/intel-tdx-module-1.5-abi-spec-348551004.pdf) |
| 普通 VM 回归 | 同一内核镜像在 4 vCPU 的普通 QEMU/TCG VM 启动，virtio 根盘与网络通过，未检测到 TDX 或出现 `/dev/tdx_guest`。 |
| 远程证明 | Host 的 `qgsd.service` 处于运行状态。`/run/tdx-qgs/qgs.socket` 为 `0660 qgsd:qgsd`，当前实验账号连接得到 `EACCES`。真实 Quote 生成、签名与 TCB 校验材料验证、远程挑战校验仍待实测。 [Intel DCAP 验证接口](https://github.com/intel/confidential-computing.tee.dcap/blob/main/QuoteVerification/dcap_quoteverify/inc/sgx_dcap_quoteverify.h) |

Canonical 镜像的 SHA-256 为 `f5f26a1ebca5416d216877998d00108a753d2daa897ec625a721b5bb6731a695`。本次实验的完整串口日志保存在执行机 `/tmp/tdx-jammy94/jammy-cloud/first-boot.log`、`/tmp/tdx-jammy94/jammy-base/rootfs-report-restart.log` 和 `/tmp/tdx-jammy94/jammy-base/rootfs-8vcpu.log`。

当前配置为内建驱动的实验配置。Ubuntu `-94-generic` 配置已验证 TDX、CC platform、AMD 内存加密和 CPA 对象可以同时编译。完整的发行版内核打包、依赖原版 ABI 的外部模块、部署环境的引导信任链、事件日志重放、按需接收内存、热迁移和 TD Partitioning 仍需各自验收。 [Intel Migration TD 设计指南](https://www.intel.com/content/www/us/en/content-details/733580/intel-tdx-migration-td-design-guide.html)

## 证据与参考代码

| 证据 | 核对结果及用途 |
| --- | --- |
| Ubuntu `linux-headers-5.15.0-94-generic` amd64（`5.15.0-94.104`） | 解包后的 `.config` 共 11,413 行，`TDX` 匹配为零。现有 `CONFIG_SWIOTLB=y` 和 `CONFIG_VIRTIO_PCI=y` 仍需要 TDX 的私有／共享内存和 I/O 适配才能在 TD 中正常工作。原版二进制缺少基础 Guest 支持。 [Ubuntu 官方快照](https://snapshot.ubuntu.com/ubuntu/20240220T000000Z/pool/main/l/linux/linux-headers-5.15.0-94-generic_5.15.0-94.104_amd64.deb) |
| Linux 5.19 合入的基础 TDX Guest 支持 | 可按提交梳理启动、`#VE`、端口 I/O、MMIO、内存转换和 DMA 等依赖，再选取与目标固件和设备相关的后续修复。 [上游合入记录](https://lkml.indiana.edu/hypermail/linux/kernel/2205.2/09496.html) · [Linux TDX 内核文档](https://www.kernel.org/doc/html/v6.8/arch/x86/tdx.html) |
| 参考仓库 `2023ww15`（`d2b4982`） | 用上游 `v6.2` 和 `MVP-KERNEL-6.2-v1.8` 补丁集构建内核，再安装到 Jammy 镜像。可参考其 Guest 补丁、镜像布局和启动流程。 [内核构建脚本](../build/ubuntu-22.04/intel-mvp-tdx-kernel/build.sh#L5) · [Guest 镜像脚本](../build/ubuntu-22.04/guest-image/tdx-guest-stack.sh#L46) |
| 参考仓库历史 commit `84be43c` | 本地 Git 对象包含 `build/common/patches-tdx-kernel-MVP-5.15-v11.0.tar.gz`。构建基线为上游 `v5.15`，对应历史 TDX 1.0 栈。补丁包含 `#VE`、解压阶段端口 I/O、TDREPORT、GetQuote 和 SWIOTLB 改动，可作为 5.15 依赖对照。 [历史版本表](https://github.com/kenplusplus/tdx-tools#readme) |

可用以下命令复核官方包的身份与配置。检查时记录的 SHA-256 为 `6d1c479460383dc17701f6fa8f648d9287bc132d8457034589d8588ddbdc1150`。

```bash
pkg=linux-headers-5.15.0-94-generic_5.15.0-94.104_amd64.deb
dpkg-deb -f "$pkg" Package Version Architecture
dpkg-deb --fsys-tarfile "$pkg" |
    tar -xOf - ./usr/src/linux-headers-5.15.0-94-generic/.config |
    awk 'NR == 3 || /^CONFIG_(SWIOTLB|VIRTIO_PCI)=/ {print} /TDX/ {n++} END {print "TDX matches:", n+0}'
```

## 回移方案

**使用 Ubuntu Jammy 的 `5.15.0-94.104` 源码。** 原型配置从 x86-64 defconfig 加入目标 Guest 所需的驱动，同时参考 Ubuntu amd64 `generic` 配置。用主线合入提交确定功能和依赖，用旧 5.15 补丁核对当时的 API 和实现。历史归档同时含 Host 和 Guest 改动，目标 Host 已有 KVM TDX 支持，Guest 回移只需要其中与 Guest 相关的功能。Intel 说明 `TDG.VP.INFO` 基础枚举方式在 1.5 仍可使用，并记录了后续元数据和状态码变化，因此旧补丁可用于移植对照，其接口和错误处理仍应按 1.5 规范核查。 [Ubuntu Jammy 内核源码仓库](https://git.launchpad.net/~ubuntu-kernel/ubuntu/+source/linux/+git/jammy/) · [Intel TDX 1.5 ABI 差异](https://cdrdv2-public.intel.com/795477/intel-tdx-module-1.5-abi-incompatibilities-354808003.pdf)

| 工作项 | 最小范围与主要风险 |
| --- | --- |
| 早期启动与运行期 `#VE` | 接入解压阶段和内核主体的 TD 探测、`TDCALL`／`TDVMCALL`、早期端口 I/O，以及运行期 `#VE` 处理。核对 CPUID、MSR、PIO/MMIO 与目标 TD 配置，保留串口日志以定位早期启动失败。 [基础 Guest 提交](https://lkml.indiana.edu/hypermail/linux/kernel/2205.2/09496.html) |
| 私有内存、内存接收与 DMA | 接入共享 GPA 位和私有／共享页转换，核对 `ioremap`、SWIOTLB 及 virtio DMA。按目标 TDVF 的 EFI 交接验证 unaccepted memory，覆盖启动早期和后续页分配。内存转换、接收和 DMA 共享边界是回移中最需要审查的部分。 [未接收内存补丁说明](https://lkml.iu.edu/2306.0/06786.html) |
| 内核打包和 ABI | 在 Jammy 构建环境生成带独立 release 后缀的内核、模块和头文件包，使其可与原版 `-94` 并存。若 `-94` 来自第三方驱动约束，用目标模块验证符号版本、模块加载和实际业务路径。若启用 Secure Boot，按部署信任链验证重编内核和模块的签名。 |
| 所需的证明接口 | 已回移 `TDG.MR.REPORT` 和 `TDX_CMD_GET_REPORT0`。Quote 可先用受权的 QGS 端点验证硬件 TDREPORT 的签发和验证链。若部署采用 Guest 用户态的 virtio-vsock 路径，须另测该传输。若客户端依赖 `/sys/kernel/config/tsm/report`，还需回移 TSM provider、GetQuote 及其依赖，并确认 Host QEMU 的 QGS 转发接口。 [Linux 6.8 TDX Guest 驱动](https://github.com/torvalds/linux/blob/v6.8/drivers/virt/coco/tdx-guest/tdx-guest.c) · [Intel DCAP 客户端源码](https://github.com/intel/confidential-computing.tee.dcap/blob/main/QuoteGeneration/quote_wrapper/tdx_attest/tdx_attest.c) |

## 实机验收顺序

1. **建立 Host 基线。** 记录 CPU SKU、BIOS、实际加载的 TDX Module 版本、Host kernel、QEMU 与 TDVF 的版本。先用 26.04 自带的 KVM/QEMU 和 `ovmf-inteltdx` 启动一个已知支持 TDX 的 Ubuntu Guest，核对 Host 模块初始化和 Guest `tdx: Guest detected`。模块初始化消息只能证明初始化成功，`1.5.x` 要由实际的平台版本记录确认。 [Ubuntu 26.04 发布说明](https://documentation.ubuntu.com/release-notes/26.04/summary-for-lts-users/) · [Ubuntu Server TDX 配置](https://ubuntu.com/server/docs/how-to/virtualisation/intel-tdx/)
2. **验收定制 `-94`。** 保持同一套 Host 栈、TDVF 与虚拟设备配置。让定制内核分别在普通 VM 和 TD 中启动。记录 `uname -r`、Guest TDX 日志和串口输出，验证挂载根盘、virtio 磁盘读写、网络传输、多 vCPU、较大内存下的分配与多次冷启动。出现启动失败时先定位 TDVF 交接、内核解压／早期 `#VE` 或 virtio 初始化的失败阶段，再确定缺失的回移提交。
3. **按需求验收远程证明。** 用验证方生成的新鲜挑战绑定 `REPORTDATA`，由 Guest 生成 TDREPORT，再经 QGS 生成可远端验证的 Quote。验证端检查签名、证书和 TCB 校验材料、挑战绑定、TD 属性，以及与启动路径对应的 MRTD／RTMR。用旧 Quote 回答新挑战时应被拒绝。若要求同一挑战只能成功使用一次，由验证端原子消费挑战。若部署依赖启动度量，按选定 TDVF 和引导链记录事件日志，并为定制内核建立对应的度量基线。 [Linux TDX 证明流程](https://www.kernel.org/doc/html/latest/arch/x86/tdx.html#attestation)

**立项判断。** 如果 `-94` 是源码或业务兼容性硬约束，建议启动回移原型。若约束只涉及 Ubuntu 22.04 用户态，先验证 Jammy 的 6.8 HWE，再依据业务结果决定是否承担定制 `-94` 的维护成本。Ubuntu 的公开文档将发行版 Guest 支持起点列为 24.04，所以 Jammy HWE 应按目标机实测验收。若定制 `-94` 要长期使用，需持续合入后续 Jammy 安全修复及所回移 TDX 代码的上游修复。 [Jammy HWE 软件包](https://packages.ubuntu.com/jammy/amd64/linux-generic-hwe-22.04) · [Ubuntu Server TDX 支持范围](https://ubuntu.com/server/docs/how-to/virtualisation/intel-tdx/)
