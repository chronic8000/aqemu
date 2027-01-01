/****************************************************************************
**
** Copyright (C) 2008-2010 Andrey Rijov <ANDron142@yandex.ru>
** Copyright (C) 2016      Tobias Gläßer
**
** This file is part of AQEMU.
**
** This program is free software; you can redistribute it and/or modify
** it under the terms of the GNU General Public License as published by
** the Free Software Foundation; either version 2 of the License.
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
** GNU General Public License for more details.
**
** You should have received a copy of the GNU General Public License
** along with this program; if not, write to the Free Software
** Foundation, Inc., 51 Franklin Street, Fifth Floor,
** Boston, MA  02110-1301, USA.
**
****************************************************************************/

#ifndef UTILS_H
#define UTILS_H

#ifndef CURRENT_AQEMU_VERSION
#define CURRENT_AQEMU_VERSION "1.7.3.0"
#endif
#ifndef CURRENT_AQEMU_RELEASE_DATE
#define CURRENT_AQEMU_RELEASE_DATE "2026-10-18"
#endif

#include <functional>
#include <QString>
#include <QByteArray>
#include <QList>
#include <QStringList>

#include "VM_Devices.h"

class QSettings;

class Disable_User_Graphic_Warning
{
    public:
        Disable_User_Graphic_Warning();
        ~Disable_User_Graphic_Warning();
};

void AQDebug( const QString &sender, const QString &mes );
void AQWarning( const QString &sender, const QString &mes );
void AQError( const QString &sender, const QString &mes );

/** Concise startup breadcrumb (stdout + run log when configured). */
void AQEMU_Startup_Log( const char *stage );
void AQEMU_Startup_Log( const QByteArray &stage );
void AQEMU_Startup_Log( const QString &stage );

void AQGraphic_Warning( const QString &caption, const QString &mes );
void AQGraphic_Warning( const QString &sender, const QString &caption, const QString &mes, bool fatal = false );
void AQGraphic_Error( const QString &sender, const QString &caption, const QString &mes, bool fatal = false );

void AQUse_Log( bool use );
void AQUse_Debug_Output( bool use, bool d, bool w, bool e );
void AQLog_Path( const QString &path );
void AQSave_To_Log( const QString &mes_type, const QString &sender, const QString &mes );

/**
 * Writable per-user data root (trailing separator).
 * Windows: %LOCALAPPDATA%\aqemu\AQEMU\ (Store-safe; never next to the exe).
 * Other OS: QStandardPaths::AppLocalDataLocation.
 * Creates the directory if needed.
 */
QString AQEMU_User_Data_Dir();

/** Default VM folder: <User_Data>/VMs/ (trailing separator). Creates it. */
QString AQEMU_Default_VM_Directory();

/** Default log file: <User_Data>/aqemu.log */
QString AQEMU_Default_Log_Path();

/**
 * SeaBIOS splash bitmap. Copies the embedded picture into the user data
 * directory and returns that path. Empty if the picture cannot be written.
 */
QString AQ_Ensure_Boot_Splash_File();

/** True if path is under the install / WindowsApps tree (not writable). */
bool AQEMU_Path_Is_Install_Dir( const QString &path );

/**
 * Ensure VM_Directory and Log/Log_Path are writable user locations.
 * Relocates empty paths and any path under the install directory to AppData.
 */
void AQEMU_Ensure_Writable_User_Paths( QSettings &settings );

/** Microsoft Store / MSIX build. Developer and self-compiled builds are false. */
bool AQ_Is_Store_Build();
/** True for an MSYS2 developer tree, on any drive. */
bool AQ_Path_Is_Msys_Tree( const QString &path );
/**
 * MSYS2 roots. MSYSTEM_PREFIX and MSYS2_ROOT win. C:/msys64 is only
 * used when it exists and nothing else was set.
 */
QStringList AQ_Msys_Roots();
/** Existing MSYS2 bin directories, joined for PATH. */
QString AQ_Msys_Bin_Path();
/** Program Files directories from the environment, not a fixed drive. */
QStringList AQ_Windows_Program_Dirs();
/** "<Program Files>/qemu" directories. */
QStringList AQ_Windows_Qemu_Dirs();
/** Store builds may launch only the QEMU shipped beside aqemu.exe. */
bool AQ_Store_May_Use_QEMU_Path( const QString &path );
/**
 * Legacy names "qemu" and "qemu-system-x86" are the old i386 binary.
 * The package ships that guest as qemu-system-i386.
 */
QString AQ_Canonical_QEMU_Binary_Name( const QString &name );
/** qemu-system-* beside aqemu.exe, or empty. Store builds ignore MSYS copies. */
QString AQ_Bundled_QEMU_Binary( const QString &system_name );
/** Empty directory used as QEMU's working directory so keymap names are not picked up from the install tree. */
QString AQ_QEMU_Process_Work_Dir();

bool Create_New_HDD_Image( bool encrypted, const QString &base_image,
						   const QString &file_name, const QString &format, VM::Device_Size size, bool verbose,
						   int cluster_size = 0 );
bool Create_New_HDD_Image( const QString &file_name, VM::Device_Size size, int cluster_size = 0 );
bool Format_HDD_Image( const QString &file_name, VM::Disk_Info info );
QString Get_QEMU_IMG_Path();

/** Formats listed by `qemu-img -h` (cached per qemu-img path). Empty on failure. */
QStringList Probe_QEMU_IMG_Formats();
/** Prefer qcow2, else qcow, else first format. */
QString Preferred_QEMU_IMG_Format( const QStringList &formats );
/**
 * Qt file-dialog filter for disk/optical/floppy images based on probed formats
 * plus common hypervisor extensions (VHD/VHDX/DMG/ISO/…).
 */
QString Disk_Image_File_Filter( bool include_optical = false, bool include_floppy = false );
/** Short help text for known formats (qemu-doc §3.7.7) + probed list. */
QString QEMU_IMG_Format_Help_Text( const QStringList &formats );

/** Directory next to aqemu.exe that contains qemu-system-* (portable / bundled build). Empty if none. */
QString AQ_Get_Bundled_QEMU_Dir();
bool AQ_Has_Bundled_QEMU();

/** Standard system-installed directory that contains qemu-system-* (e.g. C:\Program Files\qemu or /usr/bin). Empty if none. */
QString AQ_Get_System_QEMU_Dir();
bool AQ_Has_System_QEMU();

/** Default QEMU directory (prefers bundled portable, falls back to system). */
QString AQ_Get_Default_QEMU_Dir();

/** Reims UEFI GOP option ROM (reims-vgpu-gop.rom) beside aqemu.exe/share or resources. */
QString AQ_Find_Reims_GOP_ROM();
/** Matching UEFI driver PE (reims-vgpu-efi.efi) for OpenCore Drivers/. */
QString AQ_Find_Reims_GOP_EFI();
/** Inject Reims GOP EFI into an OpenCore FAT boot image and enable it in config.plist. */
bool AQ_Ensure_OpenCore_Reims_GOP( const QString &fat_img );

/**
 * Replace configured emulators with one profile pointing at dir (must contain qemu-system-*).
 * Also sets QEMU-IMG_Path from that directory. Returns false if no binaries found.
 */
bool AQ_Apply_QEMU_Dir_As_Default_Emulator( const QString &dir, const QString &display_name );

/** QSettings "QEMU_Source": "bundled" | "custom" */
QString AQ_Get_QEMU_Source_Mode();
void AQ_Set_QEMU_Source_Mode( const QString &mode );

QList<QString> Get_Templates_List();

QString Get_FS_Compatible_VM_Name( const QString &name );
QString Get_Complete_VM_File_Path( const QString &vm_name );
/** A file next to this VM's .aqemu, or in the default VM folder when the VM has no path yet. */
QString AQ_File_Beside_VM( const QString &vm_xml_path, const QString &leaf );

QString Get_TR_Size_Suffix( VM::Device_Size suf );

QString Get_Last_Dir_Path( const QString &path );

/** Trim and strip a single layer of surrounding "..." or '...' from a file path. */
QString AQ_Normalize_File_Path( const QString &path );
/** A Windows path on Linux, or a Unix absolute path on Windows. */
bool AQ_Path_Is_Foreign_To_This_Host( const QString &path );
/** The file is on this computer and can be opened. */
bool AQ_Path_Usable_On_This_Host( const QString &path );

/**
 * QEMU -drive file= key for a host path. Escapes commas and uses
 * file.driver=file,file.filename=… when the path has spaces or special chars.
 */
QString AQ_Qemu_Drive_File_Key( const QString &path );

/**
 * True when this operating system can run the named QEMU host driver.
 * Linux-only names (alsa, oss, pa, pipewire, jack, sndio, coreaudio) are
 * false on Windows. SDL is false on Windows ARM. DirectSound is allowed
 * when this QEMU build lists it.
 * A Linux process, including QEMU inside WSL, is not this check.
 */
bool AQ_Audio_Host_Can_Use( const QString &driver );

/**
 * Probe this QEMU binary's -audiodev help and the host sound servers.
 * preferred is used when that binary lists it and the host can run it.
 * Otherwise the first driver in the platform order that both sides accept.
 * Windows x86_64: DirectSound, then SDL. Windows ARM64: DirectSound.
 * SDL is not in the ARM64 QEMU build.
 * Spice is used only when the same launch passes -spice.
 * Linux x86_64 and ARM64, including WSL: ALSA. Pulse or PipeWire only
 * when that session is running.
 */
QString AQ_Pick_Host_Audio_Backend( const QString &qemu_binary, const QString &preferred = QString(),
                                    bool allow_spice = true );

/** True if s looks like a real AppleSMC OSK (not network/Proxmox junk). */
bool AQ_Is_Plausible_Apple_SMC_OSK( const QString &osk );

/**
 * True if path looks like an Apple Partition Map disk image (MIST/Pyenb "*.iso"):
 * Driver Descriptor Map "ER" at LBA 0 and Partition Map "PM" at LBA 1.
 * These are NOT ISO9660 — OpenCore only lists them when attached as ide-hd.
 */
bool AQ_Is_Apple_Partition_Map_Image( const QString &path );

/** True if path has an ISO9660 primary volume descriptor (CD001 at 0x8001). */
bool AQ_Is_Iso9660_Image( const QString &path );

/**
 * Byte offset of the first Apple_HFS/Apple_HFSX partition in an APM image, or -1.
 * Used as a fallback when OpenPartitionDxe.efi is unavailable.
 */
qint64 AQ_Apple_HFS_Partition_Offset( const QString &path );

/**
 * LongQT OpenCore ISOs enable OpenPartitionDxe in config.plist but omit the .efi.
 * Builds dest_boot_img (FAT) from the ISO's BOOT.img and injects OpenPartitionDxe.efi.
 * Returns dest path on success, or empty QString on failure.
 */
QString AQ_Ensure_OpenCore_Boot_With_PartitionDxe( const QString &opencore_iso,
                                                   const QString &dest_boot_img );

/**
 * Resolve Display_Resolution setting to pixel size.
 * "native" = primary screen physical pixels (logical × devicePixelRatio).
 * "auto"/empty = false. "WxH" = parsed. Clamped to 1024x768 … 4096x2160.
 */
bool AQ_Resolve_Display_Size( const QString &mode, int *out_w, int *out_h );

/**
 * Patch UEFI/Output/Resolution (and ForceResolution) inside an OpenCore FAT image
 * (BOOT.img). Uses WSL+mtools on Windows. Returns true on success.
 */
bool AQ_Patch_OpenCore_FAT_Resolution( const QString &fat_img, const QString &resolution_wxh );

bool It_Host_Device( const QString &path );

void Check_AQEMU_Permissions();

VM::Emulator_Version String_To_Emulator_Version( const QString &str );
QString Emulator_Version_To_String( VM::Emulator_Version ver );

bool Update_Emulators_List();
const QList<Emulator> &Get_Emulators_List();
bool Remove_All_Emulators_Files();
const Emulator &Get_Default_Emulator( );
const Emulator &Get_Emulator_By_Name( const QString &name );

int Get_Random( int min, int max );

void Load_Recent_Images_List();
const QStringList &Get_CD_Recent_Images_List();
void Add_To_Recent_CD_Files( const QString &path );
const QStringList &Get_FDD_Recent_Images_List();
void Add_To_Recent_FDD_Files( const QString &path );

bool Get_Show_Error_Window();
void Set_Show_Error_Window( bool show );

class QWidget;
class QCheckBox;
class QWidget;

void Checkbox_Dependend_Set_Enabled(QList<QWidget*>& children_to_enable, QCheckBox* checkbox, bool enabled);

double calculateContrast(const QColor& col1, const QColor& col2);

/** Show a modal busy dialog (no cancel) while work() runs on the GUI thread. */
void AQ_Run_With_Busy_Dialog( QWidget *parent, const QString &message,
                              const std::function<void()> &work );

// Find UEFI firmware CODE (default aarch64 AAVMF/EDK2; pass "x86_64" for OVMF)
QString Find_UEFI_Firmware_CODE( const QString &qemu_binary_path = QString(),
                                 const QString &arch = QStringLiteral( "aarch64" ) );
// Template VARS file (read-only source to copy for a new VM)
QString Find_UEFI_Firmware_VARS_Template( const QString &qemu_binary_path = QString(),
                                          const QString &arch = QStringLiteral( "aarch64" ) );
// Secure Boot CODE. Empty when this install has no secboot image.
// x86: edk2-x86_64-secure-code.fd. ARM: AAVMF_CODE.ms.fd / AAVMF_CODE.secboot.fd.
// The plain edk2-aarch64-code.fd is not a Secure Boot image and is never returned here.
QString Find_UEFI_Secure_CODE( const QString &qemu_binary_path = QString(),
                               const QString &arch = QStringLiteral( "aarch64" ) );
// Vars template with Microsoft keys when one is installed (AAVMF_VARS.ms.fd /
// OVMF_VARS*.ms.fd). Empty if the only template has no enrolled keys.
QString Find_UEFI_Secure_VARS_Template( const QString &qemu_binary_path = QString(),
                                        const QString &arch = QStringLiteral( "aarch64" ) );
// Copy VARS template into dest_path; returns true on success
bool Prepare_UEFI_VARS_File( const QString &dest_path, const QString &qemu_binary_path = QString(),
                             const QString &arch = QStringLiteral( "aarch64" ) );
/** VARS template for this CODE image. A smaller NVRAM file is valid. Empty if none is found. */
QString AQ_UEFI_VARS_Template_For_Code( const QString &code_path, const QString &qemu_binary_path = QString(),
                                        const QString &arch = QStringLiteral( "aarch64" ) );
/** True when CODE and VARS both exist and are non-empty. */
bool AQ_UEFI_Pair_Ready( const QString &code_path, const QString &vars_path, QString *error );

/**
 * Set EFI_OS_INDICATIONS_BOOT_TO_FW_UI in a writable OVMF/AAVMF VARS image so the
 * next boot opens the firmware UI. Returns true when the bit was written.
 * Falls back to virt-fw-vars on PATH when the variable is missing from the store.
 */
bool AQ_UEFI_Request_Boot_To_FW_UI( const QString &vars_path, QString *error = nullptr );

// Windows 11 ARM helpers (BVM-style UCPD.sys removal + OOBE skip recipes)
QString Win11_OOBE_Bypass_Guest_Commands();
QString Win11_UCPD_Guest_Commands();
// Offline removal from qcow2/raw (Linux: qemu-nbd + NTFS). On Windows returns false with guidance.
bool Remove_UCPD_From_Disk_Image( const QString &disk_path, QString *result_message );

/** Normalize CPU arch strings (x86_64, aarch64, i386, …). */
QString AQ_Normalize_CPU_Architecture( const QString &raw );
/** Cached host CPU architecture (detected once via QSysInfo / uname). */
QString AQ_Get_Host_CPU_Architecture();
/** True when guest QEMU target can use host native accel (KVM/WHPX/HVF). */
bool AQ_Guest_Matches_Host_Architecture( const QString &guest_target );
/**
 * Which accelerators can run this guest on the process that will start.
 * via_wsl true means the Linux/WSL QEMU. via_wsl false on Windows means
 * the Windows QEMU. qemu-system-applesoc.exe includes TCG only.
 * KVM is the Linux or WSL row when /dev/kvm is usable.
 * whpx: Windows process, matching 64-bit family, binary accepts whpx.
 * qemu-system-i386 and qemu-system-arm stay TCG.
 * kvm: Linux, or a real WSL start, matching family, /dev/kvm usable.
 */
struct AQ_Accel_Flags
{
	bool tcg = true;
	bool whpx = false;
	bool kvm = false;
	bool xen = false;
};

AQ_Accel_Flags AQ_Accelerator_Availability( const QString &guest_qemu_name,
                                            const QString &qemu_binary,
                                            bool via_wsl );

/**
 * Accel row that can start: "whpx", "kvm", "xen", or "tcg".
 * A usable stored TCG stays TCG. An unusable stored row becomes the
 * first of whpx, kvm, tcg that this launch can run.
 */
QString AQ_Resolve_Accel_Id( const QString &stored_id,
                             const QString &guest_qemu_name,
                             const QString &qemu_binary,
                             bool via_wsl );

/**
 * Prefer the first available of WHPX, then KVM, else TCG.
 * A cross-architecture guest prefers TCG.
 */
bool AQ_Should_Prefer_Native_Accelerator( const QString &guest_target );

/**
 * Windows Hypervisor Platform is usable on this host.
 * x64: WHvGetCapability says the hypervisor is present.
 * ARM64: that check, plus WHV_CAPABILITY_FEATURES.Arm64Support
 * (Windows 11 24H2 build 26100.3915 or later).
 */
bool AQ_Host_WHPX_Usable();

/**
 * Detailed WHPX host probe for UI / health / preflight.
 * Always reflects the architecture AQEMU itself is running on
 * (x86_64 vs aarch64), never the guest arch alone.
 */
struct AQ_WHPX_Host_Status
{
	bool usable = false;
	bool dll_loaded = false;
	bool hypervisor_present = false;
	bool arm64_support = false; // meaningful only when host is aarch64
	bool host_is_aarch64 = false;
	bool host_is_x86_64 = false;
	quint32 windows_build = 0;
	quint32 windows_ubr = 0;
	QString host_arch; // normalized: x86_64 / aarch64 / …
	QString summary;   // one-line human status
	QString advice;    // what to do if not usable
};

/** Cached detailed probe. Safe to call often. Non-Windows: usable=false. */
AQ_WHPX_Host_Status AQ_Host_WHPX_Status();

/**
 * User-facing text when WHPX cannot accelerate this guest on this host.
 * Distinguishes cross-arch guests, missing Optional Feature, and ARM64
 * build/Arm64Support requirements.
 */
QString AQ_WHPX_Unavailable_Message( const QString &guest_qemu_name );

/** True when this QEMU binary lists whpx in `-accel help`. Cached. */
bool AQ_QEMU_Has_WHPX( const QString &qemu_binary );

/**
 * True when the native accelerator for this launch path can be selected.
 * Windows without WSL: WHPX. Windows with WSL, and Linux: KVM.
 */
bool AQ_Native_Accel_Selectable( const QString &guest_qemu_name, const QString &qemu_binary, bool via_wsl );

/**
 * Probe `qemu -display help` (cached). Returns backends like "sdl", "gtk".
 */
QStringList AQ_QEMU_List_Display_Backends( const QString &qemu_binary );

/**
 * True when `qemu -tpmdev help` lists the emulator backend.
 * The probe does not open an accelerator or start a guest.
 */
bool AQ_QEMU_Accepts_TPMDev( const QString &qemu_binary );

/**
 * True when this QEMU binary accepts `-spice`. Cached.
 * Headless x64 builds without SPICE reject `-spice` and never start.
 */
bool AQ_QEMU_Has_SPICE( const QString &qemu_binary );

/**
 * True when this QEMU binary accepts `-vnc`. Cached.
 * Some Windows builds omit VNC; emitting `-vnc` then aborts launch.
 */
bool AQ_QEMU_Has_VNC( const QString &qemu_binary );

/** Prefer "sdl", else "gtk", else empty (headless-only build). */
QString AQ_QEMU_Pick_Native_Display( const QString &qemu_binary );

/**
 * Prefer preferred_path if it has sdl/gtk; else common install locations
 * (e.g. Program Files\\qemu\\qemu-system-i386.exe).
 */
QString AQ_Find_QEMU_Binary_With_Native_Display( const QString &system_name,
                                                 const QString &preferred_path );

/**
 * Resolve QEMU's firmware/data directory (-L) for a given qemu-system-* binary.
 * Prefers a portable share/ folder next to the binary (bundled layout), then
 * other common relative locations. Empty if nothing usable is found.
 */
QString AQ_Get_QEMU_Data_Dir( const QString &qemu_binary_path );
/** Firmware and keymap directories for one or more -L arguments. */
QStringList AQ_Get_QEMU_Data_Dirs( const QString &qemu_binary_path );

/**
 * Host helper binaries (Python, pyimg4, img4, …).
 * If the QSettings key is a file (or a folder that contains one of exe_names)
 * and that file exists, it wins. Otherwise search files relative to aqemu,
 * then PATH.
 */
QString AQ_Resolve_Host_Tool( const QString &settings_key,
                             const QStringList &exe_names,
                             const QStringList &app_dir_relatives = QStringList() );

class QTranslator;

/** Directories that may contain AQEMU *.qm catalogs. */
QStringList AQ_Translation_Dirs();

/** Language catalog base names (French, German, Ukrainian, Chinese_*). English is the source language. */
QStringList AQ_List_Translation_Catalogs();

/** Friendly label for a catalog base name (e.g. Chinese_Simplified → 中文（简体）). */
QString AQ_Translation_Display_Name( const QString &catalog );

/** Load a catalog into translator. Returns false for English or a missing file. */
bool AQ_Load_App_Translation( QTranslator *translator, const QString &language );

/** Executable extension for current host OS (".exe" on Windows, "" on Linux/POSIX). */
QString Get_Binary_Extension();

/** True if host Linux system has writable /dev/kvm device node. */
bool Is_Native_KVM_Available();

#endif

