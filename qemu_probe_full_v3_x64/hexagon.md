# QEMU Complete Architecture capability map: `hexagon`

- **Architecture Target:** `hexagon`
- **Binary Executable:** `C:\Users\chron\CURSOR-PROJECTS\AQEMU\aqemu\build_win\qemu-system-hexagon.exe`
- **Probed At:** 2027-01-01T18:34:30.651728
- **Fallback Machine Used for Context:** `virt`

> **INSTRUCTIONS FOR CURSOR AI:** This document contains the verified whitelist of supported flags, boards, CPUs, devices, storage drivers, audio backends, and display renderers for `qemu-system-{arch}`. Use this data as the absolute ground truth to construct and validate VM configuration parameters.

## 1. Supported Machines (`-machine help`)

```text
Supported machines are:
V66G_1024            Hexagon V66G_1024 (default)
V68N_1024            Hexagon V68N_1024
V73NC_1              Hexagon V73NC_1
V79NA_1              Hexagon V79NA_1
V81DGB_1             Hexagon V81DGB_1
V81QA_1              Hexagon V81QA_1
sim                  Hexagon V85NA_1 (alias of V85NA_1)
V85NA_1              Hexagon V85NA_1
V85QA_1              Hexagon V85QA_1
none                 empty machine
qcs6490-cdsp         QCS6490 CDSP
sa8775p-cdsp         SA8775P CDSP0
sa8797p-nsp0         SA8797P NSP
sc8480xp-nsp0        SC8480XP NSP
sm8975-nsp           SM8975 NSP
virt                 Hexagon Virtual Machine
```
Total items listed: 17

## 2. Supported CPUs (`-cpu help`)

```text
Available CPUs:
  v5
  v55
  v60
  v61
  v62
  v65
  v66
  v67
  v68
  v69
  v71
  v73
  v75
  v79
  v81
  v83
  v85
```
Total items listed: 18

## 3. Supported Devices & Busses (`-device help`)

```text

Storage devices:
name "scsi-cd", bus SCSI, desc "virtual SCSI CD-ROM", secure
name "scsi-hd", bus SCSI, desc "virtual SCSI disk", secure
name "virtio-blk-device", bus virtio-bus, alias "virtio-blk", secure
name "virtio-scsi-device", bus virtio-bus, alias "virtio-scsi", secure

Network devices:
name "virtio-net-device", bus virtio-bus, alias "virtio-net", secure

Input devices:
name "virtconsole", bus virtio-serial-bus, secure
name "virtio-keyboard-device", bus virtio-bus, alias "virtio-keyboard", secure
name "virtio-mouse-device", bus virtio-bus, alias "virtio-mouse", secure
name "virtio-multitouch-device", bus virtio-bus, secure
name "virtio-serial-device", bus virtio-bus, alias "virtio-serial", secure
name "virtio-tablet-device", bus virtio-bus, alias "virtio-tablet", secure
name "virtserialport", bus virtio-serial-bus, secure

Display devices:
name "virtio-gpu-device", bus virtio-bus, alias "virtio-gpu", secure
name "virtio-gpu-gl-device", bus virtio-bus, alias "virtio-gpu-gl"

Sound devices:
name "virtio-sound-device", bus virtio-bus, alias "virtio-sound", secure

Misc devices:
name "guest-loader", desc "Guest Loader"
name "loader", desc "Generic Loader"
name "uefi-vars-sysbus", bus System, secure
name "uefi-vars-x64", bus System, secure
name "virtio-balloon-device", bus virtio-bus, alias "virtio-balloon", secure
name "virtio-crypto-device", bus virtio-bus
name "virtio-rng-device", bus virtio-bus, alias "virtio-rng", secure
name "virtio-rtc-device", bus virtio-bus, secure
```
Total items listed: 29

## 4. Storage Image Formats (`-drive format=help`)

```text
Supported formats: blkdebug blklogwrites blkreplay blkverify bochs cloop compress copy-before-write copy-on-read dmg file ftp ftps host_device http https luks nbd nfs null-aio null-co parallels preallocate qcow qcow2 qed quorum raw replication snapshot-access ssh throttle vdi vhdx vmdk vpc vvfat
Supported formats (read-only): blkdebug blklogwrites blkreplay blkverify bochs cloop compress copy-before-write copy-on-read dmg file ftp ftps host_device http https luks nbd nfs null-aio null-co parallels preallocate qcow qcow2 qed quorum raw replication snapshot-access ssh throttle vdi vhdx vmdk vpc vvfat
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
  qemu-vdagent
  file
  spicevmc
  pipe
  console
  msmouse
  testdev
  wctablet
  hub
  null
  stdio
  memory
  socket
  dbus
  spiceport
  braille
  serial
  vc
  ringbuf
  udp
  mux
```
Total items listed: 22

## 7. Display Backends (`-display help`)

```text
Available display backend types:
none
gtk
sdl
egl-headless
curses
spice-app
dbus

Some display backends support suboptions, which can be set with
   -display backend,option=value,option=value...
For a short list of the suboptions for each display, see the top-level -help output; more detail is in the documentation.
```
Total items listed: 11

## 8. Audio Drivers (`-audiodev help`)

```text
Available audio drivers:
none
dbus
dsound
jack
sdl
spice
wav
```
Total items listed: 8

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
Total items listed: 30

## AQEMU Wizard Rules for this Architecture

1. **Machine Whitelist:** Only select machines that match strings in Section 1.
2. **Bus Attachment Matching:** Devices in Section 3 specify their required bus (e.g. `bus PCI`, `bus ISA`, `bus virtio-bus`). Do not place PCI devices on ISA-only machines like `isapc`.
3. **Network Backend Validation:** Use Section 5 backends (e.g. `user`, `tap`, `socket`).
4. **Storage Drivers:** Only attach block drivers matching Section 4 formats.
