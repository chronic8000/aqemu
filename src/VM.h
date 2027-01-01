/****************************************************************************
**
** Copyright (C) 2008-2010 Andrey Rijov <ANDron142@yandex.ru>
** Copyright (C) 2016 Tobias Gläßer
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

#ifndef VM_H
#define VM_H

#include <QDateTime>
#include <QProcess>
#include <QTcpSocket>
#include <QFile>
#include <QMap>

#include "VM_Devices.h"
#include "Error_Log_Window.h"
#include "Create_Template_Window.h"
#include "QDom.h"

class AQEMU_Service;
class Emulator_Control_Window;
class VM_Session_Widget;
class Snapshots_Window;

// Vitrual Machine
class Virtual_Machine: public QObject
{
    friend class AQEMU_Service;
    friend class VM_Session_Widget;
    friend class Snapshots_Window;

	Q_OBJECT

    // the following methods are private to give
    // AQEMU_Service exclusive access
    private:
        bool Start();
        void Pause(); // qemu command stop
        void Stop();  // qemu command quit
        void Shutdown();  // qemu command system_powerdown
        void Reset();
        void Save_VM_State(); // Save default snapshot
        void Save_VM_State( const QString &tag, bool quit );
        void Load_VM_State( const QString &tag );

	public:
		/** True if the last Start() returned false because the user cancelled a prompt. */
		bool Take_Start_Cancelled_By_User();

		/** Kill stray qemu-system (Windows + WSL) still holding this VM's disks. */
		void Kill_Orphan_QEMU_Using_Disks();
		/** Kill this VM's QEMU immediately, including a WSL guest that outlived wsl.exe. */
		void Destroy_QEMU();

		// Constructors...
		Virtual_Machine();
		Virtual_Machine( const QString &name );
		Virtual_Machine( const Virtual_Machine &vm );
		~Virtual_Machine();
		void Shared_Constructor();
		
		// oprators
		bool operator==( const Virtual_Machine &v1 ) const;
		bool operator!=( const Virtual_Machine &v1 ) const;
		Virtual_Machine &operator=( const Virtual_Machine &vm );
		
		// Create, Read, Save VM XML Files
		const QString &Get_VM_XML_File_Path() const;
		void Set_VM_XML_File_Path( const QString &path );
		bool Create_VM_File( const QString &file_name, bool template_mode );
		
		bool Create_Template( const QString &vm_path, const QString &template_name,
							  Create_Template_Window::Template_Options opts );
		
		bool Load_VM( const QString &file_name );
		bool Save_VM();
		bool Save_VM( const QString &file_name );

        QString GenerateHTMLInfoText( int info_mode = 0 );
		
		QStringList Build_QEMU_Args(); // build all args for QEMU
		QStringList Build_QEMU_Args_For_Tab_Info();
		QStringList Build_QEMU_Args_For_Script();
		
        QStringList Build_Native_Device_Args( VM_Native_Storage_Device device, bool Build_QEMU_Args_for_Script_Mode, int boot_override = -1 );
		QStringList Build_Shared_Folder_Args( VM_Shared_Folder folder, int id, bool Build_QEMU_Args_for_Script_Mode );

		bool Start_Snapshot( const QString &tag );
		void Delete_Snapshot( const QString &tag );
		
		const QString &Get_UID() const;
		void Set_UID( const QString &uid );
		
		// Emu_Ctl
		void Show_Emu_Ctl_Win();
		void Hide_Emu_Ctl_Win();
		void Update_Removable_Devices_List();
		const QString &Get_Removable_Devices_List() const;
        void Show_Monitor_Window();
		
		// Error Log Window
		void Show_Error_Log_Window();
		
		// QEMU Log
		void Show_QEMU_Error( const QString &err_str );
		void Hide_QEMU_Error_Log();
		
		// Plase wait win
		void Show_VM_Load_Window();
		void Hide_VM_Load_Window();
		
		void Show_VM_Save_Window();
		void Hide_VM_Save_Window();
		
		// Screenshot
		bool Take_Screenshot( const QString &file_name, int width=-1, int height=-1 );
		
		VM::Machine_Accelerator Get_Machine_Accelerator() const;
		void Set_Machine_Accelerator( VM::Machine_Accelerator accel );
		
		const Emulator &Get_Emulator() const;
		void Set_Emulator( const Emulator &emul );
		
		void Update_Current_Emulator_Devices();
		const Available_Devices *Get_Current_Emulator_Devices() const;
		
		QString Get_Current_Emulator_Binary_Path( const QString &names ) const;
		
        QString Get_State_Text() const;
        QString Get_QEMU_Stderr_History() const { return QEMU_Stderr_History; }
		VM::VM_State Get_State() const;
		void Set_State( VM::VM_State s, bool real_poewer_off = false );
		
		const QString &Get_Icon_Path() const;
		void Set_Icon_Path( const QString &file_name );
		
		const QString &Get_Screenshot_Path() const;
		void Set_Screenshot_Path( const QString &file_name );
		
		const QString &Get_Machine_Name() const;
		void Set_Machine_Name( const QString &name );
		
		const QString &Get_Computer_Type() const;
		void Set_Computer_Type( const QString &type );
		
		const QString &Get_Machine_Type() const;
		void Set_Machine_Type( const QString &type );
		
		const QString &Get_CPU_Type() const;
		void Set_CPU_Type( const QString &type );
		
		VM::SMP_Options Get_SMP() const;
		void Set_SMP( const VM::SMP_Options &smp );
		
		int Get_SMP_CPU_Count() const;
		void Set_SMP_CPU_Count( int count );
		
		const QString &Get_Keyboard_Layout() const;
		void Set_Keyboard_Layout( const QString &kl );
		
		const QList<VM::Boot_Order> &Get_Boot_Order_List() const;
		void Set_Boot_Order_List( QList<VM::Boot_Order> &list );

		/** Filtered BIOS boot letters for current media (e.g. "adc"). Empty if nothing bootable. */
		QString Get_X86_Boot_Order_Letters() const;
		
		bool Get_Show_Boot_Menu() const;
		void Set_Show_Boot_Menu( bool use );

		/** SeaBIOS splash. Default on. The app-wide setting can still hide it. */
		bool Get_Show_Boot_Logo() const;
		void Set_Show_Boot_Logo( bool use );

		/** Seconds the firmware boot menu stays open. 0 keeps the short default. */
		int Get_Boot_Menu_Seconds() const;
		void Set_Boot_Menu_Seconds( int seconds );

		/** Persist: every Power On opens firmware setup (UEFI) or boot menu (SeaBIOS). */
		bool Get_Always_Boot_To_Firmware_Setup() const;
		void Set_Always_Boot_To_Firmware_Setup( bool use );

		/** One-shot: next Start opens firmware setup; cleared after that Start. Does not change boot order. */
		bool Get_Boot_To_Firmware_Setup_Once() const;
		void Set_Boot_To_Firmware_Setup_Once( bool use );

		/** True when Always or Once is set for the upcoming Start. */
		bool Wants_Boot_To_Firmware_Setup() const;
		
		const QString &Get_Video_Card() const;
		void Set_Video_Card( const QString &card );

		/**
		 * Heuristic from Machine_Name: Win9x through XP/2003 (text-mode setup
		 * guests). Used to prefer VNC over SPICE in the embedded session.
		 */
		bool Is_Legacy_Windows_Text_Mode_Guest() const;

		/** Win2000 / XP / Server 2000 / 2003 — std VGA, 1 CPU, vapic=off. */
		bool Is_Windows_XP_Family() const;

		/**
		 * True when we should open QEMU's own SDL/GTK window instead of
		 * embedded VNC/SPICE (VGA text mode is unreliable over RFB/SPICE).
		 */
		bool Prefer_Native_VGA_Window() const;

		/**
		 * Apply proven XP-family defaults in-memory (std VGA, 1×pentium3,
		 * FDD boot check off, ACPI off, apic.vapic=off). Safe to call every start.
		 */
		void Ensure_Windows_XP_Family_Defaults();

		/**
		 * OS/2 / eComStation / ArcaOS: IDE disk, ACPI off, TCG, pentium3.
		 * VirtIO disks cause LVM.DLL Error 9 during Warp install.
		 */
		void Ensure_OS2_Family_Defaults();

		/**
		 * ReactOS: match reactos.org/wiki/QEMU — IDE, std VGA, AC97, e1000,
		 * usb-tablet, 1GB RAM. VirtIO disks are invisible to setup.
		 */
		void Ensure_ReactOS_Defaults();

		/** VirtIO-GPU EDID size: "native", "auto", or "WxH" (e.g. "1280x720"). */
		const QString &Get_Display_Resolution() const;
		void Set_Display_Resolution( const QString &res );

		/** Pointer device: ps2 | usb-tablet | usb-mouse | usb-wacom-tablet |
		 *  virtio-tablet-pci | virtio-mouse-pci | vmmouse */
		const QString &Get_Mouse_Type() const;
		void Set_Mouse_Type( const QString &type );

		/** USB controller for usb-* pointers: auto | uhci | xhci | none */
		const QString &Get_Mouse_USB_Controller() const;
		void Set_Mouse_USB_Controller( const QString &ctrl );

		/** usb-tablet/usb-mouse usb_version property: 0=default, 1, or 2 */
		int Get_Mouse_USB_Version() const;
		void Set_Mouse_USB_Version( int ver );

		/** SPICE agent-mouse: default | on | off */
		const QString &Get_SPICE_Agent_Mouse() const;
		void Set_SPICE_Agent_Mouse( const QString &mode );
		
		VM::Sound_Cards Get_Audio_Cards() const;
		void Set_Audio_Cards( VM::Sound_Cards card );
		
		int Get_Memory_Size() const;
		void Set_Memory_Size( int megs );
		
		bool Get_Remove_RAM_Size_Limitation() const;
		void Set_Remove_RAM_Size_Limitation( bool on );
		
		bool Use_Fullscreen_Mode() const;
		void Use_Fullscreen_Mode( bool use );
		
		bool Use_Win2K_Hack() const;
		void Use_Win2K_Hack( bool use );
		
		bool Use_Local_Time() const;
		void Use_Local_Time( bool use );
		
		bool Use_Check_FDD_Boot_Sector() const;
		void Use_Check_FDD_Boot_Sector( bool use );
		
		bool Use_ACPI() const;
		void Use_ACPI( bool use );
		
		bool Use_Snapshot_Mode() const;
		void Use_Snapshot_Mode( bool use );
		
		bool Use_Start_CPU() const;
		void Use_Start_CPU( bool start );
		
		bool Use_No_Reboot() const;
		void Use_No_Reboot( bool use );
		
		bool Use_No_Shutdown() const;
		void Use_No_Shutdown( bool use );
		
		const VM_Storage_Device &Get_FD0() const;
		void Set_FD0( const VM_Storage_Device &floppy );
		
		const VM_Storage_Device &Get_FD1() const;
		void Set_FD1( const VM_Storage_Device &floppy );
		
		const VM_Storage_Device &Get_CD_ROM() const;
		void Set_CD_ROM( const VM_Storage_Device &cdrom );
		
		const VM_HDD &Get_HDA() const;
		void Set_HDA( const VM_HDD &hdd );
		
		const VM_HDD &Get_HDB() const;
		void Set_HDB( const VM_HDD &hdd );
		
		const VM_HDD &Get_HDC() const;
		void Set_HDC( const VM_HDD &hdd );
		
		const VM_HDD &Get_HDD() const;
		void Set_HDD( const VM_HDD &hdd );
		
		const QList<VM_Snapshot> &Get_Snapshots() const;
		void Set_Snapshots( const QList<VM_Snapshot> &list );
		
		void Add_Snapshot( const QString &tag, const QString &name, const QString &desc );
		void Add_Snapshot( const VM_Snapshot &snapshot );
		
		void Set_Snapshot( int index, const VM_Snapshot &s );
		
        const QList<VM_Native_Storage_Device> &Get_Storage_Devices_List() const;
        void Set_Storage_Devices_List( const QList<VM_Native_Storage_Device> &list );
		 		
        const VM_Native_Storage_Device &Get_Storage_Device( int index ) const;
        void Set_Storage_Device( int index, const VM_Native_Storage_Device &device );
		
		const QList<VM_Shared_Folder> &Get_Shared_Folders_List() const;
		void Set_Shared_Folders_List( const QList<VM_Shared_Folder> &list );

		bool Get_Use_Network() const;
		void Set_Use_Network( bool use );
		
        bool Use_Native_Network() const;
        void Use_Native_Network( bool use );
		
		bool Get_Use_Redirections() const;
		void Set_Use_Redirections( bool r );
		
		const QString &Get_TFTP_Prefix() const;
		void Set_TFTP_Prefix( const QString &p );
		
		const QString &Get_SMB_Directory() const;
		void Set_SMB_Directory( const QString &dir );
		
		const QList<VM_Net_Card> &Get_Network_Cards() const;
		void Set_Network_Cards( const QList<VM_Net_Card> &cards );
		
		const QList<VM_Net_Card_Native> &Get_Network_Cards_Nativ() const;
		void Set_Network_Cards_Nativ( const QList<VM_Net_Card_Native> &cards );
		
		const VM_Net_Card &Get_Network_Card( int index ) const;
		void Set_VM_Network_Card( int index, const VM_Net_Card &nc );
		
		bool Add_Network_Card( const VM_Net_Card &nc );
		bool Delete_Network_Card( int ix );
		
		void Clear_Network_Cards_List();
		
		int Get_Network_Cards_Count() const;
		
		const VM_Redirection &Get_Network_Redirection( int index ) const;
		void Set_Network_Redirection( int index, const VM_Redirection &r );
		
		void Add_Network_Redirection( const VM_Redirection &r );
		bool Delete_Network_Redirection( int ix );
		
		int Get_Network_Redirections_Count() const;
		
		const QList<VM_Port> &Get_Serial_Ports() const;
		void Set_Serial_Ports( const QList<VM_Port> &list );
		
		const QList<VM_Port> &Get_Parallel_Ports() const;
		void Set_Parallel_Ports( const QList<VM_Port> &list );
		
		void Add_USB_Port( const VM_USB &u );
		bool Delete_USB_Port( int index );
		
		const QList<VM_USB> &Get_USB_Ports() const;
		void Set_USB_Ports( const QList<VM_USB> &list );
		
		bool Use_USB_Hub() const;
		void Use_USB_Hub( bool use );
		QString Get_Primary_USB_Bus() const;
		
		bool Get_Use_Linux_Boot() const;
		void Set_Use_Linux_Boot( bool use );
		
		const QString &Get_bzImage_Path() const;
		void Set_bzImage_Path( const QString &path );
		
		const QString &Get_Initrd_Path() const;
		void Set_Initrd_Path( const QString &path );

		const QString &Get_DeviceTree_Path() const;
		void Set_DeviceTree_Path( const QString &path );

		const QString &Get_App_Kernel_Path() const;
		void Set_App_Kernel_Path( const QString &path );
		
		const QString &Get_Kernel_ComLine() const;
		void Set_Kernel_ComLine( const QString &cl );
		
		const QString &Get_Additional_Args() const;
		void Set_Additional_Args( const QString &aa );
		
		bool Get_Only_User_Args() const;
		void Set_Only_User_Args( bool use );
		
		bool Get_Use_User_Emulator_Binary() const;
		void Set_Use_User_Emulator_Binary( bool use );
		
		bool Get_Use_ROM_File() const;
		void Set_Use_ROM_File( bool use );
		
		const QString &Get_ROM_File() const;
		void Set_ROM_File( const QString &path );
		
		bool Use_MTDBlock_File() const;
		void Use_MTDBlock_File( bool use );
		
		const QString &Get_MTDBlock_File() const;
		void Set_MTDBlock_File( const QString &file );
		
		bool Use_SecureDigital_File() const;
		void Use_SecureDigital_File( bool use );
		
		const QString &Get_SecureDigital_File() const;
		void Set_SecureDigital_File( const QString &file );
		
		bool Use_PFlash_File() const;
		void Use_PFlash_File( bool use );
		
		const QString &Get_PFlash_File() const;
		void Set_PFlash_File( const QString &file );
		
		bool Use_UEFI() const;
		void Use_UEFI( bool use );
		
		const QString &Get_UEFI_CODE_File() const;
		void Set_UEFI_CODE_File( const QString &file );
		
		const QString &Get_UEFI_VARS_File() const;
		void Set_UEFI_VARS_File( const QString &file );
		
		bool Use_VirtIO_RNG() const;
		void Use_VirtIO_RNG( bool use );
		
		bool Use_VirtIO_Balloon() const;
		void Use_VirtIO_Balloon( bool use );
		
		bool Use_VirtIO_Keyboard() const;
		void Use_VirtIO_Keyboard( bool use );

		VM::Win11_Lifecycle_Mode Get_Win11_Lifecycle_Mode() const;
		void Set_Win11_Lifecycle_Mode( VM::Win11_Lifecycle_Mode mode );

		/** Win95/98 and earlier: force pure TCG (no WHPX/KVM) + safe CPU. */
		bool Use_Force_TCG() const;
		void Use_Force_TCG( bool use );

		/** Pass through host Xbox / USB game controllers via usb-host. */
		bool Use_Pass_Through_Gamepads() const;
		void Use_Pass_Through_Gamepads( bool use );

		/** Empty = all detected pads; otherwise VID:PID keys (lowercase, e.g. 045e:028e). */
		const QStringList &Get_Gamepad_Filter_IDs() const;
		void Set_Gamepad_Filter_IDs( const QStringList &ids );

		/** Emulate a USB HID gamepad from the host (QEMU usb-gamepad) when available. */
		bool Use_Emulate_USB_Gamepad() const;
		void Use_Emulate_USB_Gamepad( bool use );

		/** Don't create default devices (-nodefaults). */
		bool Use_No_Defaults() const;
		void Use_No_Defaults( bool use );

		/** Guest RTC clock source: host | vm | rt (empty = host). */
		const QString &Get_RTC_Clock() const;
		void Set_RTC_Clock( const QString &clock );


		/** QEMU -display backend: empty=policy, sdl|gtk|none|curses|nographic */
		const QString &Get_Display_Backend() const;
		void Set_Display_Backend( const QString &backend );

		/** Emit -object iothread and attach to virtio block devices. */
		bool Use_IOThread() const;
		void Use_IOThread( bool use );

		/** -mem-path / optional -mem-prealloc (hugepages / pinned RAM). */
		const QString &Get_Mem_Path() const;
		void Set_Mem_Path( const QString &path );
		bool Use_Mem_Prealloc() const;
		void Use_Mem_Prealloc( bool use );

		/** Guest UUID (-uuid). Empty = omit. */
		const QString &Get_UUID() const;
		void Set_UUID( const QString &uuid );

		/** Legacy BIOS image (-bios). Empty = SeaBIOS/default. */
		const QString &Get_BIOS_File() const;
		void Set_BIOS_File( const QString &path );

		/** Extra -machine properties (e.g. gic-version=host,highmem=on). */
		const QString &Get_Machine_Extra_Props() const;
		void Set_Machine_Extra_Props( const QString &props );

		/** Prefer modern -netdev + -device over legacy -net for native cards. */
		bool Use_Modern_Netdev() const;
		void Use_Modern_Netdev( bool use );


		/** -numa node topology (simple equal-RAM split across N nodes). */
		bool Use_NUMA() const;
		void Use_NUMA( bool use );
		int Get_NUMA_Nodes() const;
		void Set_NUMA_Nodes( int nodes );

		/** Watchdog device model (empty = off). e.g. i6300esb, ib700 */
		const QString &Get_Watchdog_Model() const;
		void Set_Watchdog_Model( const QString &model );
		const QString &Get_Watchdog_Action() const;
		void Set_Watchdog_Action( const QString &action );

		/** TPM: none | emulator | passthrough */
		const QString &Get_TPM_Type() const;
		void Set_TPM_Type( const QString &type );
		const QString &Get_TPM_Path() const;
		void Set_TPM_Path( const QString &path );

		/** -object secret,id=… for encrypted disks / TLS material */
		bool Use_Secret_Object() const;
		void Use_Secret_Object( bool use );
		const QString &Get_Secret_ID() const;
		void Set_Secret_ID( const QString &id );
		const QString &Get_Secret_Data() const;
		void Set_Secret_Data( const QString &data );
		const QString &Get_Secret_File() const;
		void Set_Secret_File( const QString &path );

		/** -incoming URI for migration listen (e.g. tcp:0:4444) */
		const QString &Get_Incoming_URI() const;
		void Set_Incoming_URI( const QString &uri );

		/** Prefer -chardev + -serial chardev:id over legacy -serial backends */
		bool Use_Modern_Chardev() const;
		void Use_Modern_Chardev( bool use );

		/** Prefer -blockdev + -device for native virtio/nvme disks */
		bool Use_Blockdev() const;
		void Use_Blockdev( bool use );

		/** Extra -blockdev lines (one argument per line, no -blockdev flag). */
		const QString &Get_Blockdev_Extra_Lines() const;
		void Set_Blockdev_Extra_Lines( const QString &lines );


		/** -smbios type=0 / type=1 / file= (empty fields omitted). */
		bool Use_SMBIOS_Type0() const;
		void Use_SMBIOS_Type0( bool use );
		const QString &Get_SMBIOS_Vendor() const;
		void Set_SMBIOS_Vendor( const QString &v );
		const QString &Get_SMBIOS_Version() const;
		void Set_SMBIOS_Version( const QString &v );
		const QString &Get_SMBIOS_Date() const;
		void Set_SMBIOS_Date( const QString &v );
		bool Use_SMBIOS_Type1() const;
		void Use_SMBIOS_Type1( bool use );
		const QString &Get_SMBIOS_Manufacturer() const;
		void Set_SMBIOS_Manufacturer( const QString &v );
		const QString &Get_SMBIOS_Product() const;
		void Set_SMBIOS_Product( const QString &v );
		const QString &Get_SMBIOS_Type1_Version() const;
		void Set_SMBIOS_Type1_Version( const QString &v );
		const QString &Get_SMBIOS_Serial() const;
		void Set_SMBIOS_Serial( const QString &v );
		const QString &Get_SMBIOS_File() const;
		void Set_SMBIOS_File( const QString &path );

		/** Extra -fw_cfg lines (one per line: name=X,file=Y or name=X,string=Z). */
		const QString &Get_FW_CFG_Lines() const;
		void Set_FW_CFG_Lines( const QString &lines );

		/** Per-VM -audiodev backend (empty = use Advanced Settings global). */
		const QString &Get_Audiodev_Backend() const;
		void Set_Audiodev_Backend( const QString &backend );
		/** Optional timer-period=N microseconds for -audiodev (0 = omit). */
		int Get_Audiodev_Timer_Period() const;
		void Set_Audiodev_Timer_Period( int us );
		bool Get_Audio_Use_Host_Defaults() const;
		void Set_Audio_Use_Host_Defaults( bool use );
		const QString &Get_HDA_Codec() const;
		void Set_HDA_Codec( const QString &codec );
		const QString &Get_Audio_Options() const;
		void Set_Audio_Options( const QString &options );
		const QString &Get_Lab_Options() const;
		void Set_Lab_Options( const QString &options );
		int Get_VirtIO_Sound_Jacks() const;
		void Set_VirtIO_Sound_Jacks( int n );
		int Get_VirtIO_Sound_Streams() const;
		void Set_VirtIO_Sound_Streams( int n );
		int Get_VirtIO_Sound_Chmaps() const;
		void Set_VirtIO_Sound_Chmaps( int n );

		/** Prefer -object memory-backend-ram + -numa node,memdev=… */
		bool Use_NUMA_Memdev() const;
		void Use_NUMA_Memdev( bool use );

		/** -icount (empty = off). e.g. auto or shift=7 */
		const QString &Get_ICount() const;
		void Set_ICount( const QString &icount );

		/** -sandbox (empty = off). e.g. on */
		const QString &Get_Sandbox() const;
		void Set_Sandbox( const QString &sandbox );




		/**
		 * Guest display chrome: "auto" (legacy → QEMU SDL/GTK window; else embed),
		 * "embedded" (AQEMU SPICE/VNC session), "native" (always QEMU SDL/GTK).
		 */
		const QString &Get_Display_Window_Mode() const;
		void Set_Display_Window_Mode( const QString &mode );

		/** Experimental Intel macOS (OpenCore + Apple SMC + q35). */
		bool Use_Intel_MacOS_Profile() const;
		void Use_Intel_MacOS_Profile( bool use );

		bool Use_Apple_SMC() const;
		void Use_Apple_SMC( bool use );

		const QString &Get_Apple_SMC_OSK() const;
		void Set_Apple_SMC_OSK( const QString &osk );

		const QString &Get_OpenCore_Boot_Path() const;
		void Set_OpenCore_Boot_Path( const QString &path );

		const QString &Get_Mac_Recovery_Image_Path() const;
		void Set_Mac_Recovery_Image_Path( const QString &path );

		/** Launch this VM via wsl.exe + Linux QEMU (KVM) on Windows. */
		bool Use_Launch_Via_WSL() const;
		void Use_Launch_Via_WSL( bool use );
		/** Path this start actually took. The saved WSL preference stays unchanged. */
		bool Use_WSL_Runtime() const;
		void Clear_WSL_Runtime();

		/** AMD GPU VFIO passthrough for Intel macOS Metal (native Linux only). */
		bool Use_GPU_Passthrough() const;
		void Use_GPU_Passthrough( bool use );
		const QString &Get_GPU_PCI_Address() const;
		void Set_GPU_PCI_Address( const QString &bdf );
		const QString &Get_GPU_Audio_PCI_Address() const;
		void Set_GPU_Audio_PCI_Address( const QString &bdf );
		const QString &Get_GPU_ROM_File() const;
		void Set_GPU_ROM_File( const QString &path );
		bool Use_GPU_Passthrough_Multifunction() const;
		void Use_GPU_Passthrough_Multifunction( bool use );

		/** ChefKiss Inferno Apple SoC (iOS) profile — multi-NS NVMe + SEP + USB remote. */
		bool Use_Apple_SoC_Profile() const;
		void Use_Apple_SoC_Profile( bool use );
		const QString &Get_Apple_Trustcache_Path() const;
		void Set_Apple_Trustcache_Path( const QString &path );
		const QString &Get_Apple_Ticket_Path() const;
		void Set_Apple_Ticket_Path( const QString &path );
		const QString &Get_Apple_SEP_FW_Path() const;
		void Set_Apple_SEP_FW_Path( const QString &path );
		const QString &Get_Apple_SEP_ROM_Path() const;
		void Set_Apple_SEP_ROM_Path( const QString &path );
		const QString &Get_Apple_SecureROM_Path() const;
		void Set_Apple_SecureROM_Path( const QString &path );
		const QString &Get_Apple_IPSW_Path() const;
		void Set_Apple_IPSW_Path( const QString &path );
		/** Restore ramdisk (-initrd). Empty = normal OS boot after restore. */
		const QString &Get_Apple_Initrd_Path() const;
		void Set_Apple_Initrd_Path( const QString &path );
		/** Inferno NAND (`root`) size in GiB. Used only when creating/recreating root. */
		int Get_Apple_Nand_Size_GiB() const;
		void Set_Apple_Nand_Size_GiB( int gib );
		bool Use_Apple_KASLR_Off() const;
		void Use_Apple_KASLR_Off( bool use );
		const QString &Get_Apple_USB_Conn_Type() const;
		void Set_Apple_USB_Conn_Type( const QString &type );
		const QString &Get_Apple_USB_Conn_Addr() const;
		void Set_Apple_USB_Conn_Addr( const QString &addr );
		int Get_Apple_USB_Conn_Port() const;
		void Set_Apple_USB_Conn_Port( int port );
		/** Optional override for a named Inferno image (root, firmware, …). */
		QString Get_Apple_SoC_Image_Path( const QString &name ) const;
		void Set_Apple_SoC_Image_Path( const QString &name, const QString &path );
		const QMap<QString, QString> &Get_Apple_SoC_Image_Paths() const { return Apple_SoC_Image_Paths; }
		
		bool Use_KVM() const;
		void Use_KVM( bool use );
		
		bool Use_KVM_IRQChip() const;
		void Use_KVM_IRQChip( bool use );
		
		bool Use_No_KVM_Pit() const;
		void Use_No_KVM_Pit( bool use );
		
		bool Use_KVM_No_Pit_Reinjection() const;
		void Use_KVM_No_Pit_Reinjection( bool use );
		
		bool Use_KVM_Nesting() const;
		void Use_KVM_Nesting( bool use );
		
		bool Use_KVM_Shadow_Memory() const;
		void Use_KVM_Shadow_Memory( bool use );
		
		int Get_KVM_Shadow_Memory_Size() const;
		void Set_KVM_Shadow_Memory_Size( int size );
		
		const VM_Init_Graphic_Mode &Get_Init_Graphic_Mode() const;
		void Set_Init_Graphic_Mode( const VM_Init_Graphic_Mode &mode );
		
		bool Use_No_Frame() const;
		void Use_No_Frame( bool use );
		
		bool Use_Alt_Grab() const;
		void Use_Alt_Grab( bool use );
		
		bool Use_No_Quit() const;
		void Use_No_Quit( bool use );
		
		bool Use_Portrait() const;
		void Use_Portrait( bool use );
		
		bool Use_Show_Cursor() const;
		void Use_Show_Cursor( bool use );
		
		bool Use_Curses() const;
		void Use_Curses( bool use );
		
		bool Use_RTC_TD_Hack() const;
		void Use_RTC_TD_Hack( bool use );
		
		bool Use_Start_Date() const;
		void Use_Start_Date( bool use );
		
		const QDateTime &Get_Start_Date() const;
		void Set_Start_Date( const QDateTime &dt );
		
		const VM_SPICE &Get_SPICE() const;
		void Set_SPICE( const VM_SPICE &spice );
		
		bool Use_VNC() const;
		void Use_VNC( bool use );
		
		bool Get_VNC_Socket_Mode() const;
		void Set_VNC_Socket_Mode( bool use );
		
		const QString &Get_VNC_Unix_Socket_Path() const;
		void Set_VNC_Unix_Socket_Path( const QString &path );
		
		int Get_VNC_Display_Number() const;
		void Set_VNC_Display_Number( int num );
		
		bool Use_VNC_Password() const;
		void Use_VNC_Password( bool use );
		
		void Set_VNC_Password( const QString &pas );
		
		bool Use_VNC_TLS() const;
		void Use_VNC_TLS( bool use );
		
		bool Use_VNC_x509() const;
		void Use_VNC_x509( bool use );
		
		const QString &Get_VNC_x509_Folder_Path() const;
		void Set_VNC_x509_Folder_Path( const QString &path );
		
		bool Use_VNC_x509verify() const;
		void Use_VNC_x509verify( bool use );
		
		const QString &Get_VNC_x509verify_Folder_Path() const;
		void Set_VNC_x509verify_Folder_Path( const QString &path );
		
		int Get_Embedded_Display_Port() const;
		void Set_Embedded_Display_Port( int port );

		int Get_Embedded_Spice_Port() const { return Embedded_Spice_Port; }
		int Get_Embedded_VNC_Port() const { return Embedded_VNC_Port; }
		int Get_QMP_Port() const { return QMP_Port; }
		const QString &Get_Guest_Agent_Socket() const { return Guest_Agent_Socket; }
		const QString &Get_Guest_Files_Socket() const { return Guest_Files_Socket; }
		/** TCP port for guest serial console (0 = none / not allocated this run). */
		int Get_Serial_Console_Port() const { return Serial_Console_Port; }
		class QMP_Client *Get_QMP() const { return QMP; }
		
		// Window for control qemu/kvm
		Emulator_Control_Window *Emu_Ctl;
		
	signals:
		void State_Changed( Virtual_Machine *vm, VM::VM_State s );
		
		void Ready_StdIn( const QString &text );
		void Ready_StdOut( const QString &text );
		void Ready_StdErr( const QString &text );
		
		void QEMU_Start();
		void Loading_Complete();
		void QEMU_End();
		
		void Clean_Console( const QString &text );
		
		void Ready_Removable_Devices_List();
		
	private slots:
		void Parse_StdErr();
		void Parse_StdOut();
		
		void Send_Emulator_Command( const QString &text );

		void QEMU_Started();
		void QEMU_Finished( int exitCode, QProcess::ExitStatus exitStatus );
		void Connect_Embedded_QMP();
		void Unblock_Windows_Guest_Pipes();
		void Firmware_Setup_Send_Esc();
		void Force_Kill_QEMU();
		void Force_Kill_QEMU_Hard();
		
		void Resume_Finished( const QString &neturned_text );
		void Suspend_Finished( const QString &neturned_text );
		void Started_Booting( const QString &text );
		
		// for Emulator_Control_Window
		void Execute_Emu_Ctl_Command( const QString &com );
		
        VM_Native_Storage_Device Load_VM_Native_Storage_Device( const TXML2QDOM::QDomElement &Second_Element ) const;
		VM_Shared_Folder Load_VM_Shared_Folder( const TXML2QDOM::QDomElement &Second_Element ) const;
        void Save_VM_Native_Storage_Device( TXML2QDOM::QDomDocument &New_Dom_Document, TXML2QDOM::QDomElement &Dom_Element,
                                           const VM_Native_Storage_Device &device ) const;
		
		void Save_VM_Shared_Folder( TXML2QDOM::QDomDocument &New_Dom_Document, TXML2QDOM::QDomElement &Dom_Element,
										   const VM_Shared_Folder &device ) const;
	private:
		/** Append QEMU console output to *_inferno/qemu-boot.log (Apple SoC only). */
		void Append_Apple_SoC_QEMU_Log( const QString &chunk );
		void Begin_Apple_SoC_QEMU_Log();
		void End_Apple_SoC_QEMU_Log( int exitCode, QProcess::ExitStatus exitStatus );
        bool Start_impl();

		QProcess *QEMU_Process;
		qint64 QEMU_Kill_Target_Pid;

		QTcpSocket *Monitor_Socket; // Used for "-monitor tcp" connection type
		bool Use_Monitor_TCP; // This value set in VM start time and no changes after
		QString Monitor_Hostname;
		unsigned int Monitor_Port;

		VM::VM_State State; // Saved, Running, etc...
		VM::VM_State Old_State;
		QString VM_XML_File_Path; // for load and save
		QString Start_Snapshot_Tag;
		bool Start_Cancelled_By_User;
		bool Load_Mode;
		bool Dont_Reinit;
		bool Build_QEMU_Args_for_Tab_Info;
		bool Build_QEMU_Args_for_Script_Mode;
		
		QString UID;
		
		VM::Machine_Accelerator Machine_Accelerator;
		Emulator Current_Emulator;
		Available_Devices Current_Emulator_Devices;
		
		QString Snapshot_Name_String;
		QString Last_Output;
		QString QEMU_Stderr_History;
		QString QEMU_Stdout_History;
		QStringList Output_Parts;
		
		QString Icon_Path; // OS Logo Icon
		QString Screenshot_Path; // Screenshot in save mode
		
		QString Computer_Type; // PC, MAC, ARM...
		QString Machine_Name; // this machine name
		QString Machine_Type; // All QEMU Mach Types
		QString CPU_Type; // x86, ppc, sparc...
		VM::SMP_Options SMP; // All SMP Settings
		QString Keyboard_Layout; // language en, ru, jp...
		QList<VM::Boot_Order> Boot_Order_List; // New boot order
		bool Show_Boot_Menu; // Enable interactive boot menu
		bool Show_Boot_Logo; // SeaBIOS AQEMU picture; default on
		int Boot_Menu_Seconds; // 0 = short default, 1-60 seconds
		bool Always_Boot_To_Firmware_Setup; // Persist: open firmware UI every boot
		bool Boot_To_Firmware_Setup_Once; // Runtime one-shot; not saved
		bool Firmware_Setup_Need_Esc_Fallback; // After Start: send ESC if VARS patch failed
		int Firmware_Setup_Esc_Remaining;
        QString Video_Card; // std vga, cirus logic
		QString Display_Resolution; // virtio-gpu EDID: native|auto|WxH
		QString Mouse_Type; // ps2|usb-tablet|usb-mouse|...
		QString Mouse_USB_Controller; // auto|uhci|xhci|none
		int Mouse_USB_Version; // 0=default, 1, 2
		QString SPICE_Agent_Mouse; // default|on|off
		VM::Sound_Cards Audio_Card; // sb16, es1370
		bool Remove_RAM_Size_Limitation; // true - limitation off
		int Memory_Size; // RAM Size
		
		// General Tab Options
		bool Fullscreen;
		bool Win2K_Hack;
		bool Local_Time;
		bool Check_FDD_Boot_Sector;
		bool ACPI;
		bool Snapshot_Mode;
		bool Start_CPU;
		bool No_Reboot;
		bool No_Shutdown;
		
		// storage devices
		VM_Storage_Device FD0; // floppy 0
		VM_Storage_Device FD1; // floppy 1
		VM_Storage_Device CD_ROM; // cdrom device ide2
		VM_HDD HDA; // ide0
		VM_HDD HDB; // ide1
		VM_HDD HDC; // ide2 if cdrom is enabled, hdc be disabled
		VM_HDD HDD; // ide3
		QList<VM_Snapshot> Snapshots; // VM State Snapshots
        QList<VM_Native_Storage_Device> Storage_Devices; // For QEMU 0.8.2 Device Style
        int native_device_count; // to keep track of the number of native devices when building
                                 // the argument list
	int ahci_unit_count; // unit index on shared aqemu_ahci controller
	bool ahci_controller_added;

        // shared folders
        QList<VM_Shared_Folder> Shared_Folders;
		
		// Network
		bool Use_Network;
        bool Native_Network;
		bool Use_Redirections; // 1 or more net cards be avirable
		
		QList<VM_Net_Card> Network_Cards; // Network Cards. Max 8
		QList<VM_Net_Card_Native> Network_Cards_Nativ; // Nativ QEMU Network Cards. Max 8
		QList<VM_Redirection> Network_Redirections; // List Redirections
		
		QString TFTP_Prefix; // Buildin TFTP Server
		QString SMB_Directory; // SAMBA most be Installed on host!
		
		// Ports
		QList<VM_Port> Serial_Ports;
		QList<VM_Port> Parallel_Ports;
		QList<VM_USB> USB_Ports;
		bool USB_Hub;
		
		// Other page
		bool Linux_Boot;
		QString bzImage_Path;
		QString Initrd_Path;
		QString DeviceTree_Path;
		QString App_Kernel_Path;
		QString Kernel_ComLine;
		
		QString Additional_Args; // user arguments
		bool Only_User_Args;
		bool Use_User_Emulator_Binary;
		
		bool Use_ROM_File;
		QString ROM_File; // ROM File for EtherBoot
		
		// QEMU 0.9.1 Options
		bool MTDBlock;
		QString MTDBlock_File;
		
		bool SecureDigital;
		QString SecureDigital_File;
		
		bool PFlash;
		QString PFlash_File;
		
		bool UEFI;
		QString UEFI_CODE_File;
		QString UEFI_VARS_File;
		
		bool VirtIO_RNG;
		bool VirtIO_Balloon;
		bool VirtIO_Keyboard;

		VM::Win11_Lifecycle_Mode Win11_Lifecycle_Mode;
		bool Force_TCG;
		bool Pass_Through_Gamepads;
		QStringList Gamepad_Filter_IDs;
		bool Emulate_USB_Gamepad;
		bool No_Defaults;
		QString RTC_Clock; // host | vm | rt
		QString Display_Backend; // empty | sdl | gtk | none | curses | nographic
		bool Use_IOThread_Flag;
		QString Mem_Path;
		bool Mem_Prealloc;
		QString UUID;
		QString BIOS_File;
		QString Machine_Extra_Props;
		bool Modern_Netdev;
		bool Use_NUMA_Flag;
		int NUMA_Nodes;
		QString Watchdog_Model;
		QString Watchdog_Action;
		QString TPM_Type;
		QString TPM_Path;
		bool Use_Secret_Object_Flag;
		QString Secret_ID;
		QString Secret_Data;
		QString Secret_File;
		QString Incoming_URI;
		bool Modern_Chardev;
		bool Use_Blockdev_Flag;
		QString Blockdev_Extra_Lines;
		bool Use_SMBIOS_Type0_Flag;
		QString SMBIOS_Vendor;
		QString SMBIOS_Version;
		QString SMBIOS_Date;
		bool Use_SMBIOS_Type1_Flag;
		QString SMBIOS_Manufacturer;
		QString SMBIOS_Product;
		QString SMBIOS_Type1_Version;
		QString SMBIOS_Serial;
		QString SMBIOS_File;
		QString FW_CFG_Lines;
		QString Audiodev_Backend;
		int Audiodev_Timer_Period;
		bool Audio_Use_Host_Defaults;
		QString HDA_Codec;
		QString Audio_Options;
		QString Lab_Options;
		int VirtIO_Sound_Jacks;
		int VirtIO_Sound_Streams;
		int VirtIO_Sound_Chmaps;
		bool Use_NUMA_Memdev_Flag;
		QString ICount;
		QString Sandbox;
		QString Display_Window_Mode; // auto | embedded | native

		bool Intel_MacOS_Profile;
		bool Use_Apple_SMC_Flag;
		QString Apple_SMC_OSK;
		QString OpenCore_Boot_Path;
		QString Mac_Recovery_Image_Path;
		bool Launch_Via_WSL;
		bool WSL_Runtime;
		bool WSL_Runtime_Active;

		bool GPU_Passthrough;
		QString GPU_PCI_Address;
		QString GPU_Audio_PCI_Address;
		QString GPU_ROM_File;
		bool GPU_Passthrough_Multifunction;

		bool Apple_SoC_Profile;
		QString Apple_Trustcache_Path;
		QString Apple_Ticket_Path;
		QString Apple_SEP_FW_Path;
		QString Apple_SEP_ROM_Path;
		QString Apple_SecureROM_Path;
		QString Apple_IPSW_Path;
		QString Apple_Initrd_Path;
		int Apple_Nand_Size_GiB;
		bool Apple_KASLR_Off;
		QString Apple_USB_Conn_Type;
		QString Apple_USB_Conn_Addr;
		int Apple_USB_Conn_Port;
		QMap<QString, QString> Apple_SoC_Image_Paths;

		bool Enable_KVM;
		bool KVM_IRQChip;
		bool No_KVM_Pit;
		bool KVM_No_Pit_Reinjection;
		bool KVM_Nesting;
		bool KVM_Shadow_Memory;
		int KVM_Shadow_Memory_Size;
		
		VM_Init_Graphic_Mode Init_Graphic_Mode;
		
		bool No_Frame;
		bool Alt_Grab;
		bool No_Quit;
		bool Portrait;
		bool Show_Cursor;
		bool Curses;
		bool RTC_TD_Hack;
		
		// DateTime
		bool Start_Date;
		QDateTime Start_DateTime;
		
		// SPICE
		VM_SPICE SPICE;
		
		// VNC
		bool VNC;
		bool VNC_Socket_Mode;
		QString VNC_Unix_Socket_Path;
		int VNC_Display_Number;
		bool VNC_Password;
		bool VNC_TLS;
		bool VNC_x509;
		QString VNC_x509_Folder_Path;
		bool VNC_x509verify;
		QString VNC_x509verify_Folder_Path;
		
		// VNC Port for Embedded Display
		int Embedded_Display_Port;

		// Embedded session (SPICE / VNC / QMP)
		int Embedded_Spice_Port;
		int Embedded_VNC_Port;
		int QMP_Port;
		int Serial_Console_Port;
		QString Guest_Agent_Socket;
		QString Guest_Files_Socket;
		int QMP_Connect_Attempts;
		int Guest_Pipe_Unblock_Attempts;
		class QMP_Client *QMP;
		
		// Additional Windows
		QWidget *Load_VM_Window;
		QWidget *Save_VM_Window;
		Error_Log_Window* QEMU_Error_Win;
		bool Quit_Before_Save;
		bool User_Requested_Power_Off; // Stop/Power Off clicked — suppress "unexpected exit" UI
		bool Update_Removable_Devices_Mode;
		QString Removable_Devices_List;
		QFile *Apple_SoC_Log_File; // kept open for the whole Inferno run (avoid per-chunk open/flush stall)
		
		// For Create Templates
		QString Template_Name;
		Create_Template_Window::Template_Options Template_Opts;
		
		QSettings Settings;
};

#endif
