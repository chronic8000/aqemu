# QEMU Complete Architecture capability map: `aarch64`

- **Architecture Target:** `aarch64`
- **Binary Executable:** `C:/Users/chron/CURSOR-PROJECTS/AQEMU/aqemu/build_woa/qemu-system-aarch64.exe`
- **Probed At:** 2027-01-01T18:21:37.695679
- **Fallback Machine Used for Context:** `virt`

> **INSTRUCTIONS FOR CURSOR AI:** This document contains the verified whitelist of supported flags, boards, CPUs, devices, storage drivers, audio backends, and display renderers for `qemu-system-{arch}`. Use this data as the absolute ground truth to construct and validate VM configuration parameters.

## 1. Supported Machines (`-machine help`)

```text
Supported machines are:
xlnx-versal-virt     AMD Versal Virtual development board (alias of amd-versal-virt)
amd-versal-virt      AMD Versal Virtual development board
amd-versal2-virt     AMD Versal Gen 2 Virtual development board
anacapa-bmc          Facebook Anacapa BMC (Cortex-A7)
ast1030-evb          Aspeed AST1030 MiniBMC (Cortex-M4)
ast1040-evb          Aspeed AST1040 BIC EVB (Cortex-M4F)
ast1060-evb          Aspeed AST1060 Platform Root of Trust (Cortex-M4)
ast1080-evb          Aspeed AST1080 Platform Root of Trust (Cortex-M4)
ast2500-evb          Aspeed AST2500 EVB (ARM1176)
ast2600-evb          Aspeed AST2600 EVB (Cortex-A7)
ast2700a1-evb        Aspeed AST2700 A1 EVB (Cortex-A35)
ast2700-evb          Aspeed AST2700 A2 EVB (Cortex-A35) (alias of ast2700a2-evb)
ast2700a2-evb        Aspeed AST2700 A2 EVB (Cortex-A35)
ast2700fc            ast2700 full core support
axiado-scm3003       Axiado SCM3003 EVK Board
b-l475e-iot01a       B-L475E-IOT01A Discovery Kit (Cortex-M4)
bletchley-bmc        Facebook Bletchley BMC (Cortex-A7)
bpim2u               Bananapi M2U (Cortex-A7)
canon-a1100          Canon PowerShot A1100 IS (ARM946)
catalina-bmc         Facebook Catalina BMC (Cortex-A7)
collie               Sharp SL-5500 (Collie) PDA (SA-1110)
cubieboard           cubietech cubieboard (Cortex-A8)
emcraft-sf2          SmartFusion2 SOM kit from Emcraft (M2S010)
fby35-bmc            Facebook fby35 BMC (Cortex-A7)
fuji-bmc             Facebook Fuji BMC (Cortex-A7)
g220a-bmc            Bytedance G220A BMC (ARM1176)
gb200nvl-bmc         Nvidia GB200NVL BMC (Cortex-A7)
imx25-pdk            ARM i.MX25 PDK board (ARM926)
imx8mm-evk           NXP i.MX 8MM EVK Board
imx8mp-evk           NXP i.MX 8M Plus EVK Board
integratorcp         ARM Integrator/CP (ARM926EJ-S)
kudo-bmc             Kudo BMC (Cortex-A9)
kzm                  ARM KZM Emulation Baseboard (ARM1136)
lm3s6965evb          Stellaris LM3S6965EVB (Cortex-M3)
lm3s811evb           Stellaris LM3S811EVB (Cortex-M3)
max78000fthr         MAX78000FTHR Board (Cortex-M4 / (Unimplemented) RISC-V)
mcimx6ul-evk         Freescale i.MX6UL Evaluation Kit (Cortex-A7)
mcimx7d-sabre        Freescale i.MX7 DUAL SABRE (Cortex-A7)
microbit             BBC micro:bit (Cortex-M0)
mori-bmc             Mori BMC (Cortex-A9)
mps2-an385           ARM MPS2 with AN385 FPGA image for Cortex-M3
mps2-an386           ARM MPS2 with AN386 FPGA image for Cortex-M4
mps2-an500           ARM MPS2 with AN500 FPGA image for Cortex-M7
mps2-an505           ARM MPS2 with AN505 FPGA image for Cortex-M33
mps2-an511           ARM MPS2 with AN511 DesignStart FPGA image for Cortex-M3
mps2-an521           ARM MPS2 with AN521 FPGA image for dual Cortex-M33
mps3-an524           ARM MPS3 with AN524 FPGA image for dual Cortex-M33
mps3-an536           ARM MPS3 with AN536 FPGA image for Cortex-R52
mps3-an547           ARM MPS3 with AN547 FPGA image for Cortex-M55
mps3-an555           ARM MPS3 with AN555 FPGA image for Cortex-M85
musca-a              ARM Musca-A board (dual Cortex-M33)
musca-b1             ARM Musca-B1 board (dual Cortex-M33)
netduino2            Netduino 2 Machine (Cortex-M3)
netduinoplus2        Netduino Plus 2 Machine (Cortex-M4)
none                 empty machine
npcm750-evb          Nuvoton NPCM750 Evaluation Board (Cortex-A9)
npcm845-evb          Nuvoton NPCM845 Evaluation Board (Cortex-A35)
nuri                 Samsung NURI board (Exynos4210)
olimex-stm32-h405    Olimex STM32-H405 (Cortex-M4)
orangepi-pc          Orange Pi PC (Cortex-A7)
palmetto-bmc         OpenPOWER Palmetto BMC (ARM926EJ-S)
quanta-gbs-bmc       Quanta GBS (Cortex-A9)
quanta-gsj           Quanta GSJ (Cortex-A9) (deprecated)
quanta-q71l-bmc      Quanta-Q71l BMC (ARM926EJ-S)
rainier-bmc          IBM Rainier BMC (Cortex-A7)
raspi0               Raspberry Pi Zero (revision 1.2)
raspi1ap             Raspberry Pi A+ (revision 1.1)
raspi2b              Raspberry Pi 2B (revision 1.1)
raspi3ap             Raspberry Pi 3A+ (revision 1.0)
raspi3b              Raspberry Pi 3B (revision 1.2)
raspi4b              Raspberry Pi 4B (revision 1.5)
realview-eb          ARM RealView Emulation Baseboard (ARM926EJ-S)
realview-eb-mpcore   ARM RealView Emulation Baseboard (ARM11MPCore)
realview-pb-a8       ARM RealView Platform Baseboard for Cortex-A8
realview-pbx-a9      ARM RealView Platform Baseboard Explore for Cortex-A9
romulus-bmc          OpenPOWER Romulus BMC (ARM1176)
sabrelite            Freescale i.MX6 Quad SABRE Lite Board (Cortex-A9)
sanmiguel-bmc        Facebook SanMiguel BMC (Cortex-A7)
sbsa-ref             QEMU 'SBSA Reference' ARM Virtual Machine
scobc-a1             Space Cubics SC-OBC Module A1 (Cortex-M3)
smdkc210             Samsung SMDKC210 board (Exynos4210)
stm32vldiscovery     ST STM32VLDISCOVERY (Cortex-M3)
supermicro-x11spi-bmc Supermicro X11 SPI BMC (ARM1176)
supermicrox11-bmc    Supermicro X11 BMC (ARM926EJ-S)
sx1                  Siemens SX1 (OMAP310) V2
sx1-v1               Siemens SX1 (OMAP310) V1
tiogapass-bmc        Facebook Tiogapass BMC (ARM1176)
versatileab          ARM Versatile/AB (ARM926EJ-S)
versatilepb          ARM Versatile/PB (ARM926EJ-S)
vexpress-a15         ARM Versatile Express for Cortex-A15
vexpress-a9          ARM Versatile Express for Cortex-A9
virt-10.0            QEMU 10.0 ARM Virtual Machine (secure)
virt-10.1            QEMU 10.1 ARM Virtual Machine (secure)
virt-10.2            QEMU 10.2 ARM Virtual Machine (secure)
virt-11.0            QEMU 11.0 ARM Virtual Machine (secure)
virt-11.1            QEMU 11.1 ARM Virtual Machine (secure)
virt                 QEMU 11.2 ARM Virtual Machine (alias of virt-11.2)
virt-11.2            QEMU 11.2 ARM Virtual Machine (secure)
virt-6.1             QEMU 6.1 ARM Virtual Machine (deprecated) (secure)
virt-6.2             QEMU 6.2 ARM Virtual Machine (deprecated) (secure)
virt-7.0             QEMU 7.0 ARM Virtual Machine (deprecated) (secure)
virt-7.1             QEMU 7.1 ARM Virtual Machine (deprecated) (secure)
virt-7.2             QEMU 7.2 ARM Virtual Machine (deprecated) (secure)
virt-8.0             QEMU 8.0 ARM Virtual Machine (deprecated) (secure)
virt-8.1             QEMU 8.1 ARM Virtual Machine (deprecated) (secure)
virt-8.2             QEMU 8.2 ARM Virtual Machine (deprecated) (secure)
virt-9.0             QEMU 9.0 ARM Virtual Machine (deprecated) (secure)
virt-9.1             QEMU 9.1 ARM Virtual Machine (secure)
virt-9.2             QEMU 9.2 ARM Virtual Machine (secure)
witherspoon-bmc      OpenPOWER Witherspoon BMC (ARM1176)
xilinx-zynq-a9       Xilinx Zynq 7000 Platform Baseboard for Cortex-A9
xlnx-zcu102          Xilinx ZynqMP ZCU102 board with 4xA53s and 2xR5Fs based on the value of smp
yosemitev2-bmc       Facebook YosemiteV2 BMC (ARM1176)
```
Total items listed: 114

## 2. Supported CPUs (`-cpu help`)

```text
Available CPUs:
  a64fx
  arm1026
  arm1136
  arm1136-r2
  arm1176
  arm11mpcore
  arm926
  arm946
  cortex-a15
  cortex-a35
  cortex-a53
  cortex-a55
  cortex-a57
  cortex-a7
  cortex-a710
  cortex-a72
  cortex-a76
  cortex-a78ae
  cortex-a8
  cortex-a9
  cortex-m0
  cortex-m3
  cortex-m33
  cortex-m4
  cortex-m55
  cortex-m7
  cortex-m85
  cortex-r5
  cortex-r52
  cortex-r5f
  host
  max
  max-v8
  max-v9
  neoverse-n1
  neoverse-n2
  neoverse-v1
  sa1100
  sa1110
  ti925t
```
Total items listed: 41

## 3. Supported Devices & Busses (`-device help`)

```text
Controller/Bridge/Hub devices:
name "aspeed.pcie-root-port", bus PCI, desc "ASPEED PCIe Root Port"
name "cxl-downstream", bus PCI, desc "CXL Switch Downstream Port"
name "cxl-rp", bus PCI, desc "CXL Root Port"
name "cxl-upstream", bus PCI, desc "CXL Switch Upstream Port"
name "i82801b11-bridge", bus PCI, secure
name "ioh3420", bus PCI, desc "Intel IOH device id 3420 PCIE Root Port", secure
name "pci-bridge", bus PCI, desc "Standard PCI Bridge", secure
name "pci-bridge-seat", bus PCI, desc "Standard PCI Bridge (multiseat)", secure
name "pcie-downstream-port", bus PCI, desc "PCI Express Downstream Port", secure
name "pcie-pci-bridge", bus PCI, secure
name "pcie-root-port", bus PCI, desc "PCI Express Root Port", secure
name "pcie-upstream-port", bus PCI, desc "PCI Express Upstream Port", secure
name "pxb", bus PCI, desc "PCI Expander Bridge", secure
name "pxb-cxl", bus PCI, desc "CXL Host Bridge"
name "pxb-pcie", bus PCI, desc "PCI Express Expander Bridge", secure
name "usb-host", bus usb-bus, secure
name "usb-hub", bus usb-bus, secure
name "x3130-upstream", bus PCI, desc "TI X3130 Upstream Port of PCI Express Switch", secure
name "xio3130-downstream", bus PCI, desc "TI X3130 Downstream Port of PCI Express Switch", secure

USB devices:
name "aspeed-usb-ehci", bus PCI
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
name "cxl-type3", bus PCI, desc "CXL Memory Device (Type 3)"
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
name "nvdimm", desc "DIMM memory module", secure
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
name "dm163", desc "DM163 8x3-channel constant current LED driver"
name "led", desc "LED"
name "ramfb", bus System, desc "ram framebuffer standalone device", secure
name "secondary-vga", bus PCI, secure
name "ssd0323", bus SSI
name "VGA", bus PCI, secure
name "virtio-gpu-device", bus virtio-bus, secure
name "virtio-gpu-gl-device", bus virtio-bus
name "virtio-gpu-gl-pci", bus PCI, alias "virtio-gpu-gl"
name "virtio-gpu-pci", bus PCI, alias "virtio-gpu", secure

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
name "adc128d818", bus i2c-bus
name "adm1266", bus i2c-bus, desc "Analog Devices ADM1266 Hot Swap controller"
name "adm1272", bus i2c-bus, desc "Analog Devices ADM1272 Hot Swap controller"
name "aspeed.i2c.slave", bus i2c-bus, desc "Aspeed I2C Bus Slave"
name "at24c-eeprom", bus i2c-bus
name "axp209_pmu", bus i2c-bus
name "axp221_pmu", bus i2c-bus
name "ctucan_pci", bus PCI, desc "CTU CAN PCI"
name "dpcd", bus aux-bus
name "dps310", bus i2c-bus
name "ds1338", bus i2c-bus, desc "DS1338 I2C RTC with 56-byte NV RAM"
name "edu", bus PCI
name "emc1413", bus i2c-bus
name "emc1414", bus i2c-bus
name "guest-loader", desc "Guest Loader"
name "i2c-ddc", bus i2c-bus
name "i2c-echo", bus i2c-bus
name "iommu-testdev", bus PCI, desc "A test device for IOMMU"
name "isl69259", bus i2c-bus, desc "Renesas ISL69259 Digital Multiphase Voltage Regulator"
name "isl69260", bus i2c-bus, desc "Renesas ISL69260 Digital Multiphase Voltage Regulator"
name "kvaser_pci", bus PCI, desc "Kvaser PCICANx"
name "lm75b", bus i2c-bus
name "loader", desc "Generic Loader"
name "lsm303dlhc_mag", bus i2c-bus
name "m41t80", bus i2c-bus
name "max31785", bus i2c-bus, desc "Maxim MAX31785 6-Channel Fan Controller"
name "max34451", bus i2c-bus, desc "Maxim MAX34451 16-Channel V/I monitor"
name "mioe3680_pci", bus PCI, desc "Mioe3680 PCICANx"
name "mock-i3c-target", bus i3c-bus
name "pca9535", bus i2c-bus
name "pca9536", bus i2c-bus
name "pca9545", bus i2c-bus, desc "Pca954x i2c-mux"
name "pca9546", bus i2c-bus, desc "Pca954x i2c-mux"
name "pca9548", bus i2c-bus, desc "Pca954x i2c-mux"
name "pca9552", bus i2c-bus
name "pca9554", bus i2c-bus
name "pca9555", bus i2c-bus
name "pci-testdev", bus PCI, desc "PCI Test Device"
name "pcm3680_pci", bus PCI, desc "Pcm3680i PCICANx"
name "pvpanic-pci", bus PCI, secure
name "raa228000", bus i2c-bus, desc "Renesas 228000 Digital Multiphase Voltage Regulator"
name "raa229004", bus i2c-bus, desc "Renesas 229004 Digital Multiphase Voltage Regulator"
name "rs5c372", bus i2c-bus
name "sii9022", bus i2c-bus
name "ssd0303", bus i2c-bus
name "tmp105", bus i2c-bus
name "tmp175", bus i2c-bus
name "tmp421", bus i2c-bus
name "tmp422", bus i2c-bus
name "tmp423", bus i2c-bus
name "tmp75", bus i2c-bus
name "tpm-tis-device", bus System, secure
name "tpm-tis-i2c", bus i2c-bus, secure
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
name "sbsa-gwdt", bus System, desc "SBSA-compliant generic watchdog device", secure

Uncategorized devices:
name "arm-smmuv3", bus System, secure
name "aspeed-otp"
name "aspeed.udc-gadget", bus usb-bus, desc "ASPEED UDC gadget device"
name "cfam", bus fsi.bus, desc "FSI Slave"
name "cxl-switch-mailbox-cci", bus PCI, desc "CXL Switch Mailbox CCI"
name "fsi.master", bus opb, desc "FSI Master"
name "fsi.scratchpad", bus fsi.lbus
name "fsi.slave", bus fsi.bus, desc "FSI Slave"
name "pc-dimm", desc "DIMM memory module", secure
name "ufs-lu", bus ufs-bus, desc "Virtual UFS logical unit"
```
Total items listed: 381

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
  stdio
  spicevmc
  vc
  serial
  pipe
  console
  null
  hub
  testdev
  ringbuf
  wctablet
  qemu-vdagent
  msmouse
  dbus
  socket
  udp
  file
  spiceport
  mux
  memory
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
whpx
tcg
```
Total items listed: 3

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
