# QEMU Complete Architecture capability map: `riscv64`

- **Architecture Target:** `riscv64`
- **Binary Executable:** `C:/Users/chron/CURSOR-PROJECTS/AQEMU/aqemu/build_woa/qemu-system-riscv64.exe`
- **Probed At:** 2027-01-01T18:22:53.457105
- **Fallback Machine Used for Context:** `virt`

> **INSTRUCTIONS FOR CURSOR AI:** This document contains the verified whitelist of supported flags, boards, CPUs, devices, storage drivers, audio backends, and display renderers for `qemu-system-{arch}`. Use this data as the absolute ground truth to construct and validate VM configuration parameters.

## 1. Supported Machines (`-machine help`)

```text
Supported machines are:
amd-microblaze-v-generic AMD Microblaze-V generic platform
boston-aia           MIPS Boston-aia
k230                 RISC-V Board compatible with Kendryte K230 SDK
microchip-icicle-kit Microchip PolarFire SoC Icicle Kit
milkv-duo            Milk-V Duo Board (CV1800B)
none                 empty machine
riscv-server-ref     RISC-V Server Platform Reference Board v1.0
shakti_c             RISC-V Board compatible with Shakti SDK (deprecated)
sifive_e             RISC-V Board compatible with SiFive E SDK
sifive_u             RISC-V Board compatible with SiFive U SDK
spike                RISC-V Spike board
tt-atlantis          Tenstorrent Atlantis RISC-V SoC (Experimental)
virt                 RISC-V VirtIO board (secure)
xiangshan-kunminghu  RISC-V Board compatible with the Xiangshan Kunminghu FPGA prototype platform
```
Total items listed: 15

## 2. Supported CPUs (`-cpu help`)

```text
Available CPUs:
  lowrisc-ibex
  max
  max32
  mips-p8700
  riscv-server-ref
  rv32
  rv32e
  rv32i
  rv64
  rv64e
  rv64i
  rva22s64
  rva22u64
  rva23s64
  rva23u64
  shakti-c
  sifive-e31
  sifive-e34
  sifive-e51
  sifive-s7-ad
  sifive-u34
  sifive-u54
  thead-c906
  thead-c908
  thead-c908v
  tt-ascalon
  tt-rcpu
  veyron-v1
  x-rv128
  xiangshan-kunminghu
  xiangshan-nanhu
```
Total items listed: 32

## 3. Supported Devices & Busses (`-device help`)

```text
Controller/Bridge/Hub devices:
name "i82801b11-bridge", bus PCI, secure
name "ioh3420", bus PCI, desc "Intel IOH device id 3420 PCIE Root Port", secure
name "pci-bridge", bus PCI, desc "Standard PCI Bridge", secure
name "pci-bridge-seat", bus PCI, desc "Standard PCI Bridge (multiseat)", secure
name "pcie-downstream-port", bus PCI, desc "PCI Express Downstream Port", secure
name "pcie-pci-bridge", bus PCI, secure
name "pcie-root-port", bus PCI, desc "PCI Express Root Port", secure
name "pcie-upstream-port", bus PCI, desc "PCI Express Upstream Port", secure
name "usb-host", bus usb-bus, secure
name "usb-hub", bus usb-bus, secure
name "x3130-upstream", bus PCI, desc "TI X3130 Upstream Port of PCI Express Switch", secure
name "xio3130-downstream", bus PCI, desc "TI X3130 Downstream Port of PCI Express Switch", secure

USB devices:
name "ich9-usb-ehci1", bus PCI
name "ich9-usb-ehci2", bus PCI
name "ich9-usb-uhci1", bus PCI
name "ich9-usb-uhci2", bus PCI
name "ich9-usb-uhci3", bus PCI
name "ich9-usb-uhci4", bus PCI
name "ich9-usb-uhci5", bus PCI
name "ich9-usb-uhci6", bus PCI
name "nec-usb-xhci", bus PCI, secure
name "pci-ohci", bus PCI, desc "Apple USB Controller"
name "piix3-usb-uhci", bus PCI
name "piix4-usb-uhci", bus PCI
name "qemu-xhci", bus PCI, secure
name "usb-ehci", bus PCI

Storage devices:
name "160s33b", bus SSI, desc "Serial Flash"
name "25csm04", bus SSI, desc "Serial Flash"
name "320s33b", bus SSI, desc "Serial Flash"
name "640s33b", bus SSI, desc "Serial Flash"
name "am53c974", bus PCI, desc "AMD Am53c974 PCscsi-PCI SCSI adapter"
name "at25128a-nonjedec", bus SSI, desc "Serial Flash"
name "at25256a-nonjedec", bus SSI, desc "Serial Flash"
name "at25df041a", bus SSI, desc "Serial Flash"
name "at25df321a", bus SSI, desc "Serial Flash"
name "at25df641", bus SSI, desc "Serial Flash"
name "at25fs010", bus SSI, desc "Serial Flash"
name "at25fs040", bus SSI, desc "Serial Flash"
name "at26df081a", bus SSI, desc "Serial Flash"
name "at26df161a", bus SSI, desc "Serial Flash"
name "at26df321", bus SSI, desc "Serial Flash"
name "at26f004", bus SSI, desc "Serial Flash"
name "at45db081d", bus SSI, desc "Serial Flash"
name "dc390", bus PCI, desc "Tekram DC-390 SCSI adapter"
name "emmc", bus sd-bus, desc "eMMC"
name "en25f32", bus SSI, desc "Serial Flash"
name "en25p32", bus SSI, desc "Serial Flash"
name "en25p64", bus SSI, desc "Serial Flash"
name "en25q32b", bus SSI, desc "Serial Flash"
name "en25q64", bus SSI, desc "Serial Flash"
name "gd25q32", bus SSI, desc "Serial Flash"
name "gd25q64", bus SSI, desc "Serial Flash"
name "ich9-ahci", bus PCI, alias "ahci", secure
name "ide-cd", bus IDE, desc "virtual IDE CD-ROM", secure
name "ide-cf", bus IDE, desc "virtual CompactFlash card"
name "ide-hd", bus IDE, desc "virtual IDE disk", secure
name "is25lp016d", bus SSI, desc "Serial Flash"
name "is25lp032", bus SSI, desc "Serial Flash"
name "is25lp064", bus SSI, desc "Serial Flash"
name "is25lp080d", bus SSI, desc "Serial Flash"
name "is25lp128", bus SSI, desc "Serial Flash"
name "is25lp256", bus SSI, desc "Serial Flash"
name "is25lq040b", bus SSI, desc "Serial Flash"
name "is25wp032", bus SSI, desc "Serial Flash"
name "is25wp064", bus SSI, desc "Serial Flash"
name "is25wp128", bus SSI, desc "Serial Flash"
name "is25wp256", bus SSI, desc "Serial Flash"
name "lsi53c810", bus PCI
name "lsi53c895a", bus PCI, alias "lsi"
name "m25p05", bus SSI, desc "Serial Flash"
name "m25p10", bus SSI, desc "Serial Flash"
name "m25p128", bus SSI, desc "Serial Flash"
name "m25p16", bus SSI, desc "Serial Flash"
name "m25p20", bus SSI, desc "Serial Flash"
name "m25p32", bus SSI, desc "Serial Flash"
name "m25p40", bus SSI, desc "Serial Flash"
name "m25p64", bus SSI, desc "Serial Flash"
name "m25p80", bus SSI, desc "Serial Flash"
name "m25pe16", bus SSI, desc "Serial Flash"
name "m25pe20", bus SSI, desc "Serial Flash"
name "m25pe80", bus SSI, desc "Serial Flash"
name "m25px32", bus SSI, desc "Serial Flash"
name "m25px32-s0", bus SSI, desc "Serial Flash"
name "m25px32-s1", bus SSI, desc "Serial Flash"
name "m25px64", bus SSI, desc "Serial Flash"
name "m45pe10", bus SSI, desc "Serial Flash"
name "m45pe16", bus SSI, desc "Serial Flash"
name "m45pe80", bus SSI, desc "Serial Flash"
name "megasas", bus PCI, desc "LSI MegaRAID SAS 1078"
name "megasas-gen2", bus PCI, desc "LSI MegaRAID SAS 2108"
name "mptsas1068", bus PCI, desc "LSI SAS 1068"
name "mt25ql01g", bus SSI, desc "Serial Flash"
name "mt25ql02g", bus SSI, desc "Serial Flash"
name "mt25ql512ab", bus SSI, desc "Serial Flash"
name "mt25qu01g", bus SSI, desc "Serial Flash"
name "mt25qu02g", bus SSI, desc "Serial Flash"
name "mt35xu01g", bus SSI, desc "Serial Flash"
name "mt35xu02gbba", bus SSI, desc "Serial Flash"
name "mx25l12805d", bus SSI, desc "Serial Flash"
name "mx25l12855e", bus SSI, desc "Serial Flash"
name "mx25l1606e", bus SSI, desc "Serial Flash"
name "mx25l2005a", bus SSI, desc "Serial Flash"
name "mx25l25635e", bus SSI, desc "Serial Flash"
name "mx25l25635f", bus SSI, desc "Serial Flash"
name "mx25l25655e", bus SSI, desc "Serial Flash"
name "mx25l3205d", bus SSI, desc "Serial Flash"
name "mx25l4005a", bus SSI, desc "Serial Flash"
name "mx25l6405d", bus SSI, desc "Serial Flash"
name "mx25l8005", bus SSI, desc "Serial Flash"
name "mx66l1g45g", bus SSI, desc "Serial Flash"
name "mx66l51235f", bus SSI, desc "Serial Flash"
name "mx66u1g45g", bus SSI, desc "Serial Flash"
name "mx66u51235f", bus SSI, desc "Serial Flash"
name "n25q00", bus SSI, desc "Serial Flash"
name "n25q00a", bus SSI, desc "Serial Flash"
name "n25q032", bus SSI, desc "Serial Flash"
name "n25q032a11", bus SSI, desc "Serial Flash"
name "n25q032a13", bus SSI, desc "Serial Flash"
name "n25q064", bus SSI, desc "Serial Flash"
name "n25q064a11", bus SSI, desc "Serial Flash"
name "n25q064a13", bus SSI, desc "Serial Flash"
name "n25q128", bus SSI, desc "Serial Flash"
name "n25q128a11", bus SSI, desc "Serial Flash"
name "n25q128a13", bus SSI, desc "Serial Flash"
name "n25q256a", bus SSI, desc "Serial Flash"
name "n25q256a11", bus SSI, desc "Serial Flash"
name "n25q256a13", bus SSI, desc "Serial Flash"
name "n25q512a", bus SSI, desc "Serial Flash"
name "n25q512a11", bus SSI, desc "Serial Flash"
name "n25q512a13", bus SSI, desc "Serial Flash"
name "n25q512ax3", bus SSI, desc "Serial Flash"
name "nvme", bus PCI, desc "Non-Volatile Memory Express"
name "nvme-ns", bus nvme-bus, desc "Virtual NVMe namespace"
name "nvme-subsys", desc "Virtual NVMe subsystem"
name "pvscsi", bus PCI
name "s25fl016k", bus SSI, desc "Serial Flash"
name "s25fl064k", bus SSI, desc "Serial Flash"
name "s25fl129p0", bus SSI, desc "Serial Flash"
name "s25fl129p1", bus SSI, desc "Serial Flash"
name "s25fl256s0", bus SSI, desc "Serial Flash"
name "s25fl256s1", bus SSI, desc "Serial Flash"
name "s25fl512s", bus SSI, desc "Serial Flash"
name "s25fs512s", bus SSI, desc "Serial Flash"
name "s25sl004a", bus SSI, desc "Serial Flash"
name "s25sl008a", bus SSI, desc "Serial Flash"
name "s25sl016a", bus SSI, desc "Serial Flash"
name "s25sl032a", bus SSI, desc "Serial Flash"
name "s25sl032p", bus SSI, desc "Serial Flash"
name "s25sl064a", bus SSI, desc "Serial Flash"
name "s25sl064p", bus SSI, desc "Serial Flash"
name "s25sl12800", bus SSI, desc "Serial Flash"
name "s25sl12801", bus SSI, desc "Serial Flash"
name "s70fl01gs", bus SSI, desc "Serial Flash"
name "s70fs01gs", bus SSI, desc "Serial Flash"
name "scsi-cd", bus SCSI, desc "virtual SCSI CD-ROM", secure
name "scsi-hd", bus SCSI, desc "virtual SCSI disk", secure
name "sd-card", bus sd-bus
name "sd-card-spi", bus sd-bus, desc "SD SPI"
name "sdhci-pci", bus PCI
name "sst25vf016b", bus SSI, desc "Serial Flash"
name "sst25vf032b", bus SSI, desc "Serial Flash"
name "sst25vf040b", bus SSI, desc "Serial Flash"
name "sst25vf080b", bus SSI, desc "Serial Flash"
name "sst25wf010", bus SSI, desc "Serial Flash"
name "sst25wf020", bus SSI, desc "Serial Flash"
name "sst25wf040", bus SSI, desc "Serial Flash"
name "sst25wf080", bus SSI, desc "Serial Flash"
name "sst25wf512", bus SSI, desc "Serial Flash"
name "ufs", bus PCI, desc "Universal Flash Storage"
name "usb-bot", bus usb-bus, secure
name "usb-storage", bus usb-bus, secure
name "usb-uas", bus usb-bus
name "virtio-blk-device", bus virtio-bus, secure
name "virtio-blk-pci", bus PCI, alias "virtio-blk", secure
name "virtio-blk-pci-non-transitional", bus PCI, secure
name "virtio-blk-pci-transitional", bus PCI, secure
name "virtio-scsi-device", bus virtio-bus, secure
name "virtio-scsi-pci", bus PCI, alias "virtio-scsi", secure
name "virtio-scsi-pci-non-transitional", bus PCI, secure
name "virtio-scsi-pci-transitional", bus PCI, secure
name "w25q01jvq", bus SSI, desc "Serial Flash"
name "w25q02jvm", bus SSI, desc "Serial Flash"
name "w25q256", bus SSI, desc "Serial Flash"
name "w25q32", bus SSI, desc "Serial Flash"
name "w25q32dw", bus SSI, desc "Serial Flash"
name "w25q33pw", bus SSI, desc "Serial Flash"
name "w25q512jv", bus SSI, desc "Serial Flash"
name "w25q64", bus SSI, desc "Serial Flash"
name "w25q80", bus SSI, desc "Serial Flash"
name "w25q80bl", bus SSI, desc "Serial Flash"
name "w25x10", bus SSI, desc "Serial Flash"
name "w25x16", bus SSI, desc "Serial Flash"
name "w25x20", bus SSI, desc "Serial Flash"
name "w25x32", bus SSI, desc "Serial Flash"
name "w25x40", bus SSI, desc "Serial Flash"
name "w25x64", bus SSI, desc "Serial Flash"
name "w25x80", bus SSI, desc "Serial Flash"

Network devices:
name "e1000", bus PCI, alias "e1000-82540em", desc "Intel Gigabit Ethernet", secure
name "e1000-82544gc", bus PCI, desc "Intel Gigabit Ethernet", secure
name "e1000-82545em", bus PCI, desc "Intel Gigabit Ethernet", secure
name "e1000e", bus PCI, desc "Intel 82574L GbE Controller", secure
name "i82550", bus PCI, desc "Intel i82550 Ethernet"
name "i82551", bus PCI, desc "Intel i82551 Ethernet"
name "i82557a", bus PCI, desc "Intel i82557A Ethernet"
name "i82557b", bus PCI, desc "Intel i82557B Ethernet"
name "i82557c", bus PCI, desc "Intel i82557C Ethernet"
name "i82558a", bus PCI, desc "Intel i82558A Ethernet"
name "i82558b", bus PCI, desc "Intel i82558B Ethernet"
name "i82559a", bus PCI, desc "Intel i82559A Ethernet"
name "i82559b", bus PCI, desc "Intel i82559B Ethernet"
name "i82559c", bus PCI, desc "Intel i82559C Ethernet"
name "i82559er", bus PCI, desc "Intel i82559ER Ethernet"
name "i82562", bus PCI, desc "Intel i82562 Ethernet"
name "i82801", bus PCI, desc "Intel i82801 Ethernet"
name "igb", bus PCI, desc "Intel 82576 Gigabit Ethernet Controller"
name "ne2k_pci", bus PCI
name "pcnet", bus PCI
name "rocker", bus PCI, desc "Rocker Switch"
name "rtl8139", bus PCI, secure
name "tulip", bus PCI
name "usb-net", bus usb-bus
name "virtio-net-device", bus virtio-bus, secure
name "virtio-net-pci", bus PCI, alias "virtio-net", secure
name "virtio-net-pci-non-transitional", bus PCI, secure
name "virtio-net-pci-transitional", bus PCI, secure
name "vmxnet3", bus PCI, desc "VMWare Paravirtualized Ethernet v3"

Input devices:
name "ccid-card-emulated", bus ccid-bus, desc "emulated smartcard", secure
name "ccid-card-passthru", bus ccid-bus, desc "passthrough smartcard", secure
name "ipoctal232", bus IndustryPack, desc "GE IP-Octal 232 8-channel RS-232 IndustryPack"
name "pci-serial", bus PCI, secure
name "pci-serial-2x", bus PCI
name "pci-serial-4x", bus PCI
name "tpci200", bus PCI, desc "TEWS TPCI200 IndustryPack carrier"
name "usb-braille", bus usb-bus
name "usb-ccid", bus usb-bus, desc "CCID Rev 1.1 smartcard reader", secure
name "usb-kbd", bus usb-bus, secure
name "usb-mouse", bus usb-bus, secure
name "usb-serial", bus usb-bus
name "usb-tablet", bus usb-bus, secure
name "usb-wacom-tablet", bus usb-bus, desc "QEMU PenPartner Tablet"
name "virtconsole", bus virtio-serial-bus, secure
name "virtio-keyboard-device", bus virtio-bus, secure
name "virtio-keyboard-pci", bus PCI, alias "virtio-keyboard", secure
name "virtio-mouse-device", bus virtio-bus, secure
name "virtio-mouse-pci", bus PCI, alias "virtio-mouse", secure
name "virtio-multitouch-device", bus virtio-bus, secure
name "virtio-multitouch-pci", bus PCI, secure
name "virtio-serial-device", bus virtio-bus, secure
name "virtio-serial-pci", bus PCI, alias "virtio-serial", secure
name "virtio-serial-pci-non-transitional", bus PCI, secure
name "virtio-serial-pci-transitional", bus PCI, secure
name "virtio-tablet-device", bus virtio-bus, secure
name "virtio-tablet-pci", bus PCI, alias "virtio-tablet", secure
name "virtserialport", bus virtio-serial-bus, secure

Display devices:
name "ati-vga", bus PCI
name "bochs-display", bus PCI, secure
name "cirrus-vga", bus PCI, desc "Cirrus CLGD 54xx VGA"
name "ramfb", bus System, desc "ram framebuffer standalone device", secure
name "secondary-vga", bus PCI, secure
name "VGA", bus PCI, secure
name "virtio-gpu-device", bus virtio-bus, secure
name "virtio-gpu-gl-device", bus virtio-bus
name "virtio-gpu-gl-pci", bus PCI, alias "virtio-gpu-gl"
name "virtio-gpu-pci", bus PCI, alias "virtio-gpu", secure
name "virtio-vga", bus PCI, secure
name "virtio-vga-gl", bus PCI

Sound devices:
name "AC97", bus PCI, alias "ac97", desc "Intel 82801AA AC97 Audio"
name "ES1370", bus PCI, alias "es1370", desc "ENSONIQ AudioPCI ES1370"
name "hda-duplex", bus HDA, desc "HDA Audio Codec, duplex (line-out, line-in)", secure
name "hda-micro", bus HDA, desc "HDA Audio Codec, duplex (speaker, microphone)", secure
name "hda-output", bus HDA, desc "HDA Audio Codec, output-only (line-out)", secure
name "ich9-intel-hda", bus PCI, desc "Intel HD Audio Controller (ich9)", secure
name "intel-hda", bus PCI, desc "Intel HD Audio Controller (ich6)", secure
name "usb-audio", bus usb-bus
name "virtio-sound-device", bus virtio-bus, secure
name "virtio-sound-pci", bus PCI, alias "virtio-sound", desc "Virtio Sound", secure

Misc devices:
name "acpi-erst", bus PCI, desc "ACPI Error Record Serialization Table (ERST) device", secure
name "ctucan_pci", bus PCI, desc "CTU CAN PCI"
name "ds1338", bus i2c-bus, desc "DS1338 I2C RTC with 56-byte NV RAM"
name "edu", bus PCI
name "guest-loader", desc "Guest Loader"
name "i2c-ddc", bus i2c-bus
name "i2c-echo", bus i2c-bus
name "iommu-testdev", bus PCI, desc "A test device for IOMMU"
name "kvaser_pci", bus PCI, desc "Kvaser PCICANx"
name "lm75b", bus i2c-bus
name "loader", desc "Generic Loader"
name "mioe3680_pci", bus PCI, desc "Mioe3680 PCICANx"
name "pci-testdev", bus PCI, desc "PCI Test Device"
name "pcm3680_pci", bus PCI, desc "Pcm3680i PCICANx"
name "pvpanic-pci", bus PCI, secure
name "riscv-iommu-pci", bus PCI, desc "RISCV-IOMMU DMA Remapping device"
name "tmp105", bus i2c-bus
name "tmp175", bus i2c-bus
name "tmp75", bus i2c-bus
name "tpm-tis-device", bus System, secure
name "uefi-vars-sysbus", bus System, secure
name "uefi-vars-x64", bus System, secure
name "usb-redir", bus usb-bus, secure
name "virtio-balloon-device", bus virtio-bus, secure
name "virtio-balloon-pci", bus PCI, alias "virtio-balloon", secure
name "virtio-balloon-pci-non-transitional", bus PCI, secure
name "virtio-balloon-pci-transitional", bus PCI, secure
name "virtio-crypto-device", bus virtio-bus
name "virtio-crypto-pci", bus PCI
name "virtio-iommu-device", bus virtio-bus, secure
name "virtio-iommu-pci", bus PCI, alias "virtio-iommu", secure
name "virtio-rng-device", bus virtio-bus, secure
name "virtio-rng-pci", bus PCI, alias "virtio-rng", secure
name "virtio-rng-pci-non-transitional", bus PCI, secure
name "virtio-rng-pci-transitional", bus PCI, secure
name "virtio-rtc-device", bus virtio-bus, secure
name "virtio-rtc-pci", bus PCI, secure
name "vmcoreinfo", secure

Watchdog devices:
name "i6300esb", bus PCI, desc "Intel 6300ESB", secure

Uncategorized devices:
name "riscv.k230.soc"
name "ufs-lu", bus ufs-bus, desc "Virtual UFS logical unit"
```
Total items listed: 327

## 4. Storage Image Formats (`-drive format=help`)

```text
Supported formats: blkdebug blklogwrites blkreplay blkverify bochs cloop compress copy-before-write copy-on-read dmg file ftp ftps host_device http https iscsi iser luks nbd nfs null-aio null-co parallels preallocate qcow qcow2 qed quorum raw replication snapshot-access ssh throttle vdi vhdx vmdk vpc vvfat
Supported formats (read-only): blkdebug blklogwrites blkreplay blkverify bochs cloop compress copy-before-write copy-on-read dmg file ftp ftps host_device http https iscsi iser luks nbd nfs null-aio null-co parallels preallocate qcow qcow2 qed quorum raw replication snapshot-access ssh throttle vdi vhdx vmdk vpc vvfat
```
Total items listed: 2

## 5. Network Backends (`-netdev help`)

```text
Available netdev backend types:
socket
stream
dgram
hubport
tap
user
```
Total items listed: 7

## 6. Character Device Backends (`-chardev help`)

```text
Available chardev backend types: 
  ringbuf
  spicevmc
  mux
  pipe
  qemu-vdagent
  hub
  null
  msmouse
  console
  socket
  spiceport
  vc
  dbus
  memory
  udp
  file
  serial
  wctablet
  testdev
  stdio
```
Total items listed: 21

## 7. Display Backends (`-display help`)

```text
Available display backend types:
none
egl-headless
curses
spice-app
dbus

Some display backends support suboptions, which can be set with
   -display backend,option=value,option=value...
For a short list of the suboptions for each display, see the top-level -help output; more detail is in the documentation.
```
Total items listed: 9

## 8. Audio Drivers (`-audiodev help`)

```text
Available audio drivers:
none
dbus
dsound
jack
spice
wav
```
Total items listed: 7

## 9. Accelerators (`-accel help`)

```text
Accelerators supported in QEMU binary:
tcg
```
Total items listed: 2

## 10. User Objects (`-object help`)

```text
List of user creatable objects:
  acpi-generic-initiator
  acpi-generic-port
  authz-list
  authz-list-file
  authz-simple
  can-bus
  colo-compare
  cryptodev-backend
  cryptodev-backend-builtin
  dbus-display
  dbus-vmstate
  filter-buffer
  filter-dump
  filter-mirror
  filter-redirector
  filter-replay
  filter-rewriter
  input-barrier
  iothread
  main-loop
  memory-backend-ram
  monitor-hmp
  monitor-qmp
  qtest
  rng-builtin
  rng-egd
  secret
  throttle-group
  tls-cipher-suites
  tls-creds-anon
  tls-creds-psk
  tls-creds-x509
```
Total items listed: 33

## AQEMU Wizard Rules for this Architecture

1. **Machine Whitelist:** Only select machines that match strings in Section 1.
2. **Bus Attachment Matching:** Devices in Section 3 specify their required bus (e.g. `bus PCI`, `bus ISA`, `bus virtio-bus`). Do not place PCI devices on ISA-only machines like `isapc`.
3. **Network Backend Validation:** Use Section 5 backends (e.g. `user`, `tap`, `socket`).
4. **Storage Drivers:** Only attach block drivers matching Section 4 formats.
