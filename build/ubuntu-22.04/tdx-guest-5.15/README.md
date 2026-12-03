# Jammy 5.15.0-94 TDX Guest 原型

这组补丁以 Ubuntu amd64 `linux` 源包 `5.15.0-94.104` 为基线。上游版本号是 `5.15.136`，原型以 `5.15.0-94-tdx-poc` 启动。配置内建 UEFI、ACPI、virtio 磁盘、网络和 TDREPORT 驱动。Ubuntu `generic` 的完整配置和外部模块 ABI 需要另外验证。 [可行性与实机验证报告](../../../doc/tdx-1.5-jammy-5.15.0-94-feasibility.md)

## 构建

准备 GNU make、GCC 11、binutils、Git、`dpkg-dev`、`bc`、`bison`、`flex`、`libelf-dev` 和 `libssl-dev`。把 `.dsc`、Ubuntu 差异包和原始源码包放在同一目录。`.dsc` 中记录了输入文件的 SHA-256。 [官方 `.dsc`](https://snapshot.ubuntu.com/ubuntu/20240220T000000Z/pool/main/l/linux/linux_5.15.0-94.104.dsc) · [Ubuntu 差异包](https://snapshot.ubuntu.com/ubuntu/20240220T000000Z/pool/main/l/linux/linux_5.15.0-94.104.diff.gz) · [原始源码包](https://archive.ubuntu.com/ubuntu/pool/main/l/linux/linux_5.15.0.orig.tar.gz)

```bash
dpkg-source -x linux_5.15.0-94.104.dsc /path/to/jammy94-source
JOBS=16 bash build/ubuntu-22.04/tdx-guest-5.15/build.sh \
    /path/to/jammy94-source /path/to/jammy94-build
```

脚本在指定源码树应用补丁，在独立目录生成 `.config` 和 `arch/x86/boot/bzImage`，结束时打印镜像 SHA-256。重复执行会检查补丁是否已经应用。

## 用测试证书启动

Ubuntu 26.04 的 `OVMF.inteltdx.ms.fd` 会验证 EFI 内核签名。测试时可以用自己的证书签名，并将证书登记到 TDVF 副本的 `db`。这一步会改变该测试 TDVF 的启动度量。示例使用 `python3-virt-firmware`、`openssl` 和 `sbsigntool`，应在独立测试目录执行。 [Ubuntu Secure Boot 文档](https://documentation.ubuntu.com/security/security-features/platform-protections/secure-boot/) · [EFI 变量工具文档](https://manpages.ubuntu.com/manpages/stonking/man1/virt-fw-vars.1.html)

```bash
umask 077
openssl req -new -x509 -newkey rsa:2048 -sha256 -nodes -days 7 \
    -subj '/CN=Jammy TDX lab/' -keyout lab.key -out lab.pem
virt-fw-vars --input /usr/share/ovmf/OVMF.inteltdx.ms.fd \
    --add-db 42db2de3-e5b6-4d40-a9ac-1f45a1382b9e lab.pem \
    --output OVMF.inteltdx.lab.fd
sbsign --key lab.key --cert lab.pem --output bzImage.signed \
    /path/to/jammy94-build/arch/x86/boot/bzImage
sbverify --cert lab.pem bzImage.signed
```

以下命令假定 `jammy-root.ext4` 是专用测试磁盘，整盘为 ext4 且含有可用的 Jammy 用户态和 `/sbin/init`。使用测试 init 时，在内核参数中设置 `init=/path/to/init`。使用 Canonical Jammy Minimal Cloud QCOW2 镜像时，通过可写覆盖层运行，调整磁盘参数为 `format=qcow2`，根盘参数改为 `root=/dev/vda1`。固件须在交接前接收 Guest 可用内存。原型要求创建 TD 时设置 `SEPT_VE_DISABLE`。 [Ubuntu 26.04 TDX Host 配置](https://ubuntu.com/server/docs/how-to/virtualisation/intel-tdx/) · [QEMU TDX 参数](https://www.qemu.org/docs/master/system/i386/tdx.html)

```bash
qemu-system-x86_64 -accel kvm -cpu host -smp 2 -m 2G \
    -object tdx-guest,id=tdx,sept-ve-disable=on \
    -object memory-backend-ram,id=mem0,size=2G \
    -machine q35,hpet=off,kernel_irqchip=split,confidential-guest-support=tdx,memory-backend=mem0 \
    -bios OVMF.inteltdx.lab.fd -display none -nodefaults -serial stdio \
    -monitor none -no-reboot -kernel bzImage.signed \
    -append 'root=/dev/vda rootfstype=ext4 rw rootwait console=ttyS0' \
    -drive if=none,id=disk,format=raw,file=jammy-root.ext4 \
    -device virtio-blk-pci,drive=disk,disable-legacy=on,iommu_platform=on \
    -netdev user,id=net -device virtio-net-pci,netdev=net,disable-legacy=on,iommu_platform=on
```

## 验证 TDREPORT

在构建机上用已打补丁源码里的 UAPI 头文件编译探针，并为两次请求分别生成 64 字节挑战。

```bash
headers=$(mktemp -d)
install -D /path/to/jammy94-source/include/uapi/linux/tdx-guest.h "$headers/linux/tdx-guest.h"
cc -static -O2 -Wall -Wextra -Werror -I "$headers" \
    build/ubuntu-22.04/tdx-guest-5.15/tdreport-smoke.c -o tdreport-smoke
head -c 64 /dev/urandom > nonce-a.bin
head -c 64 /dev/urandom > nonce-b.bin
```

将探针和两个挑战文件放入实验 Guest。在有 `/dev/tdx_guest` 访问权限的 Guest 用户下分别运行。

```bash
./tdreport-smoke nonce-a.bin tdreport-a.bin
./tdreport-smoke nonce-b.bin tdreport-b.bin
wc -c tdreport-a.bin tdreport-b.bin
if cmp -s tdreport-a.bin tdreport-b.bin; then exit 1; fi
```

探针检查 `TDX_CMD_GET_REPORT0`、`REPORTDATA` 对挑战的绑定，以及非法 ioctl 和无效用户指针的错误返回。可使用 [仓库内的 pytdxmeasure](../../../attestation/pytdxmeasure/README.md) 调用相同的设备接口。转换为可远端验签的 Quote 需要可用的 QGS 和 DCAP 验证材料。 [Linux TDX 证明接口](https://www.kernel.org/doc/html/v6.3/x86/tdx.html#tdx-attestation)

## 实机结果

2026-12-03 在 Ubuntu 26.04.1 LTS Host 上实测，目标内核从 Canonical Jammy Minimal Cloud 镜像启动，完成 systemd 工作负载、DHCP 和 HTTP 传输。真实 TD 的 4 vCPU／2 GiB 与 8 vCPU／4 GiB 配置通过根盘、网络和 TDREPORT 检查。Secure Boot 拒绝未签名的同一内核，普通 VM 回归也通过。Quote 签发与 DCAP 验签受宿主机 QGS socket 的访问权限阻塞。 [验证矩阵与边界](../../../doc/tdx-1.5-jammy-5.15.0-94-feasibility.md#实机验证结果)
