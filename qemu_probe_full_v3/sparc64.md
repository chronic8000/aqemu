# QEMU Complete Architecture capability map: `sparc64`

- **Architecture Target:** `sparc64`
- **Binary Executable:** `C:\Users\chron\CURSOR-PROJECTS\AQEMU\aqemu\build_woa\qemu-system-sparc64.exe`
- **Probed At:** 2027-01-01T16:30:00.282525
- **Fallback Machine Used for Context:** `none`

> **INSTRUCTIONS FOR CURSOR AI:** This document contains the verified whitelist of supported flags, boards, CPUs, devices, storage drivers, audio backends, and display renderers for `qemu-system-{arch}`. Use this data as the absolute ground truth to construct and validate VM configuration parameters.

## 1. Supported Machines (`-machine help`)

```text
Supported machines are:
niagara              Sun4v platform, Niagara
none                 empty machine
sun4u                Sun4u platform (default)
sun4v                Sun4v platform
```
Total items listed: 5

## 2. Supported CPUs (`-cpu help`)

```text
Available CPU types:
 Fujitsu-Sparc64      (IU 0004000200000000 FPU 00000000 MMU 00000000 NWINS 4) 
 Fujitsu-Sparc64-III  (IU 0004000300000000 FPU 00000000 MMU 00000000 NWINS 5) 
 Fujitsu-Sparc64-IV   (IU 0004000400000000 FPU 00000000 MMU 00000000 NWINS 8) 
 Fujitsu-Sparc64-V    (IU 0004000551000000 FPU 00000000 MMU 00000000 NWINS 8) 
 TI-UltraSparc-I      (IU 0017001040000000 FPU 00000000 MMU 00000000 NWINS 8) 
 TI-UltraSparc-II     (IU 0017001120000000 FPU 00000000 MMU 00000000 NWINS 8) 
 TI-UltraSparc-IIi    (IU 0017001291000000 FPU 00000000 MMU 00000000 NWINS 8) 
 TI-UltraSparc-IIe    (IU 0017001314000000 FPU 00000000 MMU 00000000 NWINS 8) 
 Sun-UltraSparc-III   (IU 003e001434000000 FPU 00000000 MMU 00000000 NWINS 8) 
 Sun-UltraSparc-III-Cu (IU 003e001541000000 FPU 00000000 MMU 00000001 NWINS 8) 
 Sun-UltraSparc-IIIi  (IU 003e001634000000 FPU 00000000 MMU 00000000 NWINS 8) 
 Sun-UltraSparc-IV    (IU 003e001831000000 FPU 00000000 MMU 00000002 NWINS 8) 
 Sun-UltraSparc-IV-plus (IU 003e001922000000 FPU 00000000 MMU 00000000 NWINS 8) +cmt 
 Sun-UltraSparc-IIIi-plus (IU 003e002200000000 FPU 00000000 MMU 00000001 NWINS 8) 
 Sun-UltraSparc-T1    (IU 003e002302000000 FPU 00000000 MMU 00000003 NWINS 8) +hypv +cmt +gl 
 Sun-UltraSparc-T2    (IU 003e002402000000 FPU 00000000 MMU 00000003 NWINS 8) +hypv +cmt +gl 
 NEC-UltraSparc-I     (IU 0022001040000000 FPU 00000000 MMU 00000000 NWINS 8) 
Default CPU feature flags (use '-' to remove): vis1 vis2 
Available CPU feature flags (use '+' to add): float128 hypv cmt gl fmaf vis3 ima vis4 crypto 
Numerical features (use '=' to set): iu_version fpu_version mmu_version nwindows
```
Total items listed: 21

## 3. Supported Devices & Busses (`-device help`)

```text
Controller/Bridge/Hub devices:
name "pbm-bridge", bus PCI
name "pci-bridge", bus PCI, desc "Standard PCI Bridge", secure
name "pci-bridge-seat", bus PCI, desc "Standard PCI Bridge (multiseat)", secure
name "usb-host", bus usb-bus, secure
name "usb-hub", bus usb-bus, secure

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
name "am53c974", bus PCI, desc "AMD Am53c974 PCscsi-PCI SCSI adapter"
name "cmd646-ide", bus PCI
name "dc390", bus PCI, desc "Tekram DC-390 SCSI adapter"
name "emmc", bus sd-bus, desc "eMMC"
name "floppy", bus floppy-bus, desc "virtual floppy drive"
name "ich9-ahci", bus PCI, alias "ahci", secure
name "ide-cd", bus IDE, desc "virtual IDE CD-ROM", secure
name "ide-cf", bus IDE, desc "virtual CompactFlash card"
name "ide-hd", bus IDE, desc "virtual IDE disk", secure
name "isa-fdc", bus ISA, desc "virtual floppy controller"
name "lsi53c810", bus PCI
name "lsi53c895a", bus PCI, alias "lsi"
name "megasas", bus PCI, desc "LSI MegaRAID SAS 1078"
name "megasas-gen2", bus PCI, desc "LSI MegaRAID SAS 2108"
name "mptsas1068", bus PCI, desc "LSI SAS 1068"
name "nvme", bus PCI, desc "Non-Volatile Memory Express"
name "nvme-ns", bus nvme-bus, desc "Virtual NVMe namespace"
name "nvme-subsys", desc "Virtual NVMe subsystem"
name "pvscsi", bus PCI
name "scsi-cd", bus SCSI, desc "virtual SCSI CD-ROM", secure
name "scsi-hd", bus SCSI, desc "virtual SCSI disk", secure
name "sd-card", bus sd-bus
name "sd-card-spi", bus sd-bus, desc "SD SPI"
name "sdhci-pci", bus PCI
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

Network devices:
name "e1000", bus PCI, alias "e1000-82540em", desc "Intel Gigabit Ethernet", secure
name "e1000-82544gc", bus PCI, desc "Intel Gigabit Ethernet", secure
name "e1000-82545em", bus PCI, desc "Intel Gigabit Ethernet", secure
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
name "ne2k_isa", bus ISA
name "ne2k_pci", bus PCI
name "pcnet", bus PCI
name "rtl8139", bus PCI, secure
name "sunhme", bus PCI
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
name "i8042", bus ISA
name "ipoctal232", bus IndustryPack, desc "GE IP-Octal 232 8-channel RS-232 IndustryPack"
name "isa-parallel", bus ISA
name "isa-serial", bus ISA, secure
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
name "secondary-vga", bus PCI, secure
name "VGA", bus PCI, secure
name "virtio-gpu-device", bus virtio-bus, secure
name "virtio-gpu-gl-device", bus virtio-bus
name "virtio-gpu-gl-pci", bus PCI, alias "virtio-gpu-gl"
name "virtio-gpu-pci", bus PCI, alias "virtio-gpu", secure

Sound devices:
name "AC97", bus PCI, alias "ac97", desc "Intel 82801AA AC97 Audio"
name "adlib", bus ISA, desc "Yamaha YM3812 (OPL2)"
name "cs4231a", bus ISA, desc "Crystal Semiconductor CS4231A"
name "ES1370", bus PCI, alias "es1370", desc "ENSONIQ AudioPCI ES1370"
name "gus", bus ISA, desc "Gravis Ultrasound GF1"
name "hda-duplex", bus HDA, desc "HDA Audio Codec, duplex (line-out, line-in)", secure
name "hda-micro", bus HDA, desc "HDA Audio Codec, duplex (speaker, microphone)", secure
name "hda-output", bus HDA, desc "HDA Audio Codec, output-only (line-out)", secure
name "ich9-intel-hda", bus PCI, desc "Intel HD Audio Controller (ich9)", secure
name "intel-hda", bus PCI, desc "Intel HD Audio Controller (ich6)", secure
name "sb16", bus ISA, desc "Creative Sound Blaster 16"
name "usb-audio", bus usb-bus
name "virtio-sound-device", bus virtio-bus, secure
name "virtio-sound-pci", bus PCI, alias "virtio-sound", desc "Virtio Sound", secure

Misc devices:
name "ctucan_pci", bus PCI, desc "CTU CAN PCI"
name "i2c-ddc", bus i2c-bus
name "i2c-echo", bus i2c-bus
name "iommu-testdev", bus PCI, desc "A test device for IOMMU"
name "kvaser_pci", bus PCI, desc "Kvaser PCICANx"
name "loader", desc "Generic Loader"
name "mioe3680_pci", bus PCI, desc "Mioe3680 PCICANx"
name "pc-testdev", bus ISA
name "pci-testdev", bus PCI, desc "PCI Test Device"
name "pcm3680_pci", bus PCI, desc "Pcm3680i PCICANx"
name "pvpanic-pci", bus PCI, secure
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

Watchdog devices:
name "i6300esb", bus PCI, desc "Intel 6300ESB", secure
name "ib700", bus ISA, desc "iBASE 700", secure

Uncategorized devices:
name "ebus", bus PCI
name "isa-m48t59", bus ISA
name "ufs-lu", bus ufs-bus, desc "Virtual UFS logical unit"
```
Total items listed: 180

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
  console
  msmouse
  null
  dbus
  memory
  spiceport
  file
  spicevmc
  socket
  serial
  ringbuf
  pipe
  hub
  testdev
  udp
  mux
  wctablet
  qemu-vdagent
  vc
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
Total items listed: 31

## AQEMU Wizard Rules for this Architecture

1. **Machine Whitelist:** Only select machines that match strings in Section 1.
2. **Bus Attachment Matching:** Devices in Section 3 specify their required bus (e.g. `bus PCI`, `bus ISA`, `bus virtio-bus`). Do not place PCI devices on ISA-only machines like `isapc`.
3. **Network Backend Validation:** Use Section 5 backends (e.g. `user`, `tap`, `socket`).
4. **Storage Drivers:** Only attach block drivers matching Section 4 formats.
