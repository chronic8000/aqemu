/****************************************************************************
**
** Copyright (C) 2008-2010 Andrey Rijov <ANDron142@yandex.ru>
** Copyright (C) 2016 Tobias Gl??er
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

#include <QList>
#include <QSet>
#include <QObject>
#include <QString>
#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDateTime>
#include <QMessageBox>
#include <QLineEdit>
#include <QApplication>
#include <QPushButton>
#include <QSettings>
#include <QUuid>
#include <QPainter>
#include <QTimer>
#include <QThread>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QScreen>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <windows.h>
#else
#include <QTest>
#endif

#include <QRect>
#include <QLabel>
#include <QHBoxLayout>
#include <QDesktopWidget>

#if defined(Q_OS_LINUX)
#include <sys/prctl.h>
#include <signal.h>
#endif

//GenerateHTMLInfo
#include <QTextEdit>
#include <QTextFrame>
#include <QTextTableCell>
#include <QPalette>
//GenerateHTMLInfo

#include <QProcess>
#include <QLocalSocket>
#include "VM.h"
#include "Guest_Agent.h"
#include "Lab_150.h"
#include "Start_Validation.h"
#include "QMP_Client.h"
#include "Utils.h"
#include "Debug_Control.h"
#include "Physical_Drive.h"
#include "Audio_Host.h"
#include "WSL_Launch.h"
#include "WSL_Wizard_Window.h"
#include "Apple_SoC_Support.h"
#include "Apple_SoC_FS_Patch_Window.h"
#include "Emulator_Control_Window.h"
#include "System_Info.h"
#include "QEMU_Probe_Catalog.h"
#include "VNC_Password_Window.h"

namespace {
class VM_Child_Process : public QProcess
{
public:
	explicit VM_Child_Process( QObject *parent = nullptr ) : QProcess( parent )
	{
#if defined(Q_OS_WIN32)
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
		const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
		const QString msysPaths = AQ_Msys_Bin_Path();
		env.insert( QStringLiteral( "PATH" ), appDir + QLatin1Char( ';' ) + msysPaths + QLatin1Char( ';' ) + curPath );
		setProcessEnvironment( env );
#endif
	}

protected:
	void setupChildProcess() override
	{
#if defined(Q_OS_LINUX)
		prctl( PR_SET_PDEATHSIG, SIGTERM );
#endif
	}
};
}

#ifdef Q_OS_WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// One job for every QEMU / wsl.exe this process starts. The handle stays open
// until AQEMU itself exits, including TerminateProcess, and Windows then kills
// every process still in the job.
static HANDLE AQ_Qemu_Lifetime_Job()
{
	static HANDLE job = nullptr;
	if( job )
		return job;
	job = CreateJobObjectW( nullptr, nullptr );
	if( ! job || job == INVALID_HANDLE_VALUE )
	{
		job = nullptr;
		return nullptr;
	}
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
	ZeroMemory( &info, sizeof( info ) );
	info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if( ! SetInformationJobObject( job, JobObjectExtendedLimitInformation, &info, sizeof( info ) ) )
	{
		CloseHandle( job );
		job = nullptr;
	}
	return job;
}

static void AQ_Bind_Qemu_Lifetime( QProcess *proc )
{
	if( ! proc || proc->state() == QProcess::NotRunning )
		return;
	HANDLE job = AQ_Qemu_Lifetime_Job();
	if( ! job )
		return;
	const DWORD pid = static_cast<DWORD>( proc->processId() );
	if( pid == 0 )
		return;
	HANDLE ph = OpenProcess( PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, pid );
	if( ! ph )
		return;
	if( ! AssignProcessToJobObject( job, ph ) )
	{
		AQWarning( "AQ_Bind_Qemu_Lifetime",
		           QStringLiteral( "Could not tie QEMU to AQEMU exit (error %1)" )
		               .arg( GetLastError() ) );
	}
	CloseHandle( ph );
}
#else
static void AQ_Bind_Qemu_Lifetime( QProcess * )
{
}
#endif

using namespace TinyXML2QDomWrapper;

// VM Class -----------------------------------------------------------------

Virtual_Machine::Virtual_Machine()
{
    // Default Machine
	Shared_Constructor();
}

Virtual_Machine::Virtual_Machine( const QString &name )
{
	Shared_Constructor();
    Machine_Name = name;
}

Virtual_Machine::Virtual_Machine( const Virtual_Machine &vm )
{
	QEMU_Process = new VM_Child_Process();
	QEMU_Kill_Target_Pid = 0;
	Monitor_Socket = new QTcpSocket( this );
	Use_Monitor_TCP = false;
	Monitor_Hostname = "localhost";
	Monitor_Port = 26000;
	State = vm.Get_State();
	Emu_Ctl = new Emulator_Control_Window();
	VM_XML_File_Path = vm.Get_VM_XML_File_Path();
	Build_QEMU_Args_for_Script_Mode = false;
	Build_QEMU_Args_for_Tab_Info = false;
	UID = vm.Get_UID();
	QEMU_Stderr_History = "";
	QEMU_Stdout_History = "";
	Embedded_Display_Port = -1;
	Embedded_Spice_Port = 0;
	Embedded_VNC_Port = 0;
	QMP_Port = 0;
	Serial_Console_Port = 0;
	Guest_Agent_Socket.clear();
	Guest_Files_Socket.clear();
	QMP = nullptr;
	QMP_Connect_Attempts = 0;
	Guest_Pipe_Unblock_Attempts = 0;
	
	// Accel
	Machine_Accelerator = vm.Get_Machine_Accelerator();
	Current_Emulator = vm.Get_Emulator();
	
	QObject::connect( Emu_Ctl, SIGNAL(Ready_Read_Command(QString)),
					  this, SLOT(Execute_Emu_Ctl_Command(QString)) );
	
	QObject::connect( QEMU_Process, SIGNAL(readyReadStandardError()),
					  this, SLOT(Parse_StdErr()) );
	
	QObject::connect( QEMU_Process, SIGNAL(readyReadStandardOutput()),
					  this, SLOT(Parse_StdOut()) );

	QObject::connect( Monitor_Socket, SIGNAL(readyRead()),
					  this, SLOT(Parse_StdOut()) );
	
	QObject::connect( QEMU_Process, SIGNAL(started()),
					  this, SLOT(QEMU_Started()) );
	
	QObject::connect( QEMU_Process, SIGNAL(finished(int,QProcess::ExitStatus)),
					  this, SLOT(QEMU_Finished(int,QProcess::ExitStatus)) );
	
	this->Icon_Path = vm.Get_Icon_Path();
	this->Screenshot_Path = vm.Get_Screenshot_Path();
	
	// General Tab
	this->Machine_Name = vm.Get_Machine_Name();
	this->Computer_Type = vm.Get_Computer_Type();
	this->Machine_Type = vm.Get_Machine_Type();
	this->CPU_Type = vm.Get_CPU_Type();
	this->SMP = vm.Get_SMP();
	this->Keyboard_Layout = vm.Get_Keyboard_Layout();
	this->Boot_Order_List = vm.Get_Boot_Order_List();
	this->Show_Boot_Menu = vm.Get_Show_Boot_Menu();
	this->Show_Boot_Logo = vm.Get_Show_Boot_Logo();
	this->Boot_Menu_Seconds = vm.Get_Boot_Menu_Seconds();
	this->Always_Boot_To_Firmware_Setup = vm.Get_Always_Boot_To_Firmware_Setup();
	this->Boot_To_Firmware_Setup_Once = false;
	this->Firmware_Setup_Need_Esc_Fallback = false;
	this->Firmware_Setup_Esc_Remaining = 0;
    this->Video_Card = vm.Get_Video_Card();
	this->Display_Resolution = vm.Get_Display_Resolution();
	this->Mouse_Type = vm.Get_Mouse_Type();
	this->Mouse_USB_Controller = vm.Get_Mouse_USB_Controller();
	this->Mouse_USB_Version = vm.Get_Mouse_USB_Version();
	this->SPICE_Agent_Mouse = vm.Get_SPICE_Agent_Mouse();
	
	this->Audio_Card = vm.Get_Audio_Cards();
	
	this->Memory_Size = vm.Get_Memory_Size();
	this->Remove_RAM_Size_Limitation = vm.Get_Remove_RAM_Size_Limitation();
	
	this->Fullscreen = vm.Use_Fullscreen_Mode();
	this->Win2K_Hack = vm.Use_Win2K_Hack();
	this->Local_Time = vm.Use_Local_Time();
	this->Check_FDD_Boot_Sector = vm.Use_Check_FDD_Boot_Sector();
	this->ACPI = vm.Use_ACPI();
	this->Snapshot_Mode = vm.Use_Snapshot_Mode();
	this->Start_CPU = vm.Use_Start_CPU();
	this->No_Reboot = vm.Use_No_Reboot();
	this->No_Shutdown = vm.Use_No_Shutdown();
	
	// FDD/CD/DVD Tab
	this->FD0 = vm.Get_FD0();
	this->FD1 = vm.Get_FD1();
	this->CD_ROM = vm.Get_CD_ROM();
	
	// HDD Tab
	this->HDA = vm.Get_HDA();
	this->HDB = vm.Get_HDB();
	this->HDC = vm.Get_HDC();
	this->HDD = vm.Get_HDD();
	
	// Snapshots
	this->Set_Snapshots( vm.Get_Snapshots() );
	
	// Storage Devices
	this->Set_Storage_Devices_List( vm.Get_Storage_Devices_List() );
	
	// Shared Folders
	this->Set_Shared_Folders_List( vm.Get_Shared_Folders_List() );

	// Network Tab
	this->Use_Network = vm.Get_Use_Network();
    this->Native_Network = vm.Use_Native_Network();
	this->Use_Redirections = vm.Get_Use_Redirections();
	
	this->Network_Cards.clear();
	for( int nx = 0; nx < vm.Get_Network_Cards_Count(); nx++ )
	{
		VM_Net_Card n_card = vm.Get_Network_Card( nx );
		
		this->Network_Cards.append( VM_Net_Card(n_card) );
	}
	
	// Nativ
	this->Network_Cards_Nativ.clear();
	this->Network_Cards_Nativ = vm.Get_Network_Cards_Nativ();
	
	this->Network_Redirections.clear();
	for( int rx = 0; rx < vm.Get_Network_Redirections_Count(); rx++ )
	{
		VM_Redirection n_redir = vm.Get_Network_Redirection( rx );
		
		this->Network_Redirections.append( VM_Redirection(n_redir) );
	}
	
	this->SMB_Directory = vm.Get_SMB_Directory();
	this->TFTP_Prefix = vm.Get_TFTP_Prefix();
	
	// Ports Tab
	this->Serial_Ports = vm.Get_Serial_Ports();
	this->Parallel_Ports = vm.Get_Parallel_Ports();
	
	// USB
	this->USB_Ports.clear();
	for( int ux = 0; ux < vm.Get_USB_Ports().count(); ++ux )
	{
		this->USB_Ports.append( VM_USB(vm.Get_USB_Ports()[ux]) );
	}
	this->USB_Hub = vm.Use_USB_Hub();
	
	// Other Tab
	this->Linux_Boot = vm.Get_Use_Linux_Boot();
	this->bzImage_Path = vm.Get_bzImage_Path();
	this->Initrd_Path = vm.Get_Initrd_Path();
	this->DeviceTree_Path = vm.Get_DeviceTree_Path();
	this->App_Kernel_Path = vm.Get_App_Kernel_Path();
	this->Kernel_ComLine = vm.Get_Kernel_ComLine();
	
	this->Additional_Args = vm.Get_Additional_Args();
	this->Only_User_Args = vm.Get_Only_User_Args();
	this->Use_User_Emulator_Binary = vm.Get_Use_User_Emulator_Binary();
	
	this->Use_ROM_File = vm.Get_Use_ROM_File();
	this->ROM_File = vm.Get_ROM_File();
	
	this->MTDBlock = vm.Use_MTDBlock_File();
	this->MTDBlock_File = vm.Get_MTDBlock_File();
	
	this->SecureDigital = vm.Use_SecureDigital_File();
	this->SecureDigital_File = vm.Get_SecureDigital_File();
	
	this->PFlash = vm.Use_PFlash_File();
	this->PFlash_File = vm.Get_PFlash_File();
	
	this->UEFI = vm.Use_UEFI();
	this->UEFI_CODE_File = vm.Get_UEFI_CODE_File();
	this->UEFI_VARS_File = vm.Get_UEFI_VARS_File();
	this->VirtIO_RNG = vm.Use_VirtIO_RNG();
	this->VirtIO_Balloon = vm.Use_VirtIO_Balloon();
	this->VirtIO_Keyboard = vm.Use_VirtIO_Keyboard();
	this->Win11_Lifecycle_Mode = vm.Get_Win11_Lifecycle_Mode();
	this->Force_TCG = vm.Use_Force_TCG();
	this->Pass_Through_Gamepads = vm.Use_Pass_Through_Gamepads();
	this->Gamepad_Filter_IDs = vm.Get_Gamepad_Filter_IDs();
	this->Emulate_USB_Gamepad = vm.Use_Emulate_USB_Gamepad();
	this->No_Defaults = vm.Use_No_Defaults();
	this->RTC_Clock = vm.Get_RTC_Clock();
	this->Display_Backend = vm.Get_Display_Backend();
	this->Use_IOThread_Flag = vm.Use_IOThread();
	this->Mem_Path = vm.Get_Mem_Path();
	this->Mem_Prealloc = vm.Use_Mem_Prealloc();
	this->UUID = vm.Get_UUID();
	this->BIOS_File = vm.Get_BIOS_File();
	this->Machine_Extra_Props = vm.Get_Machine_Extra_Props();
	this->Modern_Netdev = vm.Use_Modern_Netdev();
	this->Use_NUMA_Flag = vm.Use_NUMA();
	this->NUMA_Nodes = vm.Get_NUMA_Nodes();
	this->Watchdog_Model = vm.Get_Watchdog_Model();
	this->Watchdog_Action = vm.Get_Watchdog_Action();
	this->TPM_Type = vm.Get_TPM_Type();
	this->TPM_Path = vm.Get_TPM_Path();
	this->Use_Secret_Object_Flag = vm.Use_Secret_Object();
	this->Secret_ID = vm.Get_Secret_ID();
	this->Secret_Data = vm.Get_Secret_Data();
	this->Secret_File = vm.Get_Secret_File();
	this->Incoming_URI = vm.Get_Incoming_URI();
	this->Modern_Chardev = vm.Use_Modern_Chardev();
	this->Use_Blockdev_Flag = vm.Use_Blockdev();
	this->Blockdev_Extra_Lines = vm.Get_Blockdev_Extra_Lines();
	this->Use_SMBIOS_Type0_Flag = vm.Use_SMBIOS_Type0();
	this->SMBIOS_Vendor = vm.Get_SMBIOS_Vendor();
	this->SMBIOS_Version = vm.Get_SMBIOS_Version();
	this->SMBIOS_Date = vm.Get_SMBIOS_Date();
	this->Use_SMBIOS_Type1_Flag = vm.Use_SMBIOS_Type1();
	this->SMBIOS_Manufacturer = vm.Get_SMBIOS_Manufacturer();
	this->SMBIOS_Product = vm.Get_SMBIOS_Product();
	this->SMBIOS_Type1_Version = vm.Get_SMBIOS_Type1_Version();
	this->SMBIOS_Serial = vm.Get_SMBIOS_Serial();
	this->SMBIOS_File = vm.Get_SMBIOS_File();
	this->FW_CFG_Lines = vm.Get_FW_CFG_Lines();
	this->Audiodev_Backend = vm.Get_Audiodev_Backend();
	this->Audiodev_Timer_Period = vm.Get_Audiodev_Timer_Period();
	this->Audio_Use_Host_Defaults = vm.Get_Audio_Use_Host_Defaults();
	this->HDA_Codec = vm.Get_HDA_Codec();
	this->Audio_Options = vm.Get_Audio_Options();
	this->Lab_Options = vm.Get_Lab_Options();
	this->VirtIO_Sound_Jacks = vm.Get_VirtIO_Sound_Jacks();
	this->VirtIO_Sound_Streams = vm.Get_VirtIO_Sound_Streams();
	this->VirtIO_Sound_Chmaps = vm.Get_VirtIO_Sound_Chmaps();
	this->Use_NUMA_Memdev_Flag = vm.Use_NUMA_Memdev();
	this->ICount = vm.Get_ICount();
	this->Sandbox = vm.Get_Sandbox();
	this->Display_Window_Mode = vm.Get_Display_Window_Mode();
	this->Intel_MacOS_Profile = vm.Use_Intel_MacOS_Profile();
	this->Use_Apple_SMC_Flag = vm.Use_Apple_SMC();
	this->Apple_SMC_OSK = vm.Get_Apple_SMC_OSK();
	this->OpenCore_Boot_Path = vm.Get_OpenCore_Boot_Path();
	this->Mac_Recovery_Image_Path = vm.Get_Mac_Recovery_Image_Path();
	this->Launch_Via_WSL = vm.Use_Launch_Via_WSL();
	this->WSL_Runtime = false;
	this->WSL_Runtime_Active = false;
	this->GPU_Passthrough = vm.Use_GPU_Passthrough();
	this->GPU_PCI_Address = vm.Get_GPU_PCI_Address();
	this->GPU_Audio_PCI_Address = vm.Get_GPU_Audio_PCI_Address();
	this->GPU_ROM_File = vm.Get_GPU_ROM_File();
	this->GPU_Passthrough_Multifunction = vm.Use_GPU_Passthrough_Multifunction();
	this->Apple_SoC_Profile = vm.Use_Apple_SoC_Profile();
	this->Apple_Trustcache_Path = vm.Get_Apple_Trustcache_Path();
	this->Apple_Ticket_Path = vm.Get_Apple_Ticket_Path();
	this->Apple_SEP_FW_Path = vm.Get_Apple_SEP_FW_Path();
	this->Apple_SEP_ROM_Path = vm.Get_Apple_SEP_ROM_Path();
	this->Apple_SecureROM_Path = vm.Get_Apple_SecureROM_Path();
	this->Apple_IPSW_Path = vm.Get_Apple_IPSW_Path();
	this->Apple_Initrd_Path = vm.Get_Apple_Initrd_Path();
	this->Apple_Nand_Size_GiB = vm.Get_Apple_Nand_Size_GiB();
	this->Apple_KASLR_Off = vm.Use_Apple_KASLR_Off();
	this->Apple_USB_Conn_Type = vm.Get_Apple_USB_Conn_Type();
	this->Apple_USB_Conn_Addr = vm.Get_Apple_USB_Conn_Addr();
	this->Apple_USB_Conn_Port = vm.Get_Apple_USB_Conn_Port();
	this->Apple_SoC_Image_Paths = vm.Get_Apple_SoC_Image_Paths();

	this->Enable_KVM = vm.Use_KVM();
	this->KVM_IRQChip = vm.Use_KVM_IRQChip();
	this->No_KVM_Pit = vm.Use_No_KVM_Pit();
	this->KVM_No_Pit_Reinjection = vm.Use_KVM_No_Pit_Reinjection();
	this->KVM_Nesting = vm.Use_KVM_Nesting();
	this->KVM_Shadow_Memory = vm.Use_KVM_Shadow_Memory();
	this->KVM_Shadow_Memory_Size = vm.Get_KVM_Shadow_Memory_Size();
	
	this->Init_Graphic_Mode = vm.Get_Init_Graphic_Mode();
	
	this->No_Frame = vm.Use_No_Frame();
	this->Alt_Grab = vm.Use_Alt_Grab();
	this->No_Quit = vm.Use_No_Quit();
	this->Portrait = vm.Use_Portrait();
	this->Show_Cursor = vm.Use_Show_Cursor();
	this->Curses = vm.Use_Curses();
	this->RTC_TD_Hack = vm.Use_RTC_TD_Hack();
	
	this->Start_Date = vm.Use_Start_Date();
	this->Start_DateTime = vm.Get_Start_Date();
	
	this->SPICE = vm.Get_SPICE();
	
	this->VNC = vm.Use_VNC();
	this->VNC_Socket_Mode = vm.Get_VNC_Socket_Mode();
	this->VNC_Unix_Socket_Path = vm.Get_VNC_Unix_Socket_Path();
	this->VNC_Display_Number = vm.Get_VNC_Display_Number();
	this->VNC_Password = vm.Use_VNC_Password();
	this->VNC_TLS = vm.Use_VNC_TLS();
	this->VNC_x509 = vm.Use_VNC_x509();
	this->VNC_x509_Folder_Path = vm.Get_VNC_x509_Folder_Path();
	this->VNC_x509verify = vm.Use_VNC_x509verify();
	this->VNC_x509verify_Folder_Path = vm.Get_VNC_x509verify_Folder_Path();
	
	this->Load_VM_Window = nullptr;
	this->Save_VM_Window = nullptr;
	this->QEMU_Error_Win = nullptr;
	this->Load_Mode = false;
	this->Quit_Before_Save = false;
	this->User_Requested_Power_Off = false;
	this->Apple_SoC_Log_File = nullptr;
	
	Update_Current_Emulator_Devices(); // FIXME
}

Virtual_Machine::~Virtual_Machine()
{
	if( QEMU_Process != NULL ) delete QEMU_Process;
	if( Emu_Ctl != NULL ) delete Emu_Ctl;
	
	Boot_Order_List.clear();
	Snapshots.clear();
	Storage_Devices.clear();
	Shared_Folders.clear();
	Network_Cards.clear();
	Network_Redirections.clear();
	USB_Ports.clear();
	
	delete Load_VM_Window;
	delete Save_VM_Window;
	delete QEMU_Error_Win;
	if( Apple_SoC_Log_File )
	{
		Apple_SoC_Log_File->close();
		delete Apple_SoC_Log_File;
		Apple_SoC_Log_File = nullptr;
	}
}

void Virtual_Machine::Shared_Constructor()
{
	QEMU_Process = new VM_Child_Process();
	QEMU_Kill_Target_Pid = 0;
	Monitor_Socket = new QTcpSocket( this );
	Use_Monitor_TCP = false;
	Monitor_Hostname = "localhost";
	Monitor_Port = 26000;
	this->State = VM::VMS_Power_Off;
	Emu_Ctl = new Emulator_Control_Window();
	Removable_Devices_List = "";
	Update_Removable_Devices_Mode = false;
	VM_XML_File_Path = "";
	Build_QEMU_Args_for_Script_Mode = false;
	Build_QEMU_Args_for_Tab_Info = false;
	UID = "";
	QEMU_Stderr_History = "";
	QEMU_Stdout_History = "";
	Start_Cancelled_By_User = false;
	
	// Accel
	Machine_Accelerator = VM::TCG;
	Current_Emulator = Emulator();
	Current_Emulator_Devices = Available_Devices();
	
	QObject::connect( Emu_Ctl, SIGNAL(Ready_Read_Command(QString)),
					  this, SLOT(Execute_Emu_Ctl_Command(QString)) );
	
	QObject::connect( QEMU_Process, SIGNAL(readyReadStandardError()),
					  this, SLOT(Parse_StdErr()) );
	
	QObject::connect( QEMU_Process, SIGNAL(readyReadStandardOutput()),
					  this, SLOT(Parse_StdOut()) );

	QObject::connect( Monitor_Socket, SIGNAL(readyRead()),
					  this, SLOT(Parse_StdOut()) );
	
	QObject::connect( QEMU_Process, SIGNAL(started()),
					  this, SLOT(QEMU_Started()) );
	
	QObject::connect( QEMU_Process, SIGNAL(finished(int, QProcess::ExitStatus)),
					  this, SLOT(QEMU_Finished(int, QProcess::ExitStatus)) );
	
	Icon_Path = ":/other.png";
	Screenshot_Path = "";
	
	Machine_Name = "NO_NAME";
	Computer_Type = "";
	Machine_Type = "";
	CPU_Type = "";
	SMP.SMP_Count = 1;
	Keyboard_Layout = "Default";
	
	VM::Boot_Order tmpBootOrder;
	
	tmpBootOrder.Enabled = false;
	tmpBootOrder.Type = VM::Boot_From_FDA;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Enabled = false;
	tmpBootOrder.Type = VM::Boot_From_FDB;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Enabled = true;
	tmpBootOrder.Type = VM::Boot_From_CDROM;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Enabled = true;
	tmpBootOrder.Type = VM::Boot_From_HDD;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Enabled = false;
	tmpBootOrder.Type = VM::Boot_From_Network1;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Type = VM::Boot_From_Network2;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Type = VM::Boot_From_Network3;
	this->Boot_Order_List << tmpBootOrder;
	
	tmpBootOrder.Type = VM::Boot_From_Network4;
	this->Boot_Order_List << tmpBootOrder;
	
	Show_Boot_Menu = true;
	Show_Boot_Logo = true;
	Boot_Menu_Seconds = 0;
	Always_Boot_To_Firmware_Setup = false;
	Boot_To_Firmware_Setup_Once = false;
	Firmware_Setup_Need_Esc_Fallback = false;
	Firmware_Setup_Esc_Remaining = 0;
	
    Video_Card = "";
	Display_Resolution = "native";
	Mouse_Type = "ps2";
	Mouse_USB_Controller = "auto";
	Mouse_USB_Version = 0;
	SPICE_Agent_Mouse = "default";
	Audio_Card = VM::Sound_Cards();
	Audio_Card.Audio_HDA = true; // sensible default for modern guests
	Remove_RAM_Size_Limitation = false;
	Memory_Size = 128;
	
	Fullscreen = false;
	Win2K_Hack = false;
	Local_Time = true;
	Check_FDD_Boot_Sector = true;
	ACPI = true;
	Snapshot_Mode = false;
	Start_CPU = true;
	No_Reboot = false;
	No_Shutdown = false;
	
	FD0 = VM_Storage_Device();
	FD1 = VM_Storage_Device();
	CD_ROM = VM_Storage_Device();
	HDA = VM_HDD();
	HDB = VM_HDD();
	HDC = VM_HDD();
	HDD = VM_HDD();
	native_device_count = 0;
	ahci_unit_count = 0;
	ahci_controller_added = false;
	
	USB_Hub = false;
	
	Use_Network = true;
    Native_Network = false;
	Use_Redirections = false;
	TFTP_Prefix = "";
	SMB_Directory = "";
	
	Linux_Boot = false;
	bzImage_Path = "";
	Initrd_Path = "";
	Kernel_ComLine = "";
	
	Additional_Args = "";
	Only_User_Args = false;
	Use_User_Emulator_Binary = false;
	
	Use_ROM_File = false;
	ROM_File = "";
	
	MTDBlock = false;
	MTDBlock_File = "";
	
	SecureDigital = false;
	SecureDigital_File = "";
	
	PFlash = false;
	PFlash_File = "";
	
	UEFI = false;
	UEFI_CODE_File = "";
	UEFI_VARS_File = "";
	VirtIO_RNG = false;
	VirtIO_Balloon = false;
	VirtIO_Keyboard = false;
	Win11_Lifecycle_Mode = VM::Win11_Normal;
	Force_TCG = false;
	Pass_Through_Gamepads = false;
	Gamepad_Filter_IDs.clear();
	Emulate_USB_Gamepad = false;
	No_Defaults = false;
	RTC_Clock = QStringLiteral( "host" );
	Display_Backend.clear();
	Use_IOThread_Flag = false;
	Mem_Path.clear();
	Mem_Prealloc = false;
	UUID.clear();
	BIOS_File.clear();
	Machine_Extra_Props.clear();
	Modern_Netdev = true;
	Use_NUMA_Flag = false;
	NUMA_Nodes = 2;
	Watchdog_Model.clear();
	Watchdog_Action = QStringLiteral( "reset" );
	TPM_Type = QStringLiteral( "none" );
	TPM_Path.clear();
	Use_Secret_Object_Flag = false;
	Secret_ID = QStringLiteral( "sec0" );
	Secret_Data.clear();
	Secret_File.clear();
	Incoming_URI.clear();
	Modern_Chardev = false;
	Use_Blockdev_Flag = false;
	Blockdev_Extra_Lines.clear();
	Use_SMBIOS_Type0_Flag = false;
	SMBIOS_Vendor.clear();
	SMBIOS_Version.clear();
	SMBIOS_Date.clear();
	Use_SMBIOS_Type1_Flag = false;
	SMBIOS_Manufacturer.clear();
	SMBIOS_Product.clear();
	SMBIOS_Type1_Version.clear();
	SMBIOS_Serial.clear();
	SMBIOS_File.clear();
	FW_CFG_Lines.clear();
	Audiodev_Backend.clear();
	Audiodev_Timer_Period = 0;
	Audio_Use_Host_Defaults = true;
	HDA_Codec.clear();
	Audio_Options.clear();
	Lab_Options.clear();
	VirtIO_Sound_Jacks = -1;
	VirtIO_Sound_Streams = -1;
	VirtIO_Sound_Chmaps = -1;
	Use_NUMA_Memdev_Flag = false;
	ICount.clear();
	Sandbox.clear();
	Display_Window_Mode = QStringLiteral( "auto" );
	Intel_MacOS_Profile = false;
	Use_Apple_SMC_Flag = false;
	Apple_SMC_OSK = "";
	OpenCore_Boot_Path = "";
	Mac_Recovery_Image_Path = "";
	Launch_Via_WSL = false;
	WSL_Runtime = false;
	WSL_Runtime_Active = false;
	GPU_Passthrough = false;
	GPU_PCI_Address = "";
	GPU_Audio_PCI_Address = "";
	GPU_ROM_File = "";
	GPU_Passthrough_Multifunction = true;
	Apple_SoC_Profile = false;
	Apple_Trustcache_Path.clear();
	Apple_Ticket_Path.clear();
	Apple_SEP_FW_Path.clear();
	Apple_SEP_ROM_Path.clear();
	Apple_SecureROM_Path.clear();
	Apple_IPSW_Path.clear();
	Apple_Initrd_Path.clear();
	Apple_Nand_Size_GiB = 32;
	Apple_KASLR_Off = true;
	Apple_USB_Conn_Type.clear();
	Apple_USB_Conn_Addr.clear();
	Apple_USB_Conn_Port = 0;
	Apple_SoC_Image_Paths.clear();

	Enable_KVM = true;
	KVM_IRQChip = false;
	No_KVM_Pit = false;
	KVM_No_Pit_Reinjection = false;
	KVM_Nesting = false;
	KVM_Shadow_Memory = false;
	KVM_Shadow_Memory_Size = 0;
	
	Init_Graphic_Mode = VM_Init_Graphic_Mode();
	
	No_Frame = false;
	Alt_Grab = false;
	No_Quit = false;
	Portrait = false;
	Show_Cursor = false;
	Curses = false;
	RTC_TD_Hack = false;
	
	Start_Date = false;
	Start_DateTime = QDateTime::fromString( "20.10.2000 23:59:00", "dd.MM.yyyy HH:mm:ss" );
	
	SPICE = VM_SPICE();
	
	VNC = false;
	VNC_Socket_Mode = false;
	VNC_Unix_Socket_Path = "";
	VNC_Display_Number = 1;
	VNC_Password = false;
	VNC_TLS = false;
	VNC_x509 = "";
	VNC_x509_Folder_Path = "";
	VNC_x509verify = false;
	VNC_x509verify_Folder_Path = "";
	
	Embedded_Display_Port = -1;
	Embedded_Spice_Port = 0;
	Embedded_VNC_Port = 0;
	QMP_Port = 0;
	Serial_Console_Port = 0;
	Guest_Agent_Socket.clear();
	Guest_Files_Socket.clear();
	QMP = nullptr;
	QMP_Connect_Attempts = 0;
	Guest_Pipe_Unblock_Attempts = 0;
	
	Template_Opts = Create_Template_Window::Template_Save_Default;
	
	Load_VM_Window = nullptr;
	Save_VM_Window = nullptr;
	QEMU_Error_Win = nullptr;
	Load_Mode = false;
	Quit_Before_Save = false;
	User_Requested_Power_Off = false;
	Apple_SoC_Log_File = nullptr;
}

bool Virtual_Machine::operator==( const Virtual_Machine &vm ) const
{
	if( this->Icon_Path == vm.Get_Icon_Path() &&
		this->Computer_Type == vm.Get_Computer_Type() &&
		this->Machine_Name == vm.Get_Machine_Name() &&
        this->Machine_Accelerator == vm.Get_Machine_Accelerator() &&
		this->Machine_Type == vm.Get_Machine_Type() &&
		this->CPU_Type == vm.Get_CPU_Type() &&
		this->SMP == vm.Get_SMP() &&
		this->Keyboard_Layout == vm.Get_Keyboard_Layout() &&
		this->Show_Boot_Menu == vm.Get_Show_Boot_Menu() &&
		this->Show_Boot_Logo == vm.Get_Show_Boot_Logo() &&
		this->Boot_Menu_Seconds == vm.Get_Boot_Menu_Seconds() &&
		this->Always_Boot_To_Firmware_Setup == vm.Get_Always_Boot_To_Firmware_Setup() &&
        this->Video_Card == vm.Get_Video_Card() &&
		this->Display_Resolution == vm.Get_Display_Resolution() &&
		this->Mouse_Type == vm.Get_Mouse_Type() &&
		this->Mouse_USB_Controller == vm.Get_Mouse_USB_Controller() &&
		this->Mouse_USB_Version == vm.Get_Mouse_USB_Version() &&
		this->SPICE_Agent_Mouse == vm.Get_SPICE_Agent_Mouse() &&
		this->Audio_Card == vm.Get_Audio_Cards() &&
		this->Memory_Size == vm.Get_Memory_Size() &&
		this->Remove_RAM_Size_Limitation == vm.Get_Remove_RAM_Size_Limitation() &&
		this->Fullscreen == vm.Use_Fullscreen_Mode() &&
		this->Win2K_Hack == vm.Use_Win2K_Hack() &&
		this->Local_Time == vm.Use_Local_Time() &&
		this->Check_FDD_Boot_Sector == vm.Use_Check_FDD_Boot_Sector() &&
		this->ACPI == vm.Use_ACPI() &&
		this->Snapshot_Mode == vm.Use_Snapshot_Mode() &&
		this->No_Shutdown == vm.Use_No_Shutdown() &&
		this->Start_CPU == vm.Use_Start_CPU() &&
		this->No_Reboot == vm.Use_No_Reboot() &&
		this->FD0 == vm.Get_FD0() &&
		this->FD1 == vm.Get_FD1() &&
		this->CD_ROM == vm.Get_CD_ROM() &&
		this->HDA == vm.Get_HDA() &&
		this->HDB == vm.Get_HDB() &&
		this->HDC == vm.Get_HDC() &&
		this->HDD == vm.Get_HDD() &&
		this->Use_Network == vm.Get_Use_Network() &&
        this->Native_Network == vm.Use_Native_Network() &&
		this->Use_Redirections == vm.Get_Use_Redirections() &&
		this->Get_Network_Cards_Count() == vm.Get_Network_Cards_Count() &&
		this->Get_Network_Redirections_Count() == vm.Get_Network_Redirections_Count() &&
		this->TFTP_Prefix == vm.Get_TFTP_Prefix() &&
		this->SMB_Directory == vm.Get_SMB_Directory() &&
		this->Linux_Boot == vm.Get_Use_Linux_Boot() &&
		this->bzImage_Path == vm.Get_bzImage_Path() &&
		this->Initrd_Path == vm.Get_Initrd_Path() &&
		this->DeviceTree_Path == vm.Get_DeviceTree_Path() &&
		this->App_Kernel_Path == vm.Get_App_Kernel_Path() &&
		this->Kernel_ComLine == vm.Get_Kernel_ComLine() &&
		this->Additional_Args == vm.Get_Additional_Args() &&
		this->Only_User_Args == vm.Get_Only_User_Args() &&
		this->Use_User_Emulator_Binary == vm.Get_Use_User_Emulator_Binary() &&
		this->Use_ROM_File == vm.Get_Use_ROM_File() &&
		this->ROM_File == vm.Get_ROM_File() &&
		this->MTDBlock == vm.Use_MTDBlock_File() &&
		this->MTDBlock_File == vm.Get_MTDBlock_File() &&
		this->SecureDigital == vm.Use_SecureDigital_File() &&
		this->SecureDigital_File == vm.Get_SecureDigital_File() &&
		this->PFlash == vm.Use_PFlash_File() &&
		this->PFlash_File == vm.Get_PFlash_File() &&
		this->UEFI == vm.Use_UEFI() &&
		this->UEFI_CODE_File == vm.Get_UEFI_CODE_File() &&
		this->UEFI_VARS_File == vm.Get_UEFI_VARS_File() &&
		this->VirtIO_RNG == vm.Use_VirtIO_RNG() &&
		this->VirtIO_Balloon == vm.Use_VirtIO_Balloon() &&
		this->VirtIO_Keyboard == vm.Use_VirtIO_Keyboard() &&
		this->Win11_Lifecycle_Mode == vm.Get_Win11_Lifecycle_Mode() &&
		this->Force_TCG == vm.Use_Force_TCG() &&
		this->Pass_Through_Gamepads == vm.Use_Pass_Through_Gamepads() &&
		this->Gamepad_Filter_IDs == vm.Get_Gamepad_Filter_IDs() &&
		this->Emulate_USB_Gamepad == vm.Use_Emulate_USB_Gamepad() &&
		this->No_Defaults == vm.Use_No_Defaults() &&
		this->RTC_Clock == vm.Get_RTC_Clock() &&
		this->Display_Backend == vm.Get_Display_Backend() &&
		this->Use_IOThread_Flag == vm.Use_IOThread() &&
		this->Mem_Path == vm.Get_Mem_Path() &&
		this->Mem_Prealloc == vm.Use_Mem_Prealloc() &&
		this->UUID == vm.Get_UUID() &&
		this->BIOS_File == vm.Get_BIOS_File() &&
		this->Machine_Extra_Props == vm.Get_Machine_Extra_Props() &&
		this->Modern_Netdev == vm.Use_Modern_Netdev() &&
		this->Use_NUMA_Flag == vm.Use_NUMA() &&
		this->NUMA_Nodes == vm.Get_NUMA_Nodes() &&
		this->Watchdog_Model == vm.Get_Watchdog_Model() &&
		this->Watchdog_Action == vm.Get_Watchdog_Action() &&
		this->TPM_Type == vm.Get_TPM_Type() &&
		this->TPM_Path == vm.Get_TPM_Path() &&
		this->Use_Secret_Object_Flag == vm.Use_Secret_Object() &&
		this->Secret_ID == vm.Get_Secret_ID() &&
		this->Secret_Data == vm.Get_Secret_Data() &&
		this->Secret_File == vm.Get_Secret_File() &&
		this->Incoming_URI == vm.Get_Incoming_URI() &&
		this->Modern_Chardev == vm.Use_Modern_Chardev() &&
		this->Use_Blockdev_Flag == vm.Use_Blockdev() &&
		this->Blockdev_Extra_Lines == vm.Get_Blockdev_Extra_Lines() &&
		this->Use_SMBIOS_Type0_Flag == vm.Use_SMBIOS_Type0() &&
		this->SMBIOS_Vendor == vm.Get_SMBIOS_Vendor() &&
		this->SMBIOS_Version == vm.Get_SMBIOS_Version() &&
		this->SMBIOS_Date == vm.Get_SMBIOS_Date() &&
		this->Use_SMBIOS_Type1_Flag == vm.Use_SMBIOS_Type1() &&
		this->SMBIOS_Manufacturer == vm.Get_SMBIOS_Manufacturer() &&
		this->SMBIOS_Product == vm.Get_SMBIOS_Product() &&
		this->SMBIOS_Type1_Version == vm.Get_SMBIOS_Type1_Version() &&
		this->SMBIOS_Serial == vm.Get_SMBIOS_Serial() &&
		this->SMBIOS_File == vm.Get_SMBIOS_File() &&
		this->FW_CFG_Lines == vm.Get_FW_CFG_Lines() &&
		this->Audiodev_Backend == vm.Get_Audiodev_Backend() &&
		this->Audio_Use_Host_Defaults == vm.Get_Audio_Use_Host_Defaults() &&
		this->HDA_Codec == vm.Get_HDA_Codec() &&
		this->Audio_Options == vm.Get_Audio_Options() &&
		this->Lab_Options == vm.Get_Lab_Options() &&
		this->VirtIO_Sound_Jacks == vm.Get_VirtIO_Sound_Jacks() &&
		this->VirtIO_Sound_Streams == vm.Get_VirtIO_Sound_Streams() &&
		this->VirtIO_Sound_Chmaps == vm.Get_VirtIO_Sound_Chmaps() &&
		this->Audiodev_Timer_Period == vm.Get_Audiodev_Timer_Period() &&
		this->Use_NUMA_Memdev_Flag == vm.Use_NUMA_Memdev() &&
		this->ICount == vm.Get_ICount() &&
		this->Sandbox == vm.Get_Sandbox() &&
		this->Display_Window_Mode == vm.Get_Display_Window_Mode() &&
		this->Intel_MacOS_Profile == vm.Use_Intel_MacOS_Profile() &&
		this->Use_Apple_SMC_Flag == vm.Use_Apple_SMC() &&
		this->Apple_SMC_OSK == vm.Get_Apple_SMC_OSK() &&
		this->Apple_SoC_Profile == vm.Use_Apple_SoC_Profile() &&
		this->Apple_Trustcache_Path == vm.Get_Apple_Trustcache_Path() &&
		this->Apple_Ticket_Path == vm.Get_Apple_Ticket_Path() &&
		this->Apple_SEP_FW_Path == vm.Get_Apple_SEP_FW_Path() &&
		this->Apple_SEP_ROM_Path == vm.Get_Apple_SEP_ROM_Path() &&
		this->Apple_SecureROM_Path == vm.Get_Apple_SecureROM_Path() &&
		this->Apple_IPSW_Path == vm.Get_Apple_IPSW_Path() &&
		this->Apple_Initrd_Path == vm.Get_Apple_Initrd_Path() &&
		this->Apple_Nand_Size_GiB == vm.Get_Apple_Nand_Size_GiB() &&
		this->Apple_KASLR_Off == vm.Use_Apple_KASLR_Off() &&
		this->Apple_USB_Conn_Type == vm.Get_Apple_USB_Conn_Type() &&
		this->Apple_USB_Conn_Addr == vm.Get_Apple_USB_Conn_Addr() &&
		this->Apple_USB_Conn_Port == vm.Get_Apple_USB_Conn_Port() &&
		this->Apple_SoC_Image_Paths == vm.Get_Apple_SoC_Image_Paths() &&
		this->OpenCore_Boot_Path == vm.Get_OpenCore_Boot_Path() &&
		this->Mac_Recovery_Image_Path == vm.Get_Mac_Recovery_Image_Path() &&
		this->Launch_Via_WSL == vm.Use_Launch_Via_WSL() &&
		this->GPU_Passthrough == vm.Use_GPU_Passthrough() &&
		this->GPU_PCI_Address == vm.Get_GPU_PCI_Address() &&
		this->GPU_Audio_PCI_Address == vm.Get_GPU_Audio_PCI_Address() &&
		this->GPU_ROM_File == vm.Get_GPU_ROM_File() &&
		this->GPU_Passthrough_Multifunction == vm.Use_GPU_Passthrough_Multifunction() &&
		this->Enable_KVM == vm.Use_KVM() &&
		this->KVM_IRQChip == vm.Use_KVM_IRQChip() &&
		this->No_KVM_Pit == vm.Use_No_KVM_Pit() &&
		this->KVM_No_Pit_Reinjection == vm.Use_KVM_No_Pit_Reinjection() &&
		this->KVM_Nesting == vm.Use_KVM_Nesting() &&
		this->KVM_Shadow_Memory == vm.Use_KVM_Shadow_Memory() &&
		this->KVM_Shadow_Memory_Size == vm.Get_KVM_Shadow_Memory_Size() &&
		this->Init_Graphic_Mode == vm.Get_Init_Graphic_Mode() &&
		this->No_Frame == vm.Use_No_Frame() &&
		this->Alt_Grab == vm.Use_Alt_Grab() &&
		this->No_Quit == vm.Use_No_Quit() &&
		this->Portrait  == vm.Use_Portrait() &&
		this->Show_Cursor == vm.Use_Show_Cursor() &&
		this->Curses == vm.Use_Curses() &&
		this->RTC_TD_Hack == vm.Use_RTC_TD_Hack() &&
		this->Start_Date == vm.Use_Start_Date() &&
		this->Start_DateTime == vm.Get_Start_Date() &&
		this->SPICE == vm.Get_SPICE() &&
		this->VNC == vm.Use_VNC() &&
		this->VNC_Socket_Mode == vm.Get_VNC_Socket_Mode() &&
		this->VNC_Unix_Socket_Path == vm.Get_VNC_Unix_Socket_Path() &&
		this->VNC_Display_Number == vm.Get_VNC_Display_Number() &&
		this->VNC_Password == vm.Use_VNC_Password() &&
		this->VNC_TLS == vm.Use_VNC_TLS() &&
		this->VNC_x509 == vm.Use_VNC_x509() &&
		this->VNC_x509_Folder_Path == vm.Get_VNC_x509_Folder_Path() &&
		this->VNC_x509verify == vm.Use_VNC_x509verify() &&
		this->VNC_x509verify_Folder_Path == vm.Get_VNC_x509verify_Folder_Path() )
	{
		// Boot Order
		if( Boot_Order_List.count() == vm.Get_Boot_Order_List().count() )
		{
			for( int bx = 0; bx < Boot_Order_List.count(); bx++ )
			{
				if( (Boot_Order_List[bx].Enabled != vm.Get_Boot_Order_List()[bx].Enabled) ||
					(Boot_Order_List[bx].Type != vm.Get_Boot_Order_List()[bx].Type) ) return false;
			}
		}
		else return false;
		
		// Storage Devices
		if( Storage_Devices.count() == vm.Get_Storage_Devices_List().count() )
		{
			for( int sx = 0; sx < Storage_Devices.count(); ++sx )
			{
				if( Storage_Devices[sx] != vm.Get_Storage_Devices_List()[sx] ) return false;
			}
		}
		else return false;

		// Storage Devices
		if( Shared_Folders.count() == vm.Get_Shared_Folders_List().count() )
		{
			for( int sx = 0; sx < Shared_Folders.count(); ++sx )
			{
				if( Shared_Folders[sx] != vm.Get_Shared_Folders_List()[sx] ) return false;
			}
		}
		else return false;
		
		// Network Cards
		if( Get_Network_Cards_Count() == vm.Get_Network_Cards_Count() )
		{
			for( int nx = 0; nx < Get_Network_Cards_Count(); ++nx )
			{
				if( Network_Cards[nx] != vm.Get_Network_Card(nx) ) return false;
			}
		}
		else return false;
		
		// Network Cards Nativ
        QList<VM_Net_Card_Native> tmp_card_nativ = vm.Get_Network_Cards_Nativ();
		
		if( Network_Cards_Nativ.count() == tmp_card_nativ.count() )
		{
			for( int nx = 0; nx < tmp_card_nativ.count(); ++nx )
			{
				if( Network_Cards_Nativ[nx] != tmp_card_nativ[nx] ) return false;
			}
		}
		else return false;
		
		// Network Redirections
		if( Get_Network_Redirections_Count() == vm.Get_Network_Redirections_Count() )
		{
			for( int rx = 0; rx < Get_Network_Redirections_Count(); ++rx )
			{
				if( Network_Redirections[rx] != vm.Get_Network_Redirection(rx) ) return false;
			}
		}
		else return false;
		
		// Serial Port
		if( Serial_Ports.count() == vm.Get_Serial_Ports().count() )
		{
			for( int sx = 0; sx < Serial_Ports.count(); ++sx )
			{
				if( Serial_Ports[sx] != vm.Get_Serial_Ports()[sx] ) return false;
			}
		}
		else return false;
		
		// Parallel Ports
		if( Parallel_Ports.count() == vm.Get_Parallel_Ports().count() )
		{
			for( int px = 0; px < Parallel_Ports.count(); ++px )
			{
				if( Parallel_Ports[px] != vm.Get_Parallel_Ports()[px] ) return false;
			}
		}
		else return false;
		
		// USB
		if( USB_Ports.count() == vm.Get_USB_Ports().count() )
		{
			for( int ux = 0; ux < USB_Ports.count(); ++ux )
			{
				if( USB_Ports[ux] != vm.Get_USB_Ports()[ux] ) return false;
			}
		}
		else return false;

		return true;
	}
	else
    {
		return false;
	}
}

bool Virtual_Machine::operator!=( const Virtual_Machine &v1 ) const
{
	return ! ( operator==(v1) );
}

Virtual_Machine &Virtual_Machine::operator=( const Virtual_Machine &vm )
{
	// IMPORTANT: Do not recreate or wipe runtime objects (QEMU_Process, Emu_Ctl,
	// Monitor_Socket, QMP). Apply/auto-save uses operator= to copy *settings*
	// from a temporary UI VM onto the live VM. Recreating those objects leaked
	// QProcesses/sockets and caused heap corruption / crashes on Start.

	if( this == &vm )
		return *this;

	VM_XML_File_Path = vm.Get_VM_XML_File_Path();
	UID = vm.Get_UID();

	// Keep live process/session state; UI temp VMs are always Power_Off.
	// State is updated only via Set_State() from QEMU lifecycle.

	Icon_Path = vm.Get_Icon_Path();
	Screenshot_Path = vm.Get_Screenshot_Path();

	Machine_Accelerator = vm.Get_Machine_Accelerator();
	Current_Emulator = vm.Get_Emulator();

	Machine_Name = vm.Get_Machine_Name();
	Computer_Type = vm.Get_Computer_Type();
	Machine_Type = vm.Get_Machine_Type();
	CPU_Type = vm.Get_CPU_Type();
	SMP = vm.Get_SMP();
	Keyboard_Layout = vm.Get_Keyboard_Layout();
	Boot_Order_List = vm.Get_Boot_Order_List();
	Show_Boot_Menu = vm.Get_Show_Boot_Menu();
	Show_Boot_Logo = vm.Get_Show_Boot_Logo();
	Boot_Menu_Seconds = vm.Get_Boot_Menu_Seconds();
	Always_Boot_To_Firmware_Setup = vm.Get_Always_Boot_To_Firmware_Setup();
	Boot_To_Firmware_Setup_Once = false;
	Firmware_Setup_Need_Esc_Fallback = false;
	Firmware_Setup_Esc_Remaining = 0;
	Video_Card = vm.Get_Video_Card();
	Display_Resolution = vm.Get_Display_Resolution();
	Mouse_Type = vm.Get_Mouse_Type();
	Mouse_USB_Controller = vm.Get_Mouse_USB_Controller();
	Mouse_USB_Version = vm.Get_Mouse_USB_Version();
	SPICE_Agent_Mouse = vm.Get_SPICE_Agent_Mouse();
	Audio_Card = vm.Get_Audio_Cards();
	Memory_Size = vm.Get_Memory_Size();
	Remove_RAM_Size_Limitation = vm.Get_Remove_RAM_Size_Limitation();
	Fullscreen = vm.Use_Fullscreen_Mode();
	Win2K_Hack = vm.Use_Win2K_Hack();
	Local_Time = vm.Use_Local_Time();
	Check_FDD_Boot_Sector = vm.Use_Check_FDD_Boot_Sector();
	ACPI = vm.Use_ACPI();
	Snapshot_Mode = vm.Use_Snapshot_Mode();
	Start_CPU = vm.Use_Start_CPU();
	No_Reboot = vm.Use_No_Reboot();
	No_Shutdown = vm.Use_No_Shutdown();

	FD0 = vm.Get_FD0();
	FD1 = vm.Get_FD1();
	CD_ROM = vm.Get_CD_ROM();

	HDA = vm.Get_HDA();
	HDB = vm.Get_HDB();
	HDC = vm.Get_HDC();
	HDD = vm.Get_HDD();

	Set_Snapshots( vm.Get_Snapshots() );
	Set_Storage_Devices_List( vm.Get_Storage_Devices_List() );
	Set_Shared_Folders_List( vm.Get_Shared_Folders_List() );

	Use_Network = vm.Get_Use_Network();
	Native_Network = vm.Use_Native_Network();
	Use_Redirections = vm.Get_Use_Redirections();

	Network_Cards.clear();
	for( int nx = 0; nx < vm.Get_Network_Cards_Count(); nx++ )
		Network_Cards.append( VM_Net_Card( vm.Get_Network_Card( nx ) ) );

	Network_Cards_Nativ = vm.Get_Network_Cards_Nativ();

	Network_Redirections.clear();
	for( int rx = 0; rx < vm.Get_Network_Redirections_Count(); rx++ )
		Network_Redirections.append( VM_Redirection( vm.Get_Network_Redirection( rx ) ) );

	SMB_Directory = vm.Get_SMB_Directory();
	TFTP_Prefix = vm.Get_TFTP_Prefix();

	Serial_Ports = vm.Get_Serial_Ports();
	Parallel_Ports = vm.Get_Parallel_Ports();

	USB_Ports.clear();
	for( int ux = 0; ux < vm.Get_USB_Ports().count(); ++ux )
		USB_Ports.append( VM_USB( vm.Get_USB_Ports()[ux] ) );
	USB_Hub = vm.Use_USB_Hub();

	Linux_Boot = vm.Get_Use_Linux_Boot();
	bzImage_Path = vm.Get_bzImage_Path();
	Initrd_Path = vm.Get_Initrd_Path();
	DeviceTree_Path = vm.Get_DeviceTree_Path();
	App_Kernel_Path = vm.Get_App_Kernel_Path();
	Kernel_ComLine = vm.Get_Kernel_ComLine();

	Additional_Args = vm.Get_Additional_Args();
	Only_User_Args = vm.Get_Only_User_Args();
	Use_User_Emulator_Binary = vm.Get_Use_User_Emulator_Binary();

	Use_ROM_File = vm.Get_Use_ROM_File();
	ROM_File = vm.Get_ROM_File();

	MTDBlock = vm.Use_MTDBlock_File();
	MTDBlock_File = vm.Get_MTDBlock_File();

	SecureDigital = vm.Use_SecureDigital_File();
	SecureDigital_File = vm.Get_SecureDigital_File();

	PFlash = vm.Use_PFlash_File();
	PFlash_File = vm.Get_PFlash_File();

	UEFI = vm.Use_UEFI();
	UEFI_CODE_File = vm.Get_UEFI_CODE_File();
	UEFI_VARS_File = vm.Get_UEFI_VARS_File();
	VirtIO_RNG = vm.Use_VirtIO_RNG();
	VirtIO_Balloon = vm.Use_VirtIO_Balloon();
	VirtIO_Keyboard = vm.Use_VirtIO_Keyboard();
	Win11_Lifecycle_Mode = vm.Get_Win11_Lifecycle_Mode();
	Force_TCG = vm.Use_Force_TCG();
	Pass_Through_Gamepads = vm.Use_Pass_Through_Gamepads();
	Gamepad_Filter_IDs = vm.Get_Gamepad_Filter_IDs();
	Emulate_USB_Gamepad = vm.Use_Emulate_USB_Gamepad();
	No_Defaults = vm.Use_No_Defaults();
	RTC_Clock = vm.Get_RTC_Clock();
	Display_Backend = vm.Get_Display_Backend();
	Use_IOThread_Flag = vm.Use_IOThread();
	Mem_Path = vm.Get_Mem_Path();
	Mem_Prealloc = vm.Use_Mem_Prealloc();
	UUID = vm.Get_UUID();
	BIOS_File = vm.Get_BIOS_File();
	Machine_Extra_Props = vm.Get_Machine_Extra_Props();
	Modern_Netdev = vm.Use_Modern_Netdev();
	Use_NUMA_Flag = vm.Use_NUMA();
	NUMA_Nodes = vm.Get_NUMA_Nodes();
	Watchdog_Model = vm.Get_Watchdog_Model();
	Watchdog_Action = vm.Get_Watchdog_Action();
	TPM_Type = vm.Get_TPM_Type();
	TPM_Path = vm.Get_TPM_Path();
	Use_Secret_Object_Flag = vm.Use_Secret_Object();
	Secret_ID = vm.Get_Secret_ID();
	Secret_Data = vm.Get_Secret_Data();
	Secret_File = vm.Get_Secret_File();
	Incoming_URI = vm.Get_Incoming_URI();
	Modern_Chardev = vm.Use_Modern_Chardev();
	Use_Blockdev_Flag = vm.Use_Blockdev();
	Blockdev_Extra_Lines = vm.Get_Blockdev_Extra_Lines();
	Use_SMBIOS_Type0_Flag = vm.Use_SMBIOS_Type0();
	SMBIOS_Vendor = vm.Get_SMBIOS_Vendor();
	SMBIOS_Version = vm.Get_SMBIOS_Version();
	SMBIOS_Date = vm.Get_SMBIOS_Date();
	Use_SMBIOS_Type1_Flag = vm.Use_SMBIOS_Type1();
	SMBIOS_Manufacturer = vm.Get_SMBIOS_Manufacturer();
	SMBIOS_Product = vm.Get_SMBIOS_Product();
	SMBIOS_Type1_Version = vm.Get_SMBIOS_Type1_Version();
	SMBIOS_Serial = vm.Get_SMBIOS_Serial();
	SMBIOS_File = vm.Get_SMBIOS_File();
	FW_CFG_Lines = vm.Get_FW_CFG_Lines();
	Audiodev_Backend = vm.Get_Audiodev_Backend();
	Audiodev_Timer_Period = vm.Get_Audiodev_Timer_Period();
	Audio_Use_Host_Defaults = vm.Get_Audio_Use_Host_Defaults();
	HDA_Codec = vm.Get_HDA_Codec();
	Audio_Options = vm.Get_Audio_Options();
	Lab_Options = vm.Get_Lab_Options();
	VirtIO_Sound_Jacks = vm.Get_VirtIO_Sound_Jacks();
	VirtIO_Sound_Streams = vm.Get_VirtIO_Sound_Streams();
	VirtIO_Sound_Chmaps = vm.Get_VirtIO_Sound_Chmaps();
	Use_NUMA_Memdev_Flag = vm.Use_NUMA_Memdev();
	ICount = vm.Get_ICount();
	Sandbox = vm.Get_Sandbox();
	Display_Window_Mode = vm.Get_Display_Window_Mode();
	Intel_MacOS_Profile = vm.Use_Intel_MacOS_Profile();
	Use_Apple_SMC_Flag = vm.Use_Apple_SMC();
	Apple_SMC_OSK = vm.Get_Apple_SMC_OSK();
	OpenCore_Boot_Path = vm.Get_OpenCore_Boot_Path();
	Mac_Recovery_Image_Path = vm.Get_Mac_Recovery_Image_Path();
	Launch_Via_WSL = vm.Use_Launch_Via_WSL();
	WSL_Runtime = false;
	WSL_Runtime_Active = false;
	GPU_Passthrough = vm.Use_GPU_Passthrough();
	GPU_PCI_Address = vm.Get_GPU_PCI_Address();
	GPU_Audio_PCI_Address = vm.Get_GPU_Audio_PCI_Address();
	GPU_ROM_File = vm.Get_GPU_ROM_File();
	GPU_Passthrough_Multifunction = vm.Use_GPU_Passthrough_Multifunction();
	Apple_SoC_Profile = vm.Use_Apple_SoC_Profile();
	Apple_Trustcache_Path = vm.Get_Apple_Trustcache_Path();
	Apple_Ticket_Path = vm.Get_Apple_Ticket_Path();
	Apple_SEP_FW_Path = vm.Get_Apple_SEP_FW_Path();
	Apple_SEP_ROM_Path = vm.Get_Apple_SEP_ROM_Path();
	Apple_SecureROM_Path = vm.Get_Apple_SecureROM_Path();
	Apple_IPSW_Path = vm.Get_Apple_IPSW_Path();
	Apple_Initrd_Path = vm.Get_Apple_Initrd_Path();
	Apple_Nand_Size_GiB = vm.Get_Apple_Nand_Size_GiB();
	Apple_KASLR_Off = vm.Use_Apple_KASLR_Off();
	Apple_USB_Conn_Type = vm.Get_Apple_USB_Conn_Type();
	Apple_USB_Conn_Addr = vm.Get_Apple_USB_Conn_Addr();
	Apple_USB_Conn_Port = vm.Get_Apple_USB_Conn_Port();
	Apple_SoC_Image_Paths = vm.Get_Apple_SoC_Image_Paths();

	Enable_KVM = vm.Use_KVM();
	KVM_IRQChip = vm.Use_KVM_IRQChip();
	No_KVM_Pit = vm.Use_No_KVM_Pit();
	KVM_No_Pit_Reinjection = vm.Use_KVM_No_Pit_Reinjection();
	KVM_Nesting = vm.Use_KVM_Nesting();
	KVM_Shadow_Memory = vm.Use_KVM_Shadow_Memory();
	KVM_Shadow_Memory_Size = vm.Get_KVM_Shadow_Memory_Size();

	Init_Graphic_Mode = vm.Get_Init_Graphic_Mode();

	No_Frame = vm.Use_No_Frame();
	Alt_Grab = vm.Use_Alt_Grab();
	No_Quit = vm.Use_No_Quit();
	Portrait = vm.Use_Portrait();
	Show_Cursor = vm.Use_Show_Cursor();
	Curses = vm.Use_Curses();
	RTC_TD_Hack = vm.Use_RTC_TD_Hack();

	Start_Date = vm.Use_Start_Date();
	Start_DateTime = vm.Get_Start_Date();

	SPICE = vm.Get_SPICE();

	VNC = vm.Use_VNC();
	VNC_Socket_Mode = vm.Get_VNC_Socket_Mode();
	VNC_Unix_Socket_Path = vm.Get_VNC_Unix_Socket_Path();
	VNC_Display_Number = vm.Get_VNC_Display_Number();
	VNC_Password = vm.Use_VNC_Password();
	VNC_TLS = vm.Use_VNC_TLS();
	VNC_x509 = vm.Use_VNC_x509();
	VNC_x509_Folder_Path = vm.Get_VNC_x509_Folder_Path();
	VNC_x509verify = vm.Use_VNC_x509verify();
	VNC_x509verify_Folder_Path = vm.Get_VNC_x509verify_Folder_Path();

	Update_Current_Emulator_Devices();

	return *this;
}

const QString &Virtual_Machine::Get_VM_XML_File_Path() const
{
	return VM_XML_File_Path;
}

void Virtual_Machine::Set_VM_XML_File_Path( const QString &path )
{
	VM_XML_File_Path = path;
}

bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )
{
	VM_XML_File_Path = file_name;
	
	if( file_name.isEmpty() )
	{
		AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
				 "File Name is Empty!" );
		return false;
	}
	
	QDomDocument New_Dom_Document( "AQEMU" );
	QDomProcessingInstruction Pro_Instr = New_Dom_Document.createProcessingInstruction( "xml", "version=\"1.0\" encoding=\"UTF-8\"" );
	New_Dom_Document.appendChild( Pro_Instr );
	QDomElement Root_Element;
	
	if( template_mode )
		Root_Element = New_Dom_Document.createElement( "AQEMU_Template" );
	else
		Root_Element = New_Dom_Document.createElement( "AQEMU" );
	
	Root_Element.setAttribute( "version", "0.8" ); // This is AQEMU Version
	New_Dom_Document.appendChild( Root_Element );
	
	QDomElement VM_Element = New_Dom_Document.createElement( "Virtual_Machine" );
	Root_Element.appendChild( VM_Element );
	
	// Save New VM Data
	QDomElement Dom_Element;
	QDomText Dom_Text;
	
	if( template_mode )
	{
		// Temlate Options
		Dom_Element = New_Dom_Document.createElement( "Template_Options" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number((int)Template_Opts) );
		Dom_Element.appendChild( Dom_Text );
	}
	
	// VM State
	Dom_Element = New_Dom_Document.createElement( "VM_State" );
	VM_Element.appendChild( Dom_Element );
	
	if( template_mode )
	{
		Dom_Text = New_Dom_Document.createTextNode( "Power_Off" );
	}
	else
	{
		switch( State )
		{
			case VM::VMS_Power_Off:
				Dom_Text = New_Dom_Document.createTextNode( "Power_Off" );
				break;
		
			case VM::VMS_Saved:
				Dom_Text = New_Dom_Document.createTextNode( "Saved" );
				break;
			
			default:
				Dom_Text = New_Dom_Document.createTextNode( "Power_Off" );
				break;
		}
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// Icon Path
	Dom_Element = New_Dom_Document.createElement( "Icon_Path" );
	VM_Element.appendChild( Dom_Element );

    QSettings settings;
    QString data_folder = settings.value("AQEMU_Data_Folder", "").toString();
    if ( ! data_folder.isEmpty() && ! Icon_Path.startsWith( QLatin1String( ":/" ) ) )
    {
		const QString native_icon = QDir::toNativeSeparators( Icon_Path );
		const QString native_data = QDir::toNativeSeparators( data_folder );
		if( native_icon.startsWith( native_data, Qt::CaseInsensitive ) )
		{
			QString rel = native_icon.mid( native_data.size() );
			while( rel.startsWith( QLatin1Char( '\\' ) ) || rel.startsWith( QLatin1Char( '/' ) ) )
				rel.remove( 0, 1 );
			Dom_Text = New_Dom_Document.createTextNode( QDir::fromNativeSeparators( rel ) );
		}
		else
			Dom_Text = New_Dom_Document.createTextNode( Icon_Path );
    }
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( Icon_Path );
	}
	Dom_Element.appendChild( Dom_Text );
	
	// Screenshot Path
	Dom_Element = New_Dom_Document.createElement( "Screenshot_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Screenshot_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// Machine Name
	Dom_Element = New_Dom_Document.createElement( "Machine_Name" );
	VM_Element.appendChild( Dom_Element );
	
	if( template_mode )
		Dom_Text = New_Dom_Document.createTextNode( Template_Name );
	else
		Dom_Text = New_Dom_Document.createTextNode( Machine_Name );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Emulator Name
	Dom_Element = New_Dom_Document.createElement( "Emulator_Name" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Current_Emulator.Get_Name() );
	Dom_Element.appendChild( Dom_Text );
	
	// Emulator Type (legacy name) = now Machine_Accelerator
	Dom_Element = New_Dom_Document.createElement( "Machine_Accelerator" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode(
		VM::Accel_To_String( Machine_Accelerator, Launch_Via_WSL ) );
	Dom_Element.appendChild( Dom_Text );
	
	// Computer Type
	Dom_Element = New_Dom_Document.createElement( "Computer_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Computer_Type );
	Dom_Element.appendChild( Dom_Text );
	
	// Machine Type
	Dom_Element = New_Dom_Document.createElement( "Machine_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Machine_Type );
	Dom_Element.appendChild( Dom_Text );
	
	// CPU Type
	Dom_Element = New_Dom_Document.createElement( "CPU_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( CPU_Type );
	Dom_Element.appendChild( Dom_Text );
	
	// SMP_CPU_Count
	Dom_Element = New_Dom_Document.createElement( "SMP_CPU_Count" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SMP.SMP_Count) );
	Dom_Element.appendChild( Dom_Text );
	
	// SMP_Cores
	Dom_Element = New_Dom_Document.createElement( "SMP_Cores" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SMP.SMP_Cores) );
	Dom_Element.appendChild( Dom_Text );
	
	// SMP_Threads
	Dom_Element = New_Dom_Document.createElement( "SMP_Threads" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SMP.SMP_Threads) );
	Dom_Element.appendChild( Dom_Text );
	
	// SMP_Sockets
	Dom_Element = New_Dom_Document.createElement( "SMP_Sockets" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SMP.SMP_Sockets) );
	Dom_Element.appendChild( Dom_Text );
	
	// SMP_MaxCPUs
	Dom_Element = New_Dom_Document.createElement( "SMP_MaxCPUs" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SMP.SMP_MaxCPUs) );
	Dom_Element.appendChild( Dom_Text );
	
	// Keyboard Layout
	Dom_Element = New_Dom_Document.createElement( "Keyboard_Layout" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Keyboard_Layout );
	Dom_Element.appendChild( Dom_Text );
	
	// Create new element
	QDomElement Sec_Element;
	
	// Boot Device
	Dom_Element = New_Dom_Document.createElement( "Boot_Device_Count" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(Boot_Order_List.count()) );
	Dom_Element.appendChild( Dom_Text );
	
	for( int bx = 0; bx < Boot_Order_List.count(); bx++ )
	{
		Dom_Element = New_Dom_Document.createElement( "Boot_Device_" + QString::number(bx) );
		
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		if( Boot_Order_List[bx].Enabled ) Dom_Text = New_Dom_Document.createTextNode( "true" );
		else Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		Sec_Element = New_Dom_Document.createElement( "Type" );
		Dom_Element.appendChild( Sec_Element );
		
		switch( Boot_Order_List[bx].Type )
		{
			case VM::Boot_From_FDA:
				Dom_Text = New_Dom_Document.createTextNode( "FDA" );
				break;
				
			case VM::Boot_From_FDB:
				Dom_Text = New_Dom_Document.createTextNode( "FDB" );
				break;
				
			case VM::Boot_From_CDROM:
				Dom_Text = New_Dom_Document.createTextNode( "CDROM" );
				break;
				
			case VM::Boot_From_HDD:
				Dom_Text = New_Dom_Document.createTextNode( "HDD" );
				break;
				
			case VM::Boot_From_Network1:
				Dom_Text = New_Dom_Document.createTextNode( "Network1" );
				break;
				
			case VM::Boot_From_Network2:
				Dom_Text = New_Dom_Document.createTextNode( "Network2" );
				break;
				
			case VM::Boot_From_Network3:
				Dom_Text = New_Dom_Document.createTextNode( "Network3" );
				break;
				
			case VM::Boot_From_Network4:
				Dom_Text = New_Dom_Document.createTextNode( "Network4" );
				break;
				
			default:
				AQWarning( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
						   "Use Default Boot Device: CD-ROM" );
				Dom_Text = New_Dom_Document.createTextNode( "CDROM" );
				break;
		}
		
		Sec_Element.appendChild( Dom_Text );
		VM_Element.appendChild( Dom_Element );
	}
	
	// Show Boot Menu
	Dom_Element = New_Dom_Document.createElement( "Show_Boot_Menu" );
	VM_Element.appendChild( Dom_Element );
	if( Show_Boot_Menu ) Dom_Text = New_Dom_Document.createTextNode( "true" );
	else Dom_Text = New_Dom_Document.createTextNode( "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Show_Boot_Logo" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Show_Boot_Logo ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Boot_Menu_Seconds" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( Boot_Menu_Seconds ) );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Always_Boot_To_Firmware_Setup" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Always_Boot_To_Firmware_Setup ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	
	// Video_Card
	Dom_Element = New_Dom_Document.createElement( "Video_Card" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Video_Card );
	Dom_Element.appendChild( Dom_Text );

	// Display_Resolution (virtio-gpu EDID: native|auto|WxH)
	Dom_Element = New_Dom_Document.createElement( "Display_Resolution" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Display_Resolution );
	Dom_Element.appendChild( Dom_Text );

	// Mouse / pointer
	Dom_Element = New_Dom_Document.createElement( "Mouse_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Mouse_Type );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Mouse_USB_Controller" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Mouse_USB_Controller );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Mouse_USB_Version" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( Mouse_USB_Version ) );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "SPICE_Agent_Mouse" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE_Agent_Mouse );
	Dom_Element.appendChild( Dom_Text );
	
	// Audio Cards
	Dom_Element = New_Dom_Document.createElement( "Audio_Cards" );
	
	// Audio_sb16
	Sec_Element = New_Dom_Document.createElement( "Audio_sb16" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_sb16 )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_es1370
	Sec_Element = New_Dom_Document.createElement( "Audio_es1370" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_es1370 )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_Adlib
	Sec_Element = New_Dom_Document.createElement( "Audio_Adlib" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_Adlib )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_PC_Speaker
	Sec_Element = New_Dom_Document.createElement( "Audio_PC_Speaker" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_PC_Speaker )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_GUS
	Sec_Element = New_Dom_Document.createElement( "Audio_GUS" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_GUS )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_AC97
	Sec_Element = New_Dom_Document.createElement( "Audio_AC97" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_AC97 )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	VM_Element.appendChild( Dom_Element );
	
	// Audio_HDA
	Sec_Element = New_Dom_Document.createElement( "Audio_HDA" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_HDA )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	VM_Element.appendChild( Dom_Element );
	
	// Audio_cs4231a
	Sec_Element = New_Dom_Document.createElement( "Audio_cs4231a" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Audio_Card.Audio_cs4231a )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_VirtIO
	Sec_Element = New_Dom_Document.createElement( "Audio_VirtIO" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( Audio_Card.Audio_VirtIO ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Audio_USB
	Sec_Element = New_Dom_Document.createElement( "Audio_USB" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( Audio_Card.Audio_USB ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	VM_Element.appendChild( Dom_Element );
	
	// Check Free RAM
	Dom_Element = New_Dom_Document.createElement( "Remove_RAM_Size_Limitation" );
	VM_Element.appendChild( Dom_Element );
	
	if( Remove_RAM_Size_Limitation )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Memory Size ( RAM )
	Dom_Element = New_Dom_Document.createElement( "Memory_Size" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(Memory_Size) );
	Dom_Element.appendChild( Dom_Text );
	
	// Fullscreen
	Dom_Element = New_Dom_Document.createElement( "Fullscreen" );
	VM_Element.appendChild( Dom_Element );
	
	if( Fullscreen )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Win2K_Hack
	Dom_Element = New_Dom_Document.createElement( "Win2K_Hack" );
	VM_Element.appendChild( Dom_Element );
	
	if( Win2K_Hack )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Localtime
	Dom_Element = New_Dom_Document.createElement( "Local_Time" );
	VM_Element.appendChild( Dom_Element );
	
	if( Local_Time )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Check FDD Boot Sector
	Dom_Element = New_Dom_Document.createElement( "Check_FDD_Boot_Sector" );
	VM_Element.appendChild( Dom_Element );
	
	if( Check_FDD_Boot_Sector )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// ACPI
	Dom_Element = New_Dom_Document.createElement( "ACPI" );
	VM_Element.appendChild( Dom_Element );
	
	if( ACPI )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Snapshot_Mode
	Dom_Element = New_Dom_Document.createElement( "Snapshot_Mode" );
	VM_Element.appendChild( Dom_Element );
	
	if( Snapshot_Mode )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Start_CPU
	Dom_Element = New_Dom_Document.createElement( "Start_CPU" );
	VM_Element.appendChild( Dom_Element );
	
	if( Start_CPU )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// No_Reboot
	Dom_Element = New_Dom_Document.createElement( "No_Reboot" );
	VM_Element.appendChild( Dom_Element );
	
	if( No_Reboot )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// No_Shutdown
	Dom_Element = New_Dom_Document.createElement( "No_Shutdown" );
	VM_Element.appendChild( Dom_Element );
	
	if( No_Shutdown )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Floppy's and CD-ROM
	if( template_mode &&
		! (Template_Opts & Create_Template_Window::Template_Save_FDD_CD) )
	{
		// Floppy 0
		Dom_Element = New_Dom_Document.createElement( "FD0" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// Floppy 1
		Dom_Element = New_Dom_Document.createElement( "FD1" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// CD-ROM
		Dom_Element = New_Dom_Document.createElement( "CD_ROM" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
	}
	else
	{
		// Floppy 0
		Dom_Element = New_Dom_Document.createElement( "FD0" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		if( FD0.Get_Enabled() ) Dom_Text = New_Dom_Document.createTextNode( "true" );
		else Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( FD0.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, FD0.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// Floppy 1
		Dom_Element = New_Dom_Document.createElement( "FD1" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		if( FD1.Get_Enabled() ) Dom_Text = New_Dom_Document.createTextNode( "true" );
		else Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( FD1.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, FD1.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// CD-ROM
		Dom_Element = New_Dom_Document.createElement( "CD_ROM" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		if( CD_ROM.Get_Enabled() ) Dom_Text = New_Dom_Document.createTextNode( "true" );
		else Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( CD_ROM.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, CD_ROM.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
	}
	
	if( template_mode &&
		! (Template_Opts & Create_Template_Window::Template_Save_HDD) )
	{
		// HDA
		Dom_Element = New_Dom_Document.createElement( "HDA" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDB
		Dom_Element = New_Dom_Document.createElement( "HDB" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDC
		Dom_Element = New_Dom_Document.createElement( "HDC" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDD
		Dom_Element = New_Dom_Document.createElement( "HDD" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, VM_Native_Storage_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
	}
	else
	{
		// HDA
		Dom_Element = New_Dom_Document.createElement( "HDA" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		
		if( HDA.Get_Enabled() )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( HDA.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, HDA.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDB
		Dom_Element = New_Dom_Document.createElement( "HDB" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		
		if( HDB.Get_Enabled() )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( HDB.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, HDB.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDC
		Dom_Element = New_Dom_Document.createElement( "HDC" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		
		if( HDC.Get_Enabled() )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( HDC.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, HDC.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
		
		// HDD
		Dom_Element = New_Dom_Document.createElement( "HDD" );
		
		// Enabled
		Sec_Element = New_Dom_Document.createElement( "Enabled" );
		Dom_Element.appendChild( Sec_Element );
		
		if( HDD.Get_Enabled() )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Sec_Element.appendChild( Dom_Text );
		
		// Image File Name
		Sec_Element = New_Dom_Document.createElement( "Image_File_Name" );
		Dom_Element.appendChild( Sec_Element );
		Dom_Text = New_Dom_Document.createTextNode( HDD.Get_File_Name() );
		Sec_Element.appendChild( Dom_Text );
		
		// Nativ Device
        Sec_Element = New_Dom_Document.createElement( "Native_Device" );
        Save_VM_Native_Storage_Device( New_Dom_Document, Sec_Element, HDD.Get_Native_Device() );
		Dom_Element.appendChild( Sec_Element );
		
		VM_Element.appendChild( Dom_Element );
	}
	
	// Storage Devices
	if( Get_Current_Emulator_Devices()->PSO_Drive &&
	    (template_mode == false || (template_mode == true && Template_Opts & Create_Template_Window::Template_Save_HDD)) )
	{
		// Storage Device Count
		Dom_Element = New_Dom_Document.createElement( "Storage_Device_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Storage_Devices.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int sx = 0; sx < Storage_Devices.count(); ++sx )
		{
			Dom_Element = New_Dom_Document.createElement( "Storage_Device_" + QString::number(sx) );
            Save_VM_Native_Storage_Device( New_Dom_Document, Dom_Element, Storage_Devices[sx] );
			VM_Element.appendChild( Dom_Element );
		}
	}
	else
	{
		// Not Devices
		Dom_Element = New_Dom_Document.createElement( "Storage_Device_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
	}

	// Shared Folders
	if( true /*(template_mode == false || (template_mode == true && Template_Opts & Create_Template_Window::Template_Save_Shared_Folders)) //TODO: not using template mode, not sure if it's needed */ )
	{
		// Storage Device Count
		Dom_Element = New_Dom_Document.createElement( "Shared_Folder_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Shared_Folders.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int sx = 0; sx < Shared_Folders.count(); ++sx )
		{
			Dom_Element = New_Dom_Document.createElement( "Shared_Folder_" + QString::number(sx) );
			Save_VM_Shared_Folder( New_Dom_Document, Dom_Element, Shared_Folders[sx] );
			VM_Element.appendChild( Dom_Element );
		}
	} /*
	else
	{
		// Not Devices
		Dom_Element = New_Dom_Document.createElement( "Shared_Folders_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
	}*/
	
	// Snapshots
	if( template_mode )
	{
		// Snapshots Count
		Dom_Element = New_Dom_Document.createElement( "Snapshots_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "0" );
		Dom_Element.appendChild( Dom_Text );
	}
	else
	{
		// Snapshots Count
		Dom_Element = New_Dom_Document.createElement( "Snapshots_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Snapshots.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int sx = 0; sx < Snapshots.count(); ++sx )
		{
			Dom_Element = New_Dom_Document.createElement( "Snapshot_" + QString::number(sx) );
			
			// Tag
			Sec_Element = New_Dom_Document.createElement( "Tag" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Snapshots[sx].Get_Tag() );
			Sec_Element.appendChild( Dom_Text );
			
			// Name
			Sec_Element = New_Dom_Document.createElement( "Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Snapshots[sx].Get_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// Description
			Sec_Element = New_Dom_Document.createElement( "Description" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Snapshots[sx].Get_Description() );
			Sec_Element.appendChild( Dom_Text );
			
			// END
			VM_Element.appendChild( Dom_Element );
		}
	}
	
	// Network
	if( template_mode &&
		! (Template_Opts & Create_Template_Window::Template_Save_Network) )
	{
		// Use Network
		Dom_Element = New_Dom_Document.createElement( "Use_Network" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Dom_Element.appendChild( Dom_Text );
		
        // Use Native_Network
        Dom_Element = New_Dom_Document.createElement( "Native_Network" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Dom_Element.appendChild( Dom_Text );
		
		// Use Redirections
		Dom_Element = New_Dom_Document.createElement( "Use_Redirections" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "false" );
		Dom_Element.appendChild( Dom_Text );
		
		// Network Cards Count
		Dom_Element = New_Dom_Document.createElement( "Network_Cards_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
		
		// Network Cards Count
        Dom_Element = New_Dom_Document.createElement( "Network_Cards_Native_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
		
		// Redirections count
		Dom_Element = New_Dom_Document.createElement( "Redirections_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
		
		// TFTP Prefix
		Dom_Element = New_Dom_Document.createElement( "TFTP_Prefix" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Dom_Element.appendChild( Dom_Text );
		
		// SMB Directory
		Dom_Element = New_Dom_Document.createElement( "SMB_Directory" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( "" );
		Dom_Element.appendChild( Dom_Text );
	}
	else
	{
		// Use Network
		Dom_Element = New_Dom_Document.createElement( "Use_Network" );
		VM_Element.appendChild( Dom_Element );
		
		if( Use_Network )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Dom_Element.appendChild( Dom_Text );
		
		// Use Redirections
		Dom_Element = New_Dom_Document.createElement( "Use_Redirections" );
		VM_Element.appendChild( Dom_Element );
		
		if( Use_Redirections )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Dom_Element.appendChild( Dom_Text );
		
		// Network Cards Count
		Dom_Element = New_Dom_Document.createElement( "Network_Cards_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int nx = 0; nx < Network_Cards.count(); nx++ )
		{
			Dom_Element = New_Dom_Document.createElement( "Network_Card_" + QString::number(nx) );
			
			// Card Model
			Sec_Element = New_Dom_Document.createElement( "Card_Model" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_Card_Model() );
			Sec_Element.appendChild( Dom_Text );
			
			// Network Mode
			Sec_Element = New_Dom_Document.createElement( "Network_Mode" );
			Dom_Element.appendChild( Sec_Element );
			
			switch( Network_Cards[nx].Get_Net_Mode() )
			{
				case VM::Net_Mode_None:
					Dom_Text = New_Dom_Document.createTextNode( "None" );
					break;
				
				case VM::Net_Mode_Usermode:
					Dom_Text = New_Dom_Document.createTextNode( "Usermode" );
					break;
				
				case VM::Net_Mode_Tuntap:
					Dom_Text = New_Dom_Document.createTextNode( "Tuntap" );
					break;
				
				case VM::Net_Mode_Tuntapfd:
					Dom_Text = New_Dom_Document.createTextNode( "Tuntapfd" );
					break;
				
				case VM::Net_Mode_Tcplisten:
					Dom_Text = New_Dom_Document.createTextNode( "Tcplisten" );
					break;
				
				case VM::Net_Mode_Tcpfd:
					Dom_Text = New_Dom_Document.createTextNode( "Tcpfd" );
					break;
				
				case VM::Net_Mode_Tcpconnect:
					Dom_Text = New_Dom_Document.createTextNode( "Tcpconnect" );
					break;
				
				case VM::Net_Mode_Multicast:
					Dom_Text = New_Dom_Document.createTextNode( "Multicast" );
					break;
				
				case VM::Net_Mode_Multicastfd:
					Dom_Text = New_Dom_Document.createTextNode( "Multicastfd" );
					break;
				
				default:
					Dom_Text = New_Dom_Document.createTextNode( "Dummy" );
					break;
			}
			
			Sec_Element.appendChild( Dom_Text );
			
			// Hostname
			Sec_Element = New_Dom_Document.createElement( "Hostname" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_Hostname() );
			Sec_Element.appendChild( Dom_Text );
			
			// IP Address
			Sec_Element = New_Dom_Document.createElement( "IP_Address" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_IP_Address() );
			Sec_Element.appendChild( Dom_Text );
			
			// MAC Address
			Sec_Element = New_Dom_Document.createElement( "MAC_Address" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_MAC_Address() );
			Sec_Element.appendChild( Dom_Text );
			
			// Port
			Sec_Element = New_Dom_Document.createElement( "Port" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards[nx].Get_Port()) );
			Sec_Element.appendChild( Dom_Text );
			
			// VLAN
			Sec_Element = New_Dom_Document.createElement( "VLAN" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards[nx].Get_VLAN()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Use TUN TAP Script
			Sec_Element = New_Dom_Document.createElement( "Use_TUN_TAP_Script" );
			Dom_Element.appendChild( Sec_Element );
			
			if( Network_Cards[nx].Get_Use_TUN_TAP_Script() )
				Dom_Text = New_Dom_Document.createTextNode( "true" );
			else
				Dom_Text = New_Dom_Document.createTextNode( "false" );
			
			Sec_Element.appendChild( Dom_Text );
			
			// TUN TAP Script
			Sec_Element = New_Dom_Document.createElement( "TUN_TAP_Script" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_TUN_TAP_Script() );
			Sec_Element.appendChild( Dom_Text );
			
			// Interface Name
			Sec_Element = New_Dom_Document.createElement( "Interface_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards[nx].Get_Interface_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// File Descriptor
			Sec_Element = New_Dom_Document.createElement( "File_Descriptor" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards[nx].Get_File_Descriptor()) );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
		}
		
        // Use Native_Network
        Dom_Element = New_Dom_Document.createElement( "Native_Network" );
		VM_Element.appendChild( Dom_Element );
		
        if( Native_Network )
			Dom_Text = New_Dom_Document.createTextNode( "true" );
		else
			Dom_Text = New_Dom_Document.createTextNode( "false" );
		
		Dom_Element.appendChild( Dom_Text );
		
		// Nativ Network Card
		// Network Cards Count
        Dom_Element = New_Dom_Document.createElement( "Network_Cards_Native_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int nx = 0; nx < Network_Cards_Nativ.count(); nx++ )
		{
            Dom_Element = New_Dom_Document.createElement( "Network_Card_Native_" + QString::number(nx) );
			
			Sec_Element = New_Dom_Document.createElement( "Network_Type" );
			Dom_Element.appendChild( Sec_Element );
			
			switch( Network_Cards_Nativ[nx].Get_Network_Type() )
			{
                case VM::Net_Mode_Native_NIC:
					Dom_Text = New_Dom_Document.createTextNode( "NIC" );
					break;
					
                case VM::Net_Mode_Native_User:
					Dom_Text = New_Dom_Document.createTextNode( "User" );
					break;
					
                case VM::Net_Mode_Native_Chanel:
					Dom_Text = New_Dom_Document.createTextNode( "Chanel" );
                    break;

                case VM::Net_Mode_Native_Bridge:
                    Dom_Text = New_Dom_Document.createTextNode( "Bridge" );
                    break;

                case VM::Net_Mode_Native_TAP:
					Dom_Text = New_Dom_Document.createTextNode( "TAP" );
					break;
					
                case VM::Net_Mode_Native_Socket:
					Dom_Text = New_Dom_Document.createTextNode( "Socket" );
					break;
					
                case VM::Net_Mode_Native_MulticastSocket:
					Dom_Text = New_Dom_Document.createTextNode( "MulticastSocket" );
					break;
					
                case VM::Net_Mode_Native_VDE:
					Dom_Text = New_Dom_Document.createTextNode( "VDE" );
					break;
					
                case VM::Net_Mode_Native_Dump:
					Dom_Text = New_Dom_Document.createTextNode( "Dump" );
					break;
					
				default:
					AQWarning( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
							   "Invalid Network Type. Use Default: User" );
					Dom_Text = New_Dom_Document.createTextNode( "User" );
					break;
			}
			
			Sec_Element.appendChild( Dom_Text );
			
			// Card_Model
			Sec_Element = New_Dom_Document.createElement( "Card_Model" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Card_Model() );
			Sec_Element.appendChild( Dom_Text );
			
			// MAC_Address
			Sec_Element = New_Dom_Document.createElement( "Use_MAC_Address" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_MAC_Address() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "MAC_Address" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_MAC_Address() );
			Sec_Element.appendChild( Dom_Text );
			
			// VLAN
			Sec_Element = New_Dom_Document.createElement( "Use_VLAN" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_VLAN() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "VLAN" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_VLAN()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Name
			Sec_Element = New_Dom_Document.createElement( "Use_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Name() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// Hostname
			Sec_Element = New_Dom_Document.createElement( "Use_Hostname" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Hostname() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Hostname" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Hostname() );
			Sec_Element.appendChild( Dom_Text );
			
			// PortDev
			Sec_Element = New_Dom_Document.createElement( "PortDev" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_PortDev() );
			Sec_Element.appendChild( Dom_Text );
			
			// File_Descriptor
			Sec_Element = New_Dom_Document.createElement( "Use_File_Descriptor" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_File_Descriptor() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "File_Descriptor" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_File_Descriptor()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Interface_Name
			Sec_Element = New_Dom_Document.createElement( "Use_Interface_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Interface_Name() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Interface_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Interface_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// Bridge_Name
			Sec_Element = New_Dom_Document.createElement( "Use_Bridge_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Bridge_Name() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );

			Sec_Element = New_Dom_Document.createElement( "Bridge_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Bridge_Name() );
			Sec_Element.appendChild( Dom_Text );

			// TUN_TAP_Script
			Sec_Element = New_Dom_Document.createElement( "Use_TUN_TAP_Script" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_TUN_TAP_Script() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "TUN_TAP_Script" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_TUN_TAP_Script() );
			Sec_Element.appendChild( Dom_Text );
			
			// TUN_TAP_Down_Script
			Sec_Element = New_Dom_Document.createElement( "Use_TUN_TAP_Down_Script" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_TUN_TAP_Down_Script() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "TUN_TAP_Down_Script" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_TUN_TAP_Down_Script() );
			Sec_Element.appendChild( Dom_Text );
			
			// Bridge_Helper
			Sec_Element = New_Dom_Document.createElement( "Use_Bridge_Helper" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Bridge_Helper() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );

			Sec_Element = New_Dom_Document.createElement( "Bridge_Helper" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Bridge_Helper() );
			Sec_Element.appendChild( Dom_Text );

			// Listen
			Sec_Element = New_Dom_Document.createElement( "Use_Listen" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Listen() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Listen" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Listen() );
			Sec_Element.appendChild( Dom_Text );
			
			// Connect
			Sec_Element = New_Dom_Document.createElement( "Use_Connect" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Connect() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Connect" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Connect() );
			Sec_Element.appendChild( Dom_Text );
			
			// MCast
			Sec_Element = New_Dom_Document.createElement( "Use_MCast" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_MCast() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "MCast" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_MCast() );
			Sec_Element.appendChild( Dom_Text );
			
			// Sock
			Sec_Element = New_Dom_Document.createElement( "Use_Sock" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Sock() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Sock" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Sock() );
			Sec_Element.appendChild( Dom_Text );
			
			// Port
			Sec_Element = New_Dom_Document.createElement( "Use_Port" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Port() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Port" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_Port()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Group
			Sec_Element = New_Dom_Document.createElement( "Use_Group" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Group() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Group" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Group() );
			Sec_Element.appendChild( Dom_Text );
			
			// Mode
			Sec_Element = New_Dom_Document.createElement( "Use_Mode" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Mode() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Mode" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Mode() );
			Sec_Element.appendChild( Dom_Text );
			
			// File
			Sec_Element = New_Dom_Document.createElement( "Use_File" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_File() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "File" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_File() );
			Sec_Element.appendChild( Dom_Text );
			
			// Len
			Sec_Element = New_Dom_Document.createElement( "Use_Len" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Len() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Len" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_Len()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Addr
			Sec_Element = New_Dom_Document.createElement( "Use_Addr" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Addr() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Addr" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Addr() );
			Sec_Element.appendChild( Dom_Text );
			
			// Vectors
			Sec_Element = New_Dom_Document.createElement( "Use_Vectors" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Vectors() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Vectors" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_Vectors()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Net
			Sec_Element = New_Dom_Document.createElement( "Use_Net" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Net() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Net" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Net() );
			Sec_Element.appendChild( Dom_Text );
			
			// Host
			Sec_Element = New_Dom_Document.createElement( "Use_Host" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Host() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Host" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Host() );
			Sec_Element.appendChild( Dom_Text );
			
			// Restrict
			Sec_Element = New_Dom_Document.createElement( "Use_Restrict" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Restrict() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Restrict" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Restrict() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			// DHCPstart
			Sec_Element = New_Dom_Document.createElement( "Use_DHCPstart" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_DHCPstart() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "DHCPstart" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_DHCPstart() );
			Sec_Element.appendChild( Dom_Text );
			
			// DNS
			Sec_Element = New_Dom_Document.createElement( "Use_DNS" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_DNS() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "DNS" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_DNS() );
			Sec_Element.appendChild( Dom_Text );
			
			// Tftp
			Sec_Element = New_Dom_Document.createElement( "Use_Tftp" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Tftp() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Tftp" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Tftp() );
			Sec_Element.appendChild( Dom_Text );
			
			// Bootfile
			Sec_Element = New_Dom_Document.createElement( "Use_Bootfile" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Bootfile() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Bootfile" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_Bootfile() );
			Sec_Element.appendChild( Dom_Text );
			
			// HostFwd
			Sec_Element = New_Dom_Document.createElement( "Use_HostFwd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_HostFwd() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "HostFwd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_HostFwd() );
			Sec_Element.appendChild( Dom_Text );
			
			// GuestFwd
			Sec_Element = New_Dom_Document.createElement( "Use_GuestFwd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_GuestFwd() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "GuestFwd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_GuestFwd() );
			Sec_Element.appendChild( Dom_Text );
			
			// SMB
			Sec_Element = New_Dom_Document.createElement( "Use_SMB" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_SMB() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "SMB" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_SMB() );
			Sec_Element.appendChild( Dom_Text );
			
			// SMBserver
			Sec_Element = New_Dom_Document.createElement( "Use_SMBserver" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_SMBserver() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "SMBserver" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_SMBserver() );
			Sec_Element.appendChild( Dom_Text );
			
			// Sndbuf
			Sec_Element = New_Dom_Document.createElement( "Use_Sndbuf" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_Sndbuf() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "Sndbuf" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_Sndbuf()) );
			Sec_Element.appendChild( Dom_Text );
			
			// VNet_hdr
			Sec_Element = New_Dom_Document.createElement( "Use_VNet_hdr" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_VNet_hdr() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "VNet_hdr" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_VNet_hdr() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			// VHost
			Sec_Element = New_Dom_Document.createElement( "Use_VHost" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_VHost() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "VHost" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Get_VHost() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			// VHostFd
			Sec_Element = New_Dom_Document.createElement( "Use_VHostFd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Cards_Nativ[nx].Use_VHostFd() ? "yes" : "no" );
			Sec_Element.appendChild( Dom_Text );
			
			Sec_Element = New_Dom_Document.createElement( "VHostFd" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Cards_Nativ[nx].Get_VHostFd()) );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
		}
		
		// Redirections count
		Dom_Element = New_Dom_Document.createElement( "Redirections_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Redirections.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		// Network Redirections
		for( int rx = 0; rx < Network_Redirections.count(); rx++ )
		{
			Dom_Element = New_Dom_Document.createElement( "Network_Redirections_" + QString::number(rx) );
			
			// Protocol
			Sec_Element = New_Dom_Document.createElement( "Protocol" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Redirections[rx].Get_Protocol() );
			Sec_Element.appendChild( Dom_Text );
			
			// Host Port
			Sec_Element = New_Dom_Document.createElement( "Host_Port" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Redirections[rx].Get_Host_Port()) );
			Sec_Element.appendChild( Dom_Text );
			
			// Guest IP
			Sec_Element = New_Dom_Document.createElement( "Guest_IP" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Network_Redirections[rx].Get_Guest_IP() );
			Sec_Element.appendChild( Dom_Text );
			
			// Guest Port
			Sec_Element = New_Dom_Document.createElement( "Guest_Port" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( QString::number(Network_Redirections[rx].Get_Guest_Port()) );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
		}
		
		// TFTP Prefix
		Dom_Element = New_Dom_Document.createElement( "TFTP_Prefix" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( TFTP_Prefix );
		Dom_Element.appendChild( Dom_Text );
		
		// SMB Directory
		Dom_Element = New_Dom_Document.createElement( "SMB_Directory" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( SMB_Directory );
		Dom_Element.appendChild( Dom_Text );
	}
	
	if( template_mode &&
		! (Template_Opts & Create_Template_Window::Template_Save_Ports) )
	{
		// Serial Port
		Dom_Element = New_Dom_Document.createElement( "Serial_Ports_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
		
		// Parallel Port
		Dom_Element = New_Dom_Document.createElement( "Parallel_Ports_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
		
		// USB Ports
		Dom_Element = New_Dom_Document.createElement( "USB_Ports_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(0) );
		Dom_Element.appendChild( Dom_Text );
	}
	else
	{
		// Serial Port
		Dom_Element = New_Dom_Document.createElement( "Serial_Port_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Serial_Ports.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int px = 0; px < Serial_Ports.count(); px++ )
		{
			Dom_Element = New_Dom_Document.createElement( "Serial_Port_" + QString::number(px) );
			
			// Port Redirection
			Sec_Element = New_Dom_Document.createElement( "Port_Redirection" );
			Dom_Element.appendChild( Sec_Element );
			
			switch( Serial_Ports[px].Get_Port_Redirection() )
			{
				case VM::PR_vc:
					Dom_Text = New_Dom_Document.createTextNode( "vc" );
					break;
				
				case VM::PR_pty:
					Dom_Text = New_Dom_Document.createTextNode( "pty" );
					break;
				
				case VM::PR_none:
					Dom_Text = New_Dom_Document.createTextNode( "none" );
					break;
				
				case VM::PR_null:
					Dom_Text = New_Dom_Document.createTextNode( "null" );
					break;
				
				case VM::PR_dev:
					Dom_Text = New_Dom_Document.createTextNode( "dev" );
					break;
				
				case VM::PR_file:
					Dom_Text = New_Dom_Document.createTextNode( "file" );
					break;
				
				case VM::PR_stdio:
					Dom_Text = New_Dom_Document.createTextNode( "stdio" );
					break;
				
				case VM::PR_pipe:
					Dom_Text = New_Dom_Document.createTextNode( "pipe" );
					break;
				
				case VM::PR_udp:
					Dom_Text = New_Dom_Document.createTextNode( "udp" );
					break;
				
				case VM::PR_tcp:
					Dom_Text = New_Dom_Document.createTextNode( "tcp" );
					break;
				
				case VM::PR_telnet:
					Dom_Text = New_Dom_Document.createTextNode( "telnet" );
					break;
				
				case VM::PR_unix:
					Dom_Text = New_Dom_Document.createTextNode( "unix" );
					break;
					
				case VM::PR_com:
					Dom_Text = New_Dom_Document.createTextNode( "com" );
					break;
					
				case VM::PR_msmouse:
					Dom_Text = New_Dom_Document.createTextNode( "msmouse" );
					break;
					
				case VM::PR_mon:
					Dom_Text = New_Dom_Document.createTextNode( "mon" );
					break;
					
				case VM::PR_braille:
					Dom_Text = New_Dom_Document.createTextNode( "braille" );
					break;
				
				default:
					Dom_Text = New_Dom_Document.createTextNode( "Default" );
					break;
			}
			
			Sec_Element.appendChild( Dom_Text );
			
			// Parametrs Line
			Sec_Element = New_Dom_Document.createElement( "Parametrs" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Serial_Ports[px].Get_Parametrs_Line() );
			Sec_Element.appendChild( Dom_Text );
		
			VM_Element.appendChild( Dom_Element );
		}
		
		// Parallel Port
		Dom_Element = New_Dom_Document.createElement( "Parallel_Port_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(Parallel_Ports.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		for( int px = 0; px < Parallel_Ports.count(); px++ )
		{
			Dom_Element = New_Dom_Document.createElement( "Parallel_Port_" + QString::number(px) );
			
			// Port Redirection
			Sec_Element = New_Dom_Document.createElement( "Port_Redirection" );
			Dom_Element.appendChild( Sec_Element );
			
			switch( Parallel_Ports[px].Get_Port_Redirection() )
			{
				case VM::PR_vc:
					Dom_Text = New_Dom_Document.createTextNode( "vc" );
					break;
				
				case VM::PR_pty:
					Dom_Text = New_Dom_Document.createTextNode( "pty" );
					break;
				
				case VM::PR_none:
					Dom_Text = New_Dom_Document.createTextNode( "none" );
					break;
				
				case VM::PR_null:
					Dom_Text = New_Dom_Document.createTextNode( "null" );
					break;
				
				case VM::PR_dev:
					Dom_Text = New_Dom_Document.createTextNode( "dev" );
					break;
					
				case VM::PR_file:
					Dom_Text = New_Dom_Document.createTextNode( "file" );
					break;
				
				case VM::PR_stdio:
					Dom_Text = New_Dom_Document.createTextNode( "stdio" );
					break;
				
				case VM::PR_pipe:
					Dom_Text = New_Dom_Document.createTextNode( "pipe" );
					break;
				
				case VM::PR_udp:
					Dom_Text = New_Dom_Document.createTextNode( "udp" );
					break;
				
				case VM::PR_tcp:
					Dom_Text = New_Dom_Document.createTextNode( "tcp" );
					break;
				
				case VM::PR_telnet:
					Dom_Text = New_Dom_Document.createTextNode( "telnet" );
					break;
				
				case VM::PR_unix:
					Dom_Text = New_Dom_Document.createTextNode( "unix" );
					break;
				
				case VM::PR_com:
					Dom_Text = New_Dom_Document.createTextNode( "com" );
					break;
					
				case VM::PR_msmouse:
					Dom_Text = New_Dom_Document.createTextNode( "msmouse" );
					break;
					
				case VM::PR_mon:
					Dom_Text = New_Dom_Document.createTextNode( "mon" );
					break;
					
				case VM::PR_braille:
					Dom_Text = New_Dom_Document.createTextNode( "braille" );
					break;
					
				default:
					Dom_Text = New_Dom_Document.createTextNode( "Default" );
					break;
			}
			
			Sec_Element.appendChild( Dom_Text );
			
			// Parametrs Line
			Sec_Element = New_Dom_Document.createElement( "Parametrs" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( Parallel_Ports[px].Get_Parametrs_Line() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
		}
		
		// USB Ports
		Dom_Element = New_Dom_Document.createElement( "USB_Hub" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( USB_Hub ? "true" : "false" );
		Dom_Element.appendChild( Dom_Text );
		
		Dom_Element = New_Dom_Document.createElement( "USB_Ports_Count" );
		VM_Element.appendChild( Dom_Element );
		Dom_Text = New_Dom_Document.createTextNode( QString::number(USB_Ports.count()) );
		Dom_Element.appendChild( Dom_Text );
		
		// USB Devices
		for( int ux = 0; ux < USB_Ports.count(); ++ux )
		{
			Dom_Element = New_Dom_Document.createElement( "USB_Port_" + QString::number(ux) );
			
			// Use Host Device
			Sec_Element = New_Dom_Document.createElement( "Use_Host_Device" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Use_Host_Device() ? "true" : "false" );
			Sec_Element.appendChild( Dom_Text );
			
			// Manufacturer Name
			Sec_Element = New_Dom_Document.createElement( "Manufacturer_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Manufacturer_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// Product Name
			Sec_Element = New_Dom_Document.createElement( "Product_Name" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Product_Name() );
			Sec_Element.appendChild( Dom_Text );
			
			// Vendor_ID
			Sec_Element = New_Dom_Document.createElement( "Vendor_ID" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Vendor_ID() );
			Sec_Element.appendChild( Dom_Text );
			
			// Product_ID
			Sec_Element = New_Dom_Document.createElement( "Product_ID" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Product_ID() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// Bus
			Sec_Element = New_Dom_Document.createElement( "Bus" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Bus() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// Addr
			Sec_Element = New_Dom_Document.createElement( "Addr" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Addr() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// Path
			Sec_Element = New_Dom_Document.createElement( "Path" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_DevPath() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// Serial Number
			Sec_Element = New_Dom_Document.createElement( "Serial_Number" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Serial_Number() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// Speed
			Sec_Element = New_Dom_Document.createElement( "Speed" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( USB_Ports[ux].Get_Speed() );
			Sec_Element.appendChild( Dom_Text );
			
			VM_Element.appendChild( Dom_Element );
			
			// QEMU USB Devices
			bool usb_k, usb_m, usb_t, usb_wt, usb_b;
			usb_k = usb_m = usb_t = usb_wt = usb_b = false;
			USB_Ports[ux].Get_USB_QEMU_Devices( usb_k, usb_m, usb_t, usb_wt, usb_b );
			
			// Keyboard
			Dom_Element = New_Dom_Document.createElement( "USB_Keyboard" );
			VM_Element.appendChild( Dom_Element );
			Dom_Text = New_Dom_Document.createTextNode( usb_k ? "true" : "false" );
			Dom_Element.appendChild( Dom_Text );
			
			// Mouse
			Dom_Element = New_Dom_Document.createElement( "USB_Mouse" );
			VM_Element.appendChild( Dom_Element );
			Dom_Text = New_Dom_Document.createTextNode( usb_m ? "true" : "false" );
			Dom_Element.appendChild( Dom_Text );
			
			// Tablet
			Dom_Element = New_Dom_Document.createElement( "USB_Tablet" );
			VM_Element.appendChild( Dom_Element );
			Dom_Text = New_Dom_Document.createTextNode( usb_t ? "true" : "false" );
			Dom_Element.appendChild( Dom_Text );
			
			// Wacom Tablet
			Dom_Element = New_Dom_Document.createElement( "USB_WacomTablet" );
			VM_Element.appendChild( Dom_Element );
			Dom_Text = New_Dom_Document.createTextNode( usb_wt ? "true" : "false" );
			Dom_Element.appendChild( Dom_Text );
			
			// Braille
			Dom_Element = New_Dom_Document.createElement( "USB_Braille" );
			VM_Element.appendChild( Dom_Element );
			Dom_Text = New_Dom_Document.createTextNode( usb_b ? "true" : "false" );
			Dom_Element.appendChild( Dom_Text );
		}
	}
	
	// Linux Boot
	Dom_Element = New_Dom_Document.createElement( "Linux_Boot" );
	VM_Element.appendChild( Dom_Element );
	
	if( Linux_Boot )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// bzImage Path
	Dom_Element = New_Dom_Document.createElement( "bzImage_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( bzImage_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// Initrd Path
	Dom_Element = New_Dom_Document.createElement( "Initrd_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Initrd_Path );
	Dom_Element.appendChild( Dom_Text );

	// DeviceTree Path
	Dom_Element = New_Dom_Document.createElement( "DeviceTree_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( DeviceTree_Path );
	Dom_Element.appendChild( Dom_Text );

	// App_Kernel_Path
	Dom_Element = New_Dom_Document.createElement( "App_Kernel_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( App_Kernel_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// Kernel Command Line Arguments
	Dom_Element = New_Dom_Document.createElement( "Kernel_ComLine" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Kernel_ComLine );
	Dom_Element.appendChild( Dom_Text );
	
	// Use ROM File
	Dom_Element = New_Dom_Document.createElement( "Use_ROM_File" );
	VM_Element.appendChild( Dom_Element );
	
	if( Use_ROM_File )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// ROM File Path
	Dom_Element = New_Dom_Document.createElement( "ROM_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( ROM_File );
	Dom_Element.appendChild( Dom_Text );
	
	// Use MTDBlock File
	Dom_Element = New_Dom_Document.createElement( "Use_MTDBlock_File" );
	VM_Element.appendChild( Dom_Element );
	
	if( MTDBlock )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// MTDBlock File
	Dom_Element = New_Dom_Document.createElement( "MTDBlock_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( MTDBlock_File );
	Dom_Element.appendChild( Dom_Text );
	
	// Use SecureDigital File
	Dom_Element = New_Dom_Document.createElement( "Use_SecureDigital_File" );
	VM_Element.appendChild( Dom_Element );
	
	if( SecureDigital )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// SecureDigital File
	Dom_Element = New_Dom_Document.createElement( "SecureDigital_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SecureDigital_File );
	Dom_Element.appendChild( Dom_Text );
	
	// Use PFlash File
	Dom_Element = New_Dom_Document.createElement( "Use_PFlash_File" );
	VM_Element.appendChild( Dom_Element );
	
	if( PFlash )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// PFlash File
	Dom_Element = New_Dom_Document.createElement( "PFlash_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( PFlash_File );
	Dom_Element.appendChild( Dom_Text );
	
	// UEFI dual pflash
	Dom_Element = New_Dom_Document.createElement( "Use_UEFI" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( UEFI ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	
	Dom_Element = New_Dom_Document.createElement( "UEFI_CODE_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( UEFI_CODE_File );
	Dom_Element.appendChild( Dom_Text );
	
	Dom_Element = New_Dom_Document.createElement( "UEFI_VARS_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( UEFI_VARS_File );
	Dom_Element.appendChild( Dom_Text );
	
	Dom_Element = New_Dom_Document.createElement( "Use_VirtIO_RNG" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VirtIO_RNG ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	
	Dom_Element = New_Dom_Document.createElement( "Use_VirtIO_Balloon" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VirtIO_Balloon ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	
	Dom_Element = New_Dom_Document.createElement( "Use_VirtIO_Keyboard" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VirtIO_Keyboard ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Win11_Lifecycle_Mode" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VM::Win11_Lifecycle_To_String( Win11_Lifecycle_Mode ) );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Force_TCG" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Force_TCG ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Pass_Through_Gamepads" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Pass_Through_Gamepads ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Emulate_USB_Gamepad" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Emulate_USB_Gamepad ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "No_Defaults" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( No_Defaults ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "RTC_Clock" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( RTC_Clock.isEmpty() ? "host" : RTC_Clock );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Gamepad_Filter_IDs" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Gamepad_Filter_IDs.join( "," ) );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Display_Backend" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Display_Backend );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Use_IOThread" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_IOThread_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Mem_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Mem_Path );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Mem_Prealloc" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Mem_Prealloc ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "UUID" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( UUID );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "BIOS_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( BIOS_File );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Machine_Extra_Props" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Machine_Extra_Props );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Modern_Netdev" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Modern_Netdev ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Use_NUMA" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_NUMA_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "NUMA_Nodes" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( NUMA_Nodes ) );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Watchdog_Model" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Watchdog_Model );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Watchdog_Action" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Watchdog_Action );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "TPM_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( TPM_Type );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "TPM_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( TPM_Path );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Use_Secret_Object" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_Secret_Object_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Secret_ID" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Secret_ID );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Secret_Data" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Secret_Data );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Secret_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Secret_File );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Incoming_URI" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Incoming_URI );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Modern_Chardev" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Modern_Chardev ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Use_Blockdev" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_Blockdev_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Blockdev_Extra_Lines" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Blockdev_Extra_Lines );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Use_SMBIOS_Type0" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_SMBIOS_Type0_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Vendor" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Vendor );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Version" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Version );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Date" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Date );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Use_SMBIOS_Type1" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_SMBIOS_Type1_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Manufacturer" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Manufacturer );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Product" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Product );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Type1_Version" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Type1_Version );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_Serial" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_Serial );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "SMBIOS_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( SMBIOS_File );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "FW_CFG_Lines" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( FW_CFG_Lines );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Audiodev_Backend" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Audiodev_Backend );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Audiodev_Timer_Period" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( Audiodev_Timer_Period ) );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Audio_Use_Host_Defaults" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Audio_Use_Host_Defaults ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "HDA_Codec" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( HDA_Codec );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Audio_Options" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Audio_Options );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Lab_Options" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Lab_Options );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "VirtIO_Sound_Jacks" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( VirtIO_Sound_Jacks ) );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "VirtIO_Sound_Streams" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( VirtIO_Sound_Streams ) );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "VirtIO_Sound_Chmaps" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( VirtIO_Sound_Chmaps ) );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Use_NUMA_Memdev" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_NUMA_Memdev_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "ICount" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( ICount );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Sandbox" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Sandbox );
	Dom_Element.appendChild( Dom_Text );


	Dom_Element = New_Dom_Document.createElement( "Display_Window_Mode" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode(
		Display_Window_Mode.trimmed().isEmpty() ? QStringLiteral( "auto" ) : Display_Window_Mode.trimmed() );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Intel_MacOS_Profile" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Intel_MacOS_Profile ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Use_Apple_SMC" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Use_Apple_SMC_Flag ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Apple_SMC_OSK" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_SMC_OSK );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "OpenCore_Boot_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( OpenCore_Boot_Path );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Mac_Recovery_Image_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Mac_Recovery_Image_Path );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Launch_Via_WSL" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Launch_Via_WSL ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "GPU_Passthrough" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( GPU_Passthrough ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "GPU_PCI_Address" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( GPU_PCI_Address );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "GPU_Audio_PCI_Address" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( GPU_Audio_PCI_Address );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "GPU_ROM_File" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( GPU_ROM_File );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "GPU_Passthrough_Multifunction" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( GPU_Passthrough_Multifunction ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );

	Dom_Element = New_Dom_Document.createElement( "Apple_SoC_Profile" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_SoC_Profile ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_Trustcache_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_Trustcache_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_Ticket_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_Ticket_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_SEP_FW_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_SEP_FW_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_SEP_ROM_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_SEP_ROM_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_SecureROM_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_SecureROM_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_IPSW_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_IPSW_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_Initrd_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_Initrd_Path );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_Nand_Size_GiB" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( Apple_Nand_Size_GiB ) );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_KASLR_Off" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_KASLR_Off ? "true" : "false" );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_USB_Conn_Type" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_USB_Conn_Type );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_USB_Conn_Addr" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Apple_USB_Conn_Addr );
	Dom_Element.appendChild( Dom_Text );
	Dom_Element = New_Dom_Document.createElement( "Apple_USB_Conn_Port" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( Apple_USB_Conn_Port ) );
	Dom_Element.appendChild( Dom_Text );
	{
		Dom_Element = New_Dom_Document.createElement( "Apple_SoC_Images" );
		VM_Element.appendChild( Dom_Element );
		for( auto it = Apple_SoC_Image_Paths.constBegin(); it != Apple_SoC_Image_Paths.constEnd(); ++it )
		{
			if( it.key().trimmed().isEmpty() || it.value().trimmed().isEmpty() )
				continue;
			QDomElement img = New_Dom_Document.createElement( "Image" );
			img.setAttribute( QStringLiteral( "name" ), it.key() );
			QDomText t = New_Dom_Document.createTextNode( it.value() );
			img.appendChild( t );
			Dom_Element.appendChild( img );
		}
	}
	
	// Additional Arguments
	Dom_Element = New_Dom_Document.createElement( "Additional_Args" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Additional_Args );
	Dom_Element.appendChild( Dom_Text );
	
	// Only_User_Args
	Dom_Element = New_Dom_Document.createElement( "Only_User_Args" );
	VM_Element.appendChild( Dom_Element );
	
	if( Only_User_Args )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use_User_Emulator_Binary
	Dom_Element = New_Dom_Document.createElement( "Use_User_Emulator_Binary" );
	VM_Element.appendChild( Dom_Element );
	
	if( Use_User_Emulator_Binary )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Enable KVM
	Dom_Element = New_Dom_Document.createElement( "Enable_KVM" );
	VM_Element.appendChild( Dom_Element );
	
	if( Enable_KVM )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use KVM IRQChip
	Dom_Element = New_Dom_Document.createElement( "Use_KVM_IRQChip" );
	VM_Element.appendChild( Dom_Element );
	
	if( KVM_IRQChip )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use No KVM Pit
	Dom_Element = New_Dom_Document.createElement( "Use_No_KVM_Pit" );
	VM_Element.appendChild( Dom_Element );
	
	if( No_KVM_Pit )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// KVM_Nesting
	Dom_Element = New_Dom_Document.createElement( "Use_KVM_Nesting" );
	VM_Element.appendChild( Dom_Element );
	
	if( KVM_Nesting )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// KVM_No_Pit_Reinjection
	Dom_Element = New_Dom_Document.createElement( "Use_KVM_No_Pit_Reinjection" );
	VM_Element.appendChild( Dom_Element );
	
	if( KVM_No_Pit_Reinjection )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use_KVM_Shadow_Memory
	Dom_Element = New_Dom_Document.createElement( "Use_KVM_Shadow_Memory" );
	VM_Element.appendChild( Dom_Element );
	
	if( KVM_Shadow_Memory )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// KVM_Shadow_Memory_Size
	Dom_Element = New_Dom_Document.createElement( "KVM_Shadow_Memory_Size" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(KVM_Shadow_Memory_Size) );
	Dom_Element.appendChild( Dom_Text );
	
	// Init_Graphic_Mode
	Dom_Element = New_Dom_Document.createElement( "Init_Graphic_Mode" );
	
	// Enabled
	Sec_Element = New_Dom_Document.createElement( "Enabled" );
	Dom_Element.appendChild( Sec_Element );
	
	if( Init_Graphic_Mode.Get_Enabled() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Width
	Sec_Element = New_Dom_Document.createElement( "Width" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(Init_Graphic_Mode.Get_Width()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Height
	Sec_Element = New_Dom_Document.createElement( "Height" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(Init_Graphic_Mode.Get_Height()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Depth
	Sec_Element = New_Dom_Document.createElement( "Depth" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(Init_Graphic_Mode.Get_Depth()) );
	Sec_Element.appendChild( Dom_Text );
	
	VM_Element.appendChild( Dom_Element );
	
	// Use No Frame
	Dom_Element = New_Dom_Document.createElement( "Use_No_Frame" );
	VM_Element.appendChild( Dom_Element );
	
	if( No_Frame )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use Alt Grab
	Dom_Element = New_Dom_Document.createElement( "Use_Alt_Grab" );
	VM_Element.appendChild( Dom_Element );
	
	if( Alt_Grab )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use No Quit
	Dom_Element = New_Dom_Document.createElement( "Use_No_Quit" );
	VM_Element.appendChild( Dom_Element );
	
	if( No_Quit )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use Portrait
	Dom_Element = New_Dom_Document.createElement( "Use_Portrait" );
	VM_Element.appendChild( Dom_Element );
	
	if( Portrait )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use Show_Cursor
	Dom_Element = New_Dom_Document.createElement( "Show_Cursor" );
	VM_Element.appendChild( Dom_Element );
	
	if( Show_Cursor )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use Curses
	Dom_Element = New_Dom_Document.createElement( "Curses" );
	VM_Element.appendChild( Dom_Element );
	
	if( Curses )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use RTC_TD_Hack
	Dom_Element = New_Dom_Document.createElement( "RTC_TD_Hack" );
	VM_Element.appendChild( Dom_Element );
	
	if( RTC_TD_Hack )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Start Date
	Dom_Element = New_Dom_Document.createElement( "Use_Start_Date" );
	VM_Element.appendChild( Dom_Element );
	
	if( Start_Date )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Dom_Element.appendChild( Dom_Text );
	
	// Start_DateTime
	Dom_Element = New_Dom_Document.createElement( "Start_Date" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( Start_DateTime.toString("dd.MM.yyyy HH:mm:ss") );
	Dom_Element.appendChild( Dom_Text );
	
	// SPICE
	Dom_Element = New_Dom_Document.createElement( "SPICE" );
		
	// Use SPICE
	Sec_Element = New_Dom_Document.createElement( "Use_SPICE" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_SPICE() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// GXL_Devices_Count
	Sec_Element = New_Dom_Document.createElement( "GXL_Devices_Count" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SPICE.Get_GXL_Devices_Count()) );
	Sec_Element.appendChild( Dom_Text );
		
	// RAM_Size
	Sec_Element = New_Dom_Document.createElement( "RAM_Size" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SPICE.Get_RAM_Size()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Port
	Sec_Element = New_Dom_Document.createElement( "Port" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SPICE.Get_Port()) );
	Sec_Element.appendChild( Dom_Text );
		
	// Use_SPort
	Sec_Element = New_Dom_Document.createElement( "Use_SPort" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_SPort() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// SPort
	Sec_Element = New_Dom_Document.createElement( "SPort" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(SPICE.Get_SPort()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Use_Hostname
	Sec_Element = New_Dom_Document.createElement( "Use_Hostname" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Hostname() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Hostname
	Sec_Element = New_Dom_Document.createElement( "Hostname" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Get_Hostname() );
	Sec_Element.appendChild( Dom_Text );
	
	// Use_Image_Compression
	Sec_Element = New_Dom_Document.createElement( "Use_Image_Compression" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Image_Compression() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Image_Compression_Type
	Sec_Element = New_Dom_Document.createElement( "Image_Compression_Type" );
	Dom_Element.appendChild( Sec_Element );
	
	switch( SPICE.Get_Image_Compression() )
	{
		case VM::SPICE_IC_Type_on:
			Dom_Text = New_Dom_Document.createTextNode( "on" );
			break;
			
		case VM::SPICE_IC_Type_auto_glz:
			Dom_Text = New_Dom_Document.createTextNode( "auto_glz" );
			break;
			
		case VM::SPICE_IC_Type_auto_lz:
			Dom_Text = New_Dom_Document.createTextNode( "auto_lz" );
			break;
			
		case VM::SPICE_IC_Type_quic:
			Dom_Text = New_Dom_Document.createTextNode( "quic" );
			break;
			
		case VM::SPICE_IC_Type_glz:
			Dom_Text = New_Dom_Document.createTextNode( "glz" );
			break;
			
		case VM::SPICE_IC_Type_lz:
			Dom_Text = New_Dom_Document.createTextNode( "lz" );
			break;
			
		case VM::SPICE_IC_Type_off:
			Dom_Text = New_Dom_Document.createTextNode( "off" );
			break;
			
		default:
			AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
					 "SPICE image compression type invalid!" );
			Dom_Text = New_Dom_Document.createTextNode( "on" );
			break;
	}
	
	Sec_Element.appendChild( Dom_Text );
	
	// Use_Video_Stream_Compression
	Sec_Element = New_Dom_Document.createElement( "Use_Video_Stream_Compression" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Video_Stream_Compression() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Use_Renderer
	Sec_Element = New_Dom_Document.createElement( "Use_Renderer" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Renderer() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Renderers_List
	QDomElement rendererListElement = New_Dom_Document.createElement( "Renderers_List" );
	
	for( int ix = 0; ix < SPICE.Get_Renderer_List().count(); ++ix )
	{
		switch( SPICE.Get_Renderer_List()[ix] )
		{
			case VM::SPICE_Renderer_oglpbuf:
				Sec_Element = New_Dom_Document.createElement( "oglpbuf" );
				break;
				
			case VM::SPICE_Renderer_oglpixmap:
				Sec_Element = New_Dom_Document.createElement( "oglpixmap" );
				break;
				
			case VM::SPICE_Renderer_cairo:
				Sec_Element = New_Dom_Document.createElement( "cairo" );
				break;
				
			default:
				AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
						 "SPICE renderer type invalid!" );
				Sec_Element = New_Dom_Document.createElement( "cairo" );
				break;
		}
		
		rendererListElement.appendChild( Sec_Element );
	}
	
	Dom_Element.appendChild( rendererListElement );
	
	// Use_Playback_Compression
	Sec_Element = New_Dom_Document.createElement( "Use_Playback_Compression" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Playback_Compression() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Use_Password
	Sec_Element = New_Dom_Document.createElement( "Use_Password" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Use_Password() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );
	
	// Password
	Sec_Element = New_Dom_Document.createElement( "Password" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( SPICE.Get_Password() );
	Sec_Element.appendChild( Dom_Text );
	
	VM_Element.appendChild( Dom_Element );

	// Use VNC
	Dom_Element = New_Dom_Document.createElement( "Use_VNC" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// VNC Socket Mode
	Dom_Element = New_Dom_Document.createElement( "VNC_Socket_Mode" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC_Socket_Mode )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// VNC Unix Socket Path
	Dom_Element = New_Dom_Document.createElement( "VNC_Unix_Socket_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VNC_Unix_Socket_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// VNC Display Number
	Dom_Element = New_Dom_Document.createElement( "VNC_Display_Number" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(VNC_Display_Number) );
	Dom_Element.appendChild( Dom_Text );
	
	// Use VNC Password
	Dom_Element = New_Dom_Document.createElement( "Use_VNC_Password" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC_Password )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use VNC TLS
	Dom_Element = New_Dom_Document.createElement( "Use_VNC_TLS" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC_TLS )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// Use VNC x509
	Dom_Element = New_Dom_Document.createElement( "Use_VNC_x509" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC_x509 )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// VNC x509 Folder Path
	Dom_Element = New_Dom_Document.createElement( "VNC_x509_Folder_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VNC_x509_Folder_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// Use VNC x509verify
	Dom_Element = New_Dom_Document.createElement( "Use_VNC_x509verify" );
	VM_Element.appendChild( Dom_Element );
	
	if( VNC_x509verify )
	{
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	}
	else
	{
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	}
	
	Dom_Element.appendChild( Dom_Text );
	
	// VNC x509verify Folder Path
	Dom_Element = New_Dom_Document.createElement( "VNC_x509verify_Folder_Path" );
	VM_Element.appendChild( Dom_Element );
	Dom_Text = New_Dom_Document.createTextNode( VNC_x509verify_Folder_Path );
	Dom_Element.appendChild( Dom_Text );
	
	// Write to a temp file first, then atomically rename so a failed write never
	// corrupts the existing .aqemu file.
	QSaveFile VM_XML_File( file_name );

	if( ! VM_XML_File.open(QIODevice::WriteOnly) )
	{
		AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
				 QString("Cannot Create New VM File \"%1\"").arg(file_name) );
		return false;
	}

	{
		QTextStream Out_Stream( &VM_XML_File );
		New_Dom_Document.save( Out_Stream, 4 );
	}

	if( ! VM_XML_File.commit() )
	{
		AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
				 QString("Cannot Commit VM File \"%1\": %2").arg(file_name).arg(VM_XML_File.errorString()) );
		return false;
	}

	return true;
}

bool Virtual_Machine::Create_Template( const QString &vm_path, const QString &template_name,
									   Create_Template_Window::Template_Options opts )
{
	Template_Name = template_name;
	Template_Opts = opts;
	return Create_VM_File( vm_path, true );
}

bool Virtual_Machine::Load_VM( const QString &file_name )
{

    TXML2QDOM::QDomDocument VM_Dom_Document; // vm xml file

	VM_XML_File_Path = file_name;
	
	QFile VM_File( file_name );
	
	if( ! VM_File.open(QFile::ReadOnly | QFile::Text) )
	{
		AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
				 QString("Cannot Read VM File \"%1\"! Error String: %2")
				 .arg(file_name).arg(VM_File.errorString()) );
		
		return false;
	}
	else
	{
		QString Error_String;
		int Error_Line, Error_Column;
		
		if( ! VM_Dom_Document.setContent(&VM_File, true, &Error_String, &Error_Line, &Error_Column) )
		{
			AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
					 QString("Parse Error!\nLine: %1\nColumn: %2\nString: %3" )
					 .arg(Error_Line).arg(Error_Column).arg(Error_String) );
			
			return false;
		}
		else
		{
			QDomElement Root_Element = VM_Dom_Document.documentElement();
			
			bool template_mode = false;
			
			if( Root_Element.tagName() != "AQEMU" )
			{
				if( Root_Element.tagName() != "AQEMU_Template" )
				{
					AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
							 "This is not a AQEMU VM File!" );
					return false;
				}
				else
				{
					template_mode = true;
				}
			}
			
			// Read All Data in File
			QDomElement Child_Element = Root_Element.firstChildElement( "Virtual_Machine" );
			bool load_emulator = true;
			bool old_version_storage_devices = false;
			bool load_boot_order_setcton = false;
			QString aqemu_vm_file_version = "";
			
			if( Root_Element.hasAttribute("version") )
			{
				aqemu_vm_file_version = Root_Element.attribute( "version" );
			}
			
			if( aqemu_vm_file_version == "0.8" )
			{
				AQDebug( "bool Virtual_Machine::Load_VM( const QString &file_name )",
						 "This is AQEMU VM File Version 0.8!" );
				load_boot_order_setcton = true; // for QEMU > 0.11
			}
			else if( aqemu_vm_file_version == "0.7.2" )
			{
				AQWarning( "bool Virtual_Machine::Load_VM( const QString &file_name )",
						   "This is AQEMU VM File Version 0.7.2!" );
				
				old_version_storage_devices = true;
			}
			else if( aqemu_vm_file_version == "0.5" )
			{
				AQWarning( "bool Virtual_Machine::Load_VM( const QString &file_name )",
						   "Uses compatible mode for config version 0.5" );
				
			    Current_Emulator = Get_Default_Emulator( );
			    Current_Emulator.Set_Name( "" );
			    Machine_Accelerator = VM::TCG;
				
				// KVM ?
				if( Child_Element.firstChildElement("Computer_Type").text() == "qemu-kvm" )
				{
					Machine_Accelerator = VM::KVM;
			    }

				old_version_storage_devices = true;
				load_emulator = false;
			}
			else
			{
				AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
						 "This is AQEMU VM File Version Not Support!" );
				
				int ret_but = QMessageBox::question( NULL, tr("Version Invalid!"),
													 tr("Version of this AQEMU VM File isn't 0.5\nLoad This File anyway?"),
													 QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes );
				
				if( ret_but != QMessageBox::Yes ) return false;
			}
			
			if( template_mode )
			{
				// Template Options
				Template_Opts = (Create_Template_Window::Template_Options)Child_Element.firstChildElement("Template_Options").text().toInt();
			}
			
			if( load_emulator )
			{
				// Emulator Name
				QString emul_name = Child_Element.firstChildElement("Emulator_Name").text();
				
				// Emulator Type (legacy option) = equals Machine Name

                QString accel = "";
                if( ! Child_Element.firstChildElement("Machine_Accelerator").text().isEmpty() )
                {
                    accel = Child_Element.firstChildElement("Machine_Accelerator").text();
                }
                else
                {
                    if  ( ! Child_Element.firstChildElement("Emulator_Type").text().isEmpty() )
                        accel = Child_Element.firstChildElement("Emulator_Type").text();
                }

                Machine_Accelerator = VM::String_To_Accel(accel);
				
    			Current_Emulator = Get_Default_Emulator();
				Current_Emulator.Set_Name( "" );
			}
			
			// Computer Type
			Computer_Type = Child_Element.firstChildElement("Computer_Type").text();
			if( Computer_Type == "qemu-system-x86" || Computer_Type == "qemu" )
				Computer_Type = "qemu-system-i386";
			if( Computer_Type == "qemu-kvm" )
            {
                Computer_Type = "qemu-system-x86_64";            
		        Machine_Accelerator = VM::KVM;
			}

			// VM State
			if( Child_Element.firstChildElement("VM_State").text() == "Saved" )
			{
				Set_State( VM::VMS_Saved );
			}
			else
			{
				Set_State( VM::VMS_Power_Off );
			}
			

			// Check Emulator
			AQDebug( "bool Virtual_Machine::Load_VM( const QString &file_name )",
					 "Emulator Name: " + Current_Emulator.Get_Name() );
			
			// Emulator Found?
			/*if( Current_Emulator.Get_Name().isEmpty() && (Current_Emulator.Get_Version() == VM::Obsolete) )
			{
				AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
						 "Cannot Load Emulator!" );
				
				Set_State( VM::VMS_In_Error );
			}
			else
			{*/
				Update_Current_Emulator_Devices();
			/*}*/
			
			// Icon Path
			Icon_Path = Child_Element.firstChildElement("Icon_Path").text();
            if ( Icon_Path.startsWith(":/images/") ) //for compatibility with old .aqemu files
			{
                Icon_Path.replace(":/images/",":/");
            }

            if ( ! Icon_Path.startsWith(":/") )
            {
				QSettings settings;
				const QString data_folder = settings.value( "AQEMU_Data_Folder", "" ).toString();

				// Remap old Linux install prefixes onto the current data folder.
				QStringList dataDirs;
				dataDirs << "/usr/share/aqemu/"
				         << "/usr/share/apps/aqemu/"
				         << "/usr/local/share/aqemu/";

				bool remapped = false;
				for( int i = 0; i < dataDirs.count(); i++ )
				{
					if( Icon_Path.startsWith( dataDirs.at( i ) ) )
					{
						Icon_Path.replace( dataDirs.at( i ), data_folder );
						remapped = true;
						break;
					}
				}

				if( ! remapped )
				{
					const QFileInfo icon_fi( Icon_Path );
					// Absolute paths (esp. Windows C:/...) must not be prefixed -
					// old code did data_folder + absolute and blanked the list icon.
					if( ! icon_fi.isAbsolute() )
					{
						if( data_folder.isEmpty() )
							Icon_Path = icon_fi.filePath();
						else
							Icon_Path = QDir( data_folder ).filePath( Icon_Path );
					}
				}
            }

			// Screenshot Path
			Screenshot_Path = Child_Element.firstChildElement("Screenshot_Path").text();
			
			// Machine Name
			Machine_Name = Child_Element.firstChildElement("Machine_Name").text();
			
			// Machine Type
			Machine_Type = Child_Element.firstChildElement("Machine_Type").text();
			
			// CPU Type
			CPU_Type = Child_Element.firstChildElement("CPU_Type").text();
			
			// SMP
			SMP.SMP_Count = Child_Element.firstChildElement("SMP_CPU_Count").text().toInt();
			SMP.SMP_Cores = Child_Element.firstChildElement("SMP_Cores").text().toInt();
			SMP.SMP_Threads = Child_Element.firstChildElement("SMP_Threads").text().toInt();
			SMP.SMP_Sockets = Child_Element.firstChildElement("SMP_Sockets").text().toInt();
			SMP.SMP_MaxCPUs = Child_Element.firstChildElement("SMP_MaxCPUs").text().toInt();
			
			// Keyboard Layout
			Keyboard_Layout = Child_Element.firstChildElement("Keyboard_Layout").text();
			
			QDomElement Second_Element;
			
			// Boot Device
			Boot_Order_List.clear();
			
			if( load_boot_order_setcton && Child_Element.firstChildElement("Boot_Device").text().isEmpty() )
			{
				int bootOrderCount = Child_Element.firstChildElement( "Boot_Device_Count" ).text().toInt();
				
				if( bootOrderCount == 0 )
				{
					VM::Boot_Order tmpBootOrder;
					
					tmpBootOrder.Enabled = true;
					tmpBootOrder.Type = VM::Boot_From_FDA;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Enabled = false;
					tmpBootOrder.Type = VM::Boot_From_FDB;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Enabled = true;
					tmpBootOrder.Type = VM::Boot_From_CDROM;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Type = VM::Boot_From_HDD;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Enabled = false;
					tmpBootOrder.Type = VM::Boot_From_Network1;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Type = VM::Boot_From_Network2;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Type = VM::Boot_From_Network3;
					this->Boot_Order_List << tmpBootOrder;
					
					tmpBootOrder.Type = VM::Boot_From_Network4;
					this->Boot_Order_List << tmpBootOrder;
				}
				
				for( int bx = 0; bx < bootOrderCount; bx++ )
				{
					Second_Element = Child_Element.firstChildElement( "Boot_Device_" + QString::number(bx) );
					
					VM::Boot_Order tmpBootDev;
					tmpBootDev.Enabled = Second_Element.firstChildElement( "Enabled" ).text() == "true";
					QString bootType = Second_Element.firstChildElement( "Type" ).text();
					
					if( bootType == "FDA" ) tmpBootDev.Type = VM::Boot_From_FDA;
					else if( bootType == "FDB" ) tmpBootDev.Type = VM::Boot_From_FDB;
					else if( bootType == "CDROM" ) tmpBootDev.Type = VM::Boot_From_CDROM;
					else if( bootType == "HDD" ) tmpBootDev.Type = VM::Boot_From_HDD;
					else if( bootType == "Network1" ) tmpBootDev.Type = VM::Boot_From_Network1;
					else if( bootType == "Network2" ) tmpBootDev.Type = VM::Boot_From_Network2;
					else if( bootType == "Network3" ) tmpBootDev.Type = VM::Boot_From_Network3;
					else if( bootType == "Network4" ) tmpBootDev.Type = VM::Boot_From_Network4;
					else
					{
						AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
								 "Incorrect boot device type! Use default: CDROM" );
						tmpBootDev.Type = VM::Boot_From_HDD;
					}
					
					Boot_Order_List << tmpBootDev;
				}
			}
			else
			{
				VM::Boot_Order tmpBootOrder;
				tmpBootOrder.Enabled = false;
				
				tmpBootOrder.Type = VM::Boot_From_FDA;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_FDB;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_CDROM;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_HDD;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_Network1;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_Network2;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_Network3;
				this->Boot_Order_List << tmpBootOrder;
				
				tmpBootOrder.Type = VM::Boot_From_Network4;
				this->Boot_Order_List << tmpBootOrder;
				
				QString tmp_str = Child_Element.firstChildElement("Boot_Device").text();
				VM::Boot_Device bootDev;
				
				if( tmp_str == "FDD" || tmp_str == "Floppy" || tmp_str == "FDA" )
					bootDev = VM::Boot_From_FDA;
				else if( tmp_str == "FDB" ) bootDev = VM::Boot_From_FDB;
				else if( tmp_str == "CDROM" ) bootDev = VM::Boot_From_CDROM;
				else if( tmp_str == "HDD" ) bootDev = VM::Boot_From_HDD;
				else if( tmp_str == "Network" ) bootDev = VM::Boot_From_Network1;
				else if( tmp_str == "None" ) bootDev = VM::Boot_None;
				else
				{
					bootDev = VM::Boot_From_CDROM;
					AQWarning( "bool Virtual_Machine::Load_VM( const QString &file_name )",
							   "Use Default Boot Device: CD-ROM" );
				}
				
				for( int bx = 0; bx < Boot_Order_List.count(); bx++ )
				{
					if( Boot_Order_List[bx].Type == bootDev ) Boot_Order_List[ bx ].Enabled = true;
				}
			}
			
			// Expand truncated boot lists (older Win11 saves) so the UI can
			// select any device without wiping the order to "None".
			Boot_Order_List = VM::Expand_Boot_Order_List( Boot_Order_List );

			// Show Boot Menu
			Show_Boot_Menu = (Child_Element.firstChildElement("Show_Boot_Menu").text() == "true");
			{
				const QString logo_text = Child_Element.firstChildElement( "Show_Boot_Logo" ).text().trimmed();
				Show_Boot_Logo = logo_text.isEmpty() || logo_text == QLatin1String( "true" );
			}
			{
				bool ok = false;
				int seconds = Child_Element.firstChildElement( "Boot_Menu_Seconds" ).text().toInt( &ok );
				if( ! ok || seconds < 0 )
					seconds = 0;
				if( seconds > 60 )
					seconds = 60;
				Boot_Menu_Seconds = seconds;
			}
			Always_Boot_To_Firmware_Setup =
				( Child_Element.firstChildElement( "Always_Boot_To_Firmware_Setup" ).text() == "true" );
			
			// Video Card
			Video_Card = Child_Element.firstChildElement("Video_Card").text();
			Video_Card = System_Info::Sanitize_Video_Card( Computer_Type, Video_Card, Machine_Type );

			// Display Resolution (optional; default native for older VM files)
			{
				const QString dr = Child_Element.firstChildElement( "Display_Resolution" ).text().trimmed();
				Display_Resolution = dr.isEmpty() ? QStringLiteral( "native" ) : dr;

				QString mt = Child_Element.firstChildElement( "Mouse_Type" ).text().trimmed().toLower();
				if( mt.isEmpty() )
				{
					// Legacy: USB_Hub implied qemu-xhci + usb-tablet
					const bool hub = ( Child_Element.firstChildElement( "USB_Hub" ).text() == "true" );
					mt = hub ? QStringLiteral( "usb-tablet" ) : QStringLiteral( "ps2" );
					if( hub && Child_Element.firstChildElement( "Mouse_USB_Controller" ).text().trimmed().isEmpty() )
						Mouse_USB_Controller = QStringLiteral( "xhci" );
				}
				Mouse_Type = mt;

				const QString mc = Child_Element.firstChildElement( "Mouse_USB_Controller" ).text().trimmed().toLower();
				if( ! mc.isEmpty() )
					Mouse_USB_Controller = mc;
				else if( Mouse_USB_Controller.isEmpty() )
					Mouse_USB_Controller = QStringLiteral( "auto" );

				const QString mv = Child_Element.firstChildElement( "Mouse_USB_Version" ).text().trimmed();
				if( ! mv.isEmpty() )
					Mouse_USB_Version = mv.toInt();

				const QString am = Child_Element.firstChildElement( "SPICE_Agent_Mouse" ).text().trimmed().toLower();
				SPICE_Agent_Mouse = am.isEmpty() ? QStringLiteral( "default" ) : am;
			}
			
			// Audio Cards
			Second_Element = Child_Element.firstChildElement( "Audio_Cards" );
			
			VM::Sound_Cards snd_card;
			
			// Audio_sb16
			snd_card.Audio_sb16 = Second_Element.firstChildElement("Audio_sb16").text() == "true";
			
			// Audio_es1370
			snd_card.Audio_es1370 = Second_Element.firstChildElement("Audio_es1370").text() == "true" ;
			
			// Audio_Adlib
			snd_card.Audio_Adlib = Second_Element.firstChildElement("Audio_Adlib").text() == "true";
			
			// Audio_PC_Speaker
			snd_card.Audio_PC_Speaker = Second_Element.firstChildElement("Audio_PC_Speaker").text() == "true";
			
			// Audio_GUS
			snd_card.Audio_GUS = Second_Element.firstChildElement("Audio_GUS").text() == "true";
			
			// Audio_AC97
			snd_card.Audio_AC97 = Second_Element.firstChildElement("Audio_AC97").text() == "true";
			
			// Audio_HDA
			snd_card.Audio_HDA = Second_Element.firstChildElement("Audio_HDA").text() == "true";
			
			// Audio_cs4231
			snd_card.Audio_cs4231a = Second_Element.firstChildElement("Audio_cs4231a").text() == "true";
			
			// Audio_VirtIO
			snd_card.Audio_VirtIO = Second_Element.firstChildElement("Audio_VirtIO").text() == "true";
			
			// Audio_USB
			snd_card.Audio_USB = Second_Element.firstChildElement("Audio_USB").text() == "true";
			
			Set_Audio_Cards( snd_card );
			
			// Check Free RAM
			Remove_RAM_Size_Limitation = (Child_Element.firstChildElement("Remove_RAM_Size_Limitation").text() == "true");
			
			// Memory Size ( RAM )
			Memory_Size = Child_Element.firstChildElement("Memory_Size").text().toInt();
			
			// Fullscreen
			Fullscreen = (Child_Element.firstChildElement("Fullscreen").text() == "true");
			
			// Win2K_Hack
			Win2K_Hack = (Child_Element.firstChildElement("Win2K_Hack").text() == "true");
			
			// Localtime
			Local_Time = (Child_Element.firstChildElement("Local_Time").text() == "true");
			
			// Check FDD Boot Sector
			Check_FDD_Boot_Sector = (Child_Element.firstChildElement("Check_FDD_Boot_Sector").text() == "true");
			
			// ACPI
			ACPI = (Child_Element.firstChildElement("ACPI").text() == "true");
			
			// Snapshot_Mode
			Snapshot_Mode = (Child_Element.firstChildElement("Snapshot_Mode").text() == "true");
			
			// Start_CPU
			Start_CPU = (Child_Element.firstChildElement("Start_CPU").text() == "true");
			
			// No_Reboot
			No_Reboot = (Child_Element.firstChildElement("No_Reboot").text() == "true");
			
			// No_Shutdown
			No_Shutdown = (Child_Element.firstChildElement("No_Shutdown").text() == "true");
			
			// Floppy and CD-ROM
			if( template_mode &&
				Template_Opts ^ Create_Template_Window::Template_Save_FDD_CD )
			{
				// Floppy 0
				FD0 = VM_Storage_Device( false, "" );
				
				// Floppy 1
				FD1 = VM_Storage_Device( false, "" );
				
				// CD-ROM
				CD_ROM = VM_Storage_Device( false, "" );
			}
			else
			{
				if( old_version_storage_devices )
				{
					// Floppy 0
					FD0 = VM_Storage_Device();
					
					Second_Element = Child_Element.firstChildElement( "FD0" );
					FD0.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					
					if( Second_Element.firstChildElement("Host_Device").text() == "true" )
						FD0.Set_File_Name( Second_Element.firstChildElement("Host_File_Name").text() );
					else
						FD0.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
					
					// Floppy 1
					FD1 = VM_Storage_Device();
					
					Second_Element = Child_Element.firstChildElement( "FD1" );
					FD1.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					
					if( Second_Element.firstChildElement("Host_Device").text() == "true" )
						FD1.Set_File_Name( Second_Element.firstChildElement("Host_File_Name").text() );
					else
						FD1.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
					
					// CD-ROM
					CD_ROM = VM_Storage_Device();
					
					Second_Element = Child_Element.firstChildElement( "CD_ROM" );
					CD_ROM.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					
					if( Second_Element.firstChildElement("Host_Device").text() == "true" )
						CD_ROM.Set_File_Name( Second_Element.firstChildElement("Host_File_Name").text() );
					else
						CD_ROM.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
				}
				else
				{
					// Floppy 0
					FD0 = VM_Storage_Device();
					Second_Element = Child_Element.firstChildElement( "FD0" );
					FD0.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					FD0.Set_File_Name( Second_Element.firstChildElement("File_Name").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    FD0.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					{
						VM_Native_Storage_Device dev = FD0.Get_Native_Device();
						dev.Use_Discard( false );
						dev.Set_Discard( false );
						FD0.Set_Native_Device( dev );
					}
					
					// Floppy 1
					FD1 = VM_Storage_Device();
					Second_Element = Child_Element.firstChildElement( "FD1" );
					FD1.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					FD1.Set_File_Name( Second_Element.firstChildElement("File_Name").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    FD1.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					{
						VM_Native_Storage_Device dev = FD1.Get_Native_Device();
						dev.Use_Discard( false );
						dev.Set_Discard( false );
						FD1.Set_Native_Device( dev );
					}
					
					// CD-ROM
					CD_ROM = VM_Storage_Device();
					Second_Element = Child_Element.firstChildElement( "CD_ROM" );
					CD_ROM.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					CD_ROM.Set_File_Name( Second_Element.firstChildElement("File_Name").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    CD_ROM.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					{
						VM_Native_Storage_Device dev = CD_ROM.Get_Native_Device();
						dev.Use_Discard( false );
						dev.Set_Discard( false );
						CD_ROM.Set_Native_Device( dev );
					}
				}
			}
			
			// Hard Disk's
			if( template_mode )
			{
				if( Template_Opts | Create_Template_Window::Template_Save_HDD )
				{
					// HDA
					Second_Element = Child_Element.firstChildElement( "HDA" );
					HDA.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					HDA.Set_Virtual_Size( HDA.String_to_Device_Size(Second_Element.firstChildElement("Size").text()) );
					HDA.Set_Image_Format( Second_Element.firstChildElement("Format").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    HDA.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					
					// HDB
					Second_Element = Child_Element.firstChildElement( "HDB" );
					HDB.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					HDB.Set_Virtual_Size( HDB.String_to_Device_Size(Second_Element.firstChildElement("Size").text()) );
					HDB.Set_Image_Format( Second_Element.firstChildElement("Format").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    HDB.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					
					// HDC
					Second_Element = Child_Element.firstChildElement( "HDC" );
					HDC.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					HDC.Set_Virtual_Size( HDC.String_to_Device_Size(Second_Element.firstChildElement("Size").text()) );
					HDC.Set_Image_Format( Second_Element.firstChildElement("Format").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    HDC.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
					
					// HDD
					Second_Element = Child_Element.firstChildElement( "HDD" );
					HDD.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
					HDD.Set_Virtual_Size( HDD.String_to_Device_Size(Second_Element.firstChildElement("Size").text()) );
					HDD.Set_Image_Format( Second_Element.firstChildElement("Format").text() );
					
                    Second_Element = Second_Element.firstChildElement( "Native_Device" );
                    HDD.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
				}
				else
				{
					// HDA
					Second_Element = Child_Element.firstChildElement( "HDA" );
					HDA.Set_Enabled( false );
					HDA.Set_File_Name( "" );
					
					// HDB
					Second_Element = Child_Element.firstChildElement( "HDB" );
					HDB.Set_Enabled( false );
					HDB.Set_File_Name( "" );
				
					// HDC
					Second_Element = Child_Element.firstChildElement( "HDC" );
					HDC.Set_Enabled( false );
					HDC.Set_File_Name( "" );
				
					// HDD
					Second_Element = Child_Element.firstChildElement( "HDD" );
					HDD.Set_Enabled( false );
					HDD.Set_File_Name( "" );
				}
			}
			else
			{
				// HDA
				Second_Element = Child_Element.firstChildElement( "HDA" );
				HDA.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
				HDA.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
				
                Second_Element = Second_Element.firstChildElement( "Native_Device" );
                HDA.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
				
				// HDB
				Second_Element = Child_Element.firstChildElement( "HDB" );
				HDB.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
				HDB.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
				
                Second_Element = Second_Element.firstChildElement( "Native_Device" );
                HDB.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
				
				// HDC
				Second_Element = Child_Element.firstChildElement( "HDC" );
				HDC.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
				HDC.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
				
                Second_Element = Second_Element.firstChildElement( "Native_Device" );
                HDC.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
				
				// HDD
				Second_Element = Child_Element.firstChildElement( "HDD" );
				HDD.Set_Enabled( (Second_Element.firstChildElement("Enabled").text() == "true") );
				HDD.Set_File_Name( Second_Element.firstChildElement("Image_File_Name").text() );
				
                Second_Element = Second_Element.firstChildElement( "Native_Device" );
                HDD.Set_Native_Device( Load_VM_Native_Storage_Device(Second_Element) );
			}
			
			// Nativ Storage Devices
			int Storage_Device_Count = Child_Element.firstChildElement( "Storage_Device_Count" ).text().toInt();
			
			for( int sx = 0; sx < Storage_Device_Count; ++sx )
			{
				Second_Element = Child_Element.firstChildElement( "Storage_Device_" + QString::number(sx) );
				
				// Add Device
                Storage_Devices << Load_VM_Native_Storage_Device( Second_Element );
			}

			// Shared Folders
			int Shared_Folder_Count = Child_Element.firstChildElement( "Shared_Folder_Count" ).text().toInt();
			
			for( int sx = 0; sx < Shared_Folder_Count; ++sx )
			{
				Second_Element = Child_Element.firstChildElement( "Shared_Folder_" + QString::number(sx) );
				
				// Add Device
				Shared_Folders << Load_VM_Shared_Folder( Second_Element );
			}
						
			// Snapshots
			int Snapshots_Count = Child_Element.firstChildElement( "Snapshots_Count" ).text().toInt();
			
			for( int sx = 0; sx < Snapshots_Count; ++sx )
			{
				Second_Element = Child_Element.firstChildElement( "Snapshot_" + QString::number(sx) );
				
				VM_Snapshot tmp_snapshot;
				
				// Tag
				tmp_snapshot.Set_Tag( Second_Element.firstChildElement("Tag").text() );
				
				// Name
				tmp_snapshot.Set_Name( Second_Element.firstChildElement("Name").text() );
				
				// Description
				tmp_snapshot.Set_Description( Second_Element.firstChildElement("Description").text() );
				
				// add snapshot
				Snapshots << tmp_snapshot;
			}
			
			// Use Network
			Use_Network = (Child_Element.firstChildElement("Use_Network").text() == "true");
			
			// Use Redirections
			Use_Redirections = (Child_Element.firstChildElement("Use_Redirections").text() == "true");
			
			// Network Cards Count
			int NetCardsCount = Child_Element.firstChildElement( "Network_Cards_Count" ).text().toInt();
			Network_Cards.clear();
			
			// Network Cards...
			for( int nx = 0; nx < NetCardsCount; nx++ )
			{
				Second_Element = Child_Element.firstChildElement( "Network_Card_" + QString::number(nx) );
				
				VM_Net_Card tmp_card;
				
				// Card Model
				tmp_card.Set_Card_Model(
						Second_Element.firstChildElement( "Card_Model" ).text() );
				
                QString tmp_str = Second_Element.firstChildElement( "Network_Mode" ).text();
				
				// Network Mode
				if( tmp_str == "None" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_None );
				}
				else if( tmp_str == "Usermode" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Usermode );
				}
				else if( tmp_str == "Tuntap" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Tuntap );
				}
				else if( tmp_str == "Tuntapfd" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Tuntapfd );
				}
				else if( tmp_str == "Tcplisten" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Tcplisten );
				}
				else if( tmp_str == "Tcpfd" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Tcpfd );
				}
				else if( tmp_str == "Tcpconnect" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Tcpconnect );
				}
				else if( tmp_str == "Multicast" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Multicast );
				}
				else if( tmp_str == "Multicastfd" )
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Multicastfd );
				}
				else
				{
					tmp_card.Set_Net_Mode( VM::Net_Mode_Dummy );
					AQWarning( "bool Virtual_Machine::Load_VM( const QString &file_name )",
							   "Net Card Network Mode Invalid! Use Default!" );
				}
				
				// Hostname
				tmp_card.Set_Hostname( Second_Element.firstChildElement("Hostname").text() );
				
				// IP Address
				tmp_card.Set_IP_Address( Second_Element.firstChildElement("IP_Address").text() );
				
				// MAC Address
				tmp_card.Set_MAC_Address( Second_Element.firstChildElement("MAC_Address").text() );
				
				// Port
				tmp_card.Set_Port( Second_Element.firstChildElement("Port").text().toInt() );
				
				// VLAN
				tmp_card.Set_VLAN( Second_Element.firstChildElement("VLAN").text().toInt() );
				
				// Use TUN TAP Script
				tmp_card.Set_Use_TUN_TAP_Script( ! (Second_Element.firstChildElement("Use_TUN_TAP_Script").text() == "false") );
				
				// TUN TAP Script
				tmp_card.Set_TUN_TAP_Script( Second_Element.firstChildElement("TUN_TAP_Script").text() );
				
				// Interface Name
				tmp_card.Set_Interface_Name( Second_Element.firstChildElement("Interface_Name").text() );
				
				// File Descriptor
				tmp_card.Set_File_Descriptor( Second_Element.firstChildElement("File_Descriptor").text().toInt() );
				
				Add_Network_Card( tmp_card );
			}
			
			// Nativ Network Card
            // Use Native_Network
            Native_Network = (Child_Element.firstChildElement("Native_Network").text() == "true");
			
			// Network Cards Count
            int NetCardsNativCount = Child_Element.firstChildElement( "Network_Cards_Native_Count" ).text().toInt();
			Network_Cards_Nativ.clear();
			
			// Network Cards...
			for( int nx = 0; nx < NetCardsNativCount; nx++ )
			{
                Second_Element = Child_Element.firstChildElement( "Network_Card_Native_" + QString::number(nx) );
				
                VM_Net_Card_Native tmp_card;
				
				// Network_Type
                QString netCardNative_Type = Second_Element.firstChildElement( "Network_Type" ).text();
				
                if( netCardNative_Type == "NIC" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_NIC );
                else if( netCardNative_Type == "User" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_User );
                else if( netCardNative_Type == "Chanel" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_Chanel );
                else if( netCardNative_Type == "Bridge" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_Bridge );
                else if( netCardNative_Type == "TAP" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_TAP );
                else if( netCardNative_Type == "Socket" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_Socket );
                else if( netCardNative_Type == "MulticastSocket" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_MulticastSocket );
                else if( netCardNative_Type == "VDE" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_VDE );
                else if( netCardNative_Type == "Dump" )
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_Dump );
				else
				{
					AQWarning( "bool Virtual_Machine::Load_VM( const QString &file_name )",
							   "Invalid Network Type. Use Default: User" );
                    tmp_card.Set_Network_Type( VM::Net_Mode_Native_User );
				}
				
				tmp_card.Set_Card_Model( Second_Element.firstChildElement("Card_Model").text() );
				tmp_card.Use_MAC_Address( Second_Element.firstChildElement("Use_MAC_Address").text() == "yes" );
				
				tmp_card.Set_MAC_Address( Second_Element.firstChildElement("MAC_Address").text() );
				tmp_card.Use_VLAN( Second_Element.firstChildElement("Use_VLAN").text() == "yes" );
				
				tmp_card.Set_VLAN( Second_Element.firstChildElement("VLAN").text().toInt() );
				tmp_card.Use_Name( Second_Element.firstChildElement("Use_Name").text() == "yes" );
				
				tmp_card.Set_Name( Second_Element.firstChildElement("Name").text() );
				tmp_card.Use_Hostname( Second_Element.firstChildElement("Use_Hostname").text() == "yes" );
				
				tmp_card.Set_Hostname( Second_Element.firstChildElement("Hostname").text() );
				tmp_card.Set_PortDev( Second_Element.firstChildElement("PortDev").text() );
				
				tmp_card.Use_File_Descriptor( Second_Element.firstChildElement("Use_File_Descriptor").text() == "yes" );
				tmp_card.Set_File_Descriptor( Second_Element.firstChildElement("File_Descriptor").text().toInt() );
				
				tmp_card.Use_Interface_Name( Second_Element.firstChildElement("Use_Interface_Name").text() == "yes" );
				tmp_card.Set_Interface_Name( Second_Element.firstChildElement("Interface_Name").text() );
				
				tmp_card.Use_Bridge_Name( Second_Element.firstChildElement("Use_Bridge_Name").text() == "yes" );
				tmp_card.Set_Bridge_Name( Second_Element.firstChildElement("Bridge_Name").text() );

				tmp_card.Use_TUN_TAP_Script( Second_Element.firstChildElement("Use_TUN_TAP_Script").text() == "yes" );
				tmp_card.Set_TUN_TAP_Script( Second_Element.firstChildElement("TUN_TAP_Script").text() );
				
				tmp_card.Use_TUN_TAP_Down_Script( Second_Element.firstChildElement("Use_TUN_TAP_Down_Script").text() == "yes" );
				tmp_card.Set_TUN_TAP_Down_Script( Second_Element.firstChildElement("TUN_TAP_Down_Script").text() );
				
				tmp_card.Use_Bridge_Helper( Second_Element.firstChildElement("Use_Bridge_Helper").text() == "yes" );
				tmp_card.Set_Bridge_Helper( Second_Element.firstChildElement("Bridge_Helper").text() );

				tmp_card.Use_Listen( Second_Element.firstChildElement("Use_Listen").text() == "yes" );
				tmp_card.Set_Listen( Second_Element.firstChildElement("Listen").text() );
				
				tmp_card. Use_Connect( Second_Element.firstChildElement("Use_Connect").text() == "yes" );
				tmp_card.Set_Connect( Second_Element.firstChildElement("Connect").text() );
				
				tmp_card.Use_MCast( Second_Element.firstChildElement("Use_MCast").text() == "yes" );
				tmp_card.Set_MCast( Second_Element.firstChildElement("MCast").text() );
				
				tmp_card.Use_Sock( Second_Element.firstChildElement("Use_Sock").text() == "yes" );
				tmp_card.Set_Sock( Second_Element.firstChildElement("Sock").text() );
				
				tmp_card.Use_Port( Second_Element.firstChildElement("Use_Port").text() == "yes" );
				tmp_card.Set_Port( Second_Element.firstChildElement("Port").text().toInt() );
				
				tmp_card.Use_Group( Second_Element.firstChildElement("Use_Group").text() == "yes" );
				tmp_card.Set_Group( Second_Element.firstChildElement("Group").text() );
				
				tmp_card.Use_Mode( Second_Element.firstChildElement("Use_Mode").text() == "yes" );
				tmp_card.Set_Mode( Second_Element.firstChildElement("Mode").text() );
				
				tmp_card.Use_File( Second_Element.firstChildElement("Use_File").text() == "yes" );
				tmp_card.Set_File( Second_Element.firstChildElement("File").text() );
				
				tmp_card.Use_Len( Second_Element.firstChildElement("Use_Len").text() == "yes" );
				tmp_card.Set_Len( Second_Element.firstChildElement("Len").text().toInt() );
				
				tmp_card.Use_Addr( Second_Element.firstChildElement("Use_Addr").text() == "yes" );
				tmp_card.Set_Addr( Second_Element.firstChildElement("Addr").text() );
				
				tmp_card.Use_Vectors( Second_Element.firstChildElement("Use_Vectors").text() == "yes" );
				tmp_card.Set_Vectors( Second_Element.firstChildElement("Vectors").text().toInt() );
				
				tmp_card.Use_Net( Second_Element.firstChildElement("Use_Net").text() == "yes" );
				tmp_card.Set_Net( Second_Element.firstChildElement("Net").text() );
				
				tmp_card.Use_Host( Second_Element.firstChildElement("Use_Host").text() == "yes" );
				tmp_card.Set_Host( Second_Element.firstChildElement("Host").text() );
				
				tmp_card.Use_Restrict( Second_Element.firstChildElement("Use_Restrict").text() == "yes" );
				tmp_card.Set_Restrict( Second_Element.firstChildElement("Restrict").text() == "yes" );
				
				tmp_card.Use_DHCPstart( Second_Element.firstChildElement("Use_DHCPstart").text() == "yes" );
				tmp_card.Set_DHCPstart( Second_Element.firstChildElement("DHCPstart").text() );
				
				tmp_card.Use_DNS( Second_Element.firstChildElement("Use_DNS").text() == "yes" );
				tmp_card.Set_DNS( Second_Element.firstChildElement("DNS").text() );
				
				tmp_card.Use_Tftp( Second_Element.firstChildElement("Use_Tftp").text() == "yes" );
				tmp_card.Set_Tftp( Second_Element.firstChildElement("Tftp").text() );
				
				tmp_card.Use_Bootfile( Second_Element.firstChildElement("Use_Bootfile").text() == "yes" );
				tmp_card.Set_Bootfile( Second_Element.firstChildElement("Bootfile").text() );
				
				tmp_card.Use_HostFwd( Second_Element.firstChildElement("Use_HostFwd").text() == "yes" );
				tmp_card.Set_HostFwd( Second_Element.firstChildElement("HostFwd").text() );
				
				tmp_card.Use_GuestFwd( Second_Element.firstChildElement("Use_GuestFwd").text() == "yes" );
				tmp_card.Set_GuestFwd( Second_Element.firstChildElement("GuestFwd").text() );
				
				tmp_card.Use_SMB( Second_Element.firstChildElement("Use_SMB").text() == "yes" );
				tmp_card.Set_SMB( Second_Element.firstChildElement("SMB").text() );
				
				tmp_card.Use_SMBserver( Second_Element.firstChildElement("Use_SMBserver").text() == "yes" );
				tmp_card.Set_SMBserver( Second_Element.firstChildElement("SMBserver").text() );
				
				tmp_card.Use_Sndbuf( Second_Element.firstChildElement("Use_Sndbuf").text() == "yes" );
				tmp_card.Set_Sndbuf( Second_Element.firstChildElement("Sndbuf").text().toInt() );
				
				tmp_card.Use_VNet_hdr( Second_Element.firstChildElement("Use_VNet_hdr").text() == "yes" );
				tmp_card.Set_VNet_hdr( Second_Element.firstChildElement("VNet_hdr").text() == "yes" );

				tmp_card.Use_VHost( Second_Element.firstChildElement("Use_VHost").text() == "yes" );
				tmp_card.Set_VHost( Second_Element.firstChildElement("VHost").text() == "yes" );
				
				tmp_card.Use_VHostFd( Second_Element.firstChildElement("Use_VHostFd").text() == "yes" );
				tmp_card.Set_VHostFd( Second_Element.firstChildElement("VHostFd").text().toInt() );
				
				Network_Cards_Nativ << tmp_card;
			}
			
			// Redirections count
			int RedirsCount = Child_Element.firstChildElement( "Redirections_Count" ).text().toInt();
			
			// Network Redirections...
			for( int rx = 0; rx < RedirsCount; rx++ )
			{
				Second_Element = Child_Element.firstChildElement( "Network_Redirections_" + QString::number(rx) );
				
				VM_Redirection tmp_redir;
				
				tmp_redir.Set_Protocol( Second_Element.firstChildElement("Protocol").text() );
				tmp_redir.Set_Host_Port( (Second_Element.firstChildElement("Host_Port").text().toInt()) );
				tmp_redir.Set_Guest_IP( Second_Element.firstChildElement("Guest_IP").text() );
				tmp_redir.Set_Guest_Port( Second_Element.firstChildElement("Guest_Port").text().toInt() );
				
				Add_Network_Redirection( tmp_redir );
			}
			
			// TFTP Prefix
			TFTP_Prefix = Child_Element.firstChildElement( "TFTP_Prefix" ).text();
			
			// SMB Directory
			SMB_Directory = Child_Element.firstChildElement( "SMB_Directory" ).text();
			
			// Serial Ports Count
			int serial_count = Child_Element.firstChildElement( "Serial_Port_Count" ).text().toInt();
			
			// Serial Port
			for( int px = 0; px < serial_count; ++px )
			{
				VM_Port tmp_port;
				
				Second_Element = Child_Element.firstChildElement( "Serial_Port_" + QString::number(px) );
				
                QString tmp_str = Second_Element.firstChildElement( "Port_Redirection" ).text();
				
				if( tmp_str == "vc" )
					tmp_port.Set_Port_Redirection( VM::PR_vc );
				else if( tmp_str == "pty" )
					tmp_port.Set_Port_Redirection( VM::PR_pty );
				else if( tmp_str == "none" )
					tmp_port.Set_Port_Redirection( VM::PR_none );
				else if( tmp_str == "null" )
					tmp_port.Set_Port_Redirection( VM::PR_null );
				else if( tmp_str == "dev" )
					tmp_port.Set_Port_Redirection( VM::PR_dev );
				else if( tmp_str == "file" )
					tmp_port.Set_Port_Redirection( VM::PR_file );
				else if( tmp_str == "stdio" )
					tmp_port.Set_Port_Redirection( VM::PR_stdio );
				else if( tmp_str == "pipe" )
					tmp_port.Set_Port_Redirection( VM::PR_pipe );
				else if( tmp_str == "udp" )
					tmp_port.Set_Port_Redirection( VM::PR_udp );
				else if( tmp_str == "tcp" )
					tmp_port.Set_Port_Redirection( VM::PR_tcp );
				else if( tmp_str == "telnet" )
					tmp_port.Set_Port_Redirection( VM::PR_telnet );
				else if( tmp_str == "unix" )
					tmp_port.Set_Port_Redirection( VM::PR_unix );
				else if( tmp_str == "com" )
					tmp_port.Set_Port_Redirection( VM::PR_com );
				else if( tmp_str == "msmouse" )
					tmp_port.Set_Port_Redirection( VM::PR_msmouse );
				else if( tmp_str == "mon" )
					tmp_port.Set_Port_Redirection( VM::PR_mon );
				else if( tmp_str == "braille" )
					tmp_port.Set_Port_Redirection( VM::PR_braille );
				else
					tmp_port.Set_Port_Redirection( VM::PR_Default );
				
				// Parametrs Line
				tmp_port.Set_Parametrs_Line( Second_Element.firstChildElement("Parametrs").text() );
				
				Serial_Ports << tmp_port;
			}
			
			// Parallel Ports Count
			int parallel_count = Child_Element.firstChildElement( "Parallel_Port_Count" ).text().toInt();
			
			// Parallel Port
			for( int px = 0; px < parallel_count; ++px )
			{
				VM_Port tmp_port;
				
				Second_Element = Child_Element.firstChildElement( "Parallel_Port_" + QString::number(px) );
			
                QString tmp_str = Second_Element.firstChildElement( "Port_Redirection" ).text();
				
				if( tmp_str == "vc" )
					tmp_port.Set_Port_Redirection( VM::PR_vc );
				else if( tmp_str == "pty" )
					tmp_port.Set_Port_Redirection( VM::PR_pty );
				else if( tmp_str == "none" )
					tmp_port.Set_Port_Redirection( VM::PR_none );
				else if( tmp_str == "null" )
					tmp_port.Set_Port_Redirection( VM::PR_null );
				else if( tmp_str == "dev" )
					tmp_port.Set_Port_Redirection( VM::PR_dev );
				else if( tmp_str == "file" )
					tmp_port.Set_Port_Redirection( VM::PR_file );
				else if( tmp_str == "stdio" )
					tmp_port.Set_Port_Redirection( VM::PR_stdio );
				else if( tmp_str == "pipe" )
					tmp_port.Set_Port_Redirection( VM::PR_pipe );
				else if( tmp_str == "udp" )
					tmp_port.Set_Port_Redirection( VM::PR_udp );
				else if( tmp_str == "tcp" )
					tmp_port.Set_Port_Redirection( VM::PR_tcp );
				else if( tmp_str == "telnet" )
					tmp_port.Set_Port_Redirection( VM::PR_telnet );
				else if( tmp_str == "unix" )
					tmp_port.Set_Port_Redirection( VM::PR_unix );
				else if( tmp_str == "com" )
					tmp_port.Set_Port_Redirection( VM::PR_com );
				else if( tmp_str == "msmouse" )
					tmp_port.Set_Port_Redirection( VM::PR_msmouse );
				else if( tmp_str == "mon" )
					tmp_port.Set_Port_Redirection( VM::PR_mon );
				else if( tmp_str == "braille" )
					tmp_port.Set_Port_Redirection( VM::PR_braille );
				else
					tmp_port.Set_Port_Redirection( VM::PR_Default );
				
				// Parametrs Line
				tmp_port.Set_Parametrs_Line( Second_Element.firstChildElement("Parametrs").text() );
				
				Parallel_Ports << tmp_port;
			}
			
			// USB Hub
			USB_Hub = (Child_Element.firstChildElement("USB_Hub").text() == "true");
			
			// USB Count
			int usb_count = Child_Element.firstChildElement( "USB_Ports_Count" ).text().toInt();
			
			// USB Devices
			for( int ux = 0; ux < usb_count; ++ux )
			{
				Second_Element = Child_Element.firstChildElement( "USB_Port_" + QString::number(ux) );
				
				VM_USB tmp_usb;
				
				tmp_usb.Set_Use_Host_Device( Second_Element.firstChildElement("Use_Host_Device").text() == "true" );
				tmp_usb.Set_Manufacturer_Name( Second_Element.firstChildElement("Manufacturer_Name").text() );
				tmp_usb.Set_Product_Name( Second_Element.firstChildElement("Product_Name").text() );
				tmp_usb.Set_Vendor_ID( Second_Element.firstChildElement("Vendor_ID").text() );
				tmp_usb.Set_Product_ID( Second_Element.firstChildElement("Product_ID").text() );
				tmp_usb.Set_Serial_Number( Second_Element.firstChildElement("Serial_Number").text() );
				tmp_usb.Set_Speed( Second_Element.firstChildElement("Speed").text() );
				
				// For AQEMU VM files version 0.8.2 and oldest
				if( ! Second_Element.firstChildElement("BusAddr").text().isEmpty() )
				{
					QStringList busAddrList = Second_Element.firstChildElement("BusAddr").text().split( ':', QString::SkipEmptyParts );
					if( busAddrList.count() != 2 )
					{
						AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )",
								 "Cannot parse obsolete USB Bus.Addr string! Data: " + Second_Element.firstChildElement("BusAddr").text() );
					}
					else
					{
						tmp_usb.Set_Bus( busAddrList[0] );
						tmp_usb.Set_Addr( busAddrList[1] );
					}
				}
				else // AQEMU Version > 0.8.2
				{
					tmp_usb.Set_Bus( Second_Element.firstChildElement("Bus").text() );
					tmp_usb.Set_Addr( Second_Element.firstChildElement("Addr").text() );
					tmp_usb.Set_DevPath( Second_Element.firstChildElement("Path").text() );
				}
				
				// QEMU USB Devices
				bool usb_k, usb_m, usb_t, usb_wt, usb_b;
				usb_k = usb_m = usb_t = usb_wt = usb_b = false;
				
				// Keyboard
				usb_k = (Child_Element.firstChildElement("USB_Keyboard").text() == "true" );
				
				// Mouse
				usb_m = (Child_Element.firstChildElement("USB_Mouse").text() == "true" );
				
				// Tablet
				usb_t = (Child_Element.firstChildElement("USB_Tablet").text() == "true" );
				
				// Wacom Tablet
				usb_wt = (Child_Element.firstChildElement("USB_WacomTablet").text() == "true" );
				
				// Braille
				usb_b = (Child_Element.firstChildElement("USB_Braille").text() == "true" );
				
				// Set
				tmp_usb.Set_USB_QEMU_Devices( usb_k, usb_m, usb_t, usb_wt, usb_b );
				
				// Next code for compatibity old versions
				if( usb_k == false &&
					usb_m == false &&
					usb_t == false &&
					usb_wt == false &&
					usb_b == false ) tmp_usb.Set_Use_Host_Device( true );
				
				// Add device
				USB_Ports << tmp_usb;
			}
			
			// Linux Boot
			Linux_Boot = (Child_Element.firstChildElement("Linux_Boot").text() == "true" );
			
			// bzImage Path
			bzImage_Path = Child_Element.firstChildElement( "bzImage_Path" ).text();
			
			// Initrd Path
			Initrd_Path = Child_Element.firstChildElement( "Initrd_Path" ).text();
			
			// DeviceTree Path
			DeviceTree_Path = Child_Element.firstChildElement( "DeviceTree_Path" ).text();

			// App_Kernel_Path
			App_Kernel_Path = Child_Element.firstChildElement( "App_Kernel_Path" ).text();
			
			// Kernel Command Line Arguments
			Kernel_ComLine = Child_Element.firstChildElement( "Kernel_ComLine" ).text();
			
			// Use ROM File
			Use_ROM_File = (Child_Element.firstChildElement("Use_ROM_File").text() == "true");
			
			// ROM File Path
			ROM_File =  Child_Element.firstChildElement( "ROM_File" ).text();
			
			// Use MTDBlock File
			MTDBlock = (Child_Element.firstChildElement("Use_MTDBlock_File").text() == "true" );
			
			// MTDBlock File
			MTDBlock_File = Child_Element.firstChildElement( "MTDBlock_File" ).text();
			
			// Use SecureDigital File
			SecureDigital = (Child_Element.firstChildElement("Use_SecureDigital_File").text() == "true" );
			
			// SecureDigital File
			SecureDigital_File = Child_Element.firstChildElement( "SecureDigital_File" ).text();
			
			// Use PFlash File
			PFlash = (Child_Element.firstChildElement("Use_PFlash_File").text() == "true" );
			
			// PFlash File
			PFlash_File = Child_Element.firstChildElement( "PFlash_File" ).text();
			
			// UEFI
			UEFI = (Child_Element.firstChildElement("Use_UEFI").text() == "true" );
			UEFI_CODE_File = Child_Element.firstChildElement( "UEFI_CODE_File" ).text();
			UEFI_VARS_File = Child_Element.firstChildElement( "UEFI_VARS_File" ).text();
			VirtIO_RNG = (Child_Element.firstChildElement("Use_VirtIO_RNG").text() == "true" );
			VirtIO_Balloon = (Child_Element.firstChildElement("Use_VirtIO_Balloon").text() == "true" );
			VirtIO_Keyboard = (Child_Element.firstChildElement("Use_VirtIO_Keyboard").text() == "true" );
			{
				const QString mode_txt = Child_Element.firstChildElement( "Win11_Lifecycle_Mode" ).text();
				if( ! mode_txt.isEmpty() )
					Win11_Lifecycle_Mode = VM::String_To_Win11_Lifecycle( mode_txt );
				else
					Win11_Lifecycle_Mode = VM::Win11_Normal;
			}
			Force_TCG = ( Child_Element.firstChildElement( "Force_TCG" ).text() == "true" );
			Pass_Through_Gamepads = ( Child_Element.firstChildElement( "Pass_Through_Gamepads" ).text() == "true" );
			Emulate_USB_Gamepad = ( Child_Element.firstChildElement( "Emulate_USB_Gamepad" ).text() == "true" );
			No_Defaults = ( Child_Element.firstChildElement( "No_Defaults" ).text() == "true" );
			{
				const QString clk = Child_Element.firstChildElement( "RTC_Clock" ).text().trimmed().toLower();
				RTC_Clock = clk.isEmpty() ? QStringLiteral( "host" ) : clk;
			}
			{
				const QString filt = Child_Element.firstChildElement( "Gamepad_Filter_IDs" ).text().trimmed();
				Gamepad_Filter_IDs = filt.isEmpty() ? QStringList() : filt.split( QLatin1Char( ',' ), QString::SkipEmptyParts );
			}
			Display_Backend = Child_Element.firstChildElement( "Display_Backend" ).text().trimmed().toLower();
			Use_IOThread_Flag = ( Child_Element.firstChildElement( "Use_IOThread" ).text() == "true" );
			Mem_Path = Child_Element.firstChildElement( "Mem_Path" ).text();
			Mem_Prealloc = ( Child_Element.firstChildElement( "Mem_Prealloc" ).text() == "true" );
			UUID = Child_Element.firstChildElement( "UUID" ).text().trimmed();
			BIOS_File = Child_Element.firstChildElement( "BIOS_File" ).text();
			Machine_Extra_Props = Child_Element.firstChildElement( "Machine_Extra_Props" ).text().trimmed();
			{
				const QString mn = Child_Element.firstChildElement( "Modern_Netdev" ).text();
				Modern_Netdev = ( mn.isEmpty() || mn == "true" );
			}
			Use_NUMA_Flag = ( Child_Element.firstChildElement( "Use_NUMA" ).text() == "true" );
			{
				bool ok = false;
				int n = Child_Element.firstChildElement( "NUMA_Nodes" ).text().toInt( &ok );
				NUMA_Nodes = ( ok && n >= 2 ) ? n : 2;
			}
			Watchdog_Model = Child_Element.firstChildElement( "Watchdog_Model" ).text().trimmed();
			{
				const QString wa = Child_Element.firstChildElement( "Watchdog_Action" ).text().trimmed();
				Watchdog_Action = wa.isEmpty() ? QStringLiteral( "reset" ) : wa;
			}
			{
				const QString tt = Child_Element.firstChildElement( "TPM_Type" ).text().trimmed().toLower();
				TPM_Type = tt.isEmpty() ? QStringLiteral( "none" ) : tt;
			}
			TPM_Path = Child_Element.firstChildElement( "TPM_Path" ).text();
			Use_Secret_Object_Flag = ( Child_Element.firstChildElement( "Use_Secret_Object" ).text() == "true" );
			{
				const QString sid = Child_Element.firstChildElement( "Secret_ID" ).text().trimmed();
				Secret_ID = sid.isEmpty() ? QStringLiteral( "sec0" ) : sid;
			}
			Secret_Data = Child_Element.firstChildElement( "Secret_Data" ).text();
			Secret_File = Child_Element.firstChildElement( "Secret_File" ).text();
			Incoming_URI = Child_Element.firstChildElement( "Incoming_URI" ).text().trimmed();
			Modern_Chardev = ( Child_Element.firstChildElement( "Modern_Chardev" ).text() == "true" );
			Use_Blockdev_Flag = ( Child_Element.firstChildElement( "Use_Blockdev" ).text() == "true" );
			Blockdev_Extra_Lines = Child_Element.firstChildElement( "Blockdev_Extra_Lines" ).text();
			Use_SMBIOS_Type0_Flag = ( Child_Element.firstChildElement( "Use_SMBIOS_Type0" ).text() == "true" );
			SMBIOS_Vendor = Child_Element.firstChildElement( "SMBIOS_Vendor" ).text();
			SMBIOS_Version = Child_Element.firstChildElement( "SMBIOS_Version" ).text();
			SMBIOS_Date = Child_Element.firstChildElement( "SMBIOS_Date" ).text();
			Use_SMBIOS_Type1_Flag = ( Child_Element.firstChildElement( "Use_SMBIOS_Type1" ).text() == "true" );
			SMBIOS_Manufacturer = Child_Element.firstChildElement( "SMBIOS_Manufacturer" ).text();
			SMBIOS_Product = Child_Element.firstChildElement( "SMBIOS_Product" ).text();
			SMBIOS_Type1_Version = Child_Element.firstChildElement( "SMBIOS_Type1_Version" ).text();
			SMBIOS_Serial = Child_Element.firstChildElement( "SMBIOS_Serial" ).text();
			SMBIOS_File = Child_Element.firstChildElement( "SMBIOS_File" ).text().trimmed();
			FW_CFG_Lines = Child_Element.firstChildElement( "FW_CFG_Lines" ).text();
			Audiodev_Backend = Child_Element.firstChildElement( "Audiodev_Backend" ).text().trimmed();
			{
				bool ok = false;
				const int tp = Child_Element.firstChildElement( "Audiodev_Timer_Period" ).text().toInt( &ok );
				Audiodev_Timer_Period = ok ? tp : 0;
			}
			{
				const QString host_def = Child_Element.firstChildElement( "Audio_Use_Host_Defaults" ).text().trimmed();
				Audio_Use_Host_Defaults = host_def.isEmpty() ? Audiodev_Backend.trimmed().isEmpty() : ( host_def == QLatin1String( "true" ) );
			}
			HDA_Codec = Child_Element.firstChildElement( "HDA_Codec" ).text().trimmed();
			Audio_Options = Child_Element.firstChildElement( "Audio_Options" ).text();
			Lab_Options = Child_Element.firstChildElement( "Lab_Options" ).text();
			{
				bool okj = false;
				const int j = Child_Element.firstChildElement( "VirtIO_Sound_Jacks" ).text().toInt( &okj );
				VirtIO_Sound_Jacks = okj ? j : -1;
				const int st = Child_Element.firstChildElement( "VirtIO_Sound_Streams" ).text().toInt( &okj );
				VirtIO_Sound_Streams = okj ? st : -1;
				const int ch = Child_Element.firstChildElement( "VirtIO_Sound_Chmaps" ).text().toInt( &okj );
				VirtIO_Sound_Chmaps = okj ? ch : -1;
			}
			Use_NUMA_Memdev_Flag = ( Child_Element.firstChildElement( "Use_NUMA_Memdev" ).text() == "true" );
			ICount = Child_Element.firstChildElement( "ICount" ).text().trimmed();
			Sandbox = Child_Element.firstChildElement( "Sandbox" ).text().trimmed();
			{
				const QString dwm = Child_Element.firstChildElement( "Display_Window_Mode" ).text().trimmed().toLower();
				if( dwm == QLatin1String( "embedded" ) || dwm == QLatin1String( "native" ) )
					Display_Window_Mode = dwm;
				else
					Display_Window_Mode = QStringLiteral( "auto" );
			}
			Intel_MacOS_Profile = ( Child_Element.firstChildElement( "Intel_MacOS_Profile" ).text() == "true" );
			Use_Apple_SMC_Flag = ( Child_Element.firstChildElement( "Use_Apple_SMC" ).text() == "true" );
			Apple_SMC_OSK = Child_Element.firstChildElement( "Apple_SMC_OSK" ).text();
			OpenCore_Boot_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "OpenCore_Boot_Path" ).text() );
			Mac_Recovery_Image_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Mac_Recovery_Image_Path" ).text() );
			Launch_Via_WSL = ( Child_Element.firstChildElement( "Launch_Via_WSL" ).text() == "true" );
#ifdef Q_OS_WIN
			// Explicit "whpx" storage always means native Windows Hyper-V (not WSL KVM).
			{
				QString accel_xml = Child_Element.firstChildElement( "Machine_Accelerator" ).text().trimmed().toLower();
				if( accel_xml.isEmpty() )
					accel_xml = Child_Element.firstChildElement( "Emulator_Type" ).text().trimmed().toLower();
				if( accel_xml == QLatin1String( "whpx" ) )
					Launch_Via_WSL = false;
			}
#endif
			GPU_Passthrough = ( Child_Element.firstChildElement( "GPU_Passthrough" ).text() == "true" );
			GPU_PCI_Address = Child_Element.firstChildElement( "GPU_PCI_Address" ).text().trimmed();
			GPU_Audio_PCI_Address = Child_Element.firstChildElement( "GPU_Audio_PCI_Address" ).text().trimmed();
			GPU_ROM_File = AQ_Normalize_File_Path( Child_Element.firstChildElement( "GPU_ROM_File" ).text() );
			{
				const QString mf = Child_Element.firstChildElement( "GPU_Passthrough_Multifunction" ).text();
				GPU_Passthrough_Multifunction = ( mf.isEmpty() || mf == QLatin1String( "true" ) );
			}
			Apple_SoC_Profile = ( Child_Element.firstChildElement( "Apple_SoC_Profile" ).text() == "true" ) ||
				Computer_Type.contains( QLatin1String( "applesoc" ), Qt::CaseInsensitive );
			Apple_Trustcache_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_Trustcache_Path" ).text() );
			Apple_Ticket_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_Ticket_Path" ).text() );
			Apple_SEP_FW_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_SEP_FW_Path" ).text() );
			Apple_SEP_ROM_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_SEP_ROM_Path" ).text() );
			Apple_SecureROM_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_SecureROM_Path" ).text() );
			Apple_IPSW_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_IPSW_Path" ).text() );
			Apple_Initrd_Path = AQ_Normalize_File_Path( Child_Element.firstChildElement( "Apple_Initrd_Path" ).text() );
			{
				const QString nand = Child_Element.firstChildElement( "Apple_Nand_Size_GiB" ).text().trimmed();
				bool ok = false;
				const int g = nand.toInt( &ok );
				if( ok && g > 0 )
					Apple_Nand_Size_GiB = AQ_Clamp_Apple_SoC_Nand_GiB( g );
				else
				{
					const QString root = QDir( AQ_Apple_SoC_Image_Dir( this ) )
						.filePath( QStringLiteral( "root" ) );
					const qint64 b = QFileInfo( root ).exists() ? QFileInfo( root ).size() : 0;
					Apple_Nand_Size_GiB = ( b > 0 )
						? AQ_Clamp_Apple_SoC_Nand_GiB( int( ( b + ( 1024LL * 1024 * 1024 / 2 ) )
							/ ( 1024LL * 1024 * 1024 ) ) )
						: AQ_Default_Apple_SoC_Nand_GiB();
				}
			}
			{
				const QString kaslr = Child_Element.firstChildElement( "Apple_KASLR_Off" ).text();
				// Preserve prior launch behavior for older VMs that always forced kaslr-off.
				Apple_KASLR_Off = ( kaslr.isEmpty() || kaslr == QLatin1String( "true" ) );
			}
			Apple_USB_Conn_Type = Child_Element.firstChildElement( "Apple_USB_Conn_Type" ).text().trimmed();
			Apple_USB_Conn_Addr = Child_Element.firstChildElement( "Apple_USB_Conn_Addr" ).text().trimmed();
			{
				bool ok = false;
				const int p = Child_Element.firstChildElement( "Apple_USB_Conn_Port" ).text().toInt( &ok );
				Apple_USB_Conn_Port = ( ok && p > 0 ) ? p : 0;
			}
			Apple_SoC_Image_Paths.clear();
			{
				QDomElement images = Child_Element.firstChildElement( "Apple_SoC_Images" );
				for( QDomNode n = images.firstChild(); ! n.isNull(); n = n.nextSibling() )
				{
					QDomElement img = n.toElement();
					if( img.isNull() || img.tagName() != QLatin1String( "Image" ) )
						continue;
					const QString name = img.attribute( QStringLiteral( "name" ) ).trimmed();
					const QString path = AQ_Normalize_File_Path( img.text() );
					if( ! name.isEmpty() && ! path.isEmpty() )
						Apple_SoC_Image_Paths.insert( name, path );
				}
			}
			
			// Enable KVM
			Enable_KVM = ! (Child_Element.firstChildElement("Enable_KVM").text() == "false" );
			
			// Use KVM IRQChip
			KVM_IRQChip = (Child_Element.firstChildElement("Use_KVM_IRQChip").text() == "true" );
			
			// Use No KVM Pit
			No_KVM_Pit = (Child_Element.firstChildElement("Use_No_KVM_Pit").text() == "true" );
			
			// KVM_No_Pit_Reinjection
			KVM_No_Pit_Reinjection = (Child_Element.firstChildElement("Use_KVM_No_Pit_Reinjection").text() == "true" );
			
			// Use_No_KVM_Pit
			KVM_Nesting = (Child_Element.firstChildElement("Use_KVM_Nesting").text() == "true" );
			
			// Use KVM Shadow Memory
			KVM_Shadow_Memory = (Child_Element.firstChildElement("Use_KVM_Shadow_Memory").text() == "true" );
			
			// KVM_Shadow_Memory_Size
			KVM_Shadow_Memory_Size = (uint)Child_Element.firstChildElement( "KVM_Shadow_Memory_Size" ).text().toInt();
			
			// Init Graphic Mode
			Second_Element = Child_Element.firstChildElement( "Init_Graphic_Mode" );
			
			// Enabled
			Init_Graphic_Mode.Set_Enabled( Second_Element.firstChildElement("Enabled").text() == "true" );
			
			// Width
			Init_Graphic_Mode.Set_Width( Second_Element.firstChildElement("Width").text().toInt() );
			
			// Height
			Init_Graphic_Mode.Set_Height( Second_Element.firstChildElement("Height").text().toInt() );
			
			// Depth
			Init_Graphic_Mode.Set_Depth( Second_Element.firstChildElement("Depth").text().toInt() );
			
			// Use No Frame
			No_Frame = (Child_Element.firstChildElement("Use_No_Frame").text() == "true" );
			
			// Use Alt Grab
			Alt_Grab = (Child_Element.firstChildElement("Use_Alt_Grab").text() == "true" );
			
			// Use No Quit
			No_Quit = (Child_Element.firstChildElement("Use_No_Quit").text() == "true");
			
			// Use Portrait
			Portrait = (Child_Element.firstChildElement("Use_Portrait").text() == "true");
			
			// Show_Cursor
			Show_Cursor = (Child_Element.firstChildElement("Show_Cursor").text() == "true");
			
			// Curses
			Curses = (Child_Element.firstChildElement("Curses").text() == "true");
			
			// RTC_TD_Hack
			RTC_TD_Hack = (Child_Element.firstChildElement("RTC_TD_Hack").text() == "true");
			
			// Start Date
			Start_Date = (Child_Element.firstChildElement("Use_Start_Date").text() == "true");
			
			// Start DateTime
			Start_DateTime = QDateTime::fromString( Child_Element.firstChildElement("Start_Date").text(), "dd.MM.yyyy HH:mm:ss" );
			
			// SPICE
			Second_Element = Child_Element.firstChildElement( "SPICE" );
			
			if( ! Second_Element.isNull() )
			{
				bool ok = false;
				
				SPICE.Use_SPICE( Second_Element.firstChildElement("Use_SPICE").text() == "true" );
				
				SPICE.Set_GXL_Devices_Count( Second_Element.firstChildElement("GXL_Devices_Count").text().toUInt(&ok) );
				if( ! ok ) AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE GXL_Devices_Count invalid!" );
				
				SPICE.Set_RAM_Size( Second_Element.firstChildElement("RAM_Size").text().toInt(&ok) );
				if( ! ok ) AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE RAM_Size invalid!" );
				
				SPICE.Set_Port( Second_Element.firstChildElement("Port").text().toUInt(&ok) );
				if( ! ok ) AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE Port invalid" );
				
				SPICE.Use_SPort( Second_Element.firstChildElement( "Use_SPort" ).text() == "true" );
				
				SPICE.Set_SPort( Second_Element.firstChildElement("SPort").text().toUInt(&ok) );
				if( ! ok ) AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE SPort invalid!" );
				
				SPICE.Use_Hostname( Second_Element.firstChildElement( "Use_Hostname" ).text() == "true" );
				
				SPICE.Set_Hostname( Second_Element.firstChildElement( "Hostname" ).text() );
				
				SPICE.Use_Image_Compression( Second_Element.firstChildElement( "Use_Image_Compression" ).text() == "true" );
				
				QString spiceIC = Second_Element.firstChildElement( "Image_Compression_Type" ).text();
				if( spiceIC == "on" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_on );
				else if( spiceIC == "auto_glz" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_auto_glz );
				else if( spiceIC == "auto_lz" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_auto_lz );
				else if( spiceIC == "quic" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_quic );
				else if( spiceIC == "glz" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_glz );
				else if( spiceIC == "lz" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_lz );
				else if( spiceIC == "off" )
					SPICE.Set_Image_Compression( VM::SPICE_IC_Type_off );
				else
					AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE image compression type invalid!" );
				
				SPICE.Use_Video_Stream_Compression( Second_Element.firstChildElement( "Use_Video_Stream_Compression" ).text() == "true" );
				
				SPICE.Use_Renderer( Second_Element.firstChildElement( "Use_Renderer" ).text() == "true" );
				
				QDomElement rendererListElement = Second_Element.firstChildElement( "Renderers_List" );
				if( rendererListElement.isNull() )
					AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE renderer list is empty!" );
				else
				{
					QList<VM::SPICE_Renderer> rendererList;
					QList<QDomElement> renderNodes = rendererListElement.childNodes();
                    QListIterator<QDomElement> it(renderNodes);					

					while( it.hasNext() )
					{
                        QDomElement el = it.next();
						QString rendererTypeStr = el.tagName();
						
						if( rendererTypeStr == "oglpbuf" )
							rendererList << VM::SPICE_Renderer_oglpbuf;
						else if( rendererTypeStr == "oglpixmap" )
							rendererList << VM::SPICE_Renderer_oglpixmap;
						else if( rendererTypeStr == "cairo" )
							rendererList << VM::SPICE_Renderer_cairo;
						else
							AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE renderer type invalid!" );
					}
					
					if( rendererList.isEmpty() )
						AQError( "bool Virtual_Machine::Load_VM( const QString &file_name )", "SPICE renderers list is empty!" );
					else
						SPICE.Set_Renderer_List( rendererList );
				}
				
				SPICE.Use_Playback_Compression( Second_Element.firstChildElement( "Use_Playback_Compression" ).text() == "true" );
				
				SPICE.Use_Password( Second_Element.firstChildElement( "Use_Password" ).text() == "true" );
				
				SPICE.Set_Password( Second_Element.firstChildElement( "Password" ).text() );
			}
			
			// Use VNC
			VNC = (Child_Element.firstChildElement("Use_VNC").text() == "true");
			
			// VNC Socket Mode
			VNC_Socket_Mode = (Child_Element.firstChildElement("VNC_Socket_Mode").text() == "true");
			
			// VNC Unix Socket Path
			VNC_Unix_Socket_Path = Child_Element.firstChildElement( "VNC_Unix_Socket_Path" ).text();
			
			// VNC Display Number
			VNC_Display_Number = (uint)Child_Element.firstChildElement( "VNC_Display_Number" ).text().toInt();
			
			// Use VNC Password
			VNC_Password = (Child_Element.firstChildElement("Use_VNC_Password").text() == "true");
			
			// Use VNC TLS
			VNC_TLS = (Child_Element.firstChildElement("Use_VNC_TLS").text() == "true");
			
			// Use VNC x509
			VNC_x509 = (Child_Element.firstChildElement("Use_VNC_x509").text() == "true");
			
			// VNC x509 Folder Path
			VNC_x509_Folder_Path = Child_Element.firstChildElement( "VNC_x509_Folder_Path" ).text();
			
			// Use VNC x509verify
			VNC_x509verify = (Child_Element.firstChildElement("Use_VNC_x509verify").text() == "true");
			
			// VNC x509verify Folder Path
			VNC_x509verify_Folder_Path = Child_Element.firstChildElement( "VNC_x509verify_Folder_Path" ).text();
			
			// Additional Arguments
			Additional_Args = Child_Element.firstChildElement( "Additional_Args" ).text();
			
			// Only_User_Args
			Only_User_Args = (Child_Element.firstChildElement("Only_User_Args").text() == "true");
			
			// Use_User_Emulator_Binary
			Use_User_Emulator_Binary = (Child_Element.firstChildElement("Use_User_Emulator_Binary").text() == "true");
			
			return true;
		}
	}
}

VM_Native_Storage_Device Virtual_Machine::Load_VM_Native_Storage_Device( const QDomElement &Second_Element ) const
{
    VM_Native_Storage_Device tmp_device;
	
	// Use File Path
	tmp_device.Use_File_Path( Second_Element.firstChildElement("Use_File_Path").text() == "true" );
	
	// File Path
	tmp_device.Set_File_Path( Second_Element.firstChildElement("File_Path").text() );
	
	// Use Interface
	tmp_device.Use_Interface( Second_Element.firstChildElement("Use_Interface").text() == "true" );
	
	// Interface
	QString interface_str = Second_Element.firstChildElement( "Interface" ).text();
	
	if( interface_str == "IDE" )
		tmp_device.Set_Interface( VM::DI_IDE );
	else if( interface_str == "SCSI" )
		tmp_device.Set_Interface( VM::DI_SCSI );
	else if( interface_str == "SD" )
		tmp_device.Set_Interface( VM::DI_SD );
	else if( interface_str == "MTD" )
		tmp_device.Set_Interface( VM::DI_MTD );
	else if( interface_str == "Floppy" )
		tmp_device.Set_Interface( VM::DI_Floppy );
	else if( interface_str == "PFlash" )
		tmp_device.Set_Interface( VM::DI_PFlash );
	else if( interface_str == "Virtio" )
		tmp_device.Set_Interface( VM::DI_Virtio );
	else if( interface_str == "Virtio_SCSI" )
		tmp_device.Set_Interface( VM::DI_Virtio_SCSI );
	else if( interface_str == "NVMe" || interface_str == "nvme" )
		tmp_device.Set_Interface( VM::DI_NVMe );
	else if( interface_str == "AHCI" || interface_str == "SATA" || interface_str == "ahci" )
		tmp_device.Set_Interface( VM::DI_AHCI );
	else if( interface_str == "" ) ; // No Value
	else
	{
        AQError( "VM_Native_Storage_Device Virtual_Machine::Load_VM_Native_Storage_Device( const QDomElement &Second_Element ) const",
				 "Storage Device Interface Default Section! Value: \"" + interface_str + "\"" );
	}
	
	// Use Bus Unit
	tmp_device.Use_Bus_Unit( Second_Element.firstChildElement("Use_Bus_Unit").text() == "true" );
	
	// Bus
	tmp_device.Set_Bus( Second_Element.firstChildElement("Bus").text().toInt() );
	
	// Unit
	tmp_device.Set_Unit( Second_Element.firstChildElement("Unit").text().toInt() );
	
	// Use Index
	tmp_device.Use_Index( Second_Element.firstChildElement("Use_Index").text() == "true" );
	
	// Index
	tmp_device.Set_Index( Second_Element.firstChildElement("Index").text().toInt() );
	
	// Use Media
	tmp_device.Use_Media( Second_Element.firstChildElement("Use_Media").text() == "true" );
	
	// Media
	QString media_str = Second_Element.firstChildElement( "Media" ).text().trimmed();
	
	if( media_str.isEmpty() || media_str.compare( QLatin1String( "Disk" ), Qt::CaseInsensitive ) == 0 )
		tmp_device.Set_Media( VM::DM_Disk );
	else if( media_str.compare( QLatin1String( "CD_ROM" ), Qt::CaseInsensitive ) == 0 ||
	         media_str.compare( QLatin1String( "CDROM" ), Qt::CaseInsensitive ) == 0 ||
	         media_str.compare( QLatin1String( "CD-ROM" ), Qt::CaseInsensitive ) == 0 )
	{
		tmp_device.Set_Media( VM::DM_CD_ROM );
		tmp_device.Use_Media( true ); // ensure media=cdrom survives reload (tobimensch#110)
	}
	else
	{
		AQWarning( "VM_Native_Storage_Device Virtual_Machine::Load_VM_Native_Storage_Device( const QDomElement &Second_Element ) const",
		           QStringLiteral( "Unknown Media \"%1\" - treating as Disk" ).arg( media_str ) );
		tmp_device.Set_Media( VM::DM_Disk );
	}
	
	// Use hdachs
	tmp_device.Use_hdachs( Second_Element.firstChildElement("Use_hdachs").text() == "true" );
	
	// Cyls
	tmp_device.Set_Cyls( Second_Element.firstChildElement("Cyls").text().toULongLong() );
	
	// Heads
	tmp_device.Set_Heads( Second_Element.firstChildElement("Heads").text().toULongLong() );
	
	// Secs
	tmp_device.Set_Secs( Second_Element.firstChildElement("Secs").text().toULongLong() );
	
	// Trans
	tmp_device.Set_Cyls( Second_Element.firstChildElement("Trans").text().toULongLong() );
	
	// Use Snapshot
	tmp_device.Use_Snapshot( Second_Element.firstChildElement("Use_Snapshot").text() == "true" );
	
	// Snapshot
	tmp_device.Set_Snapshot( Second_Element.firstChildElement("Snapshot").text() == "true" );
	
	// Use Cache
	tmp_device.Use_Cache( Second_Element.firstChildElement("Use_Cache").text() == "true" );
	
	// Cache
	tmp_device.Set_Cache( Second_Element.firstChildElement("Cache").text() );
	
	// Use AIO
	tmp_device.Use_AIO( Second_Element.firstChildElement("Use_AIO").text() == "true" );
	
	// AIO
	tmp_device.Set_AIO( Second_Element.firstChildElement("AIO").text() );
	
	// Use Boot
	tmp_device.Use_Boot( Second_Element.firstChildElement("Use_Boot").text() == "true" );

	// Boot
	tmp_device.Set_Boot( Second_Element.firstChildElement("Boot").text() == "true" );

	// Use Discard
	tmp_device.Use_Discard( Second_Element.firstChildElement("Use_Discard").text() == "true" );
	
	// Discard
	tmp_device.Set_Discard( Second_Element.firstChildElement("Discard").text() == "true" );
	tmp_device.Set_SSD( Second_Element.firstChildElement("SSD").text() == "true" );

	// Use Block Size
	tmp_device.Use_Block_Size( Second_Element.firstChildElement("Use_Block_Size").text() == "true" );

	// Logical Block Size
	tmp_device.Set_Logical_Block_Size( Second_Element.firstChildElement("Logical_Block_Size").text().toInt() > 0 ? Second_Element.firstChildElement("Logical_Block_Size").text().toInt() : 512 );

	// Physical Block Size
	tmp_device.Set_Physical_Block_Size( Second_Element.firstChildElement("Physical_Block_Size").text().toInt() > 0 ? Second_Element.firstChildElement("Physical_Block_Size").text().toInt() : 512 );

	// Read only. Missing on older VM files means the disk stays writable.
	tmp_device.Set_Read_Only( Second_Element.firstChildElement("Read_Only").text() == "true" );
	tmp_device.Set_Disk_Serial( Second_Element.firstChildElement("Disk_Serial").text() );

	return tmp_device;
}


VM_Shared_Folder Virtual_Machine::Load_VM_Shared_Folder( const QDomElement &Second_Element ) const
{
	VM_Shared_Folder tmp_device;
	
	// Folder Path
	tmp_device.Set_Folder( Second_Element.firstChildElement("Path").text() );
	tmp_device.Set_Security_Model( Second_Element.firstChildElement("Security_Model").text() );
	tmp_device.Set_Mount_Tag( Second_Element.firstChildElement("Mount_Tag").text() );
	tmp_device.Set_Read_Only( Second_Element.firstChildElement("Read_Only").text() == "true" );
	tmp_device.Set_Share_Kind( Second_Element.firstChildElement("Share_Kind").text() );
	
	return tmp_device;
}


void Virtual_Machine::Save_VM_Native_Storage_Device( QDomDocument &New_Dom_Document, QDomElement &Dom_Element,
                                                    const VM_Native_Storage_Device &device ) const
{
	// Use File Path
	QDomElement Sec_Element = New_Dom_Document.createElement( "Use_File_Path" );
	Dom_Element.appendChild( Sec_Element );
	QDomText Dom_Text;
	
	if( device.Use_File_Path() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// File Path
	Sec_Element = New_Dom_Document.createElement( "File_Path" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_File_Path() );
	Sec_Element.appendChild( Dom_Text );
	
	// Use Interface
	Sec_Element = New_Dom_Document.createElement( "Use_Interface" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Interface() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Interface
	switch( device.Get_Interface() )
	{
		case VM::DI_IDE:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "IDE" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_SCSI:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "SCSI" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_SD:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "SD" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_MTD:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "MTD" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_Floppy:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "Floppy" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_PFlash:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "PFlash" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DI_Virtio:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "Virtio" );
			Sec_Element.appendChild( Dom_Text );
			break;

		case VM::DI_Virtio_SCSI:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "Virtio_SCSI" );
			Sec_Element.appendChild( Dom_Text );
			break;

		case VM::DI_NVMe:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "NVMe" );
			Sec_Element.appendChild( Dom_Text );
			break;

		case VM::DI_AHCI:
			Sec_Element = New_Dom_Document.createElement( "Interface" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "AHCI" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		default:
			AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
					 "Storage Device Interface Default Section!" );
			break;
	}
	
	// Use Bus Unit
	Sec_Element = New_Dom_Document.createElement( "Use_Bus_Unit" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Bus_Unit() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Bus
	Sec_Element = New_Dom_Document.createElement( "Bus" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Bus()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Unit
	Sec_Element = New_Dom_Document.createElement( "Unit" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Unit()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Use Index
	Sec_Element = New_Dom_Document.createElement( "Use_Index" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Index() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Index
	Sec_Element = New_Dom_Document.createElement( "Index" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Index()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Use Media
	Sec_Element = New_Dom_Document.createElement( "Use_Media" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Media() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Media
	switch( device.Get_Media() )
	{
		case VM::DM_Disk:
			Sec_Element = New_Dom_Document.createElement( "Media" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "Disk" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		case VM::DM_CD_ROM:
			Sec_Element = New_Dom_Document.createElement( "Media" );
			Dom_Element.appendChild( Sec_Element );
			Dom_Text = New_Dom_Document.createTextNode( "CD_ROM" );
			Sec_Element.appendChild( Dom_Text );
			break;
			
		default:
			AQError( "bool Virtual_Machine::Create_VM_File( const QString &file_name, bool template_mode )",
						"Storage Device Media Default Section!" );
			break;
	}
	
	// Use hdachs
	Sec_Element = New_Dom_Document.createElement( "Use_hdachs" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_hdachs() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Cyls
	Sec_Element = New_Dom_Document.createElement( "Cyls" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Cyls()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Heads
	Sec_Element = New_Dom_Document.createElement( "Heads" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Heads()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Secs
	Sec_Element = New_Dom_Document.createElement( "Secs" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Secs()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Trans
	Sec_Element = New_Dom_Document.createElement( "Trans" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number(device.Get_Trans()) );
	Sec_Element.appendChild( Dom_Text );
	
	// Use Snapshot
	Sec_Element = New_Dom_Document.createElement( "Use_Snapshot" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Snapshot() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Snapshot
	Sec_Element = New_Dom_Document.createElement( "Snapshot" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Get_Snapshot() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Use Cache
	Sec_Element = New_Dom_Document.createElement( "Use_Cache" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Cache() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Cache
	Sec_Element = New_Dom_Document.createElement( "Cache" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_Cache() );
	Sec_Element.appendChild( Dom_Text );
	
	// Use AIO
	Sec_Element = New_Dom_Document.createElement( "Use_AIO" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_AIO() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// AIO
	Sec_Element = New_Dom_Document.createElement( "AIO" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_AIO() );
	Sec_Element.appendChild( Dom_Text );
	
	// Use Boot
	Sec_Element = New_Dom_Document.createElement( "Use_Boot" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Use_Boot() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	
	// Boot
	Sec_Element = New_Dom_Document.createElement( "Boot" );
	Dom_Element.appendChild( Sec_Element );
	
	if( device.Get_Boot() )
		Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
		Dom_Text = New_Dom_Document.createTextNode( "false" );
	
	Sec_Element.appendChild( Dom_Text );
	// Use Discard
	Sec_Element = New_Dom_Document.createElement( "Use_Discard" );
	Dom_Element.appendChild( Sec_Element );

	const bool can_discard = ( ! device.Use_Media() || device.Get_Media() == VM::DM_Disk );
	if( device.Use_Discard() && can_discard )
	        Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
	        Dom_Text = New_Dom_Document.createTextNode( "false" );

	Sec_Element.appendChild( Dom_Text );

	// Discard
	Sec_Element = New_Dom_Document.createElement( "Discard" );
	Dom_Element.appendChild( Sec_Element );

	if ( device.Get_Discard() && can_discard )
	        Dom_Text = New_Dom_Document.createTextNode( "true" );
	else
	        Dom_Text = New_Dom_Document.createTextNode( "false" );

	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "SSD" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_SSD() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );

	// Use Block Size
	Sec_Element = New_Dom_Document.createElement( "Use_Block_Size" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Use_Block_Size() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );

	// Logical Block Size
	Sec_Element = New_Dom_Document.createElement( "Logical_Block_Size" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( device.Get_Logical_Block_Size() ) );
	Sec_Element.appendChild( Dom_Text );

	// Physical Block Size
	Sec_Element = New_Dom_Document.createElement( "Physical_Block_Size" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( QString::number( device.Get_Physical_Block_Size() ) );
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Read_Only" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_Read_Only() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Disk_Serial" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( device.Get_Disk_Serial() );
	Sec_Element.appendChild( Dom_Text );
}

void Virtual_Machine::Save_VM_Shared_Folder( QDomDocument &New_Dom_Document, QDomElement &Dom_Element,
													const VM_Shared_Folder &shared_folder ) const
{
	// Folder Path
	QDomElement Sec_Element = New_Dom_Document.createElement( "Path" );
	Dom_Element.appendChild( Sec_Element );
	QDomText Dom_Text = New_Dom_Document.createTextNode( shared_folder.Get_Folder() );	
	
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Security_Model" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( shared_folder.Get_Security_Model() );
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Mount_Tag" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( shared_folder.Get_Mount_Tag() );
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Read_Only" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( shared_folder.Get_Read_Only() ? "true" : "false" );
	Sec_Element.appendChild( Dom_Text );

	Sec_Element = New_Dom_Document.createElement( "Share_Kind" );
	Dom_Element.appendChild( Sec_Element );
	Dom_Text = New_Dom_Document.createTextNode( shared_folder.Get_Share_Kind() );
	Sec_Element.appendChild( Dom_Text );
}


bool Virtual_Machine::Save_VM()
{
	return Create_VM_File( VM_XML_File_Path, false );
}

bool Virtual_Machine::Save_VM( const QString &file_name )
{
	return Create_VM_File( file_name, false );
}

// The IPSW companion must be Inferno's x86_64 QEMU. Stock qemu-system-x86_64
// has no usb-tcp-remote, so the iPhone never sees a USB host and never
// shows the trust dialog.
static bool AQ_VM_Is_Inferno_USB_Companion( const Virtual_Machine *vm )
{
	if( ! vm || AQ_Is_Apple_SoC_VM( vm ) )
		return false;
	const QString name = vm->Get_Machine_Name();
	if( name.contains( QLatin1String( "IPSW Restore Companion" ), Qt::CaseInsensitive ) ||
	    name.contains( QLatin1String( "Inferno Companion" ), Qt::CaseInsensitive ) )
		return true;
	for( int i = 0; i < vm->Get_Network_Redirections_Count(); ++i )
	{
		const VM_Redirection &r = vm->Get_Network_Redirection( i );
		if( r.Get_Protocol().compare( QLatin1String( "tcp" ), Qt::CaseInsensitive ) == 0 &&
		    r.Get_Host_Port() == 32222 && r.Get_Guest_Port() == 22 )
			return true;
	}
	return false;
}

static QString AQ_QEMU_Arg_Value( const QStringList &args, const QString &flag )
{
	const int ix = args.indexOf( flag );
	if( ix < 0 || ix + 1 >= args.count() )
		return QString();
	return args.at( ix + 1 );
}

static QString AQ_QEMU_Accel_Value( const QStringList &args )
{
	const QString machine = AQ_QEMU_Arg_Value( args, QStringLiteral( "-machine" ) );
	const int at = machine.indexOf( QLatin1String( "accel=" ) );
	if( at >= 0 )
	{
		QString accel = machine.mid( at + 6 );
		const int comma = accel.indexOf( QLatin1Char( ',' ) );
		if( comma >= 0 )
			accel = accel.left( comma );
		return accel;
	}
	return AQ_QEMU_Arg_Value( args, QStringLiteral( "-accel" ) );
}

static QString AQ_QEMU_Audio_Value( const QStringList &args )
{
	QString audio = AQ_QEMU_Arg_Value( args, QStringLiteral( "-audiodev" ) );
	const int comma = audio.indexOf( QLatin1Char( ',' ) );
	if( comma >= 0 )
		audio = audio.left( comma );
	return audio;
}

static int Get_Emulator_Monitor_Base_Port()
{
	QSettings settings;
	if( settings.contains( "Emulator_Monitor_Port" ) )
		return settings.value( "Emulator_Monitor_Port" ).toInt();
	return settings.value( "Emulator_MonGitor_Port", 36000 ).toInt();
}

static bool Port_Looks_HyperV_Reserved( int port )
{
	// Common dynamic exclusions seen on Win10/11 with Hyper-V / WSL / NAT.
	// Also treat the historical AQEMU default 26000 band as unsafe.
	if( port >= 25995 && port <= 26094 )
		return true;
	if( port >= 26129 && port <= 26228 )
		return true;
	return false;
}

static quint16 Allocate_Embedded_Monitor_Port( int embedded_display_port, quint16 qmp_port,
                                               int spice_port, int vnc_port )
{
	int preferred = Get_Emulator_Monitor_Base_Port()
	                + ( embedded_display_port >= 0 ? embedded_display_port : 0 );
	// Old installs defaulted to 26000, which Hyper-V often reserves ? QEMU aborts.
	if( preferred < 1024 || Port_Looks_HyperV_Reserved( preferred ) )
		preferred = 36000;

	quint16 candidate = Find_Free_TCP_Port( (quint16)preferred );

	for( int attempt = 0; attempt < 200; ++attempt )
	{
		if( candidate != 0 &&
		    ! Port_Looks_HyperV_Reserved( (int)candidate ) &&
		    candidate != qmp_port &&
		    candidate != (quint16)spice_port &&
		    candidate != (quint16)vnc_port )
		{
			return candidate;
		}
		candidate = Find_Free_TCP_Port( 0 ); // OS ephemeral - avoids reserved ranges
	}

	candidate = Find_Free_TCP_Port( 0 );
	return candidate != 0 ? candidate : (quint16)36000;
}

static QChar Boot_Letter( VM::Boot_Device type )
{
	switch( type )
	{
		case VM::Boot_From_FDA: return QLatin1Char( 'a' );
		case VM::Boot_From_FDB: return QLatin1Char( 'b' );
		case VM::Boot_From_HDD: return QLatin1Char( 'c' );
		case VM::Boot_From_CDROM: return QLatin1Char( 'd' );
		case VM::Boot_From_Network1:
		case VM::Boot_From_Network2:
		case VM::Boot_From_Network3:
		case VM::Boot_From_Network4:
			return QLatin1Char( 'n' );
		default:
			return QChar();
	}
}

static bool Is_Network_Boot( VM::Boot_Device type )
{
	return type == VM::Boot_From_Network1 || type == VM::Boot_From_Network2 ||
	       type == VM::Boot_From_Network3 || type == VM::Boot_From_Network4;
}

static QString Storage_Boot_Path( const VM_Storage_Device &dev )
{
	if( ! dev.Get_File_Name().isEmpty() )
		return dev.Get_File_Name();
	if( dev.Get_Native_Mode() && dev.Get_Native_Device().Use_File_Path() )
		return dev.Get_Native_Device().Get_File_Path();
	return QString();
}

static bool Media_Is_Bootable_Now( const Virtual_Machine &vm, VM::Boot_Device type )
{
	switch( type )
	{
		case VM::Boot_From_FDA:
		{
			const QString p = Storage_Boot_Path( vm.Get_FD0() );
			return vm.Get_FD0().Get_Enabled() && ! p.isEmpty() && QFile::exists( p );
		}
		case VM::Boot_From_FDB:
		{
			const QString p = Storage_Boot_Path( vm.Get_FD1() );
			return vm.Get_FD1().Get_Enabled() && ! p.isEmpty() && QFile::exists( p );
		}
		case VM::Boot_From_CDROM:
		{
			const QString p = Storage_Boot_Path( vm.Get_CD_ROM() );
			if( vm.Get_CD_ROM().Get_Enabled() && ! p.isEmpty() && QFile::exists( p ) )
				return true;
			// Intel macOS: OpenCore / Recovery ISOs are the CD-class boot media
			if( vm.Use_Intel_MacOS_Profile() )
			{
				const QString oc = AQ_Normalize_File_Path( vm.Get_OpenCore_Boot_Path() );
				if( ! oc.isEmpty() && QFile::exists( oc ) )
					return true;
				const QString rec = AQ_Normalize_File_Path( vm.Get_Mac_Recovery_Image_Path() );
				if( ! rec.isEmpty() && QFile::exists( rec ) )
					return true;
			}
			// Modern multi-drive support: check extra optical drives in Storage_Devices
			for( const VM_Native_Storage_Device &sd : vm.Get_Storage_Devices_List() )
			{
				if( sd.Use_Media() && sd.Get_Media() == VM::DM_CD_ROM )
				{
					if( sd.Use_File_Path() && ! sd.Get_File_Path().isEmpty() && QFile::exists( sd.Get_File_Path() ) )
						return true;
				}
			}
			return false;
		}
		case VM::Boot_From_HDD:
		{
			const VM_HDD disks[] = { vm.Get_HDA(), vm.Get_HDB(), vm.Get_HDC(), vm.Get_HDD() };
			for( const VM_HDD &d : disks )
			{
				const QString p = Storage_Boot_Path( d );
				if( d.Get_Enabled() && ! p.isEmpty() && AQ_Storage_Path_Present( p ) )
					return true;
			}
			// Native / Device Manager extra storage (virtio, NVMe, -)
			const QList<VM_Native_Storage_Device> &extra = vm.Get_Storage_Devices_List();
			for( int i = 0; i < extra.count(); ++i )
			{
				if( ! extra[i].Use_File_Path() )
					continue;
				if( extra[i].Use_Media() && extra[i].Get_Media() == VM::DM_CD_ROM )
					continue;
				const QString p = extra[i].Get_File_Path();
				if( ! p.isEmpty() && AQ_Storage_Path_Present( p ) )
					return true;
			}
			return false;
		}
		case VM::Boot_From_Network1:
		case VM::Boot_From_Network2:
		case VM::Boot_From_Network3:
		case VM::Boot_From_Network4:
			return vm.Get_Use_Network();
		default:
			return false;
	}
}

static int Bootindex_For( const Virtual_Machine &vm, VM::Boot_Device want )
{
	int idx = 1;
	bool net_seen = false;
	const QList<VM::Boot_Order> &list = vm.Get_Boot_Order_List();
	for( int i = 0; i < list.count(); ++i )
	{
		if( ! list[i].Enabled )
			continue;
		if( ! Media_Is_Bootable_Now( vm, list[i].Type ) )
			continue;
		if( Is_Network_Boot( list[i].Type ) )
		{
			if( net_seen )
				continue;
			net_seen = true;
		}
		if( list[i].Type == want ||
		    ( Is_Network_Boot( want ) && Is_Network_Boot( list[i].Type ) ) )
			return idx;
		++idx;
	}
	// Not in the enabled boot order ? omit bootindex (do not reuse 1).
	return 0;
}

// QEMU rejects a repeated bootindex. One Build_QEMU_Args pass claims each
// number once; a later device of the same boot type is left without one.
static QSet<int> Bootindex_Claimed;

static int Claim_Bootindex( int boot_idx )
{
	if( boot_idx <= 0 )
		return 0;
	if( Bootindex_Claimed.contains( boot_idx ) )
		return 0;
	Bootindex_Claimed.insert( boot_idx );
	return boot_idx;
}

static QString With_Bootindex( const QString &device_args, int boot_idx )
{
	boot_idx = Claim_Bootindex( boot_idx );
	if( boot_idx > 0 )
		return device_args + ",bootindex=" + QString::number( boot_idx );
	return device_args;
}

// When this launch uses WSL, the Windows exe may be missing or may lack a
// display server that the Linux QEMU has. Do not drop -spice/-vnc from a
// Windows-side probe in that case.
static bool Display_Server_Available( bool launch_via_wsl, const QString &qemu_binary, bool spice )
{
	if( launch_via_wsl )
		return true;
	if( qemu_binary.isEmpty() || ! QFile::exists( qemu_binary ) )
		return true;
	return spice ? AQ_QEMU_Has_SPICE( qemu_binary ) : AQ_QEMU_Has_VNC( qemu_binary );
}

// Classic IDE index 0 is primary master (-hda). On pc, index 2 is secondary
// master (ide.1 unit 0). On q35 the ICH9 AHCI ports are one drive each, and
// -drive if=ide,index=2 lands on ide.2, not ide.1.
static bool Machine_Uses_AHCI_IDE_Index( const QString &machine )
{
	return machine.contains( QLatin1String( "q35" ), Qt::CaseInsensitive );
}

static QString Classic_IDE_Device( const QString &kind, const QString &drive_id, int ide_index,
                                   bool ahci_ports = false )
{
	if( ide_index < 0 )
		ide_index = 0;
	const int bus = ahci_ports ? ide_index : ide_index / 2;
	const int unit = ahci_ports ? 0 : ide_index % 2;
	return QStringLiteral( "%1,drive=%2,bus=ide.%3,unit=%4" )
		.arg( kind, drive_id )
		.arg( bus )
		.arg( unit );
}

// Prefer the saved image format, then the qcow2 header. A .img name is not
// enough to call the file raw: some disks are qcow2 with that suffix.
static QString Drive_Format_For_File( const QString &path, const QString &stored_format )
{
	const QString stored = stored_format.trimmed().toLower();
	if( ! stored.isEmpty() &&
	    stored != QLatin1String( "auto" ) &&
	    stored != QLatin1String( "unknown" ) )
		return stored;

	QFile image( path );
	if( image.open( QIODevice::ReadOnly ) )
	{
		const QByteArray mag = image.read( 4 );
		if( mag.size() == 4 && mag.at( 0 ) == 'Q' && mag.at( 1 ) == 'F' &&
		    mag.at( 2 ) == 'I' && quint8( mag.at( 3 ) ) == 0xfb )
			return QStringLiteral( "qcow2" );
	}

	const QString lower = path.toLower();
	if( lower.endsWith( QLatin1String( ".qcow2" ) ) ||
	    lower.endsWith( QLatin1String( ".qcow" ) ) )
		return QStringLiteral( "qcow2" );
	if( lower.endsWith( QLatin1String( ".vmdk" ) ) )
		return QStringLiteral( "vmdk" );
	if( lower.endsWith( QLatin1String( ".vhdx" ) ) )
		return QStringLiteral( "vhdx" );
	if( lower.endsWith( QLatin1String( ".vdi" ) ) )
		return QStringLiteral( "vdi" );
	if( lower.endsWith( QLatin1String( ".vpc" ) ) )
		return QStringLiteral( "vpc" );
	return QString();
}

QString Virtual_Machine::Get_X86_Boot_Order_Letters() const
{
	QString letters;
	bool net_seen = false;
	const QList<VM::Boot_Order> &list = Get_Boot_Order_List();
	for( int i = 0; i < list.count(); ++i )
	{
		if( ! list[i].Enabled )
			continue;
		if( ! Media_Is_Bootable_Now( *this, list[i].Type ) )
			continue;
		if( Is_Network_Boot( list[i].Type ) )
		{
			if( net_seen )
				continue;
			net_seen = true;
		}
		const QChar letter = Boot_Letter( list[i].Type );
		if( ! letter.isNull() )
			letters += letter;
	}
	return letters;
}

static bool Guest_Supports_Boot_Splash( const Virtual_Machine &vm )
{
	// SeaBIOS on a PC. UEFI draws its own logo and ignores -boot splash.
	if( vm.Use_UEFI() )
		return false;
	const QString ct = vm.Get_Computer_Type().toLower();
	return ct.contains( QLatin1String( "qemu-system-i386" ) )
		|| ct.contains( QLatin1String( "qemu-system-x86_64" ) )
		|| ct == QLatin1String( "qemu" )
		|| ct == QLatin1String( "qemu-system-x86" );
}

static QString Build_X86_Boot_Arg( const Virtual_Machine &vm, bool show_menu )
{
	const QString letters = vm.Get_X86_Boot_Order_Letters();
	if( letters.isEmpty() )
		return QString();

	QSettings splash_settings;
	const bool app_logo = splash_settings.value( QStringLiteral( "Show_Boot_Logo" ), QStringLiteral( "yes" ) ).toString() != QLatin1String( "no" );
	const bool splash = app_logo && vm.Get_Show_Boot_Logo() && Guest_Supports_Boot_Splash( vm );
	const bool firmware_setup = vm.Wants_Boot_To_Firmware_Setup() && ! vm.Use_UEFI();
	// The picture is only drawn when menu=on. splash-time lets the guest continue.
	// SeaBIOS has no true "enter setup"; firmware-setup requests open the boot menu.
	const bool menu = show_menu || splash || firmware_setup;
	QString arg = QString( "order=%1,menu=%2" ).arg( letters, menu ? QStringLiteral( "on" ) : QStringLiteral( "off" ) );
	int wait_ms = 0;
	if( menu && vm.Get_Boot_Menu_Seconds() > 0 )
		wait_ms = vm.Get_Boot_Menu_Seconds() * 1000;
	else if( firmware_setup )
		wait_ms = 10000;
	else if( splash )
		wait_ms = 3000;
	if( splash )
	{
		QString path = AQ_Ensure_Boot_Splash_File();
		if( ! path.isEmpty() )
		{
			path.replace( QLatin1String( "," ), QLatin1String( ",," ) );
			arg += QStringLiteral( ",splash=" ) + path;
		}
	}
	if( wait_ms > 0 )
	{
		if( wait_ms > 65535 )
			wait_ms = 65535;
		arg += QStringLiteral( ",splash-time=%1" ).arg( wait_ms );
	}
	return arg;
}

#ifdef Q_OS_WIN
static void AQ_Replace_Audiodev_Argument( QStringList *args, const QString &body )
{
	if( ! args )
		return;
	const QString repl = body.trimmed();
	if( repl.isEmpty() )
		return;
	for( int i = 0; i + 1 < args->size(); ++i )
	{
		QString tok = args->at( i ).trimmed();
		if( tok.startsWith( QLatin1Char( '"' ) ) && tok.endsWith( QLatin1Char( '"' ) ) && tok.size() >= 2 )
			tok = tok.mid( 1, tok.size() - 2 );
		if( tok != QLatin1String( "-audiodev" ) )
			continue;
		const QString old = args->at( i + 1 );
		if( old.startsWith( QLatin1Char( '"' ) ) && old.endsWith( QLatin1Char( '"' ) ) )
			( *args )[ i + 1 ] = QLatin1Char( '"' ) + repl + QLatin1Char( '"' );
		else
			( *args )[ i + 1 ] = repl;
		return;
	}
}
#endif

QStringList Virtual_Machine::Build_QEMU_Args()
{
	// Existing XP/.aqemu files may still have cirrus + SMP=2; force proven defaults.
	Ensure_Windows_XP_Family_Defaults();
	// OS/2 Warp: VirtIO/ACPI ? LVM.DLL Error 9; force IDE + TCG defaults.
	Ensure_OS2_Family_Defaults();
	// ReactOS: wiki QEMU profile (IDE / std / AC97 / e1000).
	Ensure_ReactOS_Defaults();

	QStringList Args;
	Bootindex_Claimed.clear();

	// Portable / bundled QEMU: always pin -L to the share/ next to the binary
	// so embedded (-display none) sessions find SeaBIOS/EDK2 without relying on
	// a compile-time install prefix.
	if( ! Build_QEMU_Args_for_Tab_Info )
	{
		QString system_name = Current_Emulator_Devices.System.QEMU_Name;
		if( system_name.isEmpty() )
			system_name = Computer_Type;
		const QString bin_path = Get_Current_Emulator_Binary_Path( system_name );
		const QStringList data_dirs = AQ_Get_QEMU_Data_Dirs( bin_path );
		if( ! data_dirs.isEmpty() )
		{
			for( int di = 0; di < data_dirs.count(); ++di )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					Args << "-L" << ( QStringLiteral( "\"" ) + data_dirs.at( di ) + QLatin1Char( '"' ) );
				else
					Args << "-L" << data_dirs.at( di );
			}
		}
		else if( ! bin_path.isEmpty() )
		{
			AQWarning( "Virtual_Machine::Build_QEMU_Args()",
			           QString( "No QEMU firmware share/ found near \"%1\". "
			                    "Guest may fail to start (missing BIOS/EDK2)." )
			               .arg( bin_path ) );
		}
	}

	if( No_Defaults )
		Args << "-nodefaults";

	if( Use_IOThread_Flag )
		Args << "-object" << "iothread,id=aq-iothread0";

	if( Use_Secret_Object_Flag )
	{
		QString sid = Secret_ID.trimmed().isEmpty() ? QStringLiteral( "sec0" ) : Secret_ID.trimmed();
		QString sobj = QStringLiteral( "secret,id=" ) + sid;
		if( ! Secret_File.trimmed().isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				sobj += QStringLiteral( ",file=\"" ) + Secret_File + QStringLiteral( "\"" );
			else
				sobj += QStringLiteral( ",file=" ) + Secret_File;
		}
		else if( ! Secret_Data.isEmpty() )
		{
			// data= is plain text; prefer file= for production secrets
			QString d = Secret_Data;
			d.replace( QLatin1Char( ',' ), QLatin1String( ",," ) );
			sobj += QStringLiteral( ",data=" ) + d;
		}
		Args << "-object" << sobj;
	}

	// Extra user-defined -blockdev nodes (graph editor)
	{
		const QStringList bd_lines = Blockdev_Extra_Lines.split( QLatin1Char( '\n' ), QString::SkipEmptyParts );
		for( const QString &raw : bd_lines )
		{
			const QString line = raw.trimmed();
			if( line.isEmpty() || line.startsWith( QLatin1Char( '#' ) ) ) continue;
			Args << "-blockdev" << line;
		}
	}

	if( ! Incoming_URI.trimmed().isEmpty() )
		Args << "-incoming" << Incoming_URI.trimmed();

	// Introducing a second argument collector for the Storage-part,
	// because the new 'Virtio_SCSI' generated argument list requires the
	// VirtIO SCSI storage adapter leading any storage device in the
	// argument list. Because i can only detect the requirement of this
	// additional arg after each storage device has been examined, these
	// storage arguments must be collected in a separate list and then
	// appended to Args *after* the "-device" "virtio-scsi-pci,id=aq-vscsi"
	// arguments where appended ...
	QStringList StorageArgs;

	// Win9x/XP text-mode setup needs QEMU's own SDL/GTK window. Bundled QEMU
	// is often headless-only (-display none + VNC); Prefer_Native_VGA_Window
	// skips the embed path (Start_impl selects an SDL-capable binary).
	// Reims / Apple SoC on Windows/WSL must never use QEMU sdl/gtk,gl=on (WSLg DRI3 /
	// no host window). Product path is -display none + VNC embed in AQEMU.
	const bool force_nographic =
		Display_Backend.trimmed().toLower() == QLatin1String( "nographic" );
	const bool is_reims_display =
		Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
	const bool is_apple_soc_display = AQ_Is_Apple_SoC_VM( this );
#ifdef Q_OS_WIN
	const bool force_reims_embedded = is_reims_display;
	const bool force_apple_soc_embedded = is_apple_soc_display;
	// Store / headless Windows QEMU builds reject -display gtk|sdl. Force AQEMU
	// embed (-display none + VNC) when the binary has no native GUI backend.
	bool force_headless_embed = false;
	{
		QString system_name = Current_Emulator_Devices.System.QEMU_Name;
		if( system_name.isEmpty() )
			system_name = Computer_Type;
		const QString preferred = Get_Current_Emulator_Binary_Path( system_name );
		const QStringList avail = AQ_QEMU_List_Display_Backends( preferred );
		const QString db = Display_Backend.trimmed().toLower();
		// spice-app is not a window on this build. QEMU's spice server exits
		// with "Failed to open SPICE sockets" before the guest starts.
		const bool spice_app = ( db == QLatin1String( "spice-app" ) );
		const bool wants_native =
			Prefer_Native_VGA_Window() ||
			db == QLatin1String( "gtk" ) ||
			db == QLatin1String( "sdl" ) ||
			spice_app;
		if( wants_native )
		{
			const bool has_native =
				avail.contains( QLatin1String( "sdl" ) ) ||
				avail.contains( QLatin1String( "gtk" ) );
			// Force the AQEMU window when there is no gtk/sdl, when the probe
			// could not run, or when the saved backend is the broken spice-app.
			if( spice_app ||
			    ( ! avail.isEmpty() && ! has_native ) ||
			    ( avail.isEmpty() &&
			      ( db == QLatin1String( "gtk" ) || db == QLatin1String( "sdl" ) ) ) )
			{
				force_headless_embed = true;
				AQDebug( "Virtual_Machine::Build_QEMU_Args_General()",
					 QStringLiteral(
						 "QEMU has no working native window — showing the guest "
						 "with SPICE inside AQEMU instead of \"%1\"" )
						 .arg( db.isEmpty() ? QStringLiteral( "native" ) : db ) );
			}
		}
	}
#else
	const bool force_reims_embedded = false;
	const bool force_apple_soc_embedded = false;
	const bool force_headless_embed = false;
#endif
	const bool native_vga_window =
		! force_nographic &&
		! force_reims_embedded &&
		! force_apple_soc_embedded &&
		! force_headless_embed &&
		! Build_QEMU_Args_for_Tab_Info &&
		! Build_QEMU_Args_for_Script_Mode &&
		Prefer_Native_VGA_Window();

	const bool embedded_session =
		! force_nographic &&
		! Build_QEMU_Args_for_Tab_Info &&
		! Build_QEMU_Args_for_Script_Mode &&
		( force_reims_embedded ||
		  force_apple_soc_embedded ||
		  force_headless_embed ||
		  ( Settings.value( "Embedded_Session", "yes" ).toString() == "yes" &&
		    ! native_vga_window ) );

	if( embedded_session )
	{
		if( QMP_Port <= 0 )
			QMP_Port = Find_Free_TCP_Port( 4444 );
		if( Embedded_Spice_Port <= 0 )
			Embedded_Spice_Port = Find_Free_TCP_Port( 5930 );
		if( Embedded_VNC_Port <= 0 )
		{
			const int first_vnc = Settings.value( "First_VNC_Port", "5910" ).toString().toInt();
			Embedded_VNC_Port = Find_Free_TCP_Port( (quint16)qMax( 5901, first_vnc ) );
		}

		if( QMP_Port > 0 )
			Args << "-qmp" << QString( "tcp:127.0.0.1:%1,server,nowait" ).arg( QMP_Port );
	}

	#ifdef Q_OS_WIN
	QString monitor_host = Settings.value("Emulator_Monitor_Hostname", "127.0.0.1").toString();
	if( monitor_host.toLower() == "localhost" ) monitor_host = "127.0.0.1";

	Monitor_Port = Allocate_Embedded_Monitor_Port( Embedded_Display_Port, (quint16)QMP_Port,
	                                               Embedded_Spice_Port, Embedded_VNC_Port );

	Args << "-monitor" << QString("tcp:%1:%2,server,nowait")
						  .arg(monitor_host)
						  .arg( Monitor_Port );
	Monitor_Hostname = monitor_host;
	#else
	QString monitor_host = Settings.value("Emulator_Monitor_Hostname", "127.0.0.1").toString();
	if( Settings.value("Emulator_Monitor_Type", "stdio").toString() == "tcp" )
	{
		Monitor_Port = Allocate_Embedded_Monitor_Port( Embedded_Display_Port, (quint16)QMP_Port,
		                                               Embedded_Spice_Port, Embedded_VNC_Port );

		Args << "-monitor" << QString("tcp:%1:%2,server,nowait")
							  .arg(monitor_host)
							  .arg( Monitor_Port );
		Monitor_Hostname = monitor_host;
	}
	else
	{
		Args << "-monitor" << "stdio";
	}
	#endif
	
	// Saved?
	if( ! Start_Snapshot_Tag.isEmpty() )
	{
		Args << "-loadvm" << Start_Snapshot_Tag;
		Load_Mode = true;
	}
	else if( State == VM::VMS_Saved )
	{
		Args << "-loadvm" << "aqemu_save";
		Load_Mode = true;
	}
	else
	{
		Load_Mode = false;
	}
	
	if( Current_Emulator_Devices.System.QEMU_Name.isEmpty() )
	{
		AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
				 "Current_Emulator_Devices is empty!" );
		Update_Current_Emulator_Devices();
		
		if( Current_Emulator_Devices.System.QEMU_Name.isEmpty() )
		{
			AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
					 "Current_Emulator_Devices is empty! AQEMU Break :(" );
			return Args;
		}
	}
	
	// SMP Mode
	int smp_count = SMP.SMP_Count;
	if( smp_count < 1 ) smp_count = 1;
	// Win95/98/XP Force_TCG: single CPU only (SMP hangs or destabilizes legacy).
	if( Force_TCG )
		smp_count = 1;
	// aarch64 under TCG with 1 vCPU is unusably slow; match kiosk default of 4
	const bool virt_arch_for_smp =
		Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "riscv", Qt::CaseInsensitive );
	if( virt_arch_for_smp && smp_count < 2 )
		smp_count = 4;

	if( Intel_MacOS_Profile && smp_count >= 1 )
	{
		Args << "-smp" << QString( "sockets=1,cores=%1,threads=1" ).arg( smp_count );
	}
	else if( AQ_Is_Apple_SoC_VM( this ) )
	{
		// Inferno with SEP FW/ROM requires smp.cpus >= 2. Never drop -smp because a
		// probed PSO_SMP_Count (often 1) is lower than the MACHINE-tab CPU count 
		// that left QEMU at default 1 CPU and produced "Too few CPU cores SEP".
		int apple_smp = smp_count;
		if( apple_smp < 2 &&
		    ( ! Get_Apple_SEP_FW_Path().trimmed().isEmpty() ||
		      ! Get_Apple_SEP_ROM_Path().trimmed().isEmpty() ) )
			apple_smp = 2;
		Args << "-smp" << QString::number( apple_smp );
	}
	else if( smp_count <= Current_Emulator_Devices.PSO_SMP_Count )
	{
		if( Current_Emulator_Devices.PSO_SMP_Cores ||
			Current_Emulator_Devices.PSO_SMP_Threads ||
			Current_Emulator_Devices.PSO_SMP_Sockets ||
			Current_Emulator_Devices.PSO_SMP_MaxCPUs )
		{
			if( smp_count > 1 ||
				SMP.SMP_Cores > 0 ||
				SMP.SMP_Threads > 0 ||
				SMP.SMP_Sockets > 0 ||
				SMP.SMP_MaxCPUs > 0 )
			{
				QString smp_args = QString::number( smp_count );
				
				if( Current_Emulator_Devices.PSO_SMP_Cores && SMP.SMP_Cores > 0 )
					smp_args += ",cores=" + QString::number( SMP.SMP_Cores );
				
				if( Current_Emulator_Devices.PSO_SMP_Threads && SMP.SMP_Threads > 0 )
					smp_args += ",threads=" + QString::number( SMP.SMP_Threads );
				
				if( Current_Emulator_Devices.PSO_SMP_Sockets && SMP.SMP_Sockets > 0 )
					smp_args += ",sockets=" + QString::number( SMP.SMP_Sockets );
				
				if( Current_Emulator_Devices.PSO_SMP_MaxCPUs && SMP.SMP_MaxCPUs > 0 )
					smp_args += ",maxcpus=" + QString::number( SMP.SMP_MaxCPUs );
				
				Args << "-smp" << smp_args;
			}
		}
		else
		{
			if( smp_count > 1 )
				Args << "-smp" << QString::number( smp_count );
		}
	}
	
	const QString accel_bin = Get_Current_Emulator_Binary_Path( Current_Emulator_Devices.System.QEMU_Name );
	const AQ_Accel_Flags accel_avail = AQ_Accelerator_Availability( Computer_Type, accel_bin, Use_WSL_Runtime() );
	bool use_whpx_arm = false;
#ifdef Q_OS_WIN
	const bool arm_family_guest =
		Computer_Type.contains( QLatin1String( "aarch64" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "qemu-system-arm" ), Qt::CaseInsensitive );
	use_whpx_arm = arm_family_guest &&
	    ! AQ_Is_Apple_SoC_VM( this ) &&
	    ! Use_WSL_Runtime() &&
	    ! Force_TCG &&
	    Machine_Accelerator == VM::KVM &&
	    accel_avail.whpx;
#else
	Q_UNUSED( use_whpx_arm );
	Q_UNUSED( accel_avail );
#endif

	// CPU Model
	// TCG aarch64 / Win11 ARM: -cpu max,pauth-impdef=on (PAuth without full crypto cost).
	// WHPX on Windows ARM: -cpu max. -cpu host on Insider WHPX-ARM has been tied to
	// host crashes. cortex-a76 is not in QEMU's WHPX CPU list (TCG only).
	// KVM on ARM hosts: -cpu host. Bare -cpu max without pauth-impdef is too slow under TCG.
	// Win95/98 (Force_TCG): period CPU - modern "max"/"host" hangs at splash under WHPX/TCG.
	{
		QString cpu_arg;
		if( ! CPU_Type.trimmed().isEmpty() )
		{
			cpu_arg = CPU_Type.trimmed();
		}
		else if( Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
				 Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
				 Computer_Type.contains( "applesoc", Qt::CaseInsensitive ) )
		{
			#ifdef Q_OS_WIN
			cpu_arg = use_whpx_arm ? QStringLiteral( "max" ) : QStringLiteral( "max,pauth-impdef=on" );
			#else
			if( Machine_Accelerator == VM::KVM )
				cpu_arg = QStringLiteral( "host" );
			else
				cpu_arg = QStringLiteral( "max,pauth-impdef=on" );
			#endif
		}

		if( Computer_Type.contains( "applesoc", Qt::CaseInsensitive ) && cpu_arg.contains( "pauth-impdef" ) && ! CPU_Type.trimmed().isEmpty() && CPU_Type.trimmed() != "max" )
		{
			cpu_arg = CPU_Type.trimmed();
		}

		if( Force_TCG )
		{
			// pentium2 is x86-only - never rewrite POWER/SPARC/etc CPUs.
			const bool is_x86_guest =
				Computer_Type.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) ||
				Computer_Type.contains( QLatin1String( "i386" ), Qt::CaseInsensitive );
			if( is_x86_guest )
			{
				const QString c = cpu_arg.trimmed().toLower();
				if( c.isEmpty() || c == QLatin1String( "max" ) || c == QLatin1String( "host" ) ||
					c.startsWith( QLatin1String( "qemu64" ) ) || c.startsWith( QLatin1String( "qemu32" ) ) )
					cpu_arg = QStringLiteral( "pentium2" );
			}
		}

		if( Intel_MacOS_Profile )
		{
			// LongQT / modern Intel macOS (10.11+): Skylake-Client-v4 + GenuineIntel.
			// Penryn alone often reaches the kernel then dies with "still waiting for root device".
			QString base = cpu_arg.trimmed();
			if( base.isEmpty() || base == QLatin1String( "max" ) || base == QLatin1String( "host" ) ||
			    base.startsWith( QLatin1String( "qemu" ) ) ||
			    base.startsWith( QLatin1String( "Penryn" ), Qt::CaseInsensitive ) )
				base = QStringLiteral( "Skylake-Client-v4" );
			const int comma = base.indexOf( QLatin1Char( ',' ) );
			if( comma > 0 )
				base = base.left( comma );
			QStringList feats;
			feats << base;
			feats << QStringLiteral( "vendor=GenuineIntel" );
			/*
			 * macOS resets in the first seconds of XNU if the TSC is not
			 * invariant. On TCG the counter is scaled to this rate.
			 */
			feats << QStringLiteral( "+invtsc" );
			feats << QStringLiteral( "tsc-frequency=2000000000" );
			#ifdef Q_OS_WIN
			if( Use_WSL_Runtime() )
			{
				const QString distro = Settings.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
				if( WSL_Has_KVM( distro, false ) &&
				    AQ_Guest_Matches_Host_Architecture( Computer_Type ) )
				{
					feats << QStringLiteral( "kvm=on" );
					feats << QStringLiteral( "vmware-cpuid-freq=on" );
				}
			}
			#endif
			cpu_arg = feats.join( QLatin1Char( ',' ) );
		}

		if( ! cpu_arg.isEmpty() )
		{
			const bool aarch64 =
				Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
				Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive );
			#ifdef Q_OS_WIN
			if( use_whpx_arm )
				cpu_arg = QStringLiteral( "max" );
			const bool tcg_guest = aarch64 && ! use_whpx_arm;
			#else
			const bool tcg_guest = aarch64 && Machine_Accelerator != VM::KVM;
			#endif
			// Under TCG, promote bare "max" / "neoverse-n1" to max+pauth-impdef.
			if( tcg_guest )
			{
				if( cpu_arg == QLatin1String( "max" ) ||
					cpu_arg == QLatin1String( "neoverse-n1" ) )
					cpu_arg = QStringLiteral( "max,pauth-impdef=on" );
				else if( cpu_arg.startsWith( QLatin1String( "max," ) ) &&
						 ! cpu_arg.contains( QLatin1String( "pauth-impdef" ) ) )
					cpu_arg += QStringLiteral( ",pauth-impdef=on" );
			}
			Args << "-cpu" << cpu_arg;
		}
	}
	
	// Host method is -audiodev. Guest cards are -device and share id=snd0.
	// PC Speaker is not a second isa-pcspk device; it is pcspk-audiodev on -machine.
	const bool need_audiodev =
		Audio_Card.Audio_sb16 || Audio_Card.Audio_es1370 || Audio_Card.Audio_Adlib ||
		Audio_Card.Audio_GUS || Audio_Card.Audio_AC97 || Audio_Card.Audio_HDA ||
		Audio_Card.Audio_cs4231a || Audio_Card.Audio_VirtIO || Audio_Card.Audio_USB ||
		Audio_Card.Audio_PC_Speaker;
	
	if( need_audiodev )
	{
		// Spice audio is legal only together with -spice. Windows embedded
		// display is VNC and does not pass -spice. Linux embedded does.
		const QString disp_now = Display_Backend.trimmed().toLower();
		const bool spice_audio =
#ifdef Q_OS_WIN
			! embedded_session &&
#endif
			( embedded_session || SPICE.Use_SPICE() || disp_now == QLatin1String( "spice-app" ) );
		const QString forced_backend;
		const QString bin = Get_Current_Emulator_Binary_Path( Current_Emulator_Devices.System.QEMU_Name );
		// Embedded Windows sessions on a SPICE-capable QEMU do pass -spice.
		// Spice audio is valid only with that server. DirectSound is the
		// Windows speaker backend when the launch does not pass -spice.
		bool spice_audio_now = spice_audio;
#ifdef Q_OS_WIN
		spice_audio_now = Display_Server_Available( Use_WSL_Runtime(), bin, true ) &&
			( embedded_session || SPICE.Use_SPICE() ||
			  Display_Backend.trimmed().compare( QLatin1String( "spice-app" ), Qt::CaseInsensitive ) == 0 );
#endif
		const QString audiodev_arg = AQ_Audio_Build_Audiodev(
			Audio_Use_Host_Defaults, Audio_Options, Audiodev_Backend, Audiodev_Timer_Period,
			bin, forced_backend, spice_audio_now );
		Args << "-audiodev" << audiodev_arg;
		
		if( Audio_Card.Audio_VirtIO )
		{
			QString virt = QStringLiteral( "virtio-sound-pci,audiodev=snd0" );
			if( VirtIO_Sound_Jacks >= 0 )
				virt += QStringLiteral( ",jacks=%1" ).arg( VirtIO_Sound_Jacks );
			if( VirtIO_Sound_Streams >= 0 )
				virt += QStringLiteral( ",streams=%1" ).arg( VirtIO_Sound_Streams );
			if( VirtIO_Sound_Chmaps >= 0 )
				virt += QStringLiteral( ",chmaps=%1" ).arg( VirtIO_Sound_Chmaps );
			Args << "-device" << virt;
		}
		
		if( Audio_Card.Audio_USB )
		{
			// usb-audio needs a USB controller
			Args << "-device" << "qemu-xhci,id=usb_audio_xhci";
			Args << "-device" << "usb-audio,bus=usb_audio_xhci.0,audiodev=snd0";
		}
		
		if( Audio_Card.Audio_HDA )
		{
			if( Intel_MacOS_Profile )
				Args << "-device" << "ich9-intel-hda,id=hda0,bus=pcie.0,addr=0x1b";
			else
				Args << "-device" << "intel-hda,id=hda0";
			const QString codec = AQ_Audio_HDA_Codec_Name( HDA_Codec );
			Args << "-device" << QStringLiteral( "%1,bus=hda0.0,audiodev=snd0" ).arg( codec );
		}
		
		if( Audio_Card.Audio_AC97 )
			Args << "-device" << "AC97,audiodev=snd0";
		
		if( Audio_Card.Audio_es1370 )
			Args << "-device" << "ES1370,audiodev=snd0";
		
		if( Audio_Card.Audio_sb16 )
			Args << "-device" << "sb16,audiodev=snd0";
		
		if( Audio_Card.Audio_Adlib )
			Args << "-device" << "adlib,audiodev=snd0";
		
		if( Audio_Card.Audio_GUS )
			Args << "-device" << "gus,audiodev=snd0";
		
		if( Audio_Card.Audio_cs4231a )
			Args << "-device" << "cs4231a,audiodev=snd0";
		
		// PC speaker: not pluggable as -device isa-pcspk on many QEMU builds
		// ("Parameter 'driver' expects a pluggable device type"). Classic pc/isapc
		// already include it; keep the UI flag for capability display only.
	}
	
	// Effective machine type. aarch64/arm/riscv have no QEMU default ? must pass virt
	// (matches win11-pi5-kiosk: -M virt,accel=kvm).
	QString effective_machine = Machine_Type;
	// qemu-system-ppc64 with an empty -M defaults to pseries (SLOF) - fine for AIX,
	// catastrophic for classic Mac OS X if the user left Machine blank after a bad import.
	// qemu-system-ppc defaults to g3beige; prefer mac99 (New World / OS X era).
	if( effective_machine.isEmpty() &&
	    Computer_Type.contains( QLatin1String( "qemu-system-ppc" ), Qt::CaseInsensitive ) &&
	    ! Computer_Type.contains( QLatin1String( "ppc64" ), Qt::CaseInsensitive ) )
		effective_machine = QStringLiteral( "mac99" );
	const bool is_virt_arch =
		Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "riscv", Qt::CaseInsensitive );
	const bool is_apple_soc_storage = AQ_Is_Apple_SoC_VM( this );
	// pSeries / PowerNV / s390 / classic Mac (mac99) / Inferno have no PC ISA floppy/IDE bus.
	const bool no_pc_fdd_ide =
		is_virt_arch ||
		is_apple_soc_storage ||
		effective_machine.contains( QLatin1String( "pseries" ), Qt::CaseInsensitive ) ||
		effective_machine.contains( QLatin1String( "powernv" ), Qt::CaseInsensitive ) ||
		effective_machine.contains( QLatin1String( "mac99" ), Qt::CaseInsensitive ) ||
		effective_machine.contains( QLatin1String( "g3beige" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "s390" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "qemu-system-ppc" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "sparc" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "mips" ), Qt::CaseInsensitive );
	// NeXT Cube: onboard ESP SCSI + framebuffer; no PCI virtio, firmware via -bios.
	const bool is_next_cube =
		effective_machine.contains( QLatin1String( "next-cube" ), Qt::CaseInsensitive );
	if( effective_machine.isEmpty() && is_virt_arch )
		effective_machine = "virt";
	// QEMU warns that old versioned virt-N.M aliases are deprecated; alias to current "virt".
	if( is_virt_arch )
	{
		static const QRegExp virt_ver( QStringLiteral( "^virt-\\d+\\.\\d+$" ), Qt::CaseInsensitive );
		if( virt_ver.exactMatch( effective_machine.trimmed() ) )
			effective_machine = QStringLiteral( "virt" );
	}
	
	// Keyboard Layout (language)
	if( Keyboard_Layout != "Default" )
		Args << "-k" << Get_Keyboard_Layout();
	
	// Video ? architecture-aware: device-based (virtio-gpu) vs legacy -vga.
	// Win11 ARM lifecycle (BVM): install = ramfb only; first_boot/normal = virtio-gpu only.
	QString effective_video = System_Info::Sanitize_Video_Card( Computer_Type, Video_Card, Machine_Type );
	const bool is_reims_vgpu = Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
	const bool is_apple_soc_video = AQ_Is_Apple_SoC_VM( this );
	// Reims architecture always presents via reims-vgpu-pci (-vga none), never cirrus/std.
	if( is_reims_vgpu )
		effective_video = QStringLiteral( "reims-vgpu-pci" );
	// Inferno Apple SoC: no PC VGA device  display is onboard (SDL/VNC host window only).
	if( is_apple_soc_video )
		effective_video.clear();
	const bool is_x86_pc =
		Computer_Type.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "i386" ), Qt::CaseInsensitive );

	if( effective_video == QLatin1String( "virtio" ) )
		effective_video = is_x86_pc ? QStringLiteral( "virtio-vga" ) : QStringLiteral( "virtio-gpu-pci" );

	if( is_virt_arch )
	{
		// virt rejects -vga std/cirrus/qxl. vmware-svga is a PCI device and stays.
		if( effective_video == "std" || effective_video == "cirrus" ||
		    effective_video == "qxl" || effective_video == "virtio-vga" ||
		    effective_video == "virtio" )
		{
			effective_video = QStringLiteral( "virtio-gpu-pci" );
		}
	}

	const bool win11_early_display =
		is_virt_arch && Win11_Lifecycle_Mode == VM::Win11_Install;
	if( win11_early_display )
		effective_video = QStringLiteral( "ramfb" );

	const bool win11_post_install =
		is_virt_arch &&
		( Win11_Lifecycle_Mode == VM::Win11_First_Boot ||
		  Win11_Lifecycle_Mode == VM::Win11_Normal );

	const bool legacy_vga =
		effective_video == "std" || effective_video == "cirrus" ||
		effective_video == "vmware" || effective_video == "qxl" ||
		effective_video == "xenfb" || effective_video == "virtio" ||
		effective_video == "cg3" || effective_video == "tcx" ||
		effective_video == "none";

	const bool device_based_video =
		! is_apple_soc_video &&
		( System_Info::Uses_Device_Based_Video( Computer_Type ) ||
		  is_reims_vgpu ||
		  effective_video == "virtio-gpu-pci" || effective_video == "virtio-gpu-gl-pci" ||
		  effective_video == "virtio-vga" || effective_video == "virtio-vga-gl" ||
		  effective_video == "ramfb" ||
		  ( ! effective_video.isEmpty() && ! legacy_vga ) );

	if( is_apple_soc_video )
	{
		// Intentionally emit no -vga / -device <video>.
	}
	else if( effective_video == QLatin1String( "vmware" ) ||
	         effective_video == QLatin1String( "vmware-svga" ) ||
	         ( Intel_MacOS_Profile && effective_video == QLatin1String( "std" ) ) )
	{
		const bool gpu_passthrough =
			Intel_MacOS_Profile && GPU_Passthrough && ! GPU_PCI_Address.trimmed().isEmpty();
		Args << "-vga" << "none";
		if( ! gpu_passthrough )
		{
			int vram_mb = 64;
			int rw = 0, rh = 0;
			if( AQ_Resolve_Display_Size( Display_Resolution, &rw, &rh ) &&
			    ( rw * rh ) >= ( 2560 * 1440 ) )
				vram_mb = 256;
			Args << "-device"
			     << QStringLiteral( "vmware-svga,id=video0,vgamem_mb=%1" ).arg( vram_mb );
		}
	}
	else if( device_based_video )
	{
		if( effective_video == "reims-vgpu-pci" || effective_video == "apple-gfx-pci" || is_reims_vgpu )
		{
			Args << "-vga" << "none";
			// tqmane windows-native-tahoe exposes apple-gfx-pci; Linux/WSL Reims
			// commonly uses reims-vgpu-pci. Prefer the native Windows device name.
			QString reims_pci = QStringLiteral( "reims-vgpu-pci" );
#ifdef Q_OS_WIN
			if( ! Use_WSL_Runtime() )
				reims_pci = QStringLiteral( "apple-gfx-pci" );
#endif
			bool have_reims = false;
			for( int ai = 0; ai < Args.size(); ++ai )
			{
				if( Args.at( ai ).contains( QLatin1String( "reims-vgpu-pci" ), Qt::CaseInsensitive ) ||
				    Args.at( ai ).contains( QLatin1String( "apple-gfx-pci" ), Qt::CaseInsensitive ) )
				{
					have_reims = true;
					break;
				}
			}
			if( ! have_reims )
			{
				// Product path: secondary PCI bridge + UEFI GOP option ROM on BAR
				// (OpenCore has no built-in driver for 0x106B:0xEEEE without it).
				Args << "-device"
				     << QStringLiteral( "pci-bridge,chassis_nr=5,id=aqemu_reims_br,bus=pcie.0,addr=0x1e" );
				QString reims_dev = reims_pci + QStringLiteral( ",id=reimsvgpu,bus=aqemu_reims_br,addr=0x0" );
				const QString gop_rom = AQ_Find_Reims_GOP_ROM();
				if( ! gop_rom.isEmpty() )
				{
					QString rom = gop_rom;
					if( ! Build_QEMU_Args_for_Script_Mode )
						rom = rom; // WSL rewrite happens later for paths
					if( Build_QEMU_Args_for_Script_Mode )
						reims_dev += QStringLiteral( ",romfile=\"%1\",rombar=1" ).arg( rom );
					else
						reims_dev += QStringLiteral( ",romfile=%1,rombar=1" ).arg( rom );
					AQDebug( "QStringList Virtual_Machine::Build_QEMU_Args()",
					         QStringLiteral( "Reims UEFI GOP romfile=%1" ).arg( rom ) );
				}
				else
				{
					AQWarning( "QStringList Virtual_Machine::Build_QEMU_Args()",
					           QStringLiteral( "reims-vgpu-gop.rom not found under share/resources; "
					                           "OpenCore will stay black without UEFI GOP" ) );
				}
				Args << "-device" << reims_dev;
			}
		}
		else if( effective_video == "none" || effective_video == "-nographic" )
		{
			Args << "-nographic";
		}
		else if( effective_video == "ramfb" )
			Args << "-device" << "ramfb";
		else if( effective_video == "virtio-gpu-gl-pci" )
			Args << "-device" << "virtio-gpu-gl-pci";
		else if( effective_video == "virtio-vga-gl" )
			Args << "-device" << "virtio-vga-gl";
		else if( ( effective_video == "virtio-gpu-pci" ||
		           effective_video == "virtio-vga" ||
		           effective_video == "virtio" ||
		           ( ( effective_video.isEmpty() || effective_video == "default" ) &&
		             ( System_Info::Uses_Device_Based_Video( Computer_Type ) ) ) ) &&
		         !is_reims_vgpu &&
		         effective_video != "none" )
		{
			QString dev_name = is_x86_pc ? QStringLiteral( "virtio-vga" ) : QStringLiteral( "virtio-gpu-pci" );
			if( effective_video == "virtio-gpu-pci" || effective_video == "virtio-vga" )
				dev_name = effective_video;
			QString virtio = dev_name + QStringLiteral( ",edid=on,max_outputs=1" );
			const QString mode = Display_Resolution.trimmed().toLower();
			int rw = 0, rh = 0;
			bool have_size = false;

			// In embedded session mode, NEVER lock xres/yres on virtio-gpu/virtio-vga.
			// Locking xres/yres locks QEMU's scanout buffer to a fixed hardware size,
			// causing black letterboxing and preventing guest OS dynamic resolution changes.
			if( ! embedded_session && ! mode.isEmpty() && mode != "native" && mode != "auto" )
			{
				int nrw = 0, nrh = 0;
				if( AQ_Resolve_Display_Size( mode, &nrw, &nrh ) )
				{
					rw = nrw;
					rh = nrh;
					have_size = true;
				}
			}

			// BVM: virtio-gpu xres/yres can break Win11 ARM boot after OOBE.
			if( have_size && ! win11_post_install )
				virtio += QString( ",xres=%1,yres=%2" ).arg( rw ).arg( rh );

			Args << "-device" << virtio;
		}
		else if( !is_reims_vgpu && effective_video != "none" )
		{
			// Arbitrary display device from -device help / probe catalog (ati-vga, sm501, -)
			Args << "-device" << effective_video;
		}
	}
	else if( Current_Emulator_Devices.PSO_Std_VGA ) // QEMU before 0.10 style
	{
		if( effective_video == "none" )
			Args << "-nographic";
		else if( effective_video == "std" )
			Args << "-std-vga";
		else if( ! effective_video.isEmpty() )
			Args << effective_video;
	}
	else if( ! effective_video.isEmpty() )
	{
		if( effective_video == "none" )
			Args << "-vga" << "none";
		else if( Intel_MacOS_Profile && GPU_Passthrough && ! GPU_PCI_Address.trimmed().isEmpty() )
		{
			// Real AMD dGPU via VFIO - no emulated VGA.
			Args << "-vga" << "none";
		}
		else
			Args << "-vga" << effective_video;
	}

	// Machine + accelerator.
	// thread=multi is an -accel property, NOT a -machine property
	// (putting it on -machine causes: Property 'virt-*.thread' not found).
	//
	// Reims apple-gfx on Linux/WSL needs guest RAM as a shared memfd (host
	// page size, no hugetlb) so the library can remap guest pages. Windows
	// PE uses anonymous RAM (memfd is a Linux backend).
	const bool reims_shared_ram =
		is_reims_vgpu && Memory_Size > 0 &&
		!( Use_NUMA_Flag && NUMA_Nodes >= 2 )
#ifdef Q_OS_WIN
		&& Use_WSL_Runtime()
#endif
		;
	if( reims_shared_ram )
	{
		Args << QStringLiteral( "-object" )
		     << ( QStringLiteral( "memory-backend-memfd,id=aqemu_reims_ram,share=on,size=" )
		          + QString::number( Memory_Size ) + QLatin1Char( 'M' ) );
	}
	Args << "-machine";
	QStringList props;
	const bool apple_soc = AQ_Is_Apple_SoC_VM( this );
	if( apple_soc )
	{
		props << AQ_Build_Apple_SoC_Machine_Props( this, Use_WSL_Runtime() );
	}
	else
	{
		if( ! effective_machine.isEmpty() )
			props << effective_machine;

		// GICv3 for modern aarch64 guests (Win11 ARM / Linux virt).
		// Explicit gic-version=3 (not max) so TCG on x86 never silently falls back to GICv2.
		// WHPX cannot instantiate a GICv3 ITS ("ITS not supported on WHPX").
		// msi=gicv2m is the MSI controller QEMU uses for WHPX.
		// highmem=off limits the whole map to 32 bits. RAM starts at 1 GiB, so
		// an 8 GiB guest is rejected ("memory exceeds it by 5368709120 bytes").
		// The 512 GiB high PCIe window is what does not belong on this WHPX
		// path. RAM above 4 GiB stays, and those high windows stay off.
		if( is_virt_arch &&
			( Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
			  Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ) &&
			effective_machine.contains( QLatin1String( "virt" ), Qt::CaseInsensitive ) )
		{
			const bool whpx_virt =
#ifdef Q_OS_WIN
				Machine_Accelerator == VM::KVM && ! Use_WSL_Runtime() && accel_avail.whpx;
#else
				false;
#endif
			props << QStringLiteral( "gic-version=3" );
			if( whpx_virt )
			{
				props << QStringLiteral( "msi=gicv2m" );
				props << QStringLiteral( "highmem=on" );
				props << QStringLiteral( "highmem-redists=off" );
				props << QStringLiteral( "highmem-ecam=off" );
				props << QStringLiteral( "highmem-mmio=off" );
			}
			else
			{
				props << QStringLiteral( "highmem=on" );
				props << QStringLiteral( "its=on" );
			}
		}
		const bool x86_q35 =
			( Computer_Type.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) ||
			  Computer_Type.contains( QLatin1String( "i386" ), Qt::CaseInsensitive ) ) &&
			effective_machine.contains( QLatin1String( "q35" ), Qt::CaseInsensitive );
		const QString uefi_code_l = UEFI_CODE_File.toLower();
		if( x86_q35 && UEFI &&
		    ( uefi_code_l.contains( QLatin1String( "secure" ) ) ||
		      uefi_code_l.contains( QLatin1String( "secboot" ) ) ) &&
		    ! Machine_Extra_Props.contains( QLatin1String( "smm=" ), Qt::CaseInsensitive ) )
			props << QStringLiteral( "smm=on" );
		if( reims_shared_ram )
			props << QStringLiteral( "memory-backend=aqemu_reims_ram" );
	}

	bool use_separate_tcg_accel = false;
	bool legacy_force_tcg = Force_TCG && ! is_virt_arch;
	#ifdef Q_OS_WIN
	// The Machine combo is the accelerator that is launched.
	// WHPX is stored as KVM with Launch_Via_WSL off.
	// qemu-system-applesoc.exe includes TCG only. KVM is the WSL ELF.
	if( apple_soc && Machine_Accelerator == VM::KVM && Use_WSL_Runtime() )
		props << QStringLiteral( "accel=kvm" );
	else if( apple_soc )
		use_separate_tcg_accel = true;
	else if( legacy_force_tcg )
		use_separate_tcg_accel = true;
	else if( Machine_Accelerator == VM::KVM && Use_WSL_Runtime() && accel_avail.kvm )
		props << QStringLiteral( "accel=kvm" );
	else if( Machine_Accelerator == VM::KVM && ! Use_WSL_Runtime() && accel_avail.whpx )
		props << ( is_virt_arch ? QStringLiteral( "accel=whpx" ) : QStringLiteral( "accel=whpx:hax:tcg" ) );
	else if( Machine_Accelerator == VM::XEN && accel_avail.xen )
		props << QStringLiteral( "accel=xen:tcg" );
	else
		use_separate_tcg_accel = true;
	#else
	if( apple_soc )
	{
		if( Machine_Accelerator == VM::KVM && accel_avail.kvm )
			props << QStringLiteral( "accel=kvm:tcg" );
		else
			use_separate_tcg_accel = true;
	}
	else if( legacy_force_tcg || Machine_Accelerator == VM::TCG )
		use_separate_tcg_accel = true;
	else if( Machine_Accelerator == VM::KVM && accel_avail.kvm )
		props << QStringLiteral( "accel=kvm:tcg" );
	else if( Machine_Accelerator == VM::XEN && accel_avail.xen )
		props << QStringLiteral( "accel=xen:tcg" );
	else
		use_separate_tcg_accel = true;
	#endif

	if( Current_Emulator_Devices.PSO_KVM_Shadow_Memory && KVM_Shadow_Memory )
		props << "kvm_shadow_mem=" + QString::number( KVM_Shadow_Memory_Size * 1024 );

	if( ! Machine_Extra_Props.trimmed().isEmpty() )
	{
		const QStringList extra = Machine_Extra_Props.split( QLatin1Char( ',' ), QString::SkipEmptyParts );
		const bool whpx_virt =
#ifdef Q_OS_WIN
			is_virt_arch &&
			( Computer_Type.contains( QLatin1String( "aarch64" ), Qt::CaseInsensitive ) ||
			  Computer_Type.contains( QLatin1String( "qemu-system-arm" ), Qt::CaseInsensitive ) ) &&
			effective_machine.contains( QLatin1String( "virt" ), Qt::CaseInsensitive ) &&
			Machine_Accelerator == VM::KVM && ! Use_WSL_Runtime() && accel_avail.whpx;
#else
			false;
#endif
		for( int ei = 0; ei < extra.count(); ++ei )
		{
			const QString p = extra[ei].trimmed();
			if( p.isEmpty() )
				continue;
			if( whpx_virt &&
			    ( p.startsWith( QLatin1String( "its=" ), Qt::CaseInsensitive ) ||
			      p.startsWith( QLatin1String( "highmem=" ), Qt::CaseInsensitive ) ||
			      p.startsWith( QLatin1String( "highmem-" ), Qt::CaseInsensitive ) ||
			      p.compare( QLatin1String( "msi=its" ), Qt::CaseInsensitive ) == 0 ) )
				continue;
			props << p;
		}
	}

	bool pcspk_global = false;
	const bool x86_pcspk =
		Computer_Type.contains( QLatin1String( "i386" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive );
	if( Audio_Card.Audio_PC_Speaker && need_audiodev && x86_pcspk )
	{
		const QString bin = Get_Current_Emulator_Binary_Path( Current_Emulator_Devices.System.QEMU_Name );
		const QString machine_for_probe = effective_machine.trimmed().isEmpty()
			? QStringLiteral( "pc" ) : effective_machine.trimmed();
		if( AQ_Audio_Machine_Has_Pcspk_Property( bin, machine_for_probe ) )
			props << QStringLiteral( "pcspk-audiodev=snd0" );
		else
			pcspk_global = true;
	}

	Args << props.join(",");
	if( pcspk_global )
		Args << "-global" << "isa-pcspk.audiodev=snd0";

	// TCG: multi-thread + larger TB cache (Gemini/Linaro tips). tb-size is an -accel prop, not -tb-size.
	// Legacy Win9x (Force_TCG): thread=single - multi-thread TCG also breaks splash?desktop.
	// PowerPC (and other non-MTTCG guests) warn/break with thread=multi - use single.
	if( use_separate_tcg_accel )
	{
		const bool no_mttcg =
			legacy_force_tcg ||
			Computer_Type.contains( QLatin1String( "qemu-system-ppc" ), Qt::CaseInsensitive ) ||
			Computer_Type.contains( QLatin1String( "m68k" ), Qt::CaseInsensitive ) ||
			Computer_Type.contains( QLatin1String( "sparc" ), Qt::CaseInsensitive ) ||
			Computer_Type.contains( QLatin1String( "mips" ), Qt::CaseInsensitive );
		if( no_mttcg )
			Args << "-accel" << "tcg,thread=single";
		else
			Args << "-accel" << "tcg,thread=multi,tb-size=1024";
	}
	// KVM Options
	//if( Current_Emulator_Devices.PSO_Enable_KVM && Enable_KVM )
	//	Args << "-enable-kvm";
	
	if( Current_Emulator_Devices.PSO_No_KVM_IRQChip && KVM_IRQChip )
		Args << "-no-kvm-irqchip";
	
	if( Current_Emulator_Devices.PSO_No_KVM_Pit && No_KVM_Pit )
		Args << "-no-kvm-pit";
	
	if( Current_Emulator_Devices.PSO_No_KVM_Pit_Reinjection && KVM_No_Pit_Reinjection )
		Args << "-no-kvm-pit-reinjection";
	
	if( Current_Emulator_Devices.PSO_Enable_Nesting && KVM_Nesting )
		Args << "-enable-nesting";
	
	// Memory
	Args << "-m" << QString::number( Memory_Size, 10 );
	// Reims memfd is the machine RAM; -mem-path / hugetlb would break apple-gfx.
	if( ! reims_shared_ram && ! Mem_Path.trimmed().isEmpty() )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-mem-path" << "\"" + Mem_Path + "\"";
		else
			Args << "-mem-path" << Mem_Path;
		if( Mem_Prealloc )
			Args << "-mem-prealloc";
	}
	if( ! UUID.trimmed().isEmpty() )
		Args << "-uuid" << UUID.trimmed();

	// NUMA (equal split of -m across nodes). virtiofs and Reims need share=on memfd.
	bool virtiofs_share = false;
#ifndef Q_OS_WIN
	{
		const QList<VM_Shared_Folder> shares = Get_Shared_Folders_List();
		for( int si = 0; si < shares.count(); ++si )
		{
			if( shares.at( si ).Get_Share_Kind() == QLatin1String( "virtiofs" )
			    && ! QStandardPaths::findExecutable( QStringLiteral( "virtiofsd" ) ).isEmpty() )
			{
				virtiofs_share = true;
				break;
			}
		}
	}
#endif
	const bool need_shared_memfd = virtiofs_share ||
		( is_reims_vgpu
#ifdef Q_OS_WIN
		  && Use_WSL_Runtime()
#endif
		);
	if( Use_NUMA_Flag && NUMA_Nodes >= 2 && Memory_Size > 0 )
	{
		const int nodes = qMin( NUMA_Nodes, 8 );
		const int per = Memory_Size / nodes;
		int rem = Memory_Size - ( per * nodes );
		const bool memdev = Use_NUMA_Memdev_Flag || need_shared_memfd;
		for( int ni = 0; ni < nodes; ++ni )
		{
			int mb = per + ( ni == 0 ? rem : 0 );
			if( memdev )
			{
				const QString mid = QStringLiteral( "aqmem%1" ).arg( ni );
				const QString kind = need_shared_memfd
					? QStringLiteral( "memory-backend-memfd" )
					: QStringLiteral( "memory-backend-ram" );
				QString spec = QStringLiteral( "%1,id=%2,size=%3M" ).arg( kind, mid ).arg( mb );
				if( need_shared_memfd )
					spec += QStringLiteral( ",share=on" );
				Args << "-object" << spec;
				Args << "-numa" << QStringLiteral( "node,nodeid=%1,memdev=%2" ).arg( ni ).arg( mid );
			}
			else
			{
				Args << "-numa" << QStringLiteral( "node,nodeid=%1,mem=%2" ).arg( ni ).arg( mb );
			}
		}
	}
	
	// full screen (skip for embedded session ? AQEMU owns the chrome)
	if( Fullscreen && ! embedded_session )
		Args << "-full-screen";
	
	// Win2000 Hack
	if( Current_Emulator_Devices.PSO_Win2K_Hack &&
		Win2K_Hack ) Args << "-win2k-hack";
	
	// No Check FDD boot sector ? never with empty/null floppies: SeaBIOS then hangs
	// forever on "Booting from Floppy..." reading a null-co backend.
	if( Current_Emulator_Devices.PSO_No_FB_Boot_Check && Check_FDD_Boot_Sector == false )
	{
		const bool has_real_floppy =
			( FD0.Get_Enabled() && QFile::exists( FD0.Get_File_Name() ) ) ||
			( FD1.Get_Enabled() && QFile::exists( FD1.Get_File_Name() ) );
		if( has_real_floppy )
			Args << "-no-fd-bootchk";
	}
	
	// No ACPI - only pass -no-acpi if target explicitly advertises -no-acpi and guest ACPI is disabled.
	const QString qemu_target_name = Current_Emulator_Devices.System.QEMU_Name.trimmed().toLower();
	const bool target_supports_no_acpi_flag = Current_Emulator_Devices.PSO_No_ACPI &&
	                                         ! qemu_target_name.contains( QLatin1String( "reimsvgpu" ) ) &&
	                                         ! qemu_target_name.contains( QLatin1String( "applesoc" ) ) &&
	                                         ! qemu_target_name.contains( QLatin1String( "aarch64" ) );
	if( target_supports_no_acpi_flag && ACPI == false )
		Args << "-no-acpi";
	
	// Snapshot
	if( Snapshot_Mode )
		Args << "-snapshot";
	
	// Do not start CPU at startup
	if( ! Start_CPU )
		Args << "-S";
	
	// Exit instead of rebooting
	if( No_Reboot )
		Args << "-no-reboot";
	
	if( Current_Emulator_Devices.PSO_Show_Cursor && Show_Cursor )
		Args << "-show-cursor";
	
	if( Current_Emulator_Devices.PSO_Curses && Curses )
		Args << "-curses";
	
	if( Current_Emulator_Devices.PSO_No_Shutdown && No_Shutdown )
		Args << "-no-shutdown";

	// This flag is used for the decision if the 'virtio-scsi-pci' storage
	// adapter must be inserted into the argument list. It is set if only
	// one of the storage devices was defined with the 'virtio-scsi'
	// (Virtio_SCSI) interface type ...
	bool has_virt_scsi = false;
    native_device_count = 0;
	ahci_unit_count = 0;
	ahci_controller_added = false;

	bool classic_fd0 = false;
	bool classic_fd1 = false;

	// FD0
	if( FD0.Get_Enabled() )
	{
        if( FD0.Get_Native_Mode() &&
            ( FD0.Get_Native_Device().Use_Interface() || FD0.Get_Native_Device().Use_File_Path() ) )
		{
			// Testing for 'virtio-scsi' interface type
            VM::Device_Interface iftype = FD0.Get_Native_Device().Get_Interface();
			if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
            StorageArgs << Build_Native_Device_Args( FD0.Get_Native_Device(), Build_QEMU_Args_for_Tab_Info );
		}
		else if( ! no_pc_fdd_ide )
		{
			if( QFile::exists(FD0.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				StorageArgs << "-drive" << QString( "file=%1,if=floppy,index=0,format=raw,id=aqemu-fd0" )
					.arg( AQ_Normalize_File_Path( FD0.Get_File_Name() ) );
			}
			else
			{
				StorageArgs << "-drive" << QStringLiteral( "if=floppy,index=0,format=raw,id=aqemu-fd0,file.driver=null-co,file.size=1474560" );
			}
			classic_fd0 = true;
		}
	}
	
	// FD1
	if( FD1.Get_Enabled() )
	{
        if( FD1.Get_Native_Mode() &&
            ( FD1.Get_Native_Device().Use_Interface() || FD1.Get_Native_Device().Use_File_Path() ) )
        {
            // Testing for the interface type 'virtio-scsi'
            VM::Device_Interface iftype = FD1.Get_Native_Device().Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
            StorageArgs << Build_Native_Device_Args( FD1.Get_Native_Device(), Build_QEMU_Args_for_Tab_Info );
		}
		else if( ! no_pc_fdd_ide )
		{
			if( QFile::exists(FD1.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				StorageArgs << "-drive" << QString( "file=%1,if=floppy,index=1,format=raw,id=aqemu-fd1" )
					.arg( AQ_Normalize_File_Path( FD1.Get_File_Name() ) );
			}
			else
			{
				StorageArgs << "-drive" << QStringLiteral( "if=floppy,index=1,format=raw,id=aqemu-fd1,file.driver=null-co,file.size=1474560" );
			}
			classic_fd1 = true;
		}
	}

	// QEMU 11 rejects bootindex on if=floppy and on the floppy device.
	// UEFI reads isa-fdc.bootindexA / bootindexB instead. SeaBIOS still uses -boot.
	if( classic_fd0 )
	{
		const int fd_boot = Claim_Bootindex( Bootindex_For( *this, VM::Boot_From_FDA ) );
		if( fd_boot > 0 )
			StorageArgs << "-global" << QStringLiteral( "isa-fdc.bootindexA=%1" ).arg( fd_boot );
	}
	if( classic_fd1 )
	{
		const int fd_boot = Claim_Bootindex( Bootindex_For( *this, VM::Boot_From_FDB ) );
		if( fd_boot > 0 )
			StorageArgs << "-global" << QStringLiteral( "isa-fdc.bootindexB=%1" ).arg( fd_boot );
	}
	
	// CD-ROM
	bool attach_cdrom = CD_ROM.Get_Enabled();
	bool ide_index_2_used = false;
	const QString mac_recovery_norm = Intel_MacOS_Profile
		? AQ_Normalize_File_Path( Mac_Recovery_Image_Path )
		: QString();
	const bool mac_recovery_active = Intel_MacOS_Profile && ! mac_recovery_norm.isEmpty() &&
		( QFile::exists( mac_recovery_norm ) || Build_QEMU_Args_for_Tab_Info );

	// Inferno storage is multi-NS NVMe from AQ_Build_Apple_SoC_Extra_Args  never IDE/floppy/CD.
	if( is_apple_soc_storage )
		attach_cdrom = false;

	if( is_virt_arch )
	{
		// BVM install attaches the ISO; first_boot omits it.
		if( Win11_Lifecycle_Mode == VM::Win11_First_Boot )
			attach_cdrom = false;
		else if( Win11_Lifecycle_Mode == VM::Win11_Install &&
				 QFile::exists( CD_ROM.Get_File_Name() ) )
			attach_cdrom = true;
		// An enabled ISO stays attached. Boot order still prefers the hard disk
		// because the CD gets no bootindex unless CD-ROM is the chosen boot device.
		// Win11 first boot is the exception: the UI disables the CD for that phase.
	}

	// Intel macOS Recovery/installer ISO is attached separately - do not also take IDE index 2.
	if( mac_recovery_active && attach_cdrom )
	{
		const QString cd = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
		const QString cd_n = QDir::fromNativeSeparators( cd );
		const QString rec_n = QDir::fromNativeSeparators( mac_recovery_norm );
		if( cd.isEmpty() || cd_n.compare( rec_n, Qt::CaseInsensitive ) == 0 )
			attach_cdrom = false;
	}

	if( attach_cdrom )
    {
        if( CD_ROM.Get_Native_Mode() &&
            ( CD_ROM.Get_Native_Device().Use_Interface() || CD_ROM.Get_Native_Device().Use_File_Path() ) )
        {
            // Testing for the interface type 'virtio-scsi'
            VM::Device_Interface iftype = CD_ROM.Get_Native_Device().Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
			VM_Native_Storage_Device native_cd = CD_ROM.Get_Native_Device();
			if( ! native_cd.Use_File_Path() && ! CD_ROM.Get_File_Name().isEmpty() )
			{
				native_cd.Use_File_Path( true );
				native_cd.Set_File_Path( AQ_Normalize_File_Path( CD_ROM.Get_File_Name() ) );
			}
			if( ! native_cd.Use_Media() )
			{
				native_cd.Use_Media( true );
				native_cd.Set_Media( VM::DM_CD_ROM );
			}
            StorageArgs << Build_Native_Device_Args( native_cd, Build_QEMU_Args_for_Tab_Info );
		}
		else if( is_virt_arch || Win11_Lifecycle_Mode == VM::Win11_Install )
		{
			// EDK2 boots a VirtIO SCSI CD. USB mass storage is what the firmware
			// calls "QEMU USB HARDDRIVE"; that path times out on a Windows ISO.
			// The driver disc is a second SCSI CD and must not get a bootindex.
			if( QFile::exists(CD_ROM.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				has_virt_scsi = true;
				const int cd_boot = Bootindex_For( *this, VM::Boot_From_CDROM );
				const QString cd_path = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
				const QString drive = QString(
					"file=%1,if=none,id=aqemu-cdrom,format=raw,media=cdrom,readonly=on" )
					.arg( cd_path );
				const QString scsi_dev = With_Bootindex(
					QStringLiteral( "scsi-cd,bus=aq-vscsi.0,drive=aqemu-cdrom" ),
					cd_boot );
				if( Build_QEMU_Args_for_Script_Mode )
				{
					StorageArgs << "-drive" << "\"" + drive + "\"";
					StorageArgs << "-device" << scsi_dev;
				}
				else
				{
					StorageArgs << "-drive" << drive;
					StorageArgs << "-device" << scsi_dev;
				}
			}
		}
		else if( is_next_cube )
		{
			// NeXT Cube has onboard ESP SCSI (block_default_type=IF_SCSI).
			if( QFile::exists( CD_ROM.Get_File_Name() ) || Build_QEMU_Args_for_Tab_Info )
			{
				const QString cd_path = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
				const QString drive = QString(
					"file=%1,if=scsi,media=cdrom,readonly=on,format=raw,unit=3" )
					.arg( cd_path );
				if( Build_QEMU_Args_for_Script_Mode )
					StorageArgs << "-drive" << "\"" + drive + "\"";
				else
					StorageArgs << "-drive" << drive;
			}
		}
		else if( no_pc_fdd_ide && ! is_virt_arch )
		{
			// pSeries / PowerNV: no IDE - present CD on virtio-scsi when a real ISO is set.
			if( QFile::exists( CD_ROM.Get_File_Name() ) || Build_QEMU_Args_for_Tab_Info )
			{
				has_virt_scsi = true;
				const QString cd_path = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
				const QString drive = QString(
					"file=%1,if=none,id=aqemu-cdrom,format=raw,media=cdrom,readonly=on" )
					.arg( cd_path );
				StorageArgs << "-drive" << drive;
				StorageArgs << "-device" << "scsi-cd,drive=aqemu-cdrom,bus=aq-vscsi.0";
			}
		}
		else if( embedded_session )
		{
			if( QFile::exists(CD_ROM.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				const QString cd_path = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
				const int cd_boot = Bootindex_For( *this, VM::Boot_From_CDROM );
				if( cd_boot > 0 )
				{
					StorageArgs << "-drive" << QString(
						"file=%1,if=none,id=aqemu-cdrom,format=raw,media=cdrom,readonly=on" )
						.arg( cd_path );
					StorageArgs << "-device" << With_Bootindex(
						Classic_IDE_Device( QStringLiteral( "ide-cd" ),
							QStringLiteral( "aqemu-cdrom" ), 2,
							Machine_Uses_AHCI_IDE_Index( effective_machine ) ), cd_boot );
				}
				else
				{
					StorageArgs << "-drive" << QString( "file=%1,if=ide,index=2,media=cdrom,readonly=on,format=raw,id=aqemu-cdrom" )
						.arg( cd_path );
				}
				ide_index_2_used = true;
			}
			else
			{
				StorageArgs << "-drive" << QStringLiteral( "if=ide,index=2,media=cdrom,readonly=on,id=aqemu-cdrom" );
				ide_index_2_used = true;
			}
		}
		else
		{
			if( QFile::exists(CD_ROM.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				const QString cd_path = AQ_Normalize_File_Path( CD_ROM.Get_File_Name() );
				const int cd_boot = Bootindex_For( *this, VM::Boot_From_CDROM );
				if( cd_boot > 0 )
				{
					const QString drive = QString(
						"file=%1,if=none,id=aqemu-cdrom,format=raw,media=cdrom,readonly=on" )
						.arg( cd_path );
					const QString cd_dev = With_Bootindex(
						Classic_IDE_Device( QStringLiteral( "ide-cd" ),
							QStringLiteral( "aqemu-cdrom" ), 2,
							Machine_Uses_AHCI_IDE_Index( effective_machine ) ), cd_boot );
					if( Build_QEMU_Args_for_Script_Mode )
					{
						StorageArgs << "-drive" << "\"" + drive + "\"";
						StorageArgs << "-device" << cd_dev;
					}
					else
					{
						StorageArgs << "-drive" << drive;
						StorageArgs << "-device" << cd_dev;
					}
				}
				else
				{
					const QString drive = QString( "file=%1,if=ide,index=2,media=cdrom,readonly=on,format=raw,id=aqemu-cdrom" )
						.arg( cd_path );
					if( Build_QEMU_Args_for_Script_Mode )
						StorageArgs << "-drive" << "\"" + drive + "\"";
					else
						StorageArgs << "-drive" << drive;
				}
				ide_index_2_used = true;
			}
			else
			{
				StorageArgs << "-drive" << QStringLiteral( "if=ide,index=2,media=cdrom,readonly=on,id=aqemu-cdrom" );
				ide_index_2_used = true;
			}
		}
	}
	
	// OpenCore first (Intel macOS). Prefer AHCI on q35 so OpenCore scans the volume;
	// LongQT-style .iso ? patch BOOT.img with OpenPartitionDxe (missing from upstream),
	// then attach as disk; true disk/qcow OpenCore images attach as-is.
	bool mac_oc_has_partition_dxe = false;
	{
		QString oc_file = AQ_Normalize_File_Path( OpenCore_Boot_Path );
		if( Intel_MacOS_Profile && ! oc_file.isEmpty() &&
		    ( QFile::exists( oc_file ) || Build_QEMU_Args_for_Tab_Info ) )
		{
			const QString lower = oc_file.toLower();
			const bool oc_iso = lower.endsWith( QLatin1String( ".iso" ) );
			const bool is_reims_oc =
				Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
			// LongQT / Reims "OpenCore-vN.iso" files are often a GPT disk (EFI PART
			// at LBA 1) or an Apple partition map, not ISO 9660. Attaching those
			// as a CD hides the ESP, so OVMF reports the SATA DVD/HDD as Not Found.
			bool disk_opencore = false;
			if( QFile::exists( oc_file ) )
			{
				QFile gpt( oc_file );
				if( gpt.open( QIODevice::ReadOnly ) && gpt.seek( 512 ) )
					disk_opencore = ( gpt.read( 8 ) == QByteArrayLiteral( "EFI PART" ) );
				if( ! disk_opencore )
					disk_opencore = AQ_Is_Apple_Partition_Map_Image( oc_file );
			}
			if( oc_iso && ! disk_opencore && ! Build_QEMU_Args_for_Tab_Info && QFile::exists( oc_file ) )
			{
				QString dest = oc_file;
				dest.chop( 4 );
				dest += QStringLiteral( "_BOOT.img" );
				const QString vm_xml = Get_VM_XML_File_Path();
				if( ! vm_xml.isEmpty() )
				{
					const QFileInfo vmi( vm_xml );
					dest = vmi.absolutePath() + QLatin1Char( '/' ) +
					       vmi.completeBaseName() + QStringLiteral( "_OpenCore_BOOT.img" );
				}
				const QString prepared = AQ_Ensure_OpenCore_Boot_With_PartitionDxe( oc_file, dest );
				if( ! prepared.isEmpty() )
				{
					oc_file = prepared;
					mac_oc_has_partition_dxe = true;
				}
			}

			// Match host / chosen resolution into OpenCore (macOS Displays menu is mostly useless).
			if( ! Build_QEMU_Args_for_Tab_Info && QFile::exists( oc_file ) )
			{
				int rw = 0, rh = 0;
				QString res_mode = Display_Resolution.trimmed();
				if( res_mode.isEmpty() || res_mode.compare( QLatin1String( "auto" ), Qt::CaseInsensitive ) == 0 )
					res_mode = QStringLiteral( "native" );
				if( AQ_Resolve_Display_Size( res_mode, &rw, &rh ) )
				{
					// Reims + embedded VNC: "native" often patches OpenCore to 4K/5K and
					// yields a black early framebuffer. Cap native (and extreme modes).
					if( is_reims_oc )
					{
						if( res_mode.compare( QLatin1String( "native" ), Qt::CaseInsensitive ) == 0 )
						{
							rw = 1920;
							rh = 1080;
						}
						else
						{
							if( rw > 2560 ) rw = 2560;
							if( rh > 1440 ) rh = 1440;
						}
					}
					const QString wxh = QStringLiteral( "%1x%2" ).arg( rw ).arg( rh );
					const QString lower_oc = oc_file.toLower();
					const bool looks_fat =
						lower_oc.endsWith( QLatin1String( ".img" ) ) ||
						lower_oc.endsWith( QLatin1String( ".raw" ) ) ||
						lower_oc.contains( QLatin1String( "_opencore_boot" ) );
					if( looks_fat )
					{
						if( ! AQ_Patch_OpenCore_FAT_Resolution( oc_file, wxh ) )
						{
							AQWarning( "Virtual_Machine::Build_QEMU_Args()",
								QStringLiteral( "Could not patch OpenCore Resolution to %1 in %2" )
									.arg( wxh, oc_file ) );
						}
						else
						{
							AQDebug( "Virtual_Machine::Build_QEMU_Args()",
								QStringLiteral( "OpenCore Resolution set to %1" ).arg( wxh ) );
						}
						if( is_reims_oc && ! AQ_Ensure_OpenCore_Reims_GOP( oc_file ) )
						{
							AQWarning( "Virtual_Machine::Build_QEMU_Args()",
								QStringLiteral( "Could not ensure Reims GOP EFI in OpenCore image %1 "
								                "(need reims-vgpu-efi.efi under share/resources)" )
									.arg( oc_file ) );
						}
					}
				}
			}

			QString oc_fmt = QStringLiteral( "raw" );
			if( ! mac_oc_has_partition_dxe && ! oc_iso &&
			    ( lower.endsWith( QLatin1String( ".qcow2" ) ) || lower.endsWith( QLatin1String( ".qcow" ) ) ) )
				oc_fmt = QStringLiteral( "qcow2" );

			const bool as_cd = oc_iso && ! mac_oc_has_partition_dxe && ! disk_opencore;
			if( ! as_cd )
				mac_oc_has_partition_dxe = true; // disk OpenCore (patched BOOT.img) can see APM
			QString drive = AQ_Qemu_Drive_File_Key( oc_file );
			drive += QStringLiteral( ",if=none,id=OpenCore,format=%1" ).arg( oc_fmt );
			if( as_cd )
				drive += QStringLiteral( ",media=cdrom,readonly=on" );
			else
				drive += QStringLiteral( ",media=disk" );

			const QString base_dev = as_cd
				? QStringLiteral( "ide-cd,bus=aqemu_mac_ahci.0,drive=OpenCore" )
				: QStringLiteral( "ide-hd,bus=aqemu_mac_ahci.0,drive=OpenCore" );
			// UEFI: OpenCore must be bootindex 1; system disk must not collide.
			const QString dev = With_Bootindex( base_dev, 1 );

			if( Build_QEMU_Args_for_Script_Mode )
			{
				StorageArgs << "-device" << "ich9-ahci,id=aqemu_mac_ahci";
				StorageArgs << "-drive" << "\"" + drive + "\"";
				StorageArgs << "-device" << "\"" + dev + "\"";
			}
			else
			{
				StorageArgs << "-device" << "ich9-ahci,id=aqemu_mac_ahci";
				StorageArgs << "-drive" << drive;
				StorageArgs << "-device" << dev;
			}
		}
	}

	// Recovery / installer on same AHCI as OpenCore (OSX-KVM style).
	// MIST/Pyenb "*.iso" = APM+HFS disk images - must be ide-hd, not ide-cd.
	// With OpenPartitionDxe present, attach the whole APM disk (no offset) so the
	// kernel can re-find the same volume UUID after ExitBootServices.
	// Fallback: raw HFS offset when PartitionDxe prep failed.
	{
		const QString rec_file = AQ_Normalize_File_Path( Mac_Recovery_Image_Path );
		if( Intel_MacOS_Profile && ! rec_file.isEmpty() &&
		    ( QFile::exists( rec_file ) || Build_QEMU_Args_for_Tab_Info ) )
		{
			const bool apm = AQ_Is_Apple_Partition_Map_Image( rec_file );
			const bool as_cd = ! apm && AQ_Is_Iso9660_Image( rec_file );
			const qint64 hfs_off = ( apm && ! mac_oc_has_partition_dxe )
				? AQ_Apple_HFS_Partition_Offset( rec_file ) : qint64( -1 );

			QString drive = AQ_Qemu_Drive_File_Key( rec_file );
			drive += QStringLiteral( ",if=none,id=Recovery,format=raw" );
			if( hfs_off > 0 )
				drive += QStringLiteral( ",offset=%1" ).arg( hfs_off );
			if( as_cd )
				drive += QStringLiteral( ",media=cdrom,readonly=on" );
			else
				drive += QStringLiteral( ",media=disk" );

			const QStringList mac_ahci_args = StorageArgs.filter( QStringLiteral( "aqemu_mac_ahci" ) );
			if( mac_ahci_args.isEmpty() )
				StorageArgs << "-device" << "ich9-ahci,id=aqemu_mac_ahci";

			const QString base_dev = as_cd
				? QStringLiteral( "ide-cd,bus=aqemu_mac_ahci.2,drive=Recovery" )
				: QStringLiteral( "ide-hd,bus=aqemu_mac_ahci.2,drive=Recovery" );

			if( Build_QEMU_Args_for_Script_Mode )
			{
				StorageArgs << "-drive" << "\"" + drive + "\"";
				StorageArgs << "-device" << "\"" + base_dev + "\"";
			}
			else
			{
				StorageArgs << "-drive" << drive;
				StorageArgs << "-device" << base_dev;
			}
		}
	}

	// HDA  Inferno uses AQ_Build_Apple_SoC_Extra_Args NVMe namespaces instead.
	if( HDA.Get_Enabled() && ! is_apple_soc_storage )
	{
		// Intel macOS: OpenCore cannot see VirtIO disks without guest kexts.
		// Always expose the system disk on AHCI during install / everyday OC boot.
		if( Intel_MacOS_Profile &&
		    ( QFile::exists( HDA.Get_File_Name() ) || Build_QEMU_Args_for_Tab_Info ) )
		{
			QString drive = AQ_Qemu_Drive_File_Key( HDA.Get_File_Name() );
			drive += QStringLiteral( ",if=none,id=SystemDisk,media=disk" );
			// macOS_HDA.img is often qcow2 with a .img name (Reims and plain
			// Intel mac). Without format=qcow2 OVMF sees the container header.
			if( QFile::exists( HDA.Get_File_Name() ) )
			{
				QFile qcow( HDA.Get_File_Name() );
				if( qcow.open( QIODevice::ReadOnly ) )
				{
					const QByteArray mag = qcow.read( 4 );
					if( mag.size() == 4 && mag.at( 0 ) == 'Q' && mag.at( 1 ) == 'F' &&
					    mag.at( 2 ) == 'I' && quint8( mag.at( 3 ) ) == 0xfb )
						drive += QStringLiteral( ",format=qcow2" );
				}
			}
			const QStringList mac_ahci_args = StorageArgs.filter( QStringLiteral( "aqemu_mac_ahci" ) );
			if( mac_ahci_args.isEmpty() )
				StorageArgs << "-device" << "ich9-ahci,id=aqemu_mac_ahci";
			// OpenCore uses bootindex=1; system disk is always 2 for Intel macOS.
			const QString dev = With_Bootindex(
				QStringLiteral( "ide-hd,bus=aqemu_mac_ahci.1,drive=SystemDisk" ), 2 );
			if( Build_QEMU_Args_for_Script_Mode )
			{
				StorageArgs << "-drive" << "\"" + drive + "\"";
				StorageArgs << "-device" << "\"" + dev + "\"";
			}
			else
			{
				StorageArgs << "-drive" << drive;
				StorageArgs << "-device" << dev;
			}
		}
        else if( HDA.Get_Native_Mode() )
        {
            VM_Native_Storage_Device native_hda = HDA.Get_Native_Device();
			// aarch64/arm/riscv virt: never emit AHCI/IDE - UEFI cannot boot the
			// guest disk and falls through to the USB installer ("USB HARDDRIVE").
			if( is_virt_arch )
			{
				const VM::Device_Interface want = System_Info::Sanitize_Disk_Bus(
					Computer_Type,
					effective_machine.isEmpty() ? Machine_Type : effective_machine,
					native_hda.Get_Interface(),
					false );
				if( want != native_hda.Get_Interface() )
				{
					native_hda.Set_Interface( want );
					native_hda.Use_Interface( true );
					if( ! native_hda.Use_File_Path() )
					{
						native_hda.Use_File_Path( true );
						native_hda.Set_File_Path( HDA.Get_File_Name() );
					}
				}
			}
            VM::Device_Interface iftype = native_hda.Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
			// Prefer the shared virtio-blk builder (bootindex) over raw if=virtio
			if( is_virt_arch && iftype == VM::DI_Virtio &&
			    ( ! native_hda.Use_Media() || native_hda.Get_Media() == VM::DM_Disk ) &&
			    ( QFile::exists( HDA.Get_File_Name() ) || Build_QEMU_Args_for_Tab_Info ) )
			{
				const int hdd_boot = Bootindex_For( *this, VM::Boot_From_HDD );
				const bool win11_disk_bvm =
					Win11_Lifecycle_Mode != VM::Win11_Install;
				// Windows: cache=none (O_DIRECT) lies with "Image is not in qcow2 format"
				#ifdef Q_OS_WIN
				const QString cache = QStringLiteral( "writeback" );
				#else
				const QString cache = QStringLiteral( "none" );
				#endif
				QString drive;
				if( win11_disk_bvm )
				{
					drive = QString(
						"file=%1,if=none,id=aqhd0,cache=%2,aio=threads,discard=unmap" )
						.arg( HDA.Get_File_Name(), cache );
				}
				else
				{
					drive = QString( "file=%1,if=none,id=aqhd0,cache=%2,aio=threads" )
						.arg( HDA.Get_File_Name(), cache );
				}
				const bool win11_scsi_disk =
					Win11_Lifecycle_Mode == VM::Win11_Install ||
					Win11_Lifecycle_Mode == VM::Win11_First_Boot;
				if( win11_scsi_disk )
					has_virt_scsi = true;
				QString virtio_dev_str = win11_scsi_disk
					? QStringLiteral( "scsi-hd,bus=aq-vscsi.0,drive=aqhd0,serial=aqemu-aqhd0" )
					: QStringLiteral( "virtio-blk-pci,drive=aqhd0,serial=aqemu-aqhd0" );
				if( HDA.Get_Native_Device().Use_Block_Size() )
				{
					const int lbs = HDA.Get_Native_Device().Get_Logical_Block_Size() > 0 ? HDA.Get_Native_Device().Get_Logical_Block_Size() : 512;
					const int pbs = HDA.Get_Native_Device().Get_Physical_Block_Size() > 0 ? HDA.Get_Native_Device().Get_Physical_Block_Size() : 512;
					virtio_dev_str += QStringLiteral( ",logical_block_size=%1,physical_block_size=%2" ).arg( lbs ).arg( pbs );
				}
				const QString virtio_dev = With_Bootindex( virtio_dev_str, hdd_boot );
				if( Build_QEMU_Args_for_Script_Mode )
				{
					StorageArgs << "-device" << virtio_dev;
					StorageArgs << "-drive" << "\"" + drive + "\"";
				}
				else
				{
					StorageArgs << "-device" << virtio_dev;
					StorageArgs << "-drive" << drive;
				}
			}
			else
				StorageArgs << Build_Native_Device_Args( native_hda, Build_QEMU_Args_for_Tab_Info );
		}
		else
		{
			if( QFile::exists(HDA.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				// virt machines have no IDE ? use if=virtio like win11-pi5-kiosk. Custom block sizes (4Kn) also require virtio-blk-pci.
				if( effective_machine == "virt" || is_virt_arch || HDA.Get_Native_Device().Use_Block_Size() )
				{
					const int hdd_boot = Bootindex_For( *this, VM::Boot_From_HDD );
					const bool win11_disk_bvm =
						is_virt_arch &&
						Win11_Lifecycle_Mode != VM::Win11_Install;
					// Windows: cache=none (O_DIRECT) lies with "Image is not in qcow2 format"
					#ifdef Q_OS_WIN
					const QString cache = QStringLiteral( "writeback" );
					#else
					const QString cache = QStringLiteral( "none" );
					#endif
					QString drive;
					if( win11_disk_bvm )
					{
						drive = QString(
							"file=%1,if=none,id=aqhd0,cache=%2,aio=threads,discard=unmap" )
							.arg( HDA.Get_File_Name(), cache );
					}
					else
					{
						drive = QString( "file=%1,if=none,id=aqhd0,cache=%2,aio=threads" )
							.arg( HDA.Get_File_Name(), cache );
					}
					const bool win11_scsi_disk =
						( Win11_Lifecycle_Mode == VM::Win11_Install ||
						  Win11_Lifecycle_Mode == VM::Win11_First_Boot );
					if( win11_scsi_disk )
						has_virt_scsi = true;
					QString virtio_dev_str = win11_scsi_disk
						? QStringLiteral( "scsi-hd,bus=aq-vscsi.0,drive=aqhd0,serial=aqemu-aqhd0" )
						: QStringLiteral( "virtio-blk-pci,drive=aqhd0" );
					if( HDA.Get_Native_Device().Use_Block_Size() )
					{
						const int lbs = HDA.Get_Native_Device().Get_Logical_Block_Size() > 0 ? HDA.Get_Native_Device().Get_Logical_Block_Size() : 512;
						const int pbs = HDA.Get_Native_Device().Get_Physical_Block_Size() > 0 ? HDA.Get_Native_Device().Get_Physical_Block_Size() : 512;
						virtio_dev_str += QStringLiteral( ",logical_block_size=%1,physical_block_size=%2" ).arg( lbs ).arg( pbs );
					}
					const QString virtio_dev = With_Bootindex( virtio_dev_str, hdd_boot );
					if( Build_QEMU_Args_for_Script_Mode )
					{
						StorageArgs << "-device" << virtio_dev;
						StorageArgs << "-drive" << "\"" + drive + "\"";
					}
					else
					{
						StorageArgs << "-device" << virtio_dev;
						StorageArgs << "-drive" << drive;
					}
				}
				else
				{
					const int hdd_boot = Bootindex_For( *this, VM::Boot_From_HDD );
					if( hdd_boot > 0 )
					{
						const QString hda_path = AQ_Normalize_File_Path( HDA.Get_File_Name() );
						const QString hda_fmt = Drive_Format_For_File( hda_path, HDA.Get_Image_Format() );
						QString drive = QString( "file=%1,if=none,id=aqhd0" ).arg( hda_path );
						if( ! hda_fmt.isEmpty() )
							drive += QStringLiteral( ",format=" ) + hda_fmt;
						const QString hd_dev = With_Bootindex(
							Classic_IDE_Device( QStringLiteral( "ide-hd" ),
								QStringLiteral( "aqhd0" ), 0,
								Machine_Uses_AHCI_IDE_Index( effective_machine ) ), hdd_boot );
						if( Build_QEMU_Args_for_Script_Mode )
						{
							StorageArgs << "-drive" << "\"" + drive + "\"";
							StorageArgs << "-device" << hd_dev;
						}
						else
						{
							StorageArgs << "-drive" << drive;
							StorageArgs << "-device" << hd_dev;
						}
					}
					else if( Build_QEMU_Args_for_Script_Mode )
						StorageArgs << "-hda" << "\"" + HDA.Get_File_Name() + "\"";
					else
						StorageArgs << "-hda" << HDA.Get_File_Name();
				}
			}
			else
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 QString("Image \"%1\" doesn't exist!").arg(HDA.Get_File_Name()) );
			}
		}
	}
	
	// HDB
	if( HDB.Get_Enabled() && ! is_apple_soc_storage )
	{
        if( HDB.Get_Native_Mode() )
        {
            // Testing for the interface type 'virtio-scsi'
            VM::Device_Interface iftype = HDB.Get_Native_Device().Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
            StorageArgs << Build_Native_Device_Args( HDB.Get_Native_Device(), Build_QEMU_Args_for_Tab_Info );
		}
		else
		{
			if( QFile::exists(HDB.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					StorageArgs << "-hdb" << "\"" + HDB.Get_File_Name() + "\"";
				else
					StorageArgs << "-hdb" << HDB.Get_File_Name();
			}
			else
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 QString("Image \"%1\" doesn't exist!").arg(HDB.Get_File_Name()) );
			}
		}
	}
	
	// HDC
	if( HDC.Get_Enabled() && ! is_apple_soc_storage )
	{
        if( HDC.Get_Native_Mode() )
        {
            // Testing for the interface type 'virtio-scsi'
            VM::Device_Interface iftype = HDC.Get_Native_Device().Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
			}
            StorageArgs << Build_Native_Device_Args( HDC.Get_Native_Device(), Build_QEMU_Args_for_Tab_Info );
		}
		else
		{
			if( QFile::exists(HDC.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					StorageArgs << "-hdc" << "\"" + HDC.Get_File_Name() + "\"";
				else
					StorageArgs << "-hdc" << HDC.Get_File_Name();
			}
			else
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 QString("Image \"%1\" doesn't exist!").arg(HDC.Get_File_Name()) );
			}
		}
	}
	
	// HDD
	if( HDD.Get_Enabled() && ! is_apple_soc_storage )
	{
        if( HDD.Get_Native_Mode() )
        {
            // Testing for the interface type 'virtio-scsi'
            VM::Device_Interface iftype = HDD.Get_Native_Device().Get_Interface();
            if (iftype == VM::DI_Virtio_SCSI)
            {
				has_virt_scsi = true;
            }
            StorageArgs << Build_Native_Device_Args( HDD.Get_Native_Device(), Build_QEMU_Args_for_Tab_Info );
		}
		else
		{
			if( QFile::exists(HDD.Get_File_Name()) || Build_QEMU_Args_for_Tab_Info )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					StorageArgs << "-hdd" << "\"" + HDD.Get_File_Name() + "\"";
				else
					StorageArgs << "-hdd" << HDD.Get_File_Name();
			}
			else
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 QString("Image \"%1\" doesn't exist!").arg(HDD.Get_File_Name()) );
			}
		}
	}
	
	// Storage Devices
	if( Current_Emulator_Devices.PSO_Drive &&
		Storage_Devices.count() > 0 )
	{
		for( int ix = 0; ix < Storage_Devices.count(); ++ix )
        {
            VM_Native_Storage_Device extra = Storage_Devices[ix];
            const bool optical = extra.Use_Media() && extra.Get_Media() == VM::DM_CD_ROM;
            const bool driver_disc =
                extra.Get_Disk_Serial() == QLatin1String( "aqemu-virtio-drivers" );
            // A second optical disc (virtio-win) is passive: EDK2 boots any
            // SCSI CD that has a bootindex, including the driver ISO.
            if( optical && ( is_virt_arch || driver_disc ||
                             Win11_Lifecycle_Mode == VM::Win11_Install ) )
            {
                extra.Use_Interface( true );
                extra.Set_Interface( VM::DI_Virtio_SCSI );
                if( ! extra.Use_File_Path() && ! extra.Get_File_Path().isEmpty() )
                    extra.Use_File_Path( true );
                has_virt_scsi = true;
                StorageArgs << Build_Native_Device_Args( extra, Build_QEMU_Args_for_Tab_Info, 0 );
                continue;
            }
            if( extra.Get_Interface() == VM::DI_Virtio_SCSI )
				has_virt_scsi = true;
            StorageArgs << Build_Native_Device_Args( extra, Build_QEMU_Args_for_Tab_Info );
		}
	}
	
    // Shared Folders //TODO
	if( Shared_Folders.count() > 0 )
	{
		for( int ix = 0; ix < Shared_Folders.count(); ++ix )
		{
			Args << Build_Shared_Folder_Args( Shared_Folders[ix], ix,  Build_QEMU_Args_for_Tab_Info );
		}
	}

	//      AQEMU's advanced device settings. If one of the detected storage
	//      devices is defined with this interface type, the required storage
	//      adapter must be added to the argument list *before* any
	//      of the storage devices ...
	//
    if (has_virt_scsi)
    {
		// Never invent virtio-scsi-pci on NeXT Cube / non-PCI m68k boards.
		if( ! Machine_Type.contains( QLatin1String( "next-cube" ), Qt::CaseInsensitive ) )
			Args << "-device" << "virtio-scsi-pci,id=aq-vscsi";
	}

	//      After the storage adapter has been added to the argument list,
	//      the storage device arguments can be appended here without any
	//      (further) problems ...
	Args << StorageArgs;

	// Boot Device - PC BIOS only. aarch64/arm/riscv UEFI uses bootindex on devices.
	// Bundled Windows QEMU 11 accepts -boot (verified on ARM64 and x64 hosts).
	// SeaBIOS uses this order for Floppy / CD-ROM / Network; UEFI also needs
	// bootindex on the classic IDE/NIC devices emitted above.
	const bool pc_x86_boot =
		Computer_Type.contains( QLatin1String( "qemu-system-x86_64" ), Qt::CaseInsensitive ) ||
		Computer_Type.contains( QLatin1String( "qemu-system-i386" ), Qt::CaseInsensitive ) ||
		Computer_Type.compare( QLatin1String( "qemu" ), Qt::CaseInsensitive ) == 0;
	if( ( Current_Emulator_Devices.PSO_Boot_Order || pc_x86_boot ) && ! is_virt_arch )
	{
		const QString bootStr = Build_X86_Boot_Arg( *this, Show_Boot_Menu );
		if( ! bootStr.isEmpty() )
			Args << "-boot" << bootStr;
		else
			AQWarning( "QStringList Virtual_Machine::Build_QEMU_Args()",
					   "No bootable media in order list - omitting -boot" );
	}
	
	// Network Cards  Inferno t8030/s8000 do not support e1000/virtio-net PCI NICs.
	if( AQ_Is_Apple_SoC_VM( this ) ||
	    (Use_Native_Network() == false && Network_Cards.count() < 1) ||
	    (Use_Native_Network() == true  && Network_Cards_Nativ.count() < 1) ||
		Use_Network == false )
	{
		Args << "-net" << "none";
	}
	else
	{
        if( Use_Native_Network() )
		{
			for( int nc = 0; nc < Network_Cards_Nativ.count(); nc++ )
			{
				QString nic_str = "";
				bool u_vlan, u_macaddr, u_model, u_name, u_hostname, u_port_dev, u_fd, u_ifname, u_script,
					 u_downscript, u_bridge, u_helper, u_listen, u_connect, u_mcast, u_sock, u_port, u_group,
					 u_mode, u_file, u_len, u_addr, u_vectors, u_net, u_host, u_restrict, u_dhcpstart, u_dns,
					 u_tftp, u_bootfile, u_hostfwd, u_guestfwd, u_smb, u_smbserver, u_sndbuf, u_vnet_hdr,
					 u_vhost, u_vhostfd;
				
				u_vlan = u_macaddr = u_model = u_name = u_hostname = u_port_dev = u_fd = u_ifname = u_script =
				u_downscript = u_bridge = u_helper = u_listen = u_connect = u_mcast = u_sock = u_port = u_group =
				u_mode = u_file = u_len = u_addr = u_vectors = u_net = u_host = u_restrict = u_dhcpstart = u_dns =
				u_tftp = u_bootfile = u_hostfwd = u_guestfwd = u_smb = u_smbserver = u_sndbuf = u_vnet_hdr =
				u_vhost = u_vhostfd = false;
				
				switch( Network_Cards_Nativ[nc].Get_Network_Type() )
				{
					// -net nic[,vlan=n][,macaddr=mac][,model=type][,name=str][,addr=str][,vectors=v]
                    case VM::Net_Mode_Native_NIC:
						nic_str += "nic";
						u_vlan = u_macaddr = u_model = u_name = u_addr = u_vectors = true;
						break;
						
					// -net user[,vlan=n][,name=str][,net=addr[/mask]][,host=addr][,restrict=y|n]
					//			[,hostname=host][,dhcpstart=addr][,dns=addr][,tftp=dir][,bootfile=f]
					//			[,hostfwd=rule][,guestfwd=rule][,smb=dir[,smbserver=addr]]
                    case VM::Net_Mode_Native_User:
						nic_str += "user";
						u_vlan = u_name = u_net = u_host = u_restrict = u_hostname = u_dhcpstart = u_dns =
							     u_tftp = u_bootfile = u_hostfwd = u_guestfwd = u_smb = u_smbserver = true;
						break;
						
					// -net channel,port:dev
                    case VM::Net_Mode_Native_Chanel:
						nic_str += "channel";
						u_port_dev = true;
						break;

					// -net bridge[,vlan=n][,name=str][,br=bridge][,helper=helper]
                    case VM::Net_Mode_Native_Bridge:
						nic_str += "bridge";
						u_vlan = u_name = u_bridge = u_helper = true;
						break;
						
					// -net tap[,vlan=n][,name=str][,fd=h][,ifname=name][,script=file][,downscript=dfile]
                    //                 [,helper=helper][,sndbuf=nbytes][,vnet_hdr=on|off][,vhost=on|off][,vhostfd=h]
                    case VM::Net_Mode_Native_TAP:
						nic_str += "tap";
                        u_vlan = u_name = u_fd = u_ifname = u_script = u_downscript = u_helper = u_sndbuf =
                        u_vnet_hdr = u_vhost = u_vhostfd = true;
						break;
						
					// -net socket[,vlan=n][,name=str][,fd=h][,listen=[host]:port][,connect=host:port]
                    case VM::Net_Mode_Native_Socket:
						nic_str += "socket";
						u_vlan = u_name = u_fd = u_listen = u_connect = true;
						break;
						
					// -net socket[,vlan=n][,name=str][,fd=h][,mcast=maddr:port]
                    case VM::Net_Mode_Native_MulticastSocket:
						nic_str += "socket";
						u_vlan = u_name = u_fd = u_mcast = true;
						break;
						
					// -net vde[,vlan=n][,name=str][,sock=socketpath][,port=n][,group=groupname][,mode=octalmode]
                    case VM::Net_Mode_Native_VDE:
						if( ! Current_Emulator_Devices.PSO_Net_type_vde ) continue;
						nic_str += "vde";
						u_vlan = u_name = u_sock = u_port = u_group = u_mode = true;
						break;
						
					// -net dump[,vlan=n][,file=file][,len=len]
                    case VM::Net_Mode_Native_Dump:
						if( ! Current_Emulator_Devices.PSO_Net_type_dump ) continue;
						nic_str += "dump";
						u_vlan = u_file = u_len = true;
						break;
						
					default:
						break;
				}
				
				// Create String - never emit deprecated vlan= on modern QEMU (tobimensch#44/#58)
				if( Network_Cards_Nativ[nc].Use_VLAN() && u_vlan &&
				    Current_Emulator.Get_Version() == VM::Obsolete &&
				    Network_Cards_Nativ[nc].Get_VLAN() > 0 )
					nic_str += ",vlan=" + QString::number( Network_Cards_Nativ[nc].Get_VLAN() );
				
				if( Network_Cards_Nativ[nc].Use_MAC_Address() && u_macaddr )
					nic_str += ",macaddr=" + Network_Cards_Nativ[ nc ].Get_MAC_Address();
				
				if( Network_Cards_Nativ[ nc ].Get_Card_Model().isEmpty() == false && u_model )
					nic_str += ",model=" + Network_Cards_Nativ[ nc ].Get_Card_Model();
				
				if( Network_Cards_Nativ[nc].Use_Name() && u_name && Current_Emulator_Devices.PSO_Net_name )
					nic_str += ",name=\"" + Network_Cards_Nativ[ nc ].Get_Name() + "\"";
				
				if( Network_Cards_Nativ[nc].Use_Hostname() && u_hostname )
					nic_str += ",hostname=" + Network_Cards_Nativ[ nc ].Get_Hostname();
				
				if( u_port_dev )
					nic_str += ",port:" + Network_Cards_Nativ[ nc ].Get_PortDev();
				
				if( Network_Cards_Nativ[nc].Use_File_Descriptor() && u_fd )
					nic_str += ",fd=" + QString::number( Network_Cards_Nativ[nc].Get_File_Descriptor() );
				
				if( Network_Cards_Nativ[nc].Use_Interface_Name() && u_ifname && Current_Emulator_Devices.PSO_Net_ifname )
					nic_str += ",ifname=" + Network_Cards_Nativ[ nc ].Get_Interface_Name();
				
				if( Network_Cards_Nativ[nc].Use_Bridge_Name() && u_bridge && Current_Emulator_Devices.PSO_Net_bridge )
					nic_str += ",br=" + Network_Cards_Nativ[ nc ].Get_Bridge_Name();

				if( u_script && Current_Emulator_Devices.PSO_Net_script )
				{
					QString s_script;
					
					if( Network_Cards_Nativ[nc].Use_TUN_TAP_Script() )
						s_script = Network_Cards_Nativ[ nc ].Get_TUN_TAP_Script();
					else
						s_script = "no";
					
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",script=\"" + s_script + "\"";
					else
						nic_str += ",script=" + s_script;
				}
				
				if( u_downscript && Current_Emulator_Devices.PSO_Net_downscript )
				{
					QString s_downscript;
					
					if( Network_Cards_Nativ[nc].Use_TUN_TAP_Down_Script() )
						s_downscript = Network_Cards_Nativ[ nc ].Get_TUN_TAP_Down_Script();
					else
						s_downscript = "no";
					
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",downscript=\"" + s_downscript + "\"";
					else
						nic_str += ",downscript=" + s_downscript;
				}
				
				if( u_helper && Current_Emulator_Devices.PSO_Net_helper )
				{
					QString s_helper;

					if( Network_Cards_Nativ[nc].Use_Bridge_Helper() )
					{
						s_helper = Network_Cards_Nativ[ nc ].Get_Bridge_Helper();

						if( Build_QEMU_Args_for_Script_Mode )
							nic_str += ",helper=\"" + s_helper + "\"";
						else
							nic_str += ",helper=" + s_helper;
					}
				}

				if( Network_Cards_Nativ[nc].Use_Listen() && u_listen && Current_Emulator_Devices.PSO_Net_listen )
					nic_str += ",listen=" + Network_Cards_Nativ[ nc ].Get_Listen();
				
				if( Network_Cards_Nativ[nc].Use_Connect() && u_connect && Current_Emulator_Devices.PSO_Net_connect )
					nic_str += ",connect=" + Network_Cards_Nativ[ nc ].Get_Connect();
				
				if( Network_Cards_Nativ[nc].Use_MCast() && u_mcast && Current_Emulator_Devices.PSO_Net_mcast )
					nic_str += ",mcast=" + Network_Cards_Nativ[ nc ].Get_MCast();
				
				if( Network_Cards_Nativ[nc].Use_Sock() && u_sock && Current_Emulator_Devices.PSO_Net_sock )
					nic_str += ",sock=" + Network_Cards_Nativ[ nc ].Get_Sock();
				
				if( Network_Cards_Nativ[nc].Use_Port() && u_port && Current_Emulator_Devices.PSO_Net_port )
					nic_str += ",port=" + QString::number( Network_Cards_Nativ[ nc ].Get_Port() );
				
				if( Network_Cards_Nativ[nc].Use_Group() && u_group && Current_Emulator_Devices.PSO_Net_group )
					nic_str += ",group=" + Network_Cards_Nativ[ nc ].Get_Group();
				
				if( Network_Cards_Nativ[nc].Use_Mode() && u_mode && Current_Emulator_Devices.PSO_Net_mode )
					nic_str += ",mode=" + Network_Cards_Nativ[ nc ].Get_Mode();
				
				if( Network_Cards_Nativ[nc].Use_File() && u_file && Current_Emulator_Devices.PSO_Net_file )
				{
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",file=\"" + Network_Cards_Nativ[ nc ].Get_File() + "\"";
					else
						nic_str += ",file=" + Network_Cards_Nativ[ nc ].Get_File();
				}
				
				if( Network_Cards_Nativ[nc].Use_Len() && u_len && Current_Emulator_Devices.PSO_Net_len )
					nic_str += ",len=" + QString::number( Network_Cards_Nativ[nc].Get_Len() );
				
				if( Network_Cards_Nativ[nc].Use_Addr() && u_addr && Current_Emulator_Devices.PSO_Net_addr )
					nic_str += ",addr=" + Network_Cards_Nativ[ nc ].Get_Addr();
				
				if( Network_Cards_Nativ[nc].Use_Vectors() && u_vectors && Current_Emulator_Devices.PSO_Net_vectors )
					nic_str += ",vectors=" + QString::number( Network_Cards_Nativ[ nc ].Get_Vectors() );
				
				if( Network_Cards_Nativ[nc].Use_Net() && u_net && Current_Emulator_Devices.PSO_Net_net )
					nic_str += ",net=" + Network_Cards_Nativ[ nc ].Get_Net();
				
				if( Network_Cards_Nativ[nc].Use_Host() && u_host && Current_Emulator_Devices.PSO_Net_host )
					nic_str += ",host=" + Network_Cards_Nativ[ nc ].Get_Host();
				
				if( Network_Cards_Nativ[nc].Use_Restrict() && u_restrict && Current_Emulator_Devices.PSO_Net_restrict )
					nic_str += QStringLiteral( ",restrict=" ) + ( Network_Cards_Nativ[nc].Get_Restrict() ? QStringLiteral( "y" ) : QStringLiteral( "n" ) );
				
				if( Network_Cards_Nativ[nc].Use_DHCPstart() && u_dhcpstart && Current_Emulator_Devices.PSO_Net_dhcpstart )
					nic_str += ",dhcpstart=" + Network_Cards_Nativ[ nc ].Get_DHCPstart();
				
				if( Network_Cards_Nativ[nc].Use_DNS() && u_dns && Current_Emulator_Devices.PSO_Net_dns )
					nic_str += ",dns=" + Network_Cards_Nativ[ nc ].Get_DNS();
				
				if( Network_Cards_Nativ[nc].Use_Tftp() && u_tftp && Current_Emulator_Devices.PSO_Net_tftp )
				{
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",tftp=\"" + Network_Cards_Nativ[ nc ].Get_Tftp() + "\"";
					else
						nic_str += ",tftp=" + Network_Cards_Nativ[ nc ].Get_Tftp();
				}
				
				if( Network_Cards_Nativ[nc].Use_Bootfile() && u_bootfile && Current_Emulator_Devices.PSO_Net_bootfile )
				{
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",bootfile=\"" + Network_Cards_Nativ[ nc ].Get_Bootfile() + "\"";
					else
						nic_str += ",bootfile=" + Network_Cards_Nativ[ nc ].Get_Bootfile();
				}
				
				if( Network_Cards_Nativ[nc].Use_HostFwd() && u_hostfwd && Current_Emulator_Devices.PSO_Net_hostfwd )
					nic_str += ",hostfwd=" + Network_Cards_Nativ[ nc ].Get_HostFwd();
				
				if( Network_Cards_Nativ[nc].Use_GuestFwd() && u_guestfwd && Current_Emulator_Devices.PSO_Net_guestfwd )
					nic_str += ",guestfwd=" + Network_Cards_Nativ[ nc ].Get_GuestFwd();
				
				if( Network_Cards_Nativ[nc].Use_SMB() && u_smb && Current_Emulator_Devices.PSO_Net_smb )
				{
					if( Build_QEMU_Args_for_Script_Mode )
						nic_str += ",smb=\"" + Network_Cards_Nativ[ nc ].Get_SMB() + "\"";
					else
						nic_str += ",smb=" + Network_Cards_Nativ[ nc ].Get_SMB();
					
					if( Network_Cards_Nativ[nc].Use_SMBserver() && u_smbserver )
						nic_str += ",smbserver=" + Network_Cards_Nativ[ nc ].Get_SMBserver();
				}
				
				if( Network_Cards_Nativ[nc].Use_Sndbuf() && u_sndbuf && Current_Emulator_Devices.PSO_Net_sndbuf )
					nic_str += ",sndbuf=" + QString::number( Network_Cards_Nativ[nc].Get_Sndbuf() );
				
				if( Network_Cards_Nativ[nc].Use_VNet_hdr() && u_vnet_hdr && Current_Emulator_Devices.PSO_Net_vnet_hdr )
					nic_str += QStringLiteral( ",vnet_hdr=" ) + ( Network_Cards_Nativ[ nc ].Get_VNet_hdr() ? QStringLiteral( "on" ) : QStringLiteral( "off" ) );
				
				if( Network_Cards_Nativ[nc].Get_VHost() && u_vhost && Current_Emulator_Devices.PSO_Net_vhost )
					nic_str += QStringLiteral( ",vhost=" ) + ( Network_Cards_Nativ[ nc ].Get_VHost() ? QStringLiteral( "on" ) : QStringLiteral( "off" ) );
				
				if( Network_Cards_Nativ[nc].Use_VHostFd() && u_vhostfd && Current_Emulator_Devices.PSO_Net_vhostfd )
					nic_str += ",vhostfd=" + QString::number( Network_Cards_Nativ[nc].Get_VHostFd() );
				
				// Add to Args - modern -netdev+device when enabled (qemu-doc - Network)
				const VM::Network_Mode_Nativ ntype = Network_Cards_Nativ[nc].Get_Network_Type();
				const bool can_modern =
					Modern_Netdev &&
					( ntype == VM::Net_Mode_Native_User ||
					  ntype == VM::Net_Mode_Native_TAP ||
					  ntype == VM::Net_Mode_Native_Bridge ||
					  ntype == VM::Net_Mode_Native_MulticastSocket );
				if( can_modern )
				{
					const QString nid = QStringLiteral( "aqnet%1" ).arg( nc );
					QString nd = nic_str;
					// nic_str is like "user,..." or "tap,..." without type prefix issues - already has type
					const int comma = nd.indexOf( QLatin1Char( ',' ) );
					QString ntype_s = comma > 0 ? nd.left( comma ) : nd;
					QString rest = comma > 0 ? nd.mid( comma + 1 ) : QString();
					QString netdev = ntype_s + QStringLiteral( ",id=" ) + nid;
					if( ! rest.isEmpty() )
					{
						// strip NIC-only props that don't belong on netdev
						QStringList parts = rest.split( QLatin1Char( ',' ) );
						QStringList keep;
						for( int pi = 0; pi < parts.count(); ++pi )
						{
							const QString &p = parts[pi];
							if( p.startsWith( QLatin1String( "model=" ) ) ||
							    p.startsWith( QLatin1String( "macaddr=" ) ) ||
							    p.startsWith( QLatin1String( "vectors=" ) ) ||
							    p.startsWith( QLatin1String( "addr=" ) ) )
								continue;
							if( p.startsWith( QLatin1String( "vlan=" ) ) )
								continue; // vlan is legacy -net
							keep << p;
						}
						if( ! keep.isEmpty() )
							netdev += QLatin1Char( ',' ) + keep.join( QLatin1Char( ',' ) );
					}
					Args << "-netdev" << netdev;

					QString model = Network_Cards_Nativ[nc].Get_Card_Model();
					if( model.isEmpty() )
						model = QStringLiteral( "virtio-net-pci" );
					if( model == QLatin1String( "virtio" ) || model == QLatin1String( "virtio-net" ) )
						model = QStringLiteral( "virtio-net-pci" );
					QString nic_dev = model + QStringLiteral( ",netdev=" ) + nid;
					if( Network_Cards_Nativ[nc].Use_MAC_Address() &&
					    ! Network_Cards_Nativ[nc].Get_MAC_Address().isEmpty() )
						nic_dev += QStringLiteral( ",mac=" ) + Network_Cards_Nativ[nc].Get_MAC_Address();
					Args << "-device" << nic_dev;
				}
				else
				{
					Args << "-net";
					Args << nic_str;
				}
			}
		}
		else
		{
			for( int nc = 0; nc < Network_Cards.count(); nc++ )
			{
				QString model = Network_Cards[nc].Get_Card_Model();
				if( ( model == "virtio" || model == "virtio-net" || model.isEmpty() ) &&
					( effective_machine == "virt" || is_virt_arch ) )
					model = "virtio-net-pci";
				// LongQT / modern Intel macOS: VirtIO NIC (e1000-82545em often has no
				// link in Sonoma/Monterey Recovery ? "internet connection required").
				if( Intel_MacOS_Profile )
					model = QStringLiteral( "virtio-net-pci" );

				// Modern netdev for Intel macOS + aarch64/virt (usermode)
				if( ( is_virt_arch || Intel_MacOS_Profile ) &&
				    Network_Cards[nc].Get_Net_Mode() == VM::Net_Mode_Usermode )
				{
					QString nid = QString( "net%1" ).arg( nc );
					QString netdev = "user,id=" + nid;
					if( ! Network_Cards[nc].Get_Hostname().isEmpty() )
						netdev += ",hostname=" + Network_Cards[nc].Get_Hostname();
					Args << "-netdev" << netdev;
					QString nic_dev = model + ",netdev=" + nid;
					if( ! Network_Cards[nc].Get_MAC_Address().isEmpty() )
						nic_dev += ",mac=" + Network_Cards[nc].Get_MAC_Address();
					if( nc == 0 )
						nic_dev = With_Bootindex( nic_dev, Bootindex_For( *this, VM::Boot_From_Network1 ) );
					Args << "-device" << nic_dev;
					continue;
				}

				QString nic_str = "nic";
				// vlan= is removed on modern QEMU (tobimensch#44/#58/#134 hub warnings)
				if( Current_Emulator.Get_Version() == VM::Obsolete &&
				    Network_Cards[nc].Get_VLAN() > 0 )
					nic_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
				
				if( ! Network_Cards[nc].Get_MAC_Address().isEmpty() ) // Use MAC?
					nic_str += ",macaddr=" + Network_Cards[nc].Get_MAC_Address();
				
				if( ! model.isEmpty() )
					nic_str += ",model=" + model;

				const int net_boot = ( nc == 0 ) ? Bootindex_For( *this, VM::Boot_From_Network1 ) : 0;
				if( net_boot > 0 &&
				    Network_Cards[nc].Get_Net_Mode() == VM::Net_Mode_Usermode )
				{
					QString nid = QStringLiteral( "net0" );
					QString netdev = QStringLiteral( "user,id=" ) + nid;
					if( ! Network_Cards[nc].Get_Hostname().isEmpty() )
						netdev += ",hostname=" + Network_Cards[nc].Get_Hostname();
					Args << "-netdev" << netdev;
					QString nic_model = model.isEmpty() ? QStringLiteral( "e1000" ) : model;
					// -net nic,model=virtio is valid; -device virtio is not.
					if( nic_model == QLatin1String( "virtio" ) ||
					    nic_model == QLatin1String( "virtio-net" ) )
						nic_model = QStringLiteral( "virtio-net-pci" );
					QString nic_dev = nic_model + ",netdev=" + nid;
					if( ! Network_Cards[nc].Get_MAC_Address().isEmpty() )
						nic_dev += ",mac=" + Network_Cards[nc].Get_MAC_Address();
					Args << "-device" << With_Bootindex( nic_dev, net_boot );
					continue;
				}

				Args << "-net";
				Args << nic_str;
				
				// Net Modes
				QString tap_tmp;
				
				switch( Network_Cards[nc].Get_Net_Mode() )
				{
					case VM::Net_Mode_None:
						break;
					
					case VM::Net_Mode_Usermode:
						{
							QString user_str = "user";
							if( Current_Emulator.Get_Version() == VM::Obsolete &&
							    Network_Cards[nc].Get_VLAN() > 0 )
								user_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							if( ! Network_Cards[nc].Get_Hostname().isEmpty() )
								user_str += ",hostname=" + Network_Cards[nc].Get_Hostname();
							Args << "-net" << user_str;
						}
						break;
					
					case VM::Net_Mode_Tuntap:
						Args << "-net" ;
						
						tap_tmp = "tap";
						if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
							tap_tmp += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
						
						if( ! Network_Cards[nc].Get_Interface_Name().isEmpty() )
							tap_tmp += QString( ",ifname=" + Network_Cards[nc].Get_Interface_Name() );
						
						if( ! Network_Cards[nc].Get_Use_TUN_TAP_Script() )
						{
							tap_tmp += QString( ",script=no" );
						}
						else
						{
							if( ! Network_Cards[nc].Get_TUN_TAP_Script().isEmpty() )
							{
								if( Build_QEMU_Args_for_Script_Mode )
									tap_tmp += QString( ",script=\"%1\"" ).arg( Network_Cards[nc].Get_TUN_TAP_Script() );
								else
									tap_tmp += ",script=" + Network_Cards[nc].Get_TUN_TAP_Script();
							}
						}
						
						Args << tap_tmp;
						break;
						
					case VM::Net_Mode_Tuntapfd:
						{
							QString tap_fd_str = "tap";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								tap_fd_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							if( Network_Cards[nc].Get_File_Descriptor() > 0 )
								tap_fd_str += ",fd=" + QString::number( Network_Cards[nc].Get_File_Descriptor() );
							if( ! Network_Cards[nc].Get_Interface_Name().isEmpty() )
								tap_fd_str += ",ifname=" + Network_Cards[nc].Get_Interface_Name();
							Args << "-net" << tap_fd_str;
						}
						break;
						
					case VM::Net_Mode_Tcplisten:
						{
							QString sock_str = "socket";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								sock_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							if( Network_Cards[nc].Get_IP_Address().isEmpty() )
								sock_str += ",listen=:" + QString::number( Network_Cards[nc].Get_Port() );
							else
								sock_str += ",listen=" + Network_Cards[nc].Get_IP_Address() + ":" + QString::number( Network_Cards[nc].Get_Port() );
							Args << "-net" << sock_str;
						}
						break;
						
					case VM::Net_Mode_Tcpfd:
						{
							QString sock_fd_str = "socket";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								sock_fd_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							sock_fd_str += ",fd=" + QString::number( Network_Cards[nc].Get_File_Descriptor() );
							Args << "-net" << sock_fd_str;
						}
						break;
						
					case VM::Net_Mode_Tcpconnect:
						{
							QString sock_conn_str = "socket";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								sock_conn_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							if( Network_Cards[nc].Get_IP_Address().isEmpty() )
								sock_conn_str += ",connect=:" + QString::number( Network_Cards[nc].Get_Port() );
							else
								sock_conn_str += ",connect=" + Network_Cards[nc].Get_IP_Address() + ":" + QString::number( Network_Cards[nc].Get_Port() );
							Args << "-net" << sock_conn_str;
						}
						break;
						
					case VM::Net_Mode_Multicast:
						{
							QString sock_mcast_str = "socket";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								sock_mcast_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							if( Network_Cards[nc].Get_IP_Address().isEmpty() )
								sock_mcast_str += ",mcast=:" + QString::number( Network_Cards[nc].Get_Port() );
							else
								sock_mcast_str += ",mcast=" + Network_Cards[nc].Get_IP_Address() + ":" + QString::number( Network_Cards[nc].Get_Port() );
							Args << "-net" << sock_mcast_str;
						}
						break;
						
					case VM::Net_Mode_Multicastfd:
						{
							QString sock_mcastfd_str = "socket";
							if( Current_Emulator.Get_Version() == VM::Obsolete && Network_Cards[nc].Get_VLAN() > 0 )
								sock_mcastfd_str += ",vlan=" + QString::number( Network_Cards[nc].Get_VLAN() );
							sock_mcastfd_str += ",fd=" + QString::number( Network_Cards[nc].Get_File_Descriptor() );
							Args << "-net" << sock_mcastfd_str;
						}
						break;
						
					default:
						Args << "-net" << "none";
						break;
				}
			}
		}
		
		// Network Tab. Redirections - merge into one -net user (tobimensch#59)
		if( Use_Redirections )
		{
			QStringList hostfwds;
			for( int rx = 0; rx < Get_Network_Redirections_Count(); rx++ )
			{
				QString redir_str = "hostfwd=";
				if( Get_Network_Redirection(rx).Get_Protocol() == "TCP" )
					redir_str += "tcp:";
				else if( Get_Network_Redirection(rx).Get_Protocol() == "UDP" )
					redir_str += "udp:";
				else
					redir_str += "tcp:"; // qemu default is TCP
				// host IP empty ? omit (tobimensch#54 ... placeholder)
				redir_str += ":" + QString::number( Get_Network_Redirection(rx).Get_Host_Port() ) + "-";
				const QString guest_ip = Get_Network_Redirection(rx).Get_Guest_IP().trimmed();
				if( ! guest_ip.isEmpty() && guest_ip != QLatin1String( "..." ) )
					redir_str += guest_ip;
				redir_str += ":" + QString::number( Get_Network_Redirection(rx).Get_Guest_Port() );
				hostfwds << redir_str;
			}

			if( ! hostfwds.isEmpty() )
			{
				// Prefer appending to an existing -net user,... already in Args
				bool merged = false;
				for( int ai = 0; ai + 1 < Args.size(); ++ai )
				{
					if( Args.at( ai ) == QLatin1String( "-net" ) &&
					    Args.at( ai + 1 ).startsWith( QLatin1String( "user" ) ) )
					{
						Args[ ai + 1 ] = Args.at( ai + 1 ) + "," + hostfwds.join( "," );
						merged = true;
						break;
					}
				}
				if( ! merged )
					Args << "-net" << ( "user," + hostfwds.join( "," ) );
			}
		}
	}
	
	// TFTP Prefix - merge into existing user netdev when possible (tobimensch#19)
	if( ! TFTP_Prefix.isEmpty() )
	{
		const QString tftp_part = Build_QEMU_Args_for_Script_Mode
			? ( "tftp=\"" + TFTP_Prefix + "\"" )
			: ( "tftp=" + TFTP_Prefix );
		bool merged = false;
		for( int ai = 0; ai + 1 < Args.size(); ++ai )
		{
			if( Args.at( ai ) == QLatin1String( "-net" ) &&
			    Args.at( ai + 1 ).startsWith( QLatin1String( "user" ) ) )
			{
				Args[ ai + 1 ] = Args.at( ai + 1 ) + "," + tftp_part;
				merged = true;
				break;
			}
		}
		if( ! merged )
			Args << "-net" << ( "user," + tftp_part );
	}
	
	// SMB Dir
	if( ! SMB_Directory.isEmpty() )
	{
		const QString smb_part = Build_QEMU_Args_for_Script_Mode
			? ( "smb=\"" + SMB_Directory + "\"" )
			: ( "smb=" + SMB_Directory );
		bool merged = false;
		for( int ai = 0; ai + 1 < Args.size(); ++ai )
		{
			if( Args.at( ai ) == QLatin1String( "-net" ) &&
			    Args.at( ai + 1 ).startsWith( QLatin1String( "user" ) ) )
			{
				Args[ ai + 1 ] = Args.at( ai + 1 ) + "," + smb_part;
				merged = true;
				break;
			}
		}
		if( ! merged )
			Args << "-net" << ( "user," + smb_part );
	}
	
	// Ports Tabs. The debug serial monitor is off unless VM → Serial monitor is checked.
	Serial_Console_Port = 0;
	QSettings serial_dbg;
	const bool serial_monitor =
		serial_dbg.value( QStringLiteral( "Debug/Serial_Monitor" ), false ).toBool();
	QList<VM_Port> serial_for_args = Serial_Ports;
	{
		bool have_tcp_serial = false;
		for( int ix = 0; ix < serial_for_args.count(); ++ix )
		{
			const VM::Port_Redirection pr = serial_for_args[ix].Get_Port_Redirection();
			if( pr == VM::PR_tcp || pr == VM::PR_telnet )
			{
				const QString params = serial_for_args[ix].Get_Parametrs_Line();
				const QString port_s = params.contains( QLatin1Char( ':' ) )
					? params.section( QLatin1Char( ':' ), 1 ).section( QLatin1Char( ',' ), 0, 0 )
					: params.section( QLatin1Char( ',' ), 0, 0 );
				bool ok = false;
				const int p = port_s.toInt( &ok );
				if( ok && p > 0 )
				{
					// Direct OS ephemeral allocation (0) if static port is unavailable or Hyper-V reserved
					quint16 verified_port = Find_Free_TCP_Port( static_cast<quint16>( p ) );
					if( verified_port != p || Port_Looks_HyperV_Reserved( (int)verified_port ) )
					{
						verified_port = Find_Free_TCP_Port( 0 );
						while( verified_port != 0 && Port_Looks_HyperV_Reserved( (int)verified_port ) )
						{
							verified_port = Find_Free_TCP_Port( 0 );
						}
					}
					Serial_Console_Port = verified_port;
					if( verified_port != p )
					{
						const QString host = params.contains( QLatin1Char( ':' ) ) ? params.section( QLatin1Char( ':' ), 0, 0 ) : QStringLiteral( "127.0.0.1" );
						const QString rest = params.contains( QLatin1Char( ',' ) ) ? ( QLatin1Char( ',' ) + params.section( QLatin1Char( ',' ), 1 ) ) : QStringLiteral( ",server,nowait" );
						serial_for_args[ix].Set_Parametrs_Line( QStringLiteral( "%1:%2%3" ).arg( host ).arg( verified_port ).arg( rest ) );
					}
					have_tcp_serial = true;
				}
				break;
			}
		}
		// Lab serial KD must own COM1; skip the auto monitor so WinDbg debugport:1 matches.
		if( ! have_tcp_serial && serial_monitor && ! AQ_Lab_Uses_Kernel_Debug_Serial( this ) )
		{
			// OS ephemeral probe (0) guarantees an unbound port outside Hyper-V dynamic exclusion ranges
			quint16 sport = Find_Free_TCP_Port( 0 );
			while( sport != 0 && Port_Looks_HyperV_Reserved( (int)sport ) )
			{
				sport = Find_Free_TCP_Port( 0 );
			}
			if( sport > 0 )
			{
				Serial_Console_Port = sport;
				VM_Port cons;
				cons.Set_Port_Redirection( VM::PR_tcp );
				cons.Set_Parametrs_Line( QStringLiteral( "127.0.0.1:%1,server,nowait" ).arg( sport ) );
				serial_for_args.prepend( cons );
			}
		}
	}

	for( int ix = 0; ix < serial_for_args.count(); ix++ )
	{
		if( serial_for_args[ix].Get_Port_Redirection() == VM::PR_Default ) continue;

		// Modern -chardev path (qemu-doc Character devices)
		if( Modern_Chardev )
		{
			const QString cid = QStringLiteral( "aqchr%1" ).arg( ix );
			QString cdev;
			const VM::Port_Redirection pr = serial_for_args[ix].Get_Port_Redirection();
			const QString params = serial_for_args[ix].Get_Parametrs_Line();
			switch( pr )
			{
				case VM::PR_null: cdev = QStringLiteral( "null,id=" ) + cid; break;
				case VM::PR_stdio: cdev = QStringLiteral( "stdio,id=" ) + cid; break;
				case VM::PR_pty: cdev = QStringLiteral( "pty,id=" ) + cid; break;
				case VM::PR_file:
					cdev = QStringLiteral( "file,id=" ) + cid + QStringLiteral( ",path=" ) + params;
					break;
				case VM::PR_pipe:
					cdev = QStringLiteral( "pipe,id=" ) + cid + QStringLiteral( ",path=" ) + params;
					break;
				case VM::PR_tcp:
					cdev = QStringLiteral( "socket,id=" ) + cid + QStringLiteral( ",host=," )
					       + QStringLiteral( "port=" ) + params + QStringLiteral( ",server=on,wait=off" );
					// params often "host:port" or "host:port,server,nowait"
					if( params.contains( QLatin1Char( ':' ) ) )
					{
						const QString host = params.section( QLatin1Char( ':' ), 0, 0 );
						const QString port = params.section( QLatin1Char( ':' ), 1 )
							.section( QLatin1Char( ',' ), 0, 0 );
						cdev = QStringLiteral( "socket,id=" ) + cid + QStringLiteral( ",host=" )
						       + host + QStringLiteral( ",port=" ) + port + QStringLiteral( ",server=on,wait=off" );
						// COM1 and OVMF's isa-debugcon (port 0x402) share this socket.
						if( serial_monitor && port.toInt() == Serial_Console_Port )
							cdev += QStringLiteral( ",mux=on" );
					}
					break;
				case VM::PR_unix:
					cdev = QStringLiteral( "socket,id=" ) + cid + QStringLiteral( ",path=" )
					       + params + QStringLiteral( ",server=on,wait=off" );
					break;
				case VM::PR_vc:
					cdev = QStringLiteral( "vc,id=" ) + cid;
					if( ! params.isEmpty() ) cdev += QLatin1Char( ',' ) + params;
					break;
				case VM::PR_udp:
					cdev = QStringLiteral( "udp,id=" ) + cid;
					if( ! params.isEmpty() )
					{
						// params: host:port[@localaddr:localport] or raw chardev props
						if( params.contains( QLatin1Char( '=' ) ) )
							cdev += QLatin1Char( ',' ) + params;
						else
						{
							const QString host = params.section( QLatin1Char( ':' ), 0, 0 );
							const QString port = params.section( QLatin1Char( ':' ), 1 );
							cdev += QStringLiteral( ",host=" ) + host + QStringLiteral( ",port=" ) + port;
						}
					}
					break;
				case VM::PR_telnet:
					if( params.contains( QLatin1Char( ':' ) ) )
					{
						const QString host = params.section( QLatin1Char( ':' ), 0, 0 );
						const QString port = params.section( QLatin1Char( ':' ), 1 );
						cdev = QStringLiteral( "socket,id=" ) + cid + QStringLiteral( ",host=" )
						       + host + QStringLiteral( ",port=" ) + port
						       + QStringLiteral( ",server=on,wait=off,telnet=on" );
					}
					else
						cdev = QStringLiteral( "socket,id=" ) + cid + QStringLiteral( ",host=,port=" )
						       + params + QStringLiteral( ",server=on,wait=off,telnet=on" );
					break;
				case VM::PR_none:
					cdev = QStringLiteral( "null,id=" ) + cid;
					break;
				case VM::PR_dev:
				case VM::PR_com:
					cdev = QStringLiteral( "serial,id=" ) + cid + QStringLiteral( ",path=" ) + params;
					break;
				case VM::PR_msmouse:
					cdev = QStringLiteral( "msmouse,id=" ) + cid;
					break;
				case VM::PR_braille:
					cdev = QStringLiteral( "braille,id=" ) + cid;
					break;
				case VM::PR_mon:
					// Mux monitor onto this chardev after create - fall back to legacy
					cdev.clear();
					break;
				default:
					cdev.clear();
					break;
			}
			if( ! cdev.isEmpty() )
			{
				Args << "-chardev" << cdev;
				Args << "-serial" << QStringLiteral( "chardev:" ) + cid;
				continue;
			}
		}
		
		Args << "-serial";
		
		switch( serial_for_args[ix].Get_Port_Redirection() )
		{
			case VM::PR_vc:
				Args << "vc:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_pty:
				Args << "pty";
				break;
				
			case VM::PR_none:
				Args << "none";
				break;
				
			case VM::PR_null:
				Args << "null";
				break;
				
			case VM::PR_dev:
				Args << serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_file:
				Args << "file:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_stdio:
				Args << "stdio";
				break;
				
			case VM::PR_pipe:
				Args << "pipe:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_udp:
				Args << "udp:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_tcp:
				Args << "tcp:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_telnet:
				Args << "telnet:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_unix:
				Args << "unix:" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_com:
				Args << "COM" + serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_msmouse:
				Args << "msmouse";
				break;
				
			case VM::PR_mon:
				Args << "mon:" << serial_for_args[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_braille:
				Args << "braille";
				break;
				
			default:
				break;
		}
	}

	// OVMF writes its debug log to I/O port 0x402, not COM1. Mux it onto the
	// serial-monitor socket so one window shows both.
	if( serial_monitor && Serial_Console_Port > 0 )
	{
		QString dbg_id;
		const QString port_tag = QStringLiteral( "port=" ) + QString::number( Serial_Console_Port );
		for( int ai = 0; ai + 1 < Args.size(); ++ai )
		{
			if( Args.at( ai ) != QLatin1String( "-chardev" ) )
				continue;
			if( ! Args.at( ai + 1 ).contains( port_tag ) )
				continue;
			const int id_at = Args.at( ai + 1 ).indexOf( QLatin1String( "id=" ) );
			if( id_at < 0 )
				continue;
			dbg_id = Args.at( ai + 1 ).mid( id_at + 3 ).section( QLatin1Char( ',' ), 0, 0 );
			break;
		}
		if( ! dbg_id.isEmpty() )
			Args << QStringLiteral( "-device" )
			     << QStringLiteral( "isa-debugcon,iobase=0x402,chardev=%1" ).arg( dbg_id );
	}
	
	// parallel port
	for( int ix = 0; ix < Parallel_Ports.count(); ix++ )
	{
		if( Parallel_Ports[ix].Get_Port_Redirection() == VM::PR_Default ) continue;
		
		Args << "-Parallel";
		
		switch( Parallel_Ports[ix].Get_Port_Redirection() )
		{
			case VM::PR_vc:
				Args << "vc:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_pty:
				Args << "pty";
				break;
				
			case VM::PR_none:
				Args << "none";
				break;
				
			case VM::PR_null:
				Args << "null";
				break;
				
			case VM::PR_dev:
				Args << Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_file:
				Args << "file:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_stdio:
				Args << "stdio";
				break;
				
			case VM::PR_pipe:
				Args << "pipe:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_udp:
				Args << "udp:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_tcp:
				Args << "tcp:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_telnet:
				Args << "telnet:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_unix:
				Args << "unix:" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_com:
				Args << "COM" + Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_msmouse:
				Args << "msmouse";
				break;
				
			case VM::PR_mon:
				Args << "mon:" << Parallel_Ports[ix].Get_Parametrs_Line();
				break;
				
			case VM::PR_braille:
				Args << "braille";
				break;
				
			default:
				break;
		}
	}
	
	// USB
	bool usb_xhci_arg_added = false; // USB 3.0 controller
	if( ! System_Info::Update_Host_USB() ) // check USB support
	{
		AQDebug( "QStringList Virtual_Machine::Build_QEMU_Args()",
				 "No USB Support in This System!" );
	}
	else
	{
		if( USB_Ports.count() > 0 || Pass_Through_Gamepads || Emulate_USB_Gamepad )
		{
			bool usb_ehci_arg_added = false; // USB 2.0 controller
			
			Args << "-usb";
			
			if( Build_QEMU_Args_for_Tab_Info == false ) System_Info::Update_Host_USB();
			QList<VM_USB> all_usb = System_Info::Get_All_Host_USB();

			// Auto-attach Xbox / USB gamepads when enabled (local list - do not mutate USB_Ports)
			QList<VM_USB> ports = USB_Ports;
			if( Pass_Through_Gamepads )
			{
				QList<VM_USB> pads = System_Info::Get_Host_Gamepads();
				QSet<QString> already;
				QSet<QString> allow;
				for( int fi = 0; fi < Gamepad_Filter_IDs.count(); ++fi )
					allow.insert( Gamepad_Filter_IDs[fi].trimmed().toLower() );
				for( int ux = 0; ux < ports.count(); ++ux )
				{
					already.insert( ports[ux].Get_Vendor_ID().toLower() + QLatin1Char( ':' ) +
					                ports[ux].Get_Product_ID().toLower() );
				}
				for( int pi = 0; pi < pads.count(); ++pi )
				{
					const QString key = pads[pi].Get_Vendor_ID().toLower() + QLatin1Char( ':' ) +
					                    pads[pi].Get_Product_ID().toLower();
					if( ! allow.isEmpty() && ! allow.contains( key ) )
						continue;
					if( already.contains( key ) )
						continue;
					already.insert( key );
					ports.append( pads[pi] );
				}
			}
			
			// Add usb
			for( int ux = 0; ux < ports.count(); ux++ )
			{
				if( ports[ux].Get_Use_Host_Device() )
				{
					// Compare VM USB device and Host USB Device
					// Find device by Vendor and Product ID's
					bool usb_cmpr = false;
					VM_USB current_USB_Device;
					
					for( int ix = 0; ix < all_usb.count(); ix++ )
					{
						if( all_usb[ix].Get_Vendor_ID() == ports[ux].Get_Vendor_ID() &&
							all_usb[ix].Get_Product_ID() == ports[ux].Get_Product_ID() &&
							( ports[ux].Get_Serial_Number().isEmpty() ||
							  all_usb[ix].Get_Serial_Number() == ports[ux].Get_Serial_Number() ) )
						{
							usb_cmpr = true;
							current_USB_Device = all_usb[ ix ];
							all_usb.removeAt( ix );
							break;
						}
					}

					// Gamepad auto-pass: trust enumerated VID/PID even if serial differs
					if( ! usb_cmpr && Pass_Through_Gamepads &&
					    System_Info::Is_Likely_Gamepad( ports[ux] ) )
					{
						usb_cmpr = true;
						current_USB_Device = ports[ux];
					}
					
					// Device Not Connected on Host: Don't halt VM launch with a blocking modal error
					if( Build_QEMU_Args_for_Tab_Info == false && usb_cmpr == false )
					{
						AQWarning( "Virtual_Machine::Build_Args",
								   tr("Configured USB device %1 %2 (%3:%4) is not currently connected to host; skipping.").arg(ports[ux].Get_Manufacturer_Name())
																											.arg(ports[ux].Get_Product_Name())
																											.arg(ports[ux].Get_Vendor_ID())
																											.arg(ports[ux].Get_Product_ID()) );
						continue;
					}
					
					/*
							ui.RB_USB_Style_device->isChecked() )
								Settings.setValue( "USB_Style", "device" );
							else
								Settings.setValue( "USB_Style", "usbdevice" );
							
							if( ui.RB_USB_ID_BusAddr->isChecked() )
								Settings.setValue( "USB_ID_Style", "BusAddr" );
							else if( ui.RB_USB_ID_BusPath->isChecked() )
								Settings.setValue( "USB_ID_Style", "BusPath" );
							else if( ui.RB_USB_ID_VendorProduct->isChecked() )
								Settings.setValue( "USB_ID_Style", "VendorProduct" );
					 */
					
					if( Current_Emulator_Devices.PSO_Device == false ||
						Settings.value("USB_Style", "device").toString() == "usbdevice" )
					{
						if( Settings.value("USB_ID_Style","").toString() == "BusAddr" )
							Args << "-usbdevice" << QString( "host:%1.%2" ).arg( current_USB_Device.Get_Bus() ).arg( current_USB_Device.Get_Addr() );
						else if( Settings.value("USB_ID_Style","").toString() == "VendorProduct" )
							Args << "-usbdevice" << QString( "host:%1:%2" ).arg( current_USB_Device.Get_Vendor_ID() ).arg( current_USB_Device.Get_Product_ID() );
						else
							Args << "-usbdevice" << QString( "host:%1.%2" ).arg( current_USB_Device.Get_Bus() ).arg( current_USB_Device.Get_DevPath() );
					}
					else
					{
						QString usbControllerID = "";
						
						const bool modern_usb =
							is_virt_arch ||
							effective_machine.contains( QLatin1String("q35"), Qt::CaseInsensitive ) ||
							effective_machine.contains( QLatin1String("virt"), Qt::CaseInsensitive ) ||
							USB_Hub ||
							Current_Emulator_Devices.PSO_Device_USB_XHCI;

						if( modern_usb )
						{
							if( ! usb_xhci_arg_added )
							{
								Args << "-device" << "qemu-xhci,id=aqemu_usb_hub";
								usb_xhci_arg_added = true;
							}
							usbControllerID = QStringLiteral( "aqemu_usb_hub.0" );
						}
						// Add USB 3.0 controller if need
						else if( Current_Emulator_Devices.PSO_Device_USB_EHCI &&
							current_USB_Device.Get_Speed().toInt() == 5000 )
						{
							if( ! usb_xhci_arg_added )
							{
								// Only needed once
								Args << "-device" << "nec-usb-xhci,id=xhci";
								usb_xhci_arg_added = true;
							}
							
							usbControllerID = "xhci.0";
						}
						// Add USB 2.0 controller if need
						else if( Current_Emulator_Devices.PSO_Device_USB_EHCI &&
								 current_USB_Device.Get_Speed().toInt() >= 480 )
						{
							if( ! usb_ehci_arg_added )
							{
								// Only needed once
								Args << "-device" << "usb-ehci,id=ehci";
								usb_ehci_arg_added = true;
							}
							
							usbControllerID = "ehci.0";
						}
						else // USB 1.1 - modern QEMU uses usb-bus.0 (tobimensch#76/#111)
						{
							usbControllerID = "usb-bus.0";
						}

						const QString id_style = Settings.value("USB_ID_Style","").toString();
						const bool no_bus_path =
							current_USB_Device.Get_Bus().trimmed().isEmpty() ||
							( current_USB_Device.Get_Addr().trimmed().isEmpty() &&
							  current_USB_Device.Get_DevPath().trimmed().isEmpty() );
						const bool have_vid_pid =
							! current_USB_Device.Get_Vendor_ID().trimmed().isEmpty() &&
							! current_USB_Device.Get_Product_ID().trimmed().isEmpty();
						// Prefer vendorid when bus/port incomplete (tobimensch#111)
						const bool use_vid_pid =
							have_vid_pid &&
							( id_style == "VendorProduct" || no_bus_path );

						auto hex_id = []( QString id ) -> QString {
							id = id.trimmed().toLower();
							if( id.startsWith( QLatin1String( "0x" ) ) )
								return id;
							return QLatin1String( "0x" ) + id;
						};

						// Skip devices that would emit empty hostbus=/hostport= and fail start
						if( ! use_vid_pid && no_bus_path )
						{
							AQWarning( "QStringList Virtual_Machine::Build_QEMU_Args()",
								QStringLiteral( "Skipping USB device %1 - no bus/port or VID:PID" )
									.arg( current_USB_Device.Get_Product_Name().isEmpty()
										? current_USB_Device.Get_ID_Line()
										: current_USB_Device.Get_Product_Name() ) );
							continue;
						}
						
						
						// Add USB devices
						if( use_vid_pid )
						{
							Args << "-device"
								 << QString( "usb-host,bus=%1,vendorid=%2,productid=%3" )
									.arg( usbControllerID )
									.arg( hex_id( current_USB_Device.Get_Vendor_ID() ) )
									.arg( hex_id( current_USB_Device.Get_Product_ID() ) );
						}
						else if( id_style == "BusAddr" )
						{
							Args << "-device"
								 << QString( "usb-host,bus=%1,hostbus=%2,hostaddr=%3" )
									.arg( usbControllerID )
									.arg( current_USB_Device.Get_Bus() )
									.arg( current_USB_Device.Get_Addr() );
						}
						else // Bus.Path
						{
							Args << "-device"
								 << QString( "usb-host,bus=%1,hostbus=%2,hostport=%3" )
									.arg( usbControllerID )
									.arg( current_USB_Device.Get_Bus() )
									.arg( current_USB_Device.Get_DevPath() );
						}
					}
				}
				else
				{
					// QEMU USB Devices
					bool usb_k, usb_m, usb_t, usb_wt, usb_b;
					usb_k = usb_m = usb_t = usb_wt = usb_b = false;
					ports[ux].Get_USB_QEMU_Devices( usb_k, usb_m, usb_t, usb_wt, usb_b );
					
					if( usb_k ) Args << "-usbdevice" << "keyboard";
					else if( usb_m ) Args << "-usbdevice" << "mouse";
					else if( usb_t ) Args << "-usbdevice" << "tablet";
					else if( usb_wt ) Args << "-usbdevice" << "wacom-tablet";
					else if( usb_b ) Args << "-usbdevice" << "braille";
					else
					{
						AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
								 "Incorrcect USB Device!" );
					}
				}
			}
		}
	}
	
	// Emulated USB gamepad (QEMU usb-gamepad - maps host joystick when supported)
	if( Emulate_USB_Gamepad )
	{
		if( ! Args.contains( QStringLiteral( "-usb" ) ) )
			Args << "-usb";
		Args << "-device" << "usb-gamepad";
	}

	// Other Tab
	if( Linux_Boot )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-kernel" << "\"" + bzImage_Path + "\"";
		else
			Args << "-kernel" << bzImage_Path;
		
		if( ! Initrd_Path.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-initrd" << "\"" + Initrd_Path + "\"";
			else
				Args << "-initrd" << Initrd_Path;
		}
		
		if( ! DeviceTree_Path.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-dtb" << "\"" + DeviceTree_Path + "\"";
			else
				Args << "-dtb" << DeviceTree_Path;
		}
		
		if( ! Kernel_ComLine.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-append" << "\"" + Kernel_ComLine + "\"";
			else
				Args << "-append" << Kernel_ComLine;
		}
	}
	else
	{
		if( ! App_Kernel_Path.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-kernel" << "\"" + App_Kernel_Path + "\"";
			else
				Args << "-kernel" << App_Kernel_Path;
		}
		if( ! DeviceTree_Path.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-dtb" << "\"" + DeviceTree_Path + "\"";
			else
				Args << "-dtb" << DeviceTree_Path;
		}
		if( ! Kernel_ComLine.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-append" << "\"" + Kernel_ComLine + "\"";
			else
				Args << "-append" << Kernel_ComLine;
		}
		if( ! Initrd_Path.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-initrd" << "\"" + Initrd_Path + "\"";
			else
				Args << "-initrd" << Initrd_Path;
		}
	}

	if( AQ_Is_Apple_SoC_VM( this ) )
	{
		// Preview/script must not create 32GiB images; Start_impl ensures them first.
		Args << AQ_Build_Apple_SoC_Extra_Args(
			this, Build_QEMU_Args_for_Script_Mode, Use_WSL_Runtime(), false, nullptr );
	}
	
	// Use ROM File. NeXT Cube firmware is -bios from the VM-tab ROM field
	// (BIOS_File), so this etherboot checkbox must not add a second -bios.
	if( Use_ROM_File && ! is_next_cube )
	{
		if( ! AQ_Path_Usable_On_This_Host( ROM_File ) )
		{
			if( Build_QEMU_Args_for_Tab_Info == false &&
			    ! AQ_Path_Is_Foreign_To_This_Host( ROM_File ) )
			{
				AQGraphic_Warning( tr("Error!"), tr("ROM File doesn't Exists! Can't run emulator!") );
			}
		}
		else
		{
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-option-rom" << "\"" + ROM_File + "\"";
			else
				Args << "-option-rom" << ROM_File;
		}
	}
	
	// Start Date
	// Localtime
    QStringList rtc_list;

    rtc_list << "-rtc";
	if ( Local_Time )
		rtc_list << "base=localtime";
	else if ( Start_Date )
		rtc_list << "base=" + Start_DateTime.toString( "yyyy-MM-ddTHH:mm:ss" ); // QEMU Format
    else
        rtc_list << "base=utc";
	{
		const QString clk = RTC_Clock.trimmed().toLower();
		if( clk == QLatin1String( "vm" ) || clk == QLatin1String( "rt" ) )
			rtc_list.last() += ",clock=" + clk;
		else if( ! clk.isEmpty() && clk != QLatin1String( "host" ) )
			rtc_list.last() += ",clock=" + clk;
	}
	if( Current_Emulator_Devices.PSO_RTC_TD_Hack && RTC_TD_Hack )
	    rtc_list.last() += ",driftfix=slew";

    Args << rtc_list;

	// QEMU 0.9.1 Options
	// on-board Flash memory image
	if( Current_Emulator_Devices.PSO_MTDBlock && MTDBlock )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-mtdblock" << "\"" + MTDBlock_File + "\"";
		else
			Args << "-mtdblock" << MTDBlock_File;
	}
	
	// SecureDigital card image
	if( Current_Emulator_Devices.PSO_SD && SecureDigital )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-sd" << "\"" + SecureDigital_File + "\"";
		else
			Args << "-sd" << SecureDigital_File;
	}
	
	// parallel flash image (legacy single pflash)
	if( Current_Emulator_Devices.PSO_PFlash && PFlash && ! UEFI &&
	    ! AQ_Is_Apple_SoC_VM( this ) )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-pflash" << "\"" + PFlash_File + "\"";
		else
			Args << "-pflash" << PFlash_File;
	}
	
	// UEFI dual pflash (AAVMF / EDK2) — for Windows 11 ARM / aarch64 virt / x86 OVMF.
	// Inferno Apple SoC already uses SEP pflash (sep_nvram / sep_ssc) on unit 0/1;
	// stacking edk2-aarch64-code.fd causes: "drive with bus=0, unit=0 exists".
	// WHPX AArch64 without firmware has taken this host down. Require AAVMF.
#ifdef Q_OS_WIN
	if( use_whpx_arm && ! UEFI )
		UEFI = true;
#endif
	if( UEFI && ! AQ_Is_Apple_SoC_VM( this ) )
	{
		QString code_path = UEFI_CODE_File;
		QString qemu_bin = Get_Current_Emulator_Binary_Path( Computer_Type );
		QString arch;
		if( Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) )
			arch = QStringLiteral( "aarch64" );
		else if( Computer_Type.contains( "x86_64", Qt::CaseInsensitive ) )
			arch = QStringLiteral( "x86_64" );
		/* A VM saved on another computer keeps that machine's firmware path.
		   Use this install's copy when that file is not here. */
		if( ! code_path.isEmpty() && ! QFile::exists( code_path ) )
		{
			AQDebug( "QStringList Virtual_Machine::Build_QEMU_Args()",
				QStringLiteral( "UEFI firmware is not on this machine, looking locally: %1" ).arg( code_path ) );
			code_path.clear();
		}
		if( code_path.isEmpty() )
		{
			const bool want_secure =
				AQ_Lab_Get( this, QStringLiteral( "secure_boot" ) ) == QLatin1String( "on" );
			code_path = want_secure
				? Find_UEFI_Secure_CODE( qemu_bin, arch )
				: Find_UEFI_Firmware_CODE( qemu_bin, arch );
			if( code_path.isEmpty() && want_secure )
				code_path = Find_UEFI_Firmware_CODE( qemu_bin, arch );
			if( ! code_path.isEmpty() )
				UEFI_CODE_File = code_path;
		}

		if( ! code_path.isEmpty() )
		{
			/* A Windows path like C:\Users\...\OVMF_VARS.fd is one filename on Linux,
			   so its "directory" is the current folder and looks like it exists. */
			auto vars_path_on_this_host = []( const QString &path ) -> bool {
				const QString p = path.trimmed();
				if( p.isEmpty() || AQ_Path_Is_Foreign_To_This_Host( p ) )
					return false;
				return QFile::exists( p ) || QFileInfo( p ).absoluteDir().exists();
			};
			if( ! vars_path_on_this_host( UEFI_VARS_File ) )
			{
				QString vm_dir = QFileInfo( VM_XML_File_Path ).absolutePath();
				if( vm_dir.isEmpty() || vm_dir == "." )
					vm_dir = Settings.value( "VM_Directory", "~" ).toString();
				QString vm_base = Machine_Name.trimmed();
				if( vm_base.isEmpty() ) vm_base = "VM";
				UEFI_VARS_File = QDir( vm_dir ).filePath( vm_base + "_VARS.fd" );
			}

			// Dual pflash pairing: ensure writable per-VM vars file is staged on disk
			if( ! UEFI_VARS_File.isEmpty() && ! QFile::exists( UEFI_VARS_File ) )
			{
				QString arch;
				if( Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) )
					arch = QStringLiteral( "aarch64" );
				else if( Computer_Type.contains( "x86_64", Qt::CaseInsensitive ) )
					arch = QStringLiteral( "x86_64" );
				const QString tmpl = AQ_UEFI_VARS_Template_For_Code( code_path, qemu_bin, arch );
				if( ! tmpl.isEmpty() )
				{
					QDir().mkpath( QFileInfo( UEFI_VARS_File ).absolutePath() );
					QFile::copy( tmpl, UEFI_VARS_File );
				}
				else
					Prepare_UEFI_VARS_File( UEFI_VARS_File, qemu_bin, arch );
			}
		}

		const bool mac_uefi =
			Intel_MacOS_Profile ||
			Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
		// Stock QEMU edk2-x86_64 often never runs the Reims PCI option ROM / OpenCore
		// path; prefer OSX-KVM OVMF_CODE_4M when the VM still points at edk2.
		if( mac_uefi &&
		    ( code_path.contains( QLatin1String( "edk2-x86_64-code" ), Qt::CaseInsensitive ) ||
		      code_path.contains( QLatin1String( "edk2-i386-code" ), Qt::CaseInsensitive ) ) )
		{
			const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
			const QStringList ovmf_candidates = QStringList()
				<< ( app + QStringLiteral( "/share/OVMF_CODE_4M.fd" ) )
				<< ( app + QStringLiteral( "/resources/OVMF_CODE_4M.fd" ) )
				<< QDir( app ).absoluteFilePath( QStringLiteral( "../scripts/OSX-KVM/OVMF_CODE_4M.fd" ) )
				<< QDir( app ).absoluteFilePath( QStringLiteral( "../../scripts/OSX-KVM/OVMF_CODE_4M.fd" ) );
			for( const QString &cand : ovmf_candidates )
			{
				if( QFile::exists( cand ) )
				{
					code_path = cand;
					AQDebug( "QStringList Virtual_Machine::Build_QEMU_Args()",
					         QStringLiteral( "Intel/Reims macOS: using OSX-KVM OVMF %1" ).arg( cand ) );
					break;
				}
			}
		}

		if( ! code_path.isEmpty() )
		{
			// Use file.filename= form so spaces (e.g. Program Files) survive WSL rewrite
			QString code_arg = AQ_Qemu_Drive_File_Key( code_path );
			code_arg += QStringLiteral( ",if=pflash,format=raw,unit=0,readonly=on" );
			if( Build_QEMU_Args_for_Script_Mode )
				Args << "-drive" << "\"" + code_arg + "\"";
			else
				Args << "-drive" << code_arg;
			
			if( ! UEFI_VARS_File.isEmpty() )
			{
				QString vars_arg = AQ_Qemu_Drive_File_Key( UEFI_VARS_File );
				vars_arg += QStringLiteral( ",if=pflash,format=raw,unit=1" );
				if( Build_QEMU_Args_for_Script_Mode )
					Args << "-drive" << "\"" + vars_arg + "\"";
				else
					Args << "-drive" << vars_arg;
			}
		}
	}
#ifdef Q_OS_WIN
	if( use_whpx_arm )
	{
		bool have_fw = false;
		for( int ai = 0; ai < Args.count(); ++ai )
		{
			const QString &arg = Args.at( ai );
			if( arg.contains( QLatin1String( "pflash" ), Qt::CaseInsensitive ) ||
			    arg == QLatin1String( "-bios" ) )
			{
				have_fw = true;
				break;
			}
		}
		if( ! have_fw )
		{
			AQGraphic_Error( "QStringList Virtual_Machine::Build_QEMU_Args()",
				tr( "WHPX needs firmware" ),
				tr( "WHPX on this ARM PC needs the AAVMF firmware image. The VM was not started." ),
				false );
			return QStringList();
		}
	}
#endif

	// Apple SMC (Intel macOS) - only emit OSK if the user supplied one (never invent a key)
	if( Intel_MacOS_Profile && Use_Apple_SMC_Flag && ! Apple_SMC_OSK.trimmed().isEmpty() )
	{
		QString osk = Apple_SMC_OSK;
		osk.replace( QLatin1Char( ',' ), QLatin1String( ",," ) ); // QEMU comma escape
		Args << "-device" << QStringLiteral( "isa-applesmc,osk=%1" ).arg( osk );
	}

	if( Intel_MacOS_Profile )
		Args << "-smbios" << "type=2";

	// AMD GPU VFIO passthrough (Metal) - native Linux only; gated at Start_vm()
	if( Intel_MacOS_Profile && GPU_Passthrough && ! GPU_PCI_Address.trimmed().isEmpty() )
	{
		QString gpu_dev = QStringLiteral( "vfio-pci,host=%1" ).arg( GPU_PCI_Address.trimmed() );
		if( GPU_Passthrough_Multifunction )
			gpu_dev += QLatin1String( ",multifunction=on" );
		const QString rom = AQ_Normalize_File_Path( GPU_ROM_File );
		if( ! rom.isEmpty() )
		{
			if( Build_QEMU_Args_for_Script_Mode )
				gpu_dev += QStringLiteral( ",romfile=\"%1\"" ).arg( rom );
			else
				gpu_dev += QStringLiteral( ",romfile=%1" ).arg( rom );
		}
		Args << "-device" << gpu_dev;

		QString audio_bdf = GPU_Audio_PCI_Address.trimmed();
		if( audio_bdf.isEmpty() )
			audio_bdf = System_Info::Suggest_AMD_Audio_For( GPU_PCI_Address );
		if( ! audio_bdf.isEmpty() )
			Args << "-device" << QStringLiteral( "vfio-pci,host=%1" ).arg( audio_bdf );
	}

	// Recovery / installer is attached earlier with OpenCore on AHCI
	// (ide-hd for MIST APM+HFS; ide-cd for true ISO9660).
	
	// VirtIO RNG  skip on Inferno (no usable PCI slot layout for virtio-*-pci).
	if( VirtIO_RNG && ! AQ_Is_Apple_SoC_VM( this ) )
	{
		// Windows QEMU builds do not provide rng-random (/dev/urandom); use rng-builtin
		#ifdef Q_OS_WIN
		Args << "-object" << "rng-builtin,id=rng0";
		#else
		Args << "-object" << "rng-random,id=rng0,filename=/dev/urandom";
		#endif
		Args << "-device" << "virtio-rng-pci,rng=rng0";
	}
	
	// VirtIO Balloon
	if( VirtIO_Balloon && ! AQ_Is_Apple_SoC_VM( this ) )
		Args << "-device" << "virtio-balloon-pci";

	// BVM everyday boot always includes virtio-serial (guest tools / agents).
	if( win11_post_install )
		Args << "-device" << "virtio-serial-pci";
	
	// VirtIO Keyboard  Inferno PCI root only accepts slot 0; skip for Apple SoC.
	if( VirtIO_Keyboard && ! win11_post_install && ! AQ_Is_Apple_SoC_VM( this ) )
		Args << "-device" << "virtio-keyboard-pci";

	// Pointer / mouse (QEMU input devices). Inferno has onboard USB  do not add PCI xhci.
	if( ! AQ_Is_Apple_SoC_VM( this ) )
	{
		const QString mt = Mouse_Type.trimmed().toLower();
		QString effective_mt = mt;
		const bool is_virt_target =
			Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
			Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
			Machine_Type.contains( "virt", Qt::CaseInsensitive );

		// Zero-PS/2 trap prevention: virt machine has zero legacy PS/2 hardware.
		// If pointer is unset or legacy ps2, promote to modern usb-tablet so input functions.
		if( is_virt_target && ( effective_mt.isEmpty() || effective_mt == "ps2" || effective_mt == "none" ) )
		{
			effective_mt = QStringLiteral( "usb-tablet" );
		}

		const bool want_usb_ptr =
			effective_mt == "usb-tablet" || effective_mt == "usb-mouse" || effective_mt == "usb-wacom-tablet";
		const bool want_virtio_ptr =
			effective_mt == "virtio-tablet-pci" || effective_mt == "virtio-mouse-pci" ||
			effective_mt == "virtio-tablet" || effective_mt == "virtio-mouse";
		const bool want_vmmouse = ( effective_mt == "vmmouse" );

		bool added_xhci = usb_xhci_arg_added;
		bool added_uhci = false;
		QString usb_bus = added_xhci ? QStringLiteral( "aqemu_usb_hub.0" ) : QString();

		auto ensure_usb_controller = [ & ]()
		{
			QString ctrl = Mouse_USB_Controller.trimmed().toLower();
			if( ctrl.isEmpty() || ctrl == "auto" )
			{
				const bool virt_like =
					Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
					Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
					Machine_Type.contains( "virt", Qt::CaseInsensitive ) ||
					Intel_MacOS_Profile ||
					USB_Hub;
				ctrl = virt_like ? QStringLiteral( "xhci" ) : QStringLiteral( "uhci" );
			}

			if( ctrl == "none" )
				return;

			if( ctrl == "xhci" && ! added_xhci )
			{
				Args << "-device" << "qemu-xhci,id=aqemu_mouse_xhci";
				added_xhci = true;
				usb_bus = QStringLiteral( "aqemu_mouse_xhci.0" );
			}
			else if( ctrl == "uhci" && ! added_uhci )
			{
				Args << "-usb";
				added_uhci = true;
			}
		};

		if( want_usb_ptr )
		{
			ensure_usb_controller();

			QString dev = effective_mt;
			if( effective_mt == "usb-wacom-tablet" )
				dev = QStringLiteral( "usb-wacom-tablet" );

			QStringList props;
			props << "id=aqemu_mouse";
			if( added_xhci )
				props << "bus=" + usb_bus;
			if( ( effective_mt == "usb-tablet" || effective_mt == "usb-mouse" ) &&
			    ( Mouse_USB_Version == 1 || Mouse_USB_Version == 2 ) )
			{
				props << QString( "usb_version=%1" ).arg( Mouse_USB_Version );
			}

			Args << "-device" << ( props.isEmpty() ? dev : ( dev + "," + props.join( "," ) ) );
		}
		else if( want_virtio_ptr )
		{
			QString dev = mt;
			if( mt == "virtio-tablet" )
				dev = QStringLiteral( "virtio-tablet-pci" );
			else if( mt == "virtio-mouse" )
				dev = QStringLiteral( "virtio-mouse-pci" );
			Args << "-device" << ( dev + ",id=aqemu_mouse" );
		}
		else if( want_vmmouse )
		{
			Args << "-device" << "vmmouse";
		}

		// Legacy USB_Hub: ensure xHCI exists for virt profiles (audio/other USB)
		// without duplicating the tablet when Mouse_Type already added one.
		if( USB_Hub && ! added_xhci )
		{
			Args << "-device" << "qemu-xhci,id=aqemu_usb_hub";
			added_xhci = true;
			usb_xhci_arg_added = true;
			usb_bus = QStringLiteral( "aqemu_usb_hub.0" );
			// Very old configs with USB_Hub but Mouse_Type still ps2 after a bad load:
			// do not auto-add a second tablet here   Mouse_Type is authoritative.
		}

		// aarch64/virt has no PS/2; Win11 installer needs usb-kbd before virtio drivers.
		const bool need_usb_kbd =
			Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
			Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
			Machine_Type.contains( "virt", Qt::CaseInsensitive ) ||
			Intel_MacOS_Profile;
		if( need_usb_kbd )
		{
			if( ! added_xhci )
			{
				Args << "-device" << "qemu-xhci,id=aqemu_kbd_xhci";
				usb_bus = QStringLiteral( "aqemu_kbd_xhci.0" );
				added_xhci = true;
			}
			Args << "-device" << ( "usb-kbd,bus=" + usb_bus );
		}
	}
	
	// Set the initial graphical resolution and depth
	if( Current_Emulator_Devices.PSO_Initial_Graphic_Mode &&
		Init_Graphic_Mode.Get_Enabled() )
	{
		Args << "-g" << QString::number( Init_Graphic_Mode.Get_Width() ) + "x" +
						QString::number( Init_Graphic_Mode.Get_Height() ) + "x" +
						QString::number( Init_Graphic_Mode.Get_Depth() );
	}
	
	// open SDL window without a frame and window decorations
	if( Current_Emulator_Devices.PSO_No_Frame && No_Frame )
		Args << "-no-frame";
	
	// use Ctrl-Alt-Shift to grab mouse (instead of Ctrl-Alt)
	if( Current_Emulator_Devices.PSO_Alt_Grab && Alt_Grab )
		Args << "-alt-grab";
	
	// disable SDL window close capability
	if( Current_Emulator_Devices.PSO_No_Quit && No_Quit )
		Args << "-no-quit";
	
	// rotate graphical output 90 deg left (only PXA LCD)
	if( Current_Emulator_Devices.PSO_Portrait && Portrait )
		Args << "-portrait";
	
	// VM Name
	if( Current_Emulator_Devices.PSO_Name )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-name" << "\"" + Machine_Name + "\"";
		else
			Args << "-name" << Machine_Name;
	}	
	// Watchdog (qemu-doc)
	if( ! Watchdog_Model.trimmed().isEmpty() )
	{
		Args << "-watchdog" << Watchdog_Model.trimmed();
		const QString act = Watchdog_Action.trimmed().isEmpty()
			? QStringLiteral( "reset" ) : Watchdog_Action.trimmed();
		Args << "-watchdog-action" << act;
	}

	// TPM
	{
		const QString tt = TPM_Type.trimmed().toLower();
		const bool arm_virt_tpm =
			( Computer_Type.contains( QLatin1String( "aarch64" ), Qt::CaseInsensitive ) ||
			  Computer_Type.contains( QLatin1String( "qemu-system-arm" ), Qt::CaseInsensitive ) ) &&
			( Machine_Type.contains( QLatin1String( "virt" ), Qt::CaseInsensitive ) ||
			  effective_machine.contains( QLatin1String( "virt" ), Qt::CaseInsensitive ) );
		const QString tpm_frontend = arm_virt_tpm
			? QStringLiteral( "tpm-tis-device,tpmdev=tpm0" )
			: QStringLiteral( "tpm-tis,tpmdev=tpm0" );
		QString tpm_bin_name = Current_Emulator_Devices.System.QEMU_Name;
		if( tpm_bin_name.isEmpty() )
			tpm_bin_name = Computer_Type;
		const bool tpmdev_ok = AQ_QEMU_Accepts_TPMDev(
			Get_Current_Emulator_Binary_Path( tpm_bin_name ) );
		if( tt == QLatin1String( "emulator" ) )
		{
			bool tpm_chardev = false;
			QString data_host;
			QString data_port;
			QString path = TPM_Path.trimmed();
			if( path.startsWith( QLatin1String( "tcp:" ) ) )
			{
				QString rest = path.mid( 4 );
				const int slash = rest.indexOf( QLatin1Char( '/' ) );
				if( slash > 0 )
				{
					data_port = rest.mid( slash + 1 ).trimmed();
					rest = rest.left( slash );
				}
				const int colon = rest.lastIndexOf( QLatin1Char( ':' ) );
				if( colon > 0 )
				{
					data_host = rest.left( colon );
					Args << "-chardev" << QStringLiteral( "socket,id=chrtpm,host=%1,port=%2" )
						.arg( data_host, rest.mid( colon + 1 ) );
					tpm_chardev = true;
				}
			}
			else if( ! path.isEmpty() )
			{
#ifndef Q_OS_WIN
				Args << "-chardev" << QStringLiteral( "socket,id=chrtpm,path=" ) + path;
				tpm_chardev = true;
#endif
			}
			if( tpm_chardev && tpmdev_ok )
			{
				QString spec = QStringLiteral( "emulator,id=tpm0,chardev=chrtpm" );
#ifdef Q_OS_WIN
				if( data_host.isEmpty() || data_port.isEmpty() )
					tpm_chardev = false;
				else
					spec += QStringLiteral( ",datahost=%1,dataport=%2" ).arg( data_host, data_port );
#endif
				if( tpm_chardev )
				{
					Args << "-tpmdev" << spec;
					Args << "-device" << tpm_frontend;
				}
			}
		}
		else if( tpmdev_ok && tt == QLatin1String( "passthrough" ) && ! TPM_Path.trimmed().isEmpty() )
		{
			Args << "-tpmdev" << QStringLiteral( "passthrough,id=tpm0,path=" ) + TPM_Path.trimmed();
			Args << "-device" << tpm_frontend;
		}
	}

	// SMBIOS (qemu-doc)
	if( ! SMBIOS_File.trimmed().isEmpty() )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			Args << "-smbios" << "file=\"" + SMBIOS_File + "\"";
		else
			Args << "-smbios" << QStringLiteral( "file=" ) + SMBIOS_File;
	}
	if( Use_SMBIOS_Type0_Flag )
	{
		QStringList parts;
		parts << QStringLiteral( "type=0" );
		if( ! SMBIOS_Vendor.trimmed().isEmpty() )
			parts << QStringLiteral( "vendor=" ) + SMBIOS_Vendor.trimmed();
		if( ! SMBIOS_Version.trimmed().isEmpty() )
			parts << QStringLiteral( "version=" ) + SMBIOS_Version.trimmed();
		if( ! SMBIOS_Date.trimmed().isEmpty() )
			parts << QStringLiteral( "date=" ) + SMBIOS_Date.trimmed();
		Args << "-smbios" << parts.join( QLatin1Char( ',' ) );
	}
	if( Use_SMBIOS_Type1_Flag )
	{
		QStringList parts;
		parts << QStringLiteral( "type=1" );
		if( ! SMBIOS_Manufacturer.trimmed().isEmpty() )
			parts << QStringLiteral( "manufacturer=" ) + SMBIOS_Manufacturer.trimmed();
		if( ! SMBIOS_Product.trimmed().isEmpty() )
			parts << QStringLiteral( "product=" ) + SMBIOS_Product.trimmed();
		if( ! SMBIOS_Type1_Version.trimmed().isEmpty() )
			parts << QStringLiteral( "version=" ) + SMBIOS_Type1_Version.trimmed();
		if( ! SMBIOS_Serial.trimmed().isEmpty() )
			parts << QStringLiteral( "serial=" ) + SMBIOS_Serial.trimmed();
		if( ! UUID.trimmed().isEmpty() )
			parts << QStringLiteral( "uuid=" ) + UUID.trimmed();
		Args << "-smbios" << parts.join( QLatin1Char( ',' ) );
	}

	// fw_cfg (one entry per line)
	{
		const QStringList lines = FW_CFG_Lines.split( QLatin1Char( '\n' ), QString::SkipEmptyParts );
		for( const QString &raw : lines )
		{
			const QString line = raw.trimmed();
			if( line.isEmpty() || line.startsWith( QLatin1Char( '#' ) ) ) continue;
			Args << "-fw_cfg" << line;
		}
	}

	// Instruction counter / sandbox
	if( ! ICount.trimmed().isEmpty() )
		Args << "-icount" << ICount.trimmed();
	if( ! Sandbox.trimmed().isEmpty() )
		Args << "-sandbox" << Sandbox.trimmed();

	// BIOS (SeaBIOS alternative / board firmware).
	// NeXT Cube: the VM tab stores the ROM here. A path from the other
	// operating system is not passed through; QEMU would fail to open it.
	{
		QString bios = BIOS_File.trimmed();
		if( is_next_cube && ! AQ_Path_Usable_On_This_Host( bios ) && Use_ROM_File )
			bios = ROM_File.trimmed();
		if( ! bios.isEmpty() )
		{
			if( ! AQ_Path_Usable_On_This_Host( bios ) )
			{
				if( Build_QEMU_Args_for_Tab_Info == false )
				{
					if( is_next_cube )
					{
						AQGraphic_Warning( tr( "NeXT ROM" ),
							tr( "The NeXT ROM saved with this virtual machine is not on this computer:\n%1\n\n"
							    "Set it at the bottom of the VM tab. AQEMU will start without that path." )
							.arg( bios ) );
					}
					else
					{
						AQGraphic_Warning( tr( "BIOS file" ),
							tr( "The BIOS file saved with this virtual machine is not on this computer:\n%1\n\n"
							    "AQEMU will start without -bios." )
							.arg( bios ) );
					}
				}
			}
			else if( Build_QEMU_Args_for_Script_Mode )
				Args << "-bios" << "\"" + bios + "\"";
			else
				Args << "-bios" << bios;
		}
	}

	// SPICE
	// FIXME. VNC and SPICE together?
	const QString disp_backend = Display_Backend.trimmed().toLower();
	if( force_nographic )
	{
		Args << "-nographic";
	}
	else if( embedded_session )
	{
		QString disp_sys = Current_Emulator_Devices.System.QEMU_Name;
		if( disp_sys.isEmpty() )
			disp_sys = Computer_Type;
		const QString disp_bin = Get_Current_Emulator_Binary_Path( disp_sys );
		const bool qemu_has_spice = Display_Server_Available( Use_WSL_Runtime(), disp_bin, true );
		const bool qemu_has_vnc = Display_Server_Available( Use_WSL_Runtime(), disp_bin, false );

		// Headless embed needs SPICE or VNC. This host's x64 QEMU has neither,
		// but it does have SDL, so fall back to a native window instead of aborting.
		if( ! qemu_has_spice && ! qemu_has_vnc )
		{
			const QString native = AQ_QEMU_Pick_Native_Display( disp_bin );
			if( ! native.isEmpty() )
				Args << "-display" << native;
			else
				Args << "-display" << "none";
		}
		else
		{
			Args << "-display" << "none";
		}

		// TCP SPICE on localhost. -display spice-app uses a Unix socket and
		// this Windows spice server refuses it ("Failed to open SPICE sockets").
		if( qemu_has_spice )
		{
			QStringList spiceArgs;
			spiceArgs << QString( "port=%1" ).arg( Embedded_Spice_Port > 0 ? Embedded_Spice_Port : 5930 );
			spiceArgs << "addr=127.0.0.1";
			spiceArgs << "disable-ticketing=on";
			spiceArgs << "image-compression=off";
			spiceArgs << "playback-compression=off";
			spiceArgs << "streaming-video=off";
			if( SPICE_Agent_Mouse == "on" )
				spiceArgs << "agent-mouse=on";
			else if( SPICE_Agent_Mouse == "off" )
				spiceArgs << "agent-mouse=off";
			Args << "-spice" << spiceArgs.join( "," );
		}

		// VNC stays available if the SPICE client cannot connect.
		if( qemu_has_vnc )
		{
			if( Embedded_VNC_Port <= 0 )
			{
				const int first_vnc = Settings.value( "First_VNC_Port", "5910" ).toString().toInt();
				Embedded_VNC_Port = Find_Free_TCP_Port( (quint16)qMax( 5901, first_vnc ) );
			}
			if( Embedded_VNC_Port >= 5901 )
			{
				const int vnc_disp = Embedded_VNC_Port - 5900;
				Args << "-vnc" << QString( "127.0.0.1:%1,non-adaptive=on" ).arg( vnc_disp );
			}
		}
	}
	else if( ! force_headless_embed &&
	         ( native_vga_window ||
	           ( ! disp_backend.isEmpty() &&
	             disp_backend != QLatin1String( "nographic" ) &&
	             ! SPICE.Use_SPICE() && ! VNC ) ) )
	{
		QString disp = disp_backend;
		if( disp.isEmpty() || disp == QLatin1String( "auto" ) || disp == QLatin1String( "default" ) )
		{
			QString system_name = Current_Emulator_Devices.System.QEMU_Name;
			if( system_name.isEmpty() )
				system_name = Computer_Type;
			const QString preferred = Get_Current_Emulator_Binary_Path( system_name );
			const QString found = AQ_Find_QEMU_Binary_With_Native_Display( system_name, preferred );
			disp = AQ_QEMU_Pick_Native_Display( found );
			if( disp.isEmpty() )
				disp = QStringLiteral( "none" );
		}
#ifdef Q_OS_WIN
		if( disp == QLatin1String( "spice-app" ) )
		{
			QString system_name = Current_Emulator_Devices.System.QEMU_Name;
			if( system_name.isEmpty() )
				system_name = Computer_Type;
			const QString preferred = Get_Current_Emulator_Binary_Path( system_name );
			const QStringList backs = AQ_QEMU_List_Display_Backends( preferred );
			if( backs.contains( QLatin1String( "gtk" ) ) )
				disp = QStringLiteral( "gtk" );
			else if( backs.contains( QLatin1String( "sdl" ) ) )
				disp = QStringLiteral( "sdl" );
			else
				disp = QStringLiteral( "none" );
		}
#endif
		if( disp == QLatin1String( "none" ) || disp == QLatin1String( "curses" ) ||
		    disp == QLatin1String( "sdl" ) || disp == QLatin1String( "gtk" ) ||
		    disp == QLatin1String( "egl-headless" ) || disp == QLatin1String( "spice-app" ) )
		{
			if( disp == QLatin1String( "sdl" ) )
				Args << "-display" << "sdl,show-cursor=on,gl=on";
			else
				Args << "-display" << disp;
		}
		else
			Args << "-display" << QStringLiteral( "none" );
	}
	else if( SPICE.Use_SPICE() )
	{
		QString spice_sys = Current_Emulator_Devices.System.QEMU_Name;
		if( spice_sys.isEmpty() )
			spice_sys = Computer_Type;
		const QString spice_bin = Get_Current_Emulator_Binary_Path( spice_sys );
		if( ! Display_Server_Available( Use_WSL_Runtime(), spice_bin, true ) )
		{
			// An interactive VM still needs a console when this QEMU has no SPICE.
			// VNC, if the user enabled it and the binary has it, is added below.
			const bool vnc_console = VNC && AQ_QEMU_Has_VNC( spice_bin );
			if( vnc_console )
				Args << "-display" << QStringLiteral( "none" );
			else
			{
				const QString native = AQ_QEMU_Pick_Native_Display( spice_bin );
				if( ! native.isEmpty() )
					Args << "-display" << native;
				else
					Args << "-display" << QStringLiteral( "none" );
			}
		}
		else
		{
		// QLX devices count and RAM size
		if( Current_Emulator_Devices.PSO_QXL )
			Args << "-qxl" << QString( "%1,ram=%2" ).arg( SPICE.Get_GXL_Devices_Count() ).arg( SPICE.Get_RAM_Size() );
		
		// Basic SPICE options
		QStringList spiceArgs;
		
		spiceArgs << QString( "port=%1" ).arg( SPICE.Get_Port() );
		
		if( SPICE.Use_SPort() )
			spiceArgs << QString( "tls-port=%1" ).arg( SPICE.Get_SPort() );
		
		if( SPICE.Use_Hostname() )
			spiceArgs << QString( "addr=%1" ).arg( SPICE.Get_Hostname() );
		
		// Image, video & audio options
		if( SPICE.Use_Image_Compression() )
		{
			switch( SPICE.Get_Image_Compression() )
			{
				case VM::SPICE_IC_Type_on:
					spiceArgs << "image-compression=on";
					break;
					
				case VM::SPICE_IC_Type_auto_glz:
					spiceArgs << "image-compression=auto_glz";
					break;
					
				case VM::SPICE_IC_Type_auto_lz:
					spiceArgs << "image-compressionc=auto_lz";
					break;
					
				case VM::SPICE_IC_Type_quic:
					spiceArgs << "image-compression=quic";
					break;
					
				case VM::SPICE_IC_Type_glz:
					spiceArgs << "image-compression=glz";
					break;
					
				case VM::SPICE_IC_Type_lz:
					spiceArgs << "image-compression=lz";
					break;
					
				case VM::SPICE_IC_Type_off:
					spiceArgs << "image-compression=off";
					break;
					
				default:
					AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
							 "SPICE image compression type invalid!" );
					break;
			}
		}
		
		// Set video streams detection and (lossy) compression (default=on)
		if( ! SPICE.Use_Video_Stream_Compression() )
			spiceArgs << "streaming-video=off";
		
		// Select renderers. Multiple choice prioritized by order (default=cairo)		
		if( SPICE.Use_Renderer() )
		{
			QString spiceRendersStr = "";
			for( int ix = 0; ix < SPICE.Get_Renderer_List().count(); ++ix )
			{
				switch( SPICE.Get_Renderer_List()[ix] )
				{
					case VM::SPICE_Renderer_oglpbuf:
						spiceRendersStr += "oglpbuf";
						break;
						
					case VM::SPICE_Renderer_oglpixmap:
						spiceRendersStr += "oglpixmap";
						break;
						
					case VM::SPICE_Renderer_cairo:
						spiceRendersStr += "cairo";
						break;
						
					default:
						AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
								 "SPICE render type invalid!" );
						break;
				}
				
				if( ! spiceRendersStr.isEmpty() &&
					ix != SPICE.Get_Renderer_List().count() -1 )
				{
					spiceRendersStr += "+";
				}
			}
			
			if( spiceRendersStr.isEmpty() )
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 "SPICE render type order list is empty!" );
			}
			else
			{
				spiceArgs << "renderer=" + spiceRendersStr;
			}
		}
		
		// Set playback compression, using the CELT algorithm (default=on)
		if( ! SPICE.Use_Playback_Compression() )
			spiceArgs << "playback-compression=off";
		
		// Security options
		if( SPICE.Use_Password() )
		{
			spiceArgs << "password=" + SPICE.Get_Password();
		}
		else
		{
			spiceArgs << "disable-ticketing=on";
		}

		if( SPICE_Agent_Mouse == "on" )
			spiceArgs << "agent-mouse=on";
		else if( SPICE_Agent_Mouse == "off" )
			spiceArgs << "agent-mouse=off";
		
		// Add to args
		Args << "-spice" << spiceArgs.join( "," );
		}
	}
	
	// VNC (non-embedded paths; embedded already added VNC above)
	if( ! embedded_session && VNC )
	{
		QString vnc_sys = Current_Emulator_Devices.System.QEMU_Name;
		if( vnc_sys.isEmpty() )
			vnc_sys = Computer_Type;
		if( ! Display_Server_Available( Use_WSL_Runtime(), Get_Current_Emulator_Binary_Path( vnc_sys ), false ) )
		{
			AQWarning( "QStringList Virtual_Machine::Build_QEMU_Args()",
			           "QEMU binary has no -vnc; omitting VNC display" );
		}
		else
		{
		Args << "-vnc";
		
		QString vnc_args = "";
		
		if( VNC_Socket_Mode )
			vnc_args += "unix:" + VNC_Unix_Socket_Path;
		else
			vnc_args += ":" + QString::number( VNC_Display_Number );
		
		if( VNC_Password )
			vnc_args += ",password";
		
		if( VNC_TLS )
		{
			vnc_args += ",tls";
			
			if( VNC_x509 )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					vnc_args += QString( ",x509=\"%1\"" ).arg( VNC_x509_Folder_Path );
				else
					vnc_args += ",x509=" + VNC_x509_Folder_Path;
			}
			
			if( VNC_x509verify )
			{
				if( Build_QEMU_Args_for_Script_Mode )
					vnc_args += QString( ",x509verify=\"%1\"" ).arg( VNC_x509verify_Folder_Path );
				else
					vnc_args += ",x509verify=" + VNC_x509verify_Folder_Path;
			}
		}
		
		Args << vnc_args;
		}
	}
	else if( ! embedded_session )
	{
		#ifdef VNC_DISPLAY
		if( Settings.value("Use_VNC_Display", "no").toString() == "yes" )
		{
			if( Embedded_Display_Port >= 0 )
			{
				int port = (Settings.value( "First_VNC_Port", "5910" ).toString().toInt() - 5900) + Embedded_Display_Port;
				
				if( port >= 1 && port < 59636 )
					Args << "-vnc" << ":" + QString::number( port );
				else
					AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
							 "Port for Embedded Display > 1 or < 59636" );
			}
			else
			{
				AQError( "QStringList Virtual_Machine::Build_QEMU_Args()",
						 "Embedded_Display_Port < 0" );
			}
		}
		#endif
	}
	
	const bool guest_channels =
		! Build_QEMU_Args_for_Tab_Info &&
		! AQ_Is_Apple_SoC_VM( this ) &&
		AQ_Machine_Supports_Guest_Channels( Machine_Type )
#ifdef Q_OS_WIN
		// This qemu-system-reims3d.exe blocks inside ConnectNamedPipe before
		// it opens -vnc and -serial. AQEMU connects those pipes only after the
		// display is up, so the VM never finishes starting. Skip them here.
		&& ! ( ! Use_WSL_Runtime() &&
		       Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
#endif
		;
	if( guest_channels )
	{
		const QString dir = QDir( AQEMU_User_Data_Dir() ).filePath( QStringLiteral( "channels" ) );
		QDir().mkpath( dir );
		QFile::setPermissions( dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner );
		QString tag = UID;
		for( int i = 0; i < tag.size(); ++i )
		{
			const QChar c = tag.at( i );
			if( ! c.isLetterOrNumber() )
				tag[ i ] = QLatin1Char( '_' );
		}
		if( tag.isEmpty() )
			tag = QStringLiteral( "vm" );
#ifdef Q_OS_WIN
		Guest_Agent_Socket = QStringLiteral( "\\\\.\\pipe\\aqemu-ga-%1" ).arg( tag );
		Guest_Files_Socket = QStringLiteral( "\\\\.\\pipe\\aqemu-files-%1" ).arg( tag );
		Q_UNUSED( dir );
#else
		Guest_Agent_Socket = QDir( dir ).filePath( QStringLiteral( "ga-%1.sock" ).arg( tag ) );
		Guest_Files_Socket = QDir( dir ).filePath( QStringLiteral( "files-%1.sock" ).arg( tag ) );
		if( State != VM::VMS_Running && State != VM::VMS_Pause )
		{
			QFile::remove( Guest_Agent_Socket );
			QFile::remove( Guest_Files_Socket );
		}
#endif
		AQ_Append_Guest_Channels( Args, Guest_Agent_Socket, Guest_Files_Socket );
	}

	AQ_Lab_Append_Args( Args, this );

	// Additional Args...
	if( Only_User_Args )
	{
		Args.clear();
		
		if( Additional_Args.isEmpty() && Build_QEMU_Args_for_Tab_Info == false )
			AQGraphic_Warning( tr("Error!"), tr("Additional Arguments is Empty! Cannot Use User Arguments!") );
	}
	
	if( ! Additional_Args.isEmpty() )
	{
		QString tmp_str = Additional_Args;
		tmp_str.replace( "\n", " " );
		// Respect "..." / '...' so values with spaces (e.g. -prom-env "boot-command=boot disk:")
		// are not split into bogus args like "disk:" (QEMU: Unknown protocol 'disk').
		QStringList ad_args;
		QString cur;
		QChar quote;
		bool in_quote = false;
		for( int i = 0; i < tmp_str.size(); ++i )
		{
			const QChar c = tmp_str.at( i );
			if( in_quote )
			{
				if( c == quote )
					in_quote = false;
				else
					cur += c;
			}
			else if( c == QLatin1Char( '"' ) || c == QLatin1Char( '\'' ) )
			{
				in_quote = true;
				quote = c;
			}
			else if( c.isSpace() )
			{
				if( ! cur.isEmpty() )
				{
					ad_args << cur;
					cur.clear();
				}
			}
			else
				cur += c;
		}
		if( ! cur.isEmpty() )
			ad_args << cur;

		if( AQ_Is_Apple_SoC_VM( this ) )
			ad_args = AQ_Filter_Apple_SoC_Additional_Args( ad_args );

		// Drop #-comment lines / tokens. Notes mistakenly pasted into Additional Args
		// (e.g. "# After Ubuntu") become positional disk paths and clash with -hda.
		{
			QStringList cleaned;
			cleaned.reserve( ad_args.size() );
			bool skip_rest_of_comment = false;
			for( int ix = 0; ix < ad_args.count(); ++ix )
			{
				const QString &tok = ad_args[ ix ];
				if( skip_rest_of_comment )
					continue;
				if( tok.startsWith( QLatin1Char( '#' ) ) )
				{
					skip_rest_of_comment = true; // rest of original line already flattened to spaces
					continue;
				}
				cleaned << tok;
			}
			ad_args = cleaned;
		}

		for( int ix = 0; ix < ad_args.count(); ix++ )
			Args << ad_args[ ix ];
	}

	// Apple SoC restore ramdisk: dedicated field (not Additional Args  UI often overwrites that).
	if( AQ_Is_Apple_SoC_VM( this ) )
	{
		const QString initrd = Get_Apple_Initrd_Path().trimmed();
		if( ! initrd.isEmpty() && QFileInfo( initrd ).isFile() )
		{
			bool have = false;
			for( int i = 0; i < Args.size(); ++i )
			{
				if( Args.at( i ) == QLatin1String( "-initrd" ) )
				{
					have = true;
					break;
				}
			}
			if( ! have )
			{
				Args << QStringLiteral( "-initrd" )
				     << ( Build_QEMU_Args_for_Script_Mode
					      ? QStringLiteral( "\"%1\"" ).arg( AQ_Normalize_File_Path( initrd ) )
					      : AQ_Normalize_File_Path( initrd ) );
			}
		}
	}
	
	// Set All Special Modes Off
	Build_QEMU_Args_for_Script_Mode = false;
	Build_QEMU_Args_for_Tab_Info = false;
	
	return Args;
}

QStringList Virtual_Machine::Build_QEMU_Args_For_Tab_Info()
{
    Build_QEMU_Args_for_Script_Mode = true;
	Build_QEMU_Args_for_Tab_Info = true;
	return Build_QEMU_Args();
}

QStringList Virtual_Machine::Build_QEMU_Args_For_Script()
{
	Build_QEMU_Args_for_Script_Mode = true;
	return Build_QEMU_Args();
}

//      Build_Native_Device_Args now has an additional variable - an index.
//      This variable is (together with a short string) concatenated to the
//      device-id of the storage device image. The resulting name (aqcd<N> or
//      aqhd<N>) is used for concatenating the device-definition arguments
//      with the drive-image arguments, e.g.
//         -device scsi-hd,driv=aqhd3
//      with
//         -drive file=/path/to/image,if=none,id=aqhd3
// ...
QStringList Virtual_Machine::Build_Native_Device_Args( VM_Native_Storage_Device device, bool Build_QEMU_Args_for_Script_Mode, int boot_override )
{
	QStringList opt;

	// Clamp illegal buses for this arch/machine (e.g. if=sd on generic virt).
	if( device.Use_Interface() )
	{
		const bool optical = device.Use_Media() && device.Get_Media() == VM::DM_CD_ROM;
		device.Set_Interface( System_Info::Sanitize_Disk_Bus(
			Computer_Type, Machine_Type, device.Get_Interface(), optical ) );
	}

	QString vsname = (device.Get_Media() == VM::DM_CD_ROM ? "aqcd" : "aqhd")
               + QString::number (native_device_count++);
	const QString serial_token = device.Get_Disk_Serial().trimmed().isEmpty()
		? (QStringLiteral( "aqemu-" ) + vsname)
		: device.Get_Disk_Serial().trimmed();

	// File
	if( device.Use_File_Path() )
	{
		if( Build_QEMU_Args_for_Script_Mode )
			opt << "file=\"" + device.Get_File_Path() + "\"";
		else
			opt << "file=" + device.Get_File_Path();
	}
	
	// Interface
	if( device.Use_Interface() )
	{
		switch( device.Get_Interface() )
		{
			case VM::DI_IDE:
				opt << "if=ide";
				break;
			
			case VM::DI_SCSI:
				opt << "if=scsi";
				break;
				
			case VM::DI_SD:
				opt << "if=sd";
				break;
				
			case VM::DI_MTD:
				opt << "if=mtd";
				break;
				
			case VM::DI_Floppy:
				opt << "if=floppy";
				break;
				
			case VM::DI_PFlash:
				opt << "if=pflash";
				break;
				
			case VM::DI_Virtio:
				// aarch64 / arm / riscv, custom sector size, or TrueNAS/FreeNAS: use virtio-blk-pci
				if( Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
					Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
					Computer_Type.contains( "riscv", Qt::CaseInsensitive ) ||
					device.Use_Block_Size() ||
					Machine_Name.contains( "TrueNAS", Qt::CaseInsensitive ) ||
					Machine_Name.contains( "FreeNAS", Qt::CaseInsensitive ) )
					opt << "if=none,id=" + vsname;
				else
					opt << "if=virtio";
				break;

			case VM::DI_Virtio_SCSI:
				opt << "if=none,id=" + vsname;
				break;

			case VM::DI_NVMe:
				// SteamOS installer expects /dev/nvme0n1 - needs -device nvme + serial
				opt << "if=none,id=" + vsname;
				break;

			case VM::DI_AHCI:
				opt << "if=none,id=" + vsname;
				break;
				
			default:
                AQError( "QStringList Virtual_Machine::Build_Native_Device_Args( VM_Native_Storage_Device device, bool Build_QEMU_Args_for_Script_Mode )",
						 "Storage Device Interface Default Section!" );
				break;
		}
	}
	
	// Bus, Unit
	if( device.Use_Bus_Unit() )
	{
		opt << "bus=" + QString::number( device.Get_Bus() );
		opt << "unit=" + QString::number( device.Get_Unit() );
	}
	
	// Index
	if( device.Use_Index() )
		opt << "index=" + QString::number( device.Get_Index() );
	
	// Media
	if( device.Use_Media() )
	{
		switch( device.Get_Media() )
		{
			case VM::DM_Disk:
				opt << "media=disk";
				break;
				
			case VM::DM_CD_ROM:
				opt << "media=cdrom";
				break;
				
			default:
                AQError( "QStringList Virtual_Machine::Build_Native_Device_Args( VM_Native_Storage_Device device, bool Build_QEMU_Args_for_Script_Mode )",
						 "Storage Device Media Default Section!" );
				break;
		}
	}

	if( device.Get_Read_Only() )
		opt << "readonly=on";

	if( device.Get_Interface() == VM::DI_SCSI && ! device.Get_Disk_Serial().trimmed().isEmpty() )
		opt << QStringLiteral( "serial=" ) + device.Get_Disk_Serial().trimmed();

	// hdachs
	if( device.Use_hdachs() )
	{
		opt << "cyls=" + QString::number( device.Get_Cyls() );
		opt << "heads=" + QString::number( device.Get_Heads() );
		opt << "secs=" + QString::number( device.Get_Secs() );
		opt << "trans=" + QString::number( device.Get_Trans() );
	}
	
	// Snapshot
	if( device.Use_Snapshot() )
	{
		if( device.Get_Snapshot() ) opt << "snapshot=on";
		else opt << "snapshot=off";
	}
	
	// Network block protocols (qemu-doc: iscsi://, rbd:, nbd:, gluster://, ssh://)
	{
		const QString fp = device.Get_File_Path();
		const bool net_proto =
			fp.startsWith( QLatin1String( "iscsi://" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "rbd:" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "nbd:" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "nbd+" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "gluster" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "ssh://" ), Qt::CaseInsensitive );
		const bool physical_disk = AQ_Is_Physical_Disk_Path( fp );
		if( net_proto || physical_disk )
		{
			bool has_fmt = false;
			for( int oi = 0; oi < opt.count(); ++oi )
			{
				if( opt[oi].startsWith( QLatin1String( "format=" ) ) )
				{
					has_fmt = true;
					break;
				}
			}
			if( ! has_fmt )
				opt << "format=raw";
		}
	}

	// Cache ? on Windows, cache=none with qcow2 fails ("Image is not in qcow2 format")
	if( device.Use_Cache() )
	{
		QString cache = device.Get_Cache();
		#ifdef Q_OS_WIN32
		if( cache == "none" || cache == "directsync" || cache == "unsafe" )
			cache = "writeback";
		#endif
		opt << "cache=" + cache;
	}
	
	// AIO
	if( device.Use_AIO() )
		opt << "aio=" + device.Get_AIO();
	
	// Boot
	if( device.Use_Boot() )
	{
		if( device.Get_Boot() ) opt << "boot=on";
		else opt << "boot=off";
	}
	

	// Discard (disks only; optical drives do not support discard/trim)
	if( device.Use_Discard() && ( ! device.Use_Media() || device.Get_Media() != VM::DM_CD_ROM ) )
	{
	        if( device.Get_Discard() ) opt << "discard=unmap";
	        else opt << "discard=ignore";
	}

	// Block Size (disks only; never optical/CD-ROM)
	QString block_size_dev_opts = "";
	if( device.Use_Block_Size() && ( ! device.Use_Media() || device.Get_Media() == VM::DM_Disk ) )
	{
		int log_sz = device.Get_Logical_Block_Size() > 0 ? device.Get_Logical_Block_Size() : 512;
		int phys_sz = device.Get_Physical_Block_Size() > 0 ? device.Get_Physical_Block_Size() : 512;
		// IDE / AHCI (ide-hd) only supports 512-byte logical sectors (512e is supported)
		if( ( device.Get_Interface() == VM::DI_IDE || device.Get_Interface() == VM::DI_AHCI ) && log_sz > 512 )
		{
			AQWarning( "Virtual_Machine::Build_Native_Device_Args",
			           "IDE/AHCI controller does not support 4096-byte logical sectors. Clamping logical to 512 (512e mode). Use VirtIO, SCSI, or NVMe for native 4Kn." );
			log_sz = 512;
			if( phys_sz < 4096 ) phys_sz = 4096;
		}
		block_size_dev_opts = QStringLiteral( ",logical_block_size=%1,physical_block_size=%2" ).arg( log_sz ).arg( phys_sz );
		// Note: logical_block_size and physical_block_size are frontend device properties (-device),
		// NOT backend drive properties (-drive). Adding them to opt breaks QEMU drive parsing.
	}

	// Check if drive options have a valid target (file, interface, media, or driver)
	bool has_valid_target = false;
	for( const QString &o : opt )
	{
		if( o.startsWith( "file=" ) || o.startsWith( "if=" ) || o.startsWith( "media=" ) || o.startsWith( "driver=" ) )
		{
			has_valid_target = true;
			break;
		}
	}
	if( ! has_valid_target )
	{
		AQWarning( "Virtual_Machine::Build_Native_Device_Args",
				   "Native device has no file, interface, or media specified; skipping invalid -drive" );
		return QStringList();
	}

	// Create complete drive string
	QString driveStr = "";
	for( int ox = 0; ox < opt.count(); ++ox )
	{
		driveStr += opt[ox] + ((ox < opt.count() -1) ? "," : "");
	}
	
	// return
	QStringList args;
	const bool virt_arch_blk =
		Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "riscv", Qt::CaseInsensitive );

	if (device.Get_Interface() == VM::DI_Virtio_SCSI) {
	    QString devtype =
		(device.Get_Media() == VM::DM_CD_ROM ? "scsi-cd" : "scsi-hd");
	    const int boot_idx = boot_override >= 0 ? boot_override : Bootindex_For( *this,
		device.Get_Media() == VM::DM_CD_ROM ? VM::Boot_From_CDROM : VM::Boot_From_HDD );
	    const QString ssd_opt = ( device.Get_SSD() && devtype == QLatin1String( "scsi-hd" ) )
		? QStringLiteral( ",rotation_rate=1" ) : QString();
	    args << "-device" << With_Bootindex(
		devtype + ",bus=aq-vscsi.0,drive=" + vsname + (devtype == "scsi-hd" ? (block_size_dev_opts + QStringLiteral( ",serial=" ) + serial_token + ssd_opt) : QString()), boot_idx );
	}
	else if( device.Get_Interface() == VM::DI_NVMe &&
			 ( ! device.Use_Media() || device.Get_Media() == VM::DM_Disk ) )
	{
		const int boot_idx = Bootindex_For( *this, VM::Boot_From_HDD );
		// serial= is required by some guests (SteamOS recovery looks for NVMe; TrueNAS ZFS pools require unique disk serials)
		args << "-device" << With_Bootindex(
			"nvme,drive=" + vsname + ",serial=" + serial_token + block_size_dev_opts, boot_idx );
	}
	else if( device.Get_Interface() == VM::DI_AHCI )
	{
		if( ! ahci_controller_added )
		{
			args << "-device" << QStringLiteral( "ich9-ahci,id=aqemu_ahci" );
			ahci_controller_added = true;
		}
		const int unit = ahci_unit_count++;
		const QString devtype =
			( device.Get_Media() == VM::DM_CD_ROM ) ? QStringLiteral( "ide-cd" )
								: QStringLiteral( "ide-hd" );
		const int boot_idx = Bootindex_For( *this,
			device.Get_Media() == VM::DM_CD_ROM ? VM::Boot_From_CDROM : VM::Boot_From_HDD );
		const QString ssd_opt = ( device.Get_SSD() && devtype == QLatin1String( "ide-hd" ) )
			? QStringLiteral( ",rotation_rate=1" ) : QString();
		args << "-device" << With_Bootindex(
			QStringLiteral( "%1,bus=aqemu_ahci.%2,drive=%3" )
				.arg( devtype ).arg( unit ).arg( vsname ) + (devtype == "ide-hd" ? (block_size_dev_opts + QStringLiteral( ",serial=" ) + serial_token + ssd_opt) : QString()),
			boot_idx );
	}
	else if( device.Get_Interface() == VM::DI_Virtio && (virt_arch_blk || device.Use_Block_Size() || Machine_Name.contains( "TrueNAS", Qt::CaseInsensitive ) || Machine_Name.contains( "FreeNAS", Qt::CaseInsensitive )) &&
			 ( ! device.Use_Media() || device.Get_Media() == VM::DM_Disk ) )
	{
		const int boot_idx = Bootindex_For( *this, VM::Boot_From_HDD );
		QString vblk = QStringLiteral( "virtio-blk-pci,drive=" ) + vsname + block_size_dev_opts + QStringLiteral( ",serial=" ) + serial_token;
		if( Use_IOThread_Flag )
			vblk += QStringLiteral( ",iothread=aq-iothread0" );
		args << "-device" << With_Bootindex( vblk, boot_idx );
	}
	if( Use_Blockdev_Flag && device.Use_File_Path() &&
	    ( device.Get_Interface() == VM::DI_Virtio ||
	      device.Get_Interface() == VM::DI_NVMe ||
	      device.Get_Interface() == VM::DI_Virtio_SCSI ) )
	{
		const QString fp = device.Get_File_Path();
		const bool net_proto =
			fp.startsWith( QLatin1String( "iscsi://" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "rbd:" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "nbd:" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "nbd+" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "gluster" ), Qt::CaseInsensitive ) ||
			fp.startsWith( QLatin1String( "ssh://" ), Qt::CaseInsensitive );
		if( ! net_proto )
		{
			// Modern -blockdev graph (qemu-doc): file node + format node
			const QString node = QStringLiteral( "aqbd-" ) + vsname;
			const QString file_node = node + QStringLiteral( "-file" );
			QString file_bd = QStringLiteral( "driver=file,node-name=" ) + file_node +
			                  QStringLiteral( ",filename=" ) + fp;
			if( device.Get_Read_Only() )
				file_bd += QStringLiteral( ",read-only=on" );
			QString fmt = QStringLiteral( "raw" );
			if( fp.endsWith( QLatin1String( ".qcow2" ), Qt::CaseInsensitive ) )
				fmt = QStringLiteral( "qcow2" );
			QString fmt_bd = QStringLiteral( "driver=" ) + fmt + QStringLiteral( ",node-name=" ) +
			                 node + QStringLiteral( ",file=" ) + file_node;
			QStringList bd_args;
			bd_args << "-blockdev" << file_bd;
			bd_args << "-blockdev" << fmt_bd;
			if( args.isEmpty() )
			{
				if( device.Get_Interface() == VM::DI_NVMe )
					args << "-device" << QStringLiteral( "nvme,drive=%1,serial=%2" ).arg( node ).arg( serial_token ) + block_size_dev_opts;
				else
				{
					QString vblk = QStringLiteral( "virtio-blk-pci,drive=" ) + node + block_size_dev_opts + QStringLiteral( ",serial=" ) + serial_token;
					if( Use_IOThread_Flag )
						vblk += QStringLiteral( ",iothread=aq-iothread0" );
					args << "-device" << vblk;
				}
			}
			else
			{
				for( int ai = 0; ai < args.count(); ++ai )
				{
					if( args[ai].contains( QStringLiteral( "drive=" ) + vsname ) )
						args[ai].replace( QStringLiteral( "drive=" ) + vsname,
						                  QStringLiteral( "drive=" ) + node );
				}
			}
			bd_args << args;
			return bd_args;
		}
	}
	const bool classic_ide =
		device.Use_Interface() && device.Get_Interface() == VM::DI_IDE;
	if( classic_ide )
	{
		const bool optical = device.Use_Media() && device.Get_Media() == VM::DM_CD_ROM;
		const int boot_idx = boot_override >= 0 ? boot_override : Bootindex_For(
			*this, optical ? VM::Boot_From_CDROM : VM::Boot_From_HDD );
		if( boot_idx > 0 )
		{
			// if=none backends reject placement keys. Keep the classic IDE slot
			// on the frontend device instead of leaving index/bus/unit on the drive.
			const QStringList parts = driveStr.split( QLatin1Char( ',' ) );
			QStringList kept;
			kept << QStringLiteral( "if=none" );
			int ide_index = -1;
			int bus_num = -1;
			int unit_num = -1;
			QString drive_id = vsname;
			bool have_id = false;
			for( int pi = 0; pi < parts.count(); ++pi )
			{
				const QString part = parts.at( pi );
				if( part.startsWith( QLatin1String( "if=" ) ) )
					continue;
				if( part.startsWith( QLatin1String( "index=" ) ) )
				{
					ide_index = part.mid( 6 ).toInt();
					continue;
				}
				if( part.startsWith( QLatin1String( "bus=" ) ) )
				{
					bus_num = part.mid( 4 ).toInt();
					continue;
				}
				if( part.startsWith( QLatin1String( "unit=" ) ) )
				{
					unit_num = part.mid( 5 ).toInt();
					continue;
				}
				if( part.startsWith( QLatin1String( "id=" ) ) )
				{
					drive_id = part.mid( 3 );
					have_id = true;
				}
				kept << part;
			}
			if( ! have_id )
				kept << QStringLiteral( "id=" ) + drive_id;
			const bool ahci_ports = Machine_Uses_AHCI_IDE_Index( Machine_Type );
			if( ide_index < 0 && bus_num >= 0 && unit_num >= 0 )
				ide_index = ahci_ports ? bus_num : ( bus_num * 2 + unit_num );
			if( ide_index < 0 )
				ide_index = optical ? 2 : 0;
			const QString none_drive = kept.join( QLatin1Char( ',' ) );
			const QString dev = Classic_IDE_Device(
				optical ? QStringLiteral( "ide-cd" ) : QStringLiteral( "ide-hd" ),
				drive_id, ide_index, ahci_ports );
			args << "-drive" << none_drive;
			args << "-device" << With_Bootindex( dev, boot_idx );
			return args;
		}
	}

	args << "-drive" << driveStr;
	return args;
}

QStringList Virtual_Machine::Build_Shared_Folder_Args( VM_Shared_Folder folder, int id, bool Build_QEMU_Args_for_Script_Mode )
{
#ifdef Q_OS_WIN
	Q_UNUSED( folder );
	Q_UNUSED( id );
	Q_UNUSED( Build_QEMU_Args_for_Script_Mode );
	// QEMU on Windows has no virtfs local driver. Copy files from the session toolbar.
	return QStringList();
#endif
	QStringList opt;
	
    QString path = folder.Get_Folder();

    //    -virtfs fsdriver,id=[id],path=[path to share],security_model=[mapped|passthrough|none][,writeout=writeout][,readonly]
    // [,socket=socket|sock_fd=sock_fd],mount_tag=[mount tag]

    opt << "-virtfs";
 
    QStringList virtfs;

    QString driver = "local";    

    virtfs << driver+",id="+QString("shared_folder_dev_")+QString::number(id);

    virtfs << "path="+path;

    QString model = folder.Get_Security_Model().trimmed();
    if( model.isEmpty() )
        model = QStringLiteral( "none" );
    virtfs << "security_model=" + model;

    QString tag = folder.Get_Mount_Tag().trimmed();
    if( tag.isEmpty() )
        tag = QStringLiteral( "shared" ) + QString::number( id );
    virtfs << "mount_tag=" + tag;
    if( folder.Get_Read_Only() )
        virtfs << QStringLiteral( "readonly=on" );

#ifdef Q_OS_WIN
    const bool virtiofs = false;
#else
    const bool virtiofs = ( folder.Get_Share_Kind() == QLatin1String( "virtiofs" ) )
        && ! QStandardPaths::findExecutable( QStringLiteral( "virtiofsd" ) ).isEmpty();
#endif
    if( ! virtiofs )
    {
        opt << virtfs.join(",");
        return opt;
    }

    const QString sock = QDir( AQEMU_User_Data_Dir() ).filePath(
        QStringLiteral( "virtiofs-" ) + QString::number( id ) + QStringLiteral( ".sock" ) );
    QStringList args;
	if( id == 0 && ! Use_NUMA() )
	{
		const int mem = Get_Memory_Size() > 0 ? Get_Memory_Size() : 128;
		args << QStringLiteral( "-object" )
		     << ( QStringLiteral( "memory-backend-memfd,id=virtiofsmem,share=on,size=" ) + QString::number( mem ) + QLatin1Char( 'M' ) );
		args << QStringLiteral( "-numa" ) << QStringLiteral( "node,memdev=virtiofsmem" );
	}
    args << QStringLiteral( "-chardev" )
         << ( QStringLiteral( "socket,id=virtiofs" ) + QString::number( id ) + QStringLiteral( ",path=" ) + sock );
    args << QStringLiteral( "-device" )
         << ( QStringLiteral( "vhost-user-fs-pci,chardev=virtiofs" ) + QString::number( id )
              + QStringLiteral( ",tag=" ) + tag );
    return args;
}

struct Lab_Start_Companions
{
	Virtual_Machine *vm;
	bool keep;
	explicit Lab_Start_Companions( Virtual_Machine *machine ) : vm( machine ), keep( false ) {}
	~Lab_Start_Companions()
	{
		if( ! keep )
			AQ_Lab_Stop_Companions( vm );
	}
};

bool Virtual_Machine::Start_impl()
{
	if( ! AQ_Lab_Prepare_Start( this ) )
	{
		AQ_Lab_Stop_Companions( this );
		Start_Cancelled_By_User = true;
		return false;
	}
	if( ! AQ_Run_Start_Validation( this ) )
	{
		AQ_Lab_Stop_Companions( this );
		Start_Cancelled_By_User = true;
		return false;
	}
	Lab_Start_Companions lab_companions( this );
	WSL_Runtime = Launch_Via_WSL;
	WSL_Runtime_Active = true;
#ifdef Q_OS_WIN32
	bool wsl_fallback_attempted = false;
	bool wsl_launch_requested = false;
	bool wsl_launch_is_fallback = false;
#endif

#ifdef Q_OS_WIN
	// Intelligent WHPX preflight: based on the host AQEMU is running on
	// (x86_64 vs aarch64), not on wishful guest settings alone.
	// Build_QEMU_Args already emits TCG when whpx is unavailable; warn once
	// so the user knows why acceleration did not engage. Do not rewrite saved accel.
	if( ! Force_TCG && ! WSL_Runtime && Machine_Accelerator == VM::KVM &&
	    ! AQ_Is_Apple_SoC_VM( this ) )
	{
		const QString qemu_bin = Get_Current_Emulator_Binary_Path( Computer_Type );
		const AQ_Accel_Flags avail =
			AQ_Accelerator_Availability( Computer_Type, qemu_bin, false );
		if( ! avail.whpx )
		{
			static QStringList warned_keys;
			const QString key = Computer_Type + QLatin1Char( '|' ) + AQ_Get_Host_CPU_Architecture();
			if( ! warned_keys.contains( key ) )
			{
				warned_keys.append( key );
				AQGraphic_Warning( tr( "Hardware acceleration" ),
					AQ_WHPX_Unavailable_Message( Computer_Type ) );
			}
		}
	}
#endif

	QEMU_Stderr_History.clear();
	QEMU_Stdout_History.clear();
	User_Requested_Power_Off = false;
	if( AQ_Is_Apple_SoC_VM( this ) )
		Begin_Apple_SoC_QEMU_Log();

	// Drop ports from a previous run so we allocate fresh free ones
	QMP_Port = 0;
	Serial_Console_Port = 0;
	Guest_Agent_Socket.clear();
	Guest_Files_Socket.clear();
	QMP_Connect_Attempts = 0;
	Guest_Pipe_Unblock_Attempts = 0;
	Embedded_Spice_Port = 0;
	Embedded_VNC_Port = 0;

	// Intel macOS start gate: require user-supplied OpenCore + OSK (never invent OSK)
	if( Intel_MacOS_Profile )
	{
		if( AQ_Normalize_File_Path( OpenCore_Boot_Path ).isEmpty() ||
		    ! QFileInfo( AQ_Normalize_File_Path( OpenCore_Boot_Path ) ).exists() )
		{
			AQGraphic_Warning( tr( "Intel macOS" ),
				tr( "OpenCore path is missing or does not exist:\n%1\n\n"
				    "Set it in Advanced Options (Intel macOS), or recreate the VM with a valid ISO/disk." )
					.arg( OpenCore_Boot_Path.isEmpty() ? tr( "(empty)" )
					                                   : AQ_Normalize_File_Path( OpenCore_Boot_Path ) ) );
			return false;
		}
		if( Apple_SMC_OSK.trimmed().isEmpty() )
		{
			AQGraphic_Warning( tr( "Intel macOS" ),
				tr( "Apple SMC OSK is empty.\n"
				    "Paste your own OSK string into the VM settings. AQEMU does not provide one." ) );
			return false;
		}
		if( ! AQ_Is_Plausible_Apple_SMC_OSK( Apple_SMC_OSK ) )
		{
			AQGraphic_Warning( tr( "Intel macOS" ),
				tr( "Apple SMC OSK looks invalid (it resembles network/Proxmox config, not an OSK).\n\n"
				    "Current value starts with:\n%1\n\n"
				    "Clear the OSK field on the VM page and paste only the Apple SMC OSK string." )
					.arg( Apple_SMC_OSK.left( 80 ) ) );
			return false;
		}
		Use_Apple_SMC_Flag = true;

		if( GPU_Passthrough )
		{
			const bool via_wsl = WSL_Runtime;
#ifdef Q_OS_WIN32
			const bool host_ok = false;
#else
			const bool host_ok = System_Info::Host_Supports_PCI_Passthrough();
#endif
			if( via_wsl || ! host_ok )
			{
				AQGraphic_Warning( tr( "AMD GPU passthrough" ),
					tr( "GPU passthrough (Metal) needs QEMU on bare-metal Linux with VFIO.\n\n"
					    "WSLg can accelerate Linux apps, but cannot PCIe-assign a dGPU into the "
					    "macOS guest. Disable GPU passthrough or run AQEMU on native Linux with "
					    "an AMD GPU bound to vfio-pci." ) );
				return false;
			}
			if( GPU_PCI_Address.trimmed().isEmpty() )
			{
				AQGraphic_Warning( tr( "AMD GPU passthrough" ),
					tr( "GPU passthrough is enabled but no PCI address is set.\n"
					    "Select an AMD GPU in the Intel macOS settings." ) );
				return false;
			}
		}
	}

	Firmware_Setup_Need_Esc_Fallback = false;
	Firmware_Setup_Esc_Remaining = 0;
	const bool want_fw_setup = Wants_Boot_To_Firmware_Setup();

	if( UEFI && ! AQ_Is_Apple_SoC_VM( this ) )
	{
		QString qemu_bin = Get_Current_Emulator_Binary_Path( Computer_Type );
		QString arch;
		if( Computer_Type.contains( QLatin1String( "aarch64" ), Qt::CaseInsensitive ) )
			arch = QStringLiteral( "aarch64" );
		else if( Computer_Type.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) )
			arch = QStringLiteral( "x86_64" );
		const bool want_secure =
			AQ_Lab_Get( this, QStringLiteral( "secure_boot" ) ) == QLatin1String( "on" );
		if( UEFI_CODE_File.isEmpty() || ! QFile::exists( UEFI_CODE_File ) )
		{
			const QString found = want_secure
				? Find_UEFI_Secure_CODE( qemu_bin, arch )
				: Find_UEFI_Firmware_CODE( qemu_bin, arch );
			if( found.isEmpty() && want_secure )
			{
				AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "UEFI firmware" ),
					tr( "Secure Boot firmware was not found for this guest. Install an AAVMF/OVMF secboot CODE image, or turn Secure Boot off." ),
					false );
				Start_Snapshot_Tag = "";
				return false;
			}
			if( ! found.isEmpty() )
				UEFI_CODE_File = found;
		}
		if( ! UEFI_VARS_File.isEmpty() && ! QFile::exists( UEFI_VARS_File ) )
		{
			const QString tmpl = AQ_UEFI_VARS_Template_For_Code( UEFI_CODE_File, qemu_bin, arch );
			if( ! tmpl.isEmpty() )
			{
				QDir().mkpath( QFileInfo( UEFI_VARS_File ).absolutePath() );
				QFile::copy( tmpl, UEFI_VARS_File );
			}
		}
		QString fw_err;
		if( ! AQ_UEFI_Pair_Ready( UEFI_CODE_File, UEFI_VARS_File, &fw_err ) )
		{
			AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "UEFI firmware" ), fw_err, false );
			Start_Snapshot_Tag = "";
			return false;
		}
		if( want_fw_setup )
		{
			QString oi_err;
			if( AQ_UEFI_Request_Boot_To_FW_UI( UEFI_VARS_File, &oi_err ) )
			{
				AQDebug( "bool Virtual_Machine::Start()",
				         "UEFI OsIndications BOOT_TO_FW_UI set in VARS" );
			}
			else
			{
				AQWarning( "bool Virtual_Machine::Start()",
				           QStringLiteral( "VARS OsIndications patch failed (%1); will send ESC" )
				               .arg( oi_err ) );
				Firmware_Setup_Need_Esc_Fallback = true;
				Firmware_Setup_Esc_Remaining = 6;
			}
		}
	}
	else if( want_fw_setup && ! UEFI )
	{
		// SeaBIOS has no separate setup screen. Build_QEMU_Args opens the
		// boot menu through -boot menu=on when firmware setup is requested.
		AQDebug( "bool Virtual_Machine::Start()",
		         "SeaBIOS firmware-setup: boot menu requested with -boot" );
	}
	if( Boot_To_Firmware_Setup_Once )
		Boot_To_Firmware_Setup_Once = false;

	if( AQ_Is_Apple_SoC_VM( this ) )
	{
		// Inferno boots via -kernel/-dtb + SEP pflash, never EDK2 UEFI.
		if( UEFI || ! UEFI_CODE_File.isEmpty() || ! UEFI_VARS_File.isEmpty() )
		{
			UEFI = false;
			UEFI_CODE_File.clear();
			UEFI_VARS_File.clear();
			AQDebug( "bool Virtual_Machine::Start_impl()",
			         QStringLiteral( "Apple SoC: cleared UEFI pflash (conflicts with SEP)" ) );
		}
		const QString image_dir = AQ_Apple_SoC_Image_Dir( this );
		QString img_err;
		if( ! AQ_Ensure_Apple_SoC_Disk_Images( image_dir,
			AQ_Apple_SoC_Nand_Bytes( Get_Apple_Nand_Size_GiB() ), &img_err ) )
		{
			AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
				img_err.isEmpty()
					? tr( "Failed to create Apple SoC disk images." )
					: img_err, false );
			AQError( "bool Virtual_Machine::Start_impl()",
			         img_err.isEmpty() ? QStringLiteral( "Apple SoC image ensure failed" ) : img_err );
			Start_Snapshot_Tag = "";
			return false;
		}
		bool boot_args_changed = false;
		QString boot_err;
		const QString nvram = QDir( image_dir ).filePath( QStringLiteral( "nvram" ) );
		if( ! AQ_Apple_SoC_Ensure_Amfi_Boot_Args( nvram, &boot_args_changed, &boot_err ) )
		{
			AQDebug( "bool Virtual_Machine::Start_impl()",
				QStringLiteral( "AMFI boot-args not written: %1" ).arg( boot_err ) );
		}
		// Inferno's "Boot Args" line is -append (Kernel command line).
		// cs_enforcement_disable panics this kernel ("can't has cs_enforcement_disable").
		{
			const QString keep = QStringLiteral( "amfi_get_out_of_my_way=1" );
			const QString drop = QStringLiteral( "cs_enforcement_disable=1" );
			const QString old_line = Get_Kernel_ComLine();
			QString line = old_line;
			bool comline_changed = false;
			if( line.contains( drop ) )
			{
				line.replace( drop, QString() );
				line = line.simplified();
				comline_changed = true;
			}
			if( ! line.contains( keep ) )
			{
				if( ! line.isEmpty() && ! line.endsWith( QLatin1Char( ' ' ) ) )
					line += QLatin1Char( ' ' );
				line += keep;
				comline_changed = true;
			}
			if( comline_changed )
			{
				Set_Kernel_ComLine( line );
				Save_VM();
				const QList<QLineEdit *> edits = QApplication::topLevelWidgets().isEmpty()
					? QList<QLineEdit *>()
					: QApplication::instance()->findChildren<QLineEdit *>();
				for( QLineEdit *edit : edits )
				{
					if( ! edit )
						continue;
					const QString name = edit->objectName();
					if( name != QLatin1String( "Edit_App_Kernel_Args" ) &&
					    name != QLatin1String( "Edit_Linux_Command_Line" ) )
						continue;
					if( edit->text() == old_line )
						edit->setText( line );
				}
				AQDebug( "bool Virtual_Machine::Start_impl()",
					QStringLiteral( "Apple SoC -append now: %1" ).arg( line ) );
			}
		}
	}

	#ifndef Q_OS_WIN32
	// Linux runs the iPhone USB host on this machine. The bridge listens on
	// 127.0.0.1:8030 and vhci-hcd presents the phone to usbmuxd.
	if( AQ_Is_Apple_SoC_VM( this ) && ! Get_Apple_USB_Conn_Type().trimmed().isEmpty() )
		AQ_Ensure_Apple_USB_Host();
	#endif

	#ifdef Q_OS_WIN32
	// Default start uses the Windows QEMU next to aqemu.exe. An explicit
	// WSL choice, or a USB bridge that needs the Linux QEMU, keeps WSL.
	// WSL is also the fallback when that exe is missing or the Windows
	// launch fails.
	{
		const bool is_reims =
			Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
		const bool is_applesoc = AQ_Is_Apple_SoC_VM( this );
		const bool applesoc_usb_bridge =
			is_applesoc && ! Get_Apple_USB_Conn_Type().trimmed().isEmpty();
		if( applesoc_usb_bridge )
			AQ_Ensure_Apple_USB_Host();
		if( is_reims )
		{
			// Native Windows Reims uses apple-gfx-pci when that is the device the
			// bundled binary lists. Keep an explicit probe card; only fill a blank.
			if( Video_Card.trimmed().isEmpty() )
			{
#ifdef Q_OS_WIN
				if( ! Use_WSL_Runtime() )
					Video_Card = QStringLiteral( "apple-gfx-pci" );
				else
					Video_Card = QStringLiteral( "reims-vgpu-pci" );
#else
				Video_Card = QStringLiteral( "reims-vgpu-pci" );
#endif
			}
			if( ! System_Info::Host_GPU_Was_Scanned() )
				System_Info::Update_Host_GPU();
		}

		QString win_name = Current_Emulator_Devices.System.QEMU_Name;
		if( win_name.isEmpty() )
			win_name = Computer_Type;
		win_name = AQ_Canonical_QEMU_Binary_Name( win_name );
		if( is_reims )
			win_name = QStringLiteral( "qemu-system-reims3d" );
		else if( is_applesoc )
			win_name = QStringLiteral( "qemu-system-applesoc" );
		QString win_exe = Get_Current_Emulator_Binary_Path( win_name );
		if( win_exe.isEmpty() || ! QFile::exists( win_exe ) )
			win_exe = AQ_Bundled_QEMU_Binary( win_name );
		if( is_reims && ( win_exe.isEmpty() || ! QFile::exists( win_exe ) ) )
		{
			const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
			const QStringList reims_names = QStringList()
				<< QStringLiteral( "qemu-system-reims3d.exe" )
				<< QStringLiteral( "qemu-system-reimsvgpu.exe" )
				<< QStringLiteral( "qemu-system-reims.exe" );
			for( int ri = 0; ri < reims_names.size(); ++ri )
			{
				const QString cand = app + QLatin1Char( '/' ) + reims_names.at( ri );
				if( QFile::exists( cand ) )
				{
					win_exe = cand;
					break;
				}
			}
		}
		const bool win_ok = ! win_exe.isEmpty() && QFile::exists( win_exe ) &&
		                    AQ_Store_May_Use_QEMU_Path( win_exe );
		wsl_launch_requested = Launch_Via_WSL;
		const bool inferno_usb_bridge = AQ_VM_Is_Inferno_USB_Companion( this );
		const bool usb_bridge = applesoc_usb_bridge || inferno_usb_bridge;
		if( wsl_launch_requested || usb_bridge )
		{
			WSL_Runtime = true;
			if( ! wsl_launch_requested )
				wsl_launch_is_fallback = true;
			AQDebug( "bool Virtual_Machine::Start_impl()",
			         usb_bridge && ! wsl_launch_requested
			             ? QStringLiteral( "USB bridge needs the WSL QEMU" )
			             : QStringLiteral( "Launch via WSL was requested" ) );
		}
		else if( win_ok )
		{
			WSL_Runtime = false;
			if( is_applesoc && Machine_Accelerator == VM::KVM )
				Machine_Accelerator = VM::TCG;
			AQDebug( "bool Virtual_Machine::Start_impl()",
			         QStringLiteral( "Windows QEMU first: %1" ).arg( win_exe ) );
		}
		else
		{
			AQDebug( "bool Virtual_Machine::Start_impl()",
			         QStringLiteral( "Windows QEMU missing for %1; WSL is the fallback" )
			             .arg( win_name ) );
			WSL_Runtime = true;
			wsl_launch_is_fallback = true;
		}
		const bool want_wsl = WSL_Runtime;
		if( want_wsl )
		{
			QSettings s;
			WSL_Clear_Probe_Cache();
			if( ! WSL_Is_Available( true ) )
			{
				QString why = tr( "Windows QEMU (%1) is not next to AQEMU, and WSL is not available." )
					.arg( win_name.isEmpty() ? Computer_Type : win_name );
				if( wsl_launch_requested )
					why = tr( "This virtual machine is set to start through WSL, and WSL is not available." );
				else if( usb_bridge )
					why = tr( "The USB bridge needs the WSL QEMU, and WSL is not available." );
				AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ), why, false );
				Start_Snapshot_Tag = "";
				return false;
			}
			else
			{
			QString distro = s.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString().trimmed();
			QString wslUser = s.value( QStringLiteral( "WSL_Launch/Username" ), QString() ).toString().trimmed();
			if( ( is_reims || is_applesoc || WSL_Runtime ) &&
			    ( distro.isEmpty() || wslUser.isEmpty() ||
			      ! WSL_Is_Valid_Username( wslUser ) ) )
			{
				WSL_Wizard_Window wizard;
				if( wizard.exec() != QDialog::Accepted )
				{
					Start_Snapshot_Tag = "";
					Start_Cancelled_By_User = true;
					return false;
				}
				// The wizard is the distro the user just picked. Copy into that
				// one, not whatever WSL would use when -d is omitted.
				distro = wizard.Get_Distro().trimmed();
				wslUser = wizard.Get_Username().trimmed();
			}
			if( ( is_reims || is_applesoc ) && distro.isEmpty() )
			{
				AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
					tr( "Choose a WSL distro. AQEMU copies the Linux macOS and iOS "
					    "QEMU binaries into the distro you select." ), false );
				Start_Snapshot_Tag = "";
				return false;
			}
			{
				WSL_Runtime = true;
				// iOS and macOS both run a Linux QEMU inside the distro selected above.
				if( is_reims || is_applesoc )
				{
					WSL_Install_Bundled_Qemu( distro, QStringLiteral( "/usr/local/bin/qemu-system-reims3d" ) );
					WSL_Install_Bundled_Qemu( distro, QStringLiteral( "/usr/local/bin/qemu-system-applesoc" ) );
				}
				// Fix /dev/kvm permissions automatically (wsl -u root); no user commands.
				if( ! WSL_Ensure_KVM_Access( distro ) )
				{
					AQWarning( "Virtual_Machine::Start_impl()",
						"WSL /dev/kvm still not writable after automatic fix - using TCG" );
				}
				if( is_reims )
				{
					// Product display: embedded VNC for OpenCore/text; Metal frames in WSLg.
					if( Display_Window_Mode.trimmed().compare( QLatin1String( "native" ), Qt::CaseInsensitive ) == 0 ||
					    Display_Backend.trimmed().compare( QLatin1String( "sdl" ), Qt::CaseInsensitive ) == 0 ||
					    Display_Backend.trimmed().compare( QLatin1String( "gtk" ), Qt::CaseInsensitive ) == 0 )
					{
						Display_Window_Mode = QStringLiteral( "embedded" );
						Display_Backend.clear();
						AQDebug( "Virtual_Machine::Start_impl()",
						         QStringLiteral( "Reims: coerced display mode to embedded (no QEMU SDL/GTK on WSL)" ) );
					}
					if( ! s.value( QStringLiteral( "Reims/Shown_WSLg_Window_Hint_v2" ), false ).toBool() )
					{
						const bool host_win =
							s.value( QStringLiteral( "WSL_Launch/Reims_Host_Window" ), false ).toBool();
						QMessageBox::information(
							nullptr,
							tr( "Reims display" ),
							host_win
								? tr( "OpenCore and early boot text appear in AQEMU's embedded viewer.\n"
								      "You enabled the experimental WSLg Reims host window "
								      "(Advanced Settings). On some Dozen/NVIDIA WSLg stacks that "
								      "path can crash QEMU during Vulkan device create  if the VM "
								      "exits immediately, turn the option off." )
								: tr( "OpenCore and early boot text appear in AQEMU's embedded viewer.\n\n"
								      "The separate WSLg Reims host window is off by default: Mesa Dozen "
								      "on WSLg (NVIDIA) can segfault inside vkCreateDevice and kill QEMU.\n"
								      "Early boot uses VNC/GOP; enable Reims WSLg host window under "
								      "Advanced Settings only when you want to try accelerated present." ) );
						s.setValue( QStringLiteral( "Reims/Shown_WSLg_Window_Hint_v2" ), true );
					}
					QString vk_status;
					if( ! WSL_Ensure_Reims_Vulkan_Stack( distro, &vk_status, false ) )
					{
						AQWarning( "Virtual_Machine::Start_impl()", vk_status );
						const auto ans = QMessageBox::warning(
							nullptr,
							tr( "Reims WSL Vulkan" ),
							tr( "Reims needs a GPU Vulkan ICD inside WSL (usually Mesa Dozen/dzn "
							    "over WSLg D3D12).\n\n%1\n\nStart anyway?" ).arg( vk_status ),
							QMessageBox::Yes | QMessageBox::No,
							QMessageBox::No );
						if( ans != QMessageBox::Yes )
						{
							Start_Snapshot_Tag = "";
							Start_Cancelled_By_User = true;
							return false;
						}
					}
					else if( ! vk_status.isEmpty() )
					{
						AQDebug( "Virtual_Machine::Start_impl()", vk_status );
					}
				}
			}
			}
		}
	}
	#endif

	// Kill a leftover QEMU child if AQEMU thinks the VM is off but the process lives
	QEMU_Kill_Target_Pid = 0; // cancel any pending Force_Kill from a prior Stop
	if( QEMU_Process && QEMU_Process->state() != QProcess::NotRunning )
	{
		AQWarning( "bool Virtual_Machine::Start_impl()",
		           "Previous QEMU process still running - terminating it before restart" );
		QEMU_Process->kill();
		if( ! QEMU_Process->waitForFinished( 5000 ) )
		{
			AQGraphic_Error( "bool Virtual_Machine::Start_impl()", tr( "Error!" ),
			                 tr( "A previous QEMU process for this VM is still running and "
			                     "could not be stopped. End it in Task Manager (qemu-system-*) "
			                     "and try Start again." ), false );
			return false;
		}
	}

	// Also kill orphan qemu-system-* processes that still hold this VM's disks
	// (e.g. after monitor quit failed and AQEMU lost the child handle).
	Kill_Orphan_QEMU_Using_Disks();

	// Ensure our QProcess handle is idle after orphan cleanup.
	if( QEMU_Process && QEMU_Process->state() != QProcess::NotRunning )
	{
		QEMU_Process->kill();
		QEMU_Process->waitForFinished( 3000 );
		if( QEMU_Process->state() != QProcess::NotRunning )
		{
			AQGraphic_Error( "bool Virtual_Machine::Start_impl()", tr( "Error!" ),
			                 tr( "Cannot start: QEMU process handle is still busy." ), false );
			return false;
		}
	}

    delete QEMU_Error_Win;
    QEMU_Error_Win = new Error_Log_Window();

#ifndef Q_OS_WIN32
    // Check KVM
    if( (Current_Emulator_Devices.PSO_KVM || Current_Emulator_Devices.PSO_Enable_KVM ) &&
        Settings.value("Disable_KVM_Module_Check", "no").toString() != "yes" )
    {
        QProcess lsmod;

        lsmod.start( "lsmod" );

        if( ! lsmod.waitForFinished(1000) )
        {
            AQError( "bool Virtual_Machine::Start()", "lsmod not finished!" );
        }
        else
        {
            QString all_mod = lsmod.readAll();

            if( all_mod.isEmpty() )
            {
                AQError( "bool Virtual_Machine::Start()", "all_mod is empty!" );
            }
            else
            {
                bool kvm_ok = false;

                // Version Using -
                QRegExp kvm_intel_mod = QRegExp( "*kvm-intel*" );
                kvm_intel_mod.setPatternSyntax( QRegExp::Wildcard );

                QRegExp kvm_amd_mod = QRegExp( "*kvm-amd*" );
                kvm_amd_mod.setPatternSyntax( QRegExp::Wildcard );

                if( kvm_intel_mod.exactMatch(all_mod) ) kvm_ok = true;
                else if( kvm_amd_mod.exactMatch(all_mod) ) kvm_ok = true;

                // Version Using _
                kvm_intel_mod = QRegExp( "*kvm_intel*" );
                kvm_intel_mod.setPatternSyntax( QRegExp::Wildcard );

                kvm_amd_mod = QRegExp( "*kvm_amd*" );
                kvm_amd_mod.setPatternSyntax( QRegExp::Wildcard );

                if( kvm_intel_mod.exactMatch(all_mod) ) kvm_ok = true;
                else if( kvm_amd_mod.exactMatch(all_mod) ) kvm_ok = true;

                if( ! kvm_ok )
                {
                    // Module not found... KVM compiled into kernel?
                    QProcess zcat;

                    zcat.start( "zcat", QStringList("/proc/config.gz") );

                    if( ! zcat.waitForFinished(1000) )
                    {
                        AQError( "bool Virtual_Machine::Start()", "zcat not finished!" );
                    }
                    else
                    {
                        QString all_config = zcat.readAll();

                        if( all_config.isEmpty() )
                        {
                            AQError( "bool Virtual_Machine::Start()", "all_config is empty!" );
                        }
                        else
                        {
                            QRegExp kvm_intel_conf = QRegExp( "*CONFIG_KVM_INTEL=y*" );
                            kvm_intel_conf.setPatternSyntax( QRegExp::Wildcard );
                            if( kvm_intel_conf.exactMatch(all_config) ) kvm_ok = true;
                            else
                            {
                                QRegExp kvm_amd_conf = QRegExp( "*CONFIG_KVM_AMD=y*" );
                                kvm_amd_conf.setPatternSyntax( QRegExp::Wildcard );
                                if( kvm_amd_conf.exactMatch(all_config) ) kvm_ok = true;
                            }
                        }
                    }
                }

                if( ! kvm_ok )
                {
                    int retVal = QMessageBox::question( NULL, tr("Error!"),
                                           tr("KVM Kernel Module Not Loaded!\n"
                                           "To load this Module, Enter in Terminal with root privileges: \"modprobe kvm-intel\". "
                                           "Or If Use AMD Processor: \"modprobe kvm-amd\".\nIgnore This Error?"),
                                           QMessageBox::Yes | QMessageBox::No | QMessageBox::YesToAll,
                                           QMessageBox::No );

                    if( retVal == QMessageBox::No )
                    {
                        Start_Snapshot_Tag = "";
                        return false;
                    }
                    else if( retVal == QMessageBox::YesToAll )
                    {
                        Settings.setValue( "Disable_KVM_Module_Check", "yes" );
                    }
                }
                else
                {
                    AQDebug( "bool Virtual_Machine::Start()", "OK. KVM Kernel Module Loaded" );
                }
            }
        }
    }
#endif

    // QEMU Audio Environment
    if( Settings.value("QEMU_AUDIO/Use_Default_Driver", "yes").toString() == "no" )
    {
        QStringList tmp_env = QProcess::systemEnvironment();
        const QString saved_drv = Settings.value( "QEMU_AUDIO/QEMU_AUDIO_DRV", QString() ).toString();
        QString audio_system = Current_Emulator_Devices.System.QEMU_Name;
        if( audio_system.isEmpty() )
            audio_system = Computer_Type;
        const QString audio_bin = Get_Current_Emulator_Binary_Path( audio_system );
        tmp_env << "QEMU_AUDIO_DRV=" + AQ_Pick_Host_Audio_Backend( audio_bin, saved_drv );
        QEMU_Process->setEnvironment( tmp_env );
    }

    // User Args Only
    if( Use_User_Emulator_Binary && Only_User_Args )
    {
        QStringList tmp_list = this->Build_QEMU_Args();

        if( tmp_list.count() < 1 )
        {
            AQError( "bool Virtual_Machine::Start()", "Cannot Start! Args is Empty!" );
        }
        else
        {
            QString bin_name = tmp_list.takeAt( 0 );
            QEMU_Process->setWorkingDirectory( AQ_QEMU_Process_Work_Dir() );
            QEMU_Process->start( bin_name, tmp_list );
            if( QEMU_Process->waitForStarted( 15000 ) )
                AQ_Bind_Qemu_Lifetime( QEMU_Process );
        }
    }
    else
    {
        // Get bin path. "qemu" / "qemu-system-x86" are the old i386 name;
        // the package ships qemu-system-i386.exe next to aqemu.exe.
        QString find_name = Current_Emulator_Devices.System.QEMU_Name;
        if( find_name.isEmpty() ) find_name = Computer_Type;
        find_name = AQ_Canonical_QEMU_Binary_Name( find_name );
        QString bin_path = Get_Current_Emulator_Binary_Path( find_name );
#ifdef Q_OS_WIN32
		// Temporary Reims Windows PE path: prefer the reims3d.exe next to AQEMU.
		if( ! WSL_Runtime &&
		    Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
		{
			const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
			const QStringList win_reims = QStringList()
				<< ( app + QStringLiteral( "/qemu-system-reims3d.exe" ) )
				<< ( app + QStringLiteral( "/qemu-system-reimsvgpu.exe" ) )
				<< ( app + QStringLiteral( "/qemu-system-reims.exe" ) )
				<< ( AQ_Get_Bundled_QEMU_Dir() + QStringLiteral( "/qemu-system-reims3d.exe" ) )
				<< ( AQ_Get_Bundled_QEMU_Dir() + QStringLiteral( "/qemu-system-reimsvgpu.exe" ) );
			for( int ri = 0; ri < win_reims.size(); ++ri )
			{
				if( QFile::exists( win_reims.at( ri ) ) )
				{
					bin_path = QDir::cleanPath( win_reims.at( ri ) );
					AQDebug( "bool Virtual_Machine::Start_impl()",
					         QStringLiteral( "Reims Windows PE: %1" ).arg( bin_path ) );
					break;
				}
			}
			if( bin_path.isEmpty() || ! QFile::exists( bin_path ) )
			{
				AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
					tr( "Windows Reims binary not found.\n\n"
					    "Place qemu-system-reims3d.exe next to aqemu.exe, or check "
					    "“Run Reims via WSL” to use the Linux ELF instead." ), false );
				Start_Snapshot_Tag = "";
				return false;
			}
		}
#endif

		// Developer builds may follow PATH. The Store build must not: MSYS on PATH
		// is a different QEMU from the one in the package.
		if( bin_path.isEmpty() && ! find_name.isEmpty() && ! AQ_Is_Store_Build() )
		{
			QStringList search_dirs;
			if( ! Current_Emulator.Get_Path().isEmpty() )
				search_dirs << Current_Emulator.Get_Path();
			
			search_dirs << AQ_Get_Bundled_QEMU_Dir();
			const QString app_dir = QDir::cleanPath( QCoreApplication::applicationDirPath() );
			search_dirs << app_dir
			            << ( app_dir + QStringLiteral( "/qemu" ) )
			            << ( app_dir + QStringLiteral( "/bin" ) )
			            << QDir::cleanPath( app_dir + QStringLiteral( "/.." ) )
			            << QDir::cleanPath( app_dir + QStringLiteral( "/../qemu" ) );

			if( ! AQ_Is_Store_Build() )
			{
				QStringList sys_env = QProcess::systemEnvironment();
				for( int ix = 0; ix < sys_env.count(); ++ix )
				{
					if( sys_env[ix].startsWith( "PATH=", Qt::CaseInsensitive ) )
					{
						QString tmp = sys_env[ ix ].mid( 5 );
						search_dirs += tmp.split( QDir::listSeparator(), QString::SkipEmptyParts );
						break;
					}
				}
			}

			if( ! AQ_Is_Store_Build() )
			{
#ifdef Q_OS_WIN32
				search_dirs << AQ_Windows_Qemu_Dirs();
#else
				search_dirs << QStringLiteral( "/usr/bin" )
				            << QStringLiteral( "/usr/local/bin" );
#endif
			}
			search_dirs.removeDuplicates();

			for( int d_idx = 0; d_idx < search_dirs.count(); ++d_idx )
			{
				if( search_dirs[d_idx].isEmpty() || ! QFile::exists( search_dirs[d_idx] ) )
					continue;
				QMap<QString, QString> discovered = System_Info::Find_QEMU_Binary_Files( search_dirs[d_idx] );
				if( discovered.contains( find_name ) && ! discovered[ find_name ].isEmpty() &&
				    QFile::exists( discovered[ find_name ] ) &&
				    AQ_Store_May_Use_QEMU_Path( discovered[ find_name ] ) )
				{
					bin_path = discovered[ find_name ];
					break;
				}
			}
		}

		if( bin_path.isEmpty() && ! find_name.isEmpty() )
		{
			const QString bundled = AQ_Bundled_QEMU_Binary( find_name );
			if( ! bundled.isEmpty() && QFile::exists( bundled ) )
				bin_path = bundled;
		}

		// Check path. WSL can still launch when the Windows exe is absent.
		if( bin_path.isEmpty() && ! WSL_Runtime )
		{
			AQGraphic_Error( "bool Virtual_Machine::Start()", tr("Error!"),
			                 AQ_Is_Store_Build()
			                 ? tr("Cannot start emulator! AQEMU did not find %1 next to the app.\nThis package uses the QEMU shipped with AQEMU.")
			                       .arg( find_name + QStringLiteral( ".exe" ) )
			                 : tr("Cannot start emulator! Binary path is empty for '%1'!\nPlease check binary path under Advanced Settings.").arg( find_name ), false );
			Start_Snapshot_Tag = "";
			return false;
		}

		// XP/9x text-mode: prefer a QEMU build with SDL/GTK (bundled is often headless).
		if( Prefer_Native_VGA_Window() )
		{
			const QString with_ui = AQ_Find_QEMU_Binary_With_Native_Display( find_name, bin_path );
			if( ! with_ui.isEmpty() && QFile::exists( with_ui ) &&
			    AQ_Store_May_Use_QEMU_Path( with_ui ) )
			{
				if( with_ui != bin_path )
					AQDebug( "bool Virtual_Machine::Start()",
					         QString( "Legacy VGA: using SDL/GTK QEMU \"%1\" (was \"%2\")" )
					             .arg( with_ui, bin_path ) );
				bin_path = with_ui;
			}
		}

#ifdef Q_OS_WIN32
		// Bundled qemu-system-ppc 11.0.2 aborts on mac99/g3beige (0xC0000409). Prefer a
		// system install that can actually run OpenBIOS (e.g. C:\Program Files\qemu).
		if( ! AQ_Is_Store_Build() &&
		    find_name.contains( QLatin1String( "qemu-system-ppc" ), Qt::CaseInsensitive ) &&
		    ! find_name.contains( QLatin1String( "ppc64" ), Qt::CaseInsensitive ) )
		{
			QStringList ppc_candidates;
			const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
			for( int qi = 0; qi < qemu_dirs.size(); ++qi )
				ppc_candidates << qemu_dirs.at( qi ) + QStringLiteral( "/qemu-system-ppc.exe" );
			for( int ci = 0; ci < ppc_candidates.count(); ++ci )
			{
				if( QFile::exists( ppc_candidates[ci] ) )
				{
					if( bin_path != ppc_candidates[ci] )
						AQDebug( "bool Virtual_Machine::Start()",
						         QString( "Classic PPC: using \"%1\" (bundled mac99 is broken on Windows)" )
						             .arg( ppc_candidates[ci] ) );
					bin_path = ppc_candidates[ci];
					break;
				}
			}
		}

		start_wsl_qemu:
		if( WSL_Runtime )
		{
			QSettings s;
			QString distro = s.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
			QString wslUser = s.value( QStringLiteral( "WSL_Launch/Username" ), QString() ).toString();
			if( wslUser.trimmed().isEmpty() )
			{
				WSL_Wizard_Window wizard;
				if( wizard.exec() != QDialog::Accepted )
				{
					if( ! bin_path.isEmpty() && QFile::exists( bin_path ) )
					{
						AQGraphic_Warning( tr( "WSL" ),
							tr( "WSL setup was cancelled. Starting the Windows QEMU from this AQEMU package." ) );
						WSL_Runtime = false;
						goto start_bundled_qemu;
					}
					Start_Snapshot_Tag = "";
					Start_Cancelled_By_User = true;
					return false;
				}
				distro = s.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
			}

			QString linux_qemu = s.value( QStringLiteral( "WSL_Launch/Qemu_Binary" ),
			                              QStringLiteral( "qemu-system-x86_64" ) ).toString();
			const bool inferno_usb_companion = AQ_VM_Is_Inferno_USB_Companion( this );
			// The machine's system emulator is the binary name (qemu-system-sparc, …).
			if( Computer_Type.startsWith( QLatin1String( "qemu-system-" ) ) )
			{
				linux_qemu = Computer_Type;
				if( linux_qemu.endsWith( QLatin1String( ".exe" ), Qt::CaseInsensitive ) )
					linux_qemu.chop( 4 );
			}
			if( Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
			{
				// Always use the Linux Reims ELF. The Windows qemu-system-reimsvgpu.exe
				// is a mislabeled x86_64 build without reims-vgpu-pci / metal2vulkan.
				linux_qemu = QStringLiteral( "/usr/local/bin/qemu-system-reims3d" );

				// The MSIX ships the Linux ELF under wsl/<arch>/. First start copies it in.
				if( WSL_Install_Bundled_Qemu( distro, linux_qemu ) )
				{
					QStringList fw_args;
					if( ! distro.trimmed().isEmpty() )
						fw_args << QStringLiteral( "-d" ) << distro.trimmed();
					fw_args << QStringLiteral( "-u" ) << QStringLiteral( "root" )
					        << QStringLiteral( "-e" )
					        << QStringLiteral( "sh" ) << QStringLiteral( "-c" )
					        << QStringLiteral(
						"mkdir -p /usr/local/bin /usr/share/qemu; "
						"if [ -d /usr/share/seabios ] && [ ! -f /usr/share/qemu/vgabios-stdvga.bin ]; then "
						"  ln -sf /usr/share/seabios/vgabios-stdvga.bin /usr/share/qemu/vgabios-stdvga.bin; "
						"fi; "
						"if [ -d /usr/share/seabios ] && [ ! -f /usr/share/qemu/kvmvapic.bin ]; then "
						"  ln -sf /usr/share/seabios/kvmvapic.bin /usr/share/qemu/kvmvapic.bin; "
						"fi" );
					QProcess fw;
					fw.start( WSL_Program(), fw_args );
					fw.waitForFinished( 15000 );
				}

				// Require the Linux Reims binary inside WSL before launch.
				{
					QStringList test_args;
					if( ! distro.trimmed().isEmpty() )
						test_args << QStringLiteral( "-d" ) << distro.trimmed();
					test_args << QStringLiteral( "-e" ) << QStringLiteral( "test" )
					          << QStringLiteral( "-x" ) << linux_qemu;
					QProcess test_proc;
					test_proc.start( WSL_Program(), test_args );
					if( ! test_proc.waitForFinished( 10000 ) || test_proc.exitCode() != 0 )
					{
						if( ! bin_path.isEmpty() && QFile::exists( bin_path ) )
						{
							AQGraphic_Warning( tr( "WSL / Reims" ),
								tr( "WSL could not start the Linux Reims binary. "
								    "Falling back to Windows qemu-system-reims3d.exe." ) );
							WSL_Runtime = false;
							goto start_bundled_qemu;
						}
						AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
							tr( "AQEMU could not put its Linux Reims binary into the WSL distro "
							    "you selected (%1).\n\n"
							    "It copies wsl/<cpu>/qemu-system-reims3d from the app into "
							    "/usr/local/bin when a macOS VM starts. That file is not in "
							    "this package yet." )
								.arg( distro.isEmpty() ? tr( "default distro" ) : distro ), false );
						Start_Snapshot_Tag = "";
						return false;
					}
				}
			}
			else if( AQ_Is_Apple_SoC_VM( this ) )
			{
				linux_qemu = AQ_Apple_SoC_WSL_Qemu_Binary();
				// Bundled path is fixed. A custom Advanced Settings path is left as the user set it.
				if( linux_qemu == QLatin1String( "/usr/local/bin/qemu-system-applesoc" ) )
					WSL_Install_Bundled_Qemu( distro, linux_qemu );
				QStringList test_args;
				if( ! distro.trimmed().isEmpty() )
					test_args << QStringLiteral( "-d" ) << distro.trimmed();
				// Absolute/relative paths: test -x. Bare command names: PATH lookup.
				const bool path_lookup = ! linux_qemu.contains( QLatin1Char( '/' ) );
				if( path_lookup )
				{
					test_args << QStringLiteral( "-e" ) << QStringLiteral( "sh" )
					          << QStringLiteral( "-c" )
					          << QStringLiteral( "command -v -- \"$1\" >/dev/null" )
					          << QStringLiteral( "sh" ) << linux_qemu;
				}
				else
				{
					test_args << QStringLiteral( "-e" ) << QStringLiteral( "test" )
					          << QStringLiteral( "-x" ) << linux_qemu;
				}
				QProcess test_proc;
				test_proc.start( WSL_Program(), test_args );
				if( ! test_proc.waitForFinished( 10000 ) || test_proc.exitCode() != 0 )
				{
					if( ! bin_path.isEmpty() && QFile::exists( bin_path ) )
					{
						AQGraphic_Warning( tr( "WSL / Apple SoC" ),
							tr( "WSL could not start the Linux Apple SoC binary. "
							    "Starting Windows qemu-system-applesoc.exe from this AQEMU package." ) );
						WSL_Runtime = false;
						goto start_bundled_qemu;
					}
					AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
						path_lookup
							? tr( "Linux Inferno binary not found on WSL PATH:\n%1\n\n"
							      "Install ChefKiss Inferno qemu-system-applesoc into your WSL distro, "
							      "or set an absolute path under Advanced Settings -> Apple SoC binary in WSL." )
								.arg( linux_qemu )
							: tr( "AQEMU could not put its Linux Apple SoC binary into the WSL distro "
							      "you selected (%1).\n\n"
							      "It copies wsl/<cpu>/qemu-system-applesoc from the app into "
							      "/usr/local/bin when an iOS VM starts. That file is not in "
							      "this package yet." )
								.arg( distro.isEmpty() ? tr( "default distro" ) : distro ), false );
					AQError( "bool Virtual_Machine::Start_impl()",
					         QStringLiteral( "WSL Inferno binary missing: %1" ).arg( linux_qemu ) );
					Start_Snapshot_Tag = "";
					return false;
				}
			}
			else
			{
				QString seek = linux_qemu;
				if( inferno_usb_companion )
					seek = QStringLiteral( "qemu-system-x86_64-inferno" );
				const QString found = WSL_Find_System_Binary( distro, seek );
				if( found.isEmpty() && inferno_usb_companion )
				{
					if( ! bin_path.isEmpty() && QFile::exists( bin_path ) )
					{
						AQGraphic_Warning( tr( "WSL / Inferno" ),
							tr( "WSL does not have Inferno's Linux QEMU. Starting the Windows "
							    "qemu-system-x86_64.exe from this AQEMU package. USB restore "
							    "that needs usb-tcp-remote will not work until WSL is running." ) );
						WSL_Runtime = false;
						goto start_bundled_qemu;
					}
					AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
						tr( "The iPhone USB link needs Inferno's Linux QEMU "
						    "(qemu-system-x86_64-inferno).\n\n"
						    "Stock qemu-system-x86_64 has no usb-tcp-remote device, so the "
						    "phone never sees a USB host and never asks to trust this computer.\n\n"
						    "That binary is not in this WSL distro yet." ), false );
					Start_Snapshot_Tag = "";
					return false;
				}
				if( found.isEmpty() )
				{
					AQWarning( "bool Virtual_Machine::Start()",
					           QStringLiteral( "WSL has no %1. Starting the Windows QEMU %2 instead." )
					               .arg( linux_qemu, bin_path ) );
					WSL_Runtime = false;
					goto start_bundled_qemu;
				}
				linux_qemu = found;
			}

			QStringList qemu_args = this->Build_QEMU_Args();
			{
				// Linux QEMU. ALSA is valid. A later fallback to the Windows
				// exe calls Build_QEMU_Args again and does not keep this string.
				QString preferred = Audiodev_Backend.trimmed();
				if( preferred.isEmpty() )
					preferred = s.value( QStringLiteral( "WSL_Launch/Audio_Backend" ), QString() ).toString();
				bool spice_on_cmd = false;
				for( int si = 0; si < qemu_args.size(); ++si )
				{
					QString tok = qemu_args.at( si ).trimmed();
					if( tok.startsWith( QLatin1Char( '"' ) ) && tok.endsWith( QLatin1Char( '"' ) ) && tok.size() >= 2 )
						tok = tok.mid( 1, tok.size() - 2 );
					if( tok == QLatin1String( "-spice" ) )
					{
						spice_on_cmd = true;
						break;
					}
				}
				if( ! spice_on_cmd && preferred.trimmed().compare( QLatin1String( "spice" ), Qt::CaseInsensitive ) == 0 )
					preferred.clear();
				const QString linux_drv = WSL_Pick_Audio_Backend( distro, linux_qemu, preferred, spice_on_cmd );
				if( ! linux_drv.isEmpty() )
				{
					const QString body = AQ_Audio_Build_Audiodev(
						Audio_Use_Host_Defaults, Audio_Options, Audiodev_Backend,
						Audiodev_Timer_Period, QString(), linux_drv, spice_on_cmd );
					AQ_Replace_Audiodev_Argument( &qemu_args, body );
				}
			}
			if( wsl_launch_is_fallback )
			{
				const QString accel = AQ_QEMU_Accel_Value( qemu_args );
				const QString audio = AQ_QEMU_Audio_Value( qemu_args );
				QString display = AQ_QEMU_Arg_Value( qemu_args, QStringLiteral( "-display" ) );
				if( display.isEmpty() && qemu_args.contains( QStringLiteral( "-spice" ) ) )
					display = QStringLiteral( "spice" );
				if( display.isEmpty() && qemu_args.contains( QStringLiteral( "-vnc" ) ) )
					display = QStringLiteral( "vnc" );
				const QString note = tr(
					"AQEMU is starting this virtual machine through WSL.\n"
					"The saved form is unchanged. This launch uses:\n"
					"Accelerator: %1\n"
					"Audio: %2\n"
					"Display: %3" )
					.arg( accel.isEmpty() ? tr( "(none on the command line)" ) : accel,
					      audio.isEmpty() ? tr( "(no host audio)" ) : audio,
					      display.isEmpty() ? tr( "(QEMU default)" ) : display );
				AQDebug( "bool Virtual_Machine::Start_impl()", note );
				AQGraphic_Warning( tr( "WSL launch" ), note );
			}
			AQ_Lab_Adjust_Launch( this, linux_qemu, &qemu_args );
			if( inferno_usb_companion &&
			    linux_qemu.contains( QLatin1String( "qemu-system-x86_64-inferno" ) ) )
			{
				bool have_remote = false;
				bool have_ehci = false;
				bool have_usb = false;
				for( int ai = 0; ai < qemu_args.size(); ++ai )
				{
					const QString arg = qemu_args.at( ai );
					if( arg == QLatin1String( "-usb" ) )
						have_usb = true;
					if( arg.contains( QLatin1String( "usb-tcp-remote" ) ) )
						have_remote = true;
					if( arg.contains( QLatin1String( "usb-ehci" ) ) )
						have_ehci = true;
				}
				if( ! have_remote )
				{
					if( ! have_usb )
						qemu_args << QStringLiteral( "-usb" );
					if( ! have_ehci )
						qemu_args << QStringLiteral( "-device" )
						          << QStringLiteral( "usb-ehci,id=ehci" );
					QString type = Get_Apple_USB_Conn_Type().trimmed();
					if( type.isEmpty() )
						type = QStringLiteral( "ipv4" );
					QString addr = Get_Apple_USB_Conn_Addr().trimmed();
					if( addr.isEmpty() )
						addr = QStringLiteral( "127.0.0.1" );
					int port = Get_Apple_USB_Conn_Port();
					if( port <= 0 )
						port = 8030;
					QString remote = QStringLiteral( "usb-tcp-remote,bus=ehci.0,conn-type=%1" ).arg( type );
					if( type == QLatin1String( "unix" ) )
						remote += QStringLiteral( ",conn-addr=%1" ).arg( addr );
					else
						remote += QStringLiteral( ",conn-addr=%1,conn-port=%2" ).arg( addr ).arg( port );
					qemu_args << QStringLiteral( "-device" ) << remote;
					AQDebug( "bool Virtual_Machine::Start()",
					         QStringLiteral( "Companion USB bridge: %1" ).arg( remote ) );
				}
			}
			if( Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
			{
				// Ensure the Linux Reims device is present (do not skip when other -device args exist).
				bool have_reims = false;
				for( int ai = 0; ai < qemu_args.size(); ++ai )
				{
					if( qemu_args.at( ai ).contains( QLatin1String( "reims-vgpu-pci" ), Qt::CaseInsensitive ) ||
					    qemu_args.at( ai ).contains( QLatin1String( "apple-gfx-pci" ), Qt::CaseInsensitive ) )
					{
						have_reims = true;
						break;
					}
				}
				if( ! have_reims )
				{
					qemu_args << QStringLiteral( "-device" )
					          << QStringLiteral( "pci-bridge,chassis_nr=5,id=aqemu_reims_br,bus=pcie.0,addr=0x1e" );
					QString reims_dev = QStringLiteral( "reims-vgpu-pci,id=reimsvgpu,bus=aqemu_reims_br,addr=0x0" );
					const QString gop_rom = AQ_Find_Reims_GOP_ROM();
					if( ! gop_rom.isEmpty() )
						reims_dev += QStringLiteral( ",romfile=%1,rombar=1" ).arg( gop_rom );
					qemu_args << QStringLiteral( "-device" ) << reims_dev;
				}

				const QString vk_gpu = WSL_Probe_Accelerated_Vulkan_GPU( distro );
				if( vk_gpu.isEmpty() && ! WSL_Has_Dozen_ICD( distro ) )
				{
					const auto ans = QMessageBox::warning(
						nullptr,
						tr( "Reims Vulkan GPU missing in WSL" ),
						tr( "This VM launches qemu-system-reims3d with -device reims-vgpu-pci "
						    "(correct for Reims on Linux/KVM).\n\n"
						    "WSLg and your Windows GPU driver can be fine while WSL Vulkan "
						    "still only shows llvmpipe. WSLg exposes the GPU as D3D12 "
						    "(/dev/dxg), not a native Linux NVIDIA/AMD Vulkan ICD.\n\n"
						    "Stock Ubuntu often lacks Mesa Dozen (dzn) - the Vulkan-on-D3D12 "
						    "ICD - so apps fall back to CPU llvmpipe.\n\n"
						    "Fix in WSL: install a Mesa build that includes libvulkan_dzn "
						    "(e.g. Kisak PPA mesa-vulkan-drivers), then:\n"
						    "  vulkaninfo --summary\n"
						    "should list Microsoft Direct3D12 (Your GPU), not only llvmpipe.\n"
						    "Optional: Advanced Settings -> Reims Vulkan GPU.\n\n"
						    "Start anyway?" ),
						QMessageBox::Yes | QMessageBox::No,
						QMessageBox::No );
					if( ans != QMessageBox::Yes )
					{
						Start_Snapshot_Tag = "";
						Start_Cancelled_By_User = true;
						return false;
					}
				}
				else if( ! vk_gpu.isEmpty() )
				{
					AQDebug( "bool Virtual_Machine::Start()",
					         QStringLiteral( "WSL accelerated Vulkan GPU: %1" ).arg( vk_gpu ) );
				}
				else
				{
					AQDebug( "bool Virtual_Machine::Start()",
					         QStringLiteral( "Native Mesa Dozen ICD present; skipping vulkaninfo GPU warning" ) );
				}
			}
			// Ensure script-mode quoting cannot leak into argv launch
			Build_QEMU_Args_for_Script_Mode = false;
			QStringList wsl_args = Build_WSL_Launch_Args( distro, linux_qemu, qemu_args );
			// Guest channels become Unix sockets inside WSL. The Windows named
			// pipe names stored earlier are not usable from this host process.
			Guest_Agent_Socket.clear();
			Guest_Files_Socket.clear();
			AQDebug( "bool Virtual_Machine::Start()",
			         QString( "Starting via WSL: wsl.exe %1" ).arg( wsl_args.join( " " ) ) );
			QEMU_Process->start( WSL_Program(), wsl_args );
			if( ! QEMU_Process->waitForStarted( 20000 ) )
			{
				if( QEMU_Process->state() != QProcess::NotRunning )
				{
					QEMU_Process->kill();
					QEMU_Process->waitForFinished( 3000 );
				}
				if( ! bin_path.isEmpty() && QFile::exists( bin_path ) )
				{
					AQGraphic_Warning( tr( "WSL" ),
						tr( "Failed to start QEMU via WSL:\n%1\n\n"
						    "Starting the Windows QEMU from this AQEMU package instead." )
							.arg( QEMU_Process->errorString() ) );
					WSL_Runtime = false;
					goto start_bundled_qemu;
				}
				AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
				                 tr( "Failed to start QEMU via WSL:\n%1" )
				                     .arg( QEMU_Process->errorString() ), false );
				Start_Snapshot_Tag = "";
				return false;
			}
			AQ_Bind_Qemu_Lifetime( QEMU_Process );
			AQ_Lab_After_Start( this, QEMU_Process );
		}
		else
#endif
		{
		start_bundled_qemu:
		AQ_Lab_Adjust_Launch( this, bin_path, nullptr );
		if( ! QFile::exists(bin_path) )
        {
            AQGraphic_Error( "bool Virtual_Machine::Start()", tr("Error!"),
                             tr("Emulator binary not exists! Check path: %1").arg(bin_path), false );
            Start_Snapshot_Tag = "";
            return false;
        }
		else
		{

        // Add VM USB devices to used USB list
        if( USB_Ports.count() > 0 )
        {
            foreach( VM_USB usb_dev, USB_Ports )
                System_Info::Add_To_Used_USB_List( usb_dev );
        }

        QStringList qemu_args = this->Build_QEMU_Args();
        if( qemu_args.isEmpty() )
        {
            Start_Snapshot_Tag = "";
            return false;
        }
        AQ_Lab_Adjust_Launch( this, bin_path, &qemu_args );
        AQWarning( "bool Virtual_Machine::Start()",
                 QString( "Starting: \"%1\" %2" ).arg( bin_path, qemu_args.join( " " ) ) );
#if defined(Q_OS_WIN32)
        QProcessEnvironment env = QEMU_Process->processEnvironment();
        if( env.isEmpty() ) env = QProcessEnvironment::systemEnvironment();
        const QString binDir = QDir::toNativeSeparators( QFileInfo( bin_path ).absolutePath() );
        const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
        const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
        const QString msysPaths = AQ_Msys_Bin_Path();
        env.insert( QStringLiteral( "PATH" ), binDir + QLatin1Char( ';' ) + appDir + QLatin1Char( ';' ) + msysPaths + QLatin1Char( ';' ) + curPath );
        if( Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
        {
            // -vga none means AQEMU's VNC widget never receives a framebuffer.
            // The Windows binary presents through its own Vulkan window.
            // This exe reads REIMS_VGPU_LOG / TRACE / STATS. It does not read
            // REIMS_VGPU_BACKEND or RUST_LOG.
            env.insert( QStringLiteral( "REIMS_VGPU_WINDOW" ), QStringLiteral( "1" ) );
            env.insert( QStringLiteral( "REIMS_VGPU_LOG" ), QStringLiteral( "1" ) );
            env.insert( QStringLiteral( "REIMS_VGPU_TRACE" ), QStringLiteral( "1" ) );
            env.insert( QStringLiteral( "REIMS_VGPU_STATS" ), QStringLiteral( "1" ) );
            QFile::remove( QDir( AQEMU_User_Data_Dir() ).filePath( QStringLiteral( "reims-vgpu.log" ) ) );
        }
        QEMU_Process->setProcessEnvironment( env );
#endif
        QEMU_Process->setWorkingDirectory( AQ_QEMU_Process_Work_Dir() );
        QEMU_Process->start( bin_path, qemu_args );
		if( ! QEMU_Process->waitForStarted( 15000 ) )
		{
			if( QEMU_Process->state() != QProcess::NotRunning )
			{
				QEMU_Process->kill();
				QEMU_Process->waitForFinished( 3000 );
			}
#ifdef Q_OS_WIN32
			if( ! WSL_Runtime && ! wsl_fallback_attempted && WSL_Is_Available( true ) )
			{
				AQGraphic_Warning( tr( "Windows QEMU" ),
					tr( "Failed to start the Windows QEMU:\n%1\n\nTrying WSL instead." )
						.arg( QEMU_Process->errorString() ) );
				wsl_fallback_attempted = true;
				wsl_launch_is_fallback = true;
				WSL_Runtime = true;
				goto start_wsl_qemu;
			}
#endif
			AQGraphic_Error( "bool Virtual_Machine::Start()", tr( "Error!" ),
			                 tr( "Failed to start QEMU:\n%1" )
			                     .arg( QEMU_Process->errorString() ), false );
			Start_Snapshot_Tag = "";
			return false;
		}
		AQ_Bind_Qemu_Lifetime( QEMU_Process );
		AQ_Lab_After_Start( this, QEMU_Process );
		}
		}
    }

    // Do NOT Start CPU
    if( ! Start_CPU )
        Set_State( VM::VMS_Pause );

    // VNC Password
    if( VNC && VNC_Password )
    {
        Execute_Emu_Ctl_Command( "change vnc password" );
    }

    if( Load_Mode )
    {
        connect( this, SIGNAL(Ready_StdOut(const QString&)),
                 this, SLOT(Started_Booting(const QString&)) );

        Send_Emulator_Command( "info vnc\n" );
    }

    // Init Emulator Control Window
    if( Emu_Ctl->First_Start == false )
    {
        delete Emu_Ctl;

        Emu_Ctl = new Emulator_Control_Window();

        QObject::connect( Emu_Ctl, SIGNAL(Ready_Read_Command(QString)),
                          this, SLOT(Execute_Emu_Ctl_Command(QString)) );
    }

    Emu_Ctl->Use_Minimal_Size( true );
    Emu_Ctl->Set_Current_VM( this );
    Emu_Ctl->Init();

    // Show vm loading window?
    if( Start_Snapshot_Tag.isEmpty() == false ||
        State == VM::VMS_Saved )
    {
        Show_VM_Load_Window();
    }

    lab_companions.keep = true;
    return true;
}

bool Virtual_Machine::Take_Start_Cancelled_By_User()
{
	const bool cancelled = Start_Cancelled_By_User;
	Start_Cancelled_By_User = false;
	return cancelled;
}

bool Virtual_Machine::Start()
{
	Start_Cancelled_By_User = false;
    if ( Start_impl() )
    {
        // VNC Password
        if( Use_VNC_Password() )
        {
            VNC_Password_Window vnc_pas_win;

            if( vnc_pas_win.exec() == QDialog::Accepted )
                Set_VNC_Password( vnc_pas_win.Get_Password() );
        }
        return true;
    }

    Clear_WSL_Runtime();
    return false;
}

void Virtual_Machine::Pause()
{
	switch( State )
	{
		case VM::VMS_Pause:
			Send_Emulator_Command( "c\n" );
			Set_State( VM::VMS_Running );
			break;
			
		case VM::VMS_Running:
			Send_Emulator_Command( "stop\n" );
			Set_State( VM::VMS_Pause );
			break;
			
		default:
			AQDebug( "void Virtual_Machine::Pause()",
					 "Default Section!" );
			break;
	}
}

void Virtual_Machine::Stop()
{
	if( State == VM::VMS_Saved )
	{
		Set_State( VM::VMS_Power_Off, true );
		return;
	}

	User_Requested_Power_Off = true;
	AQ_Lab_Stop_Companions( this );

	if( QMP && QMP->Is_Connected() )
		QMP->Quit_QEMU();
	else
		Send_Emulator_Command( "quit\n" );

	// Monitor/QMP quit often fails (socket not connected) and left orphan QEMU
	// processes that kept the disk locked ? force-kill after a short grace period.
	// Track the PID so a later Start() cannot be killed by this timer.
	QEMU_Kill_Target_Pid = ( QEMU_Process && QEMU_Process->state() != QProcess::NotRunning )
	                       ? QEMU_Process->processId()
	                       : 0;
	if( QEMU_Kill_Target_Pid > 0 )
		QTimer::singleShot( 1200, this, SLOT(Force_Kill_QEMU()) );
}

void Virtual_Machine::Force_Kill_QEMU()
{
	if( ! QEMU_Process || QEMU_Kill_Target_Pid <= 0 )
		return;

	// A new QEMU may have started since Stop() ? never kill that process.
	if( QEMU_Process->state() == QProcess::NotRunning ||
	    QEMU_Process->processId() != QEMU_Kill_Target_Pid )
	{
		QEMU_Kill_Target_Pid = 0;
		return;
	}

	AQWarning( "Virtual_Machine::Force_Kill_QEMU()",
	           "QEMU still running after quit ? terminating process" );
	// Never waitForFinished here ? it freezes the UI / session teardown.
	QEMU_Process->terminate();
	QTimer::singleShot( 2000, this, SLOT(Force_Kill_QEMU_Hard()) );
}

void Virtual_Machine::Force_Kill_QEMU_Hard()
{
	if( ! QEMU_Process || QEMU_Kill_Target_Pid <= 0 )
		return;

	if( QEMU_Process->state() == QProcess::NotRunning ||
	    QEMU_Process->processId() != QEMU_Kill_Target_Pid )
	{
		QEMU_Kill_Target_Pid = 0;
		return;
	}

	AQWarning( "Virtual_Machine::Force_Kill_QEMU_Hard()",
	           "QEMU did not exit after terminate ? killing process" );
	QEMU_Process->kill();
	QEMU_Kill_Target_Pid = 0;
	// wsl.exe can die while Linux qemu-system keeps the disk locked
	Kill_Orphan_QEMU_Using_Disks();
	// State / session exit come from QEMU_Finished when the process actually dies.
}

void Virtual_Machine::Destroy_QEMU()
{
	User_Requested_Power_Off = true;
	AQ_Lab_Stop_Companions( this );
	if( QEMU_Process && QEMU_Process->state() != QProcess::NotRunning )
	{
		QEMU_Process->kill();
		QEMU_Process->waitForFinished( 4000 );
	}
	Kill_Orphan_QEMU_Using_Disks();
}

void Virtual_Machine::Kill_Orphan_QEMU_Using_Disks()
{
	// Collect disk paths this VM uses so we can kill stray qemu processes
	// that still have the image open (common after a failed quit on Windows).
	QStringList disks;
	auto add_disk = [ &disks ]( const QString &path )
	{
		const QString n = AQ_Normalize_File_Path( path );
		if( n.isEmpty() )
			return;
		const QString native = QDir::toNativeSeparators( n );
		if( ! disks.contains( native, Qt::CaseInsensitive ) )
			disks << native;
	};

	if( HDA.Get_Enabled() ) add_disk( HDA.Get_File_Name() );
	if( HDB.Get_Enabled() ) add_disk( HDB.Get_File_Name() );
	if( HDC.Get_Enabled() ) add_disk( HDC.Get_File_Name() );
	if( HDD.Get_Enabled() ) add_disk( HDD.Get_File_Name() );
	add_disk( OpenCore_Boot_Path );
	add_disk( Mac_Recovery_Image_Path );
	add_disk( UEFI_VARS_File );
	for( int i = 0; i < Storage_Devices.count(); ++i )
	{
		const QString p = Storage_Devices[i].Get_File_Path();
		if( ! p.isEmpty() ) add_disk( p );
	}

	if( disks.isEmpty() )
		return;

#ifdef Q_OS_WIN32
	QStringList basenames;
	QStringList escaped_bases;
	for( const QString &d : disks )
	{
		const QString base = QFileInfo( d ).fileName();
		if( base.isEmpty() || basenames.contains( base ) )
			continue;
		basenames << base;
		QString e = base;
		e.replace( '\'', "''" );
		escaped_bases << e;
	}

	// PowerShell: Windows qemu-system-*.exe, and wsl.exe clients whose command
	// line names one of this VM's disks. Killing wsl.exe does not kill the
	// Linux qemu (it is reparented to init), so that sweep is below.
	QStringList escaped;
	for( const QString &d : disks )
	{
		QString e = d;
		e.replace( '\'', "''" );
		escaped << e;
	}

	const QString ps =
		"$disks=@('" + escaped.join( "','" ) + "');"
		"$names=@('" + escaped_bases.join( "','" ) + "');"
		"Get-CimInstance Win32_Process | Where-Object { $_.Name -like 'qemu-system*' -or $_.Name -eq 'wsl.exe' } | ForEach-Object {"
		"  $cl=$_.CommandLine; if(-not $cl){return};"
		"  $hit=$false;"
		"  foreach($d in $disks){ if($d -and $cl -like ('*'+$d+'*')){ $hit=$true; break } }"
		"  if(-not $hit){ foreach($b in $names){ if($b -and $cl -like ('*'+$b+'*')){ $hit=$true; break } } }"
		"  if($hit){ Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"
		"}";

	QProcess killer;
	killer.start( "powershell", QStringList() << "-NoProfile" << "-Command" << ps );
	killer.waitForFinished( 8000 );
	if( killer.exitCode() != 0 )
	{
		AQWarning( "Virtual_Machine::Kill_Orphan_QEMU_Using_Disks()",
		           "Orphan QEMU cleanup returned " + QString::number( killer.exitCode() ) );
	}

	if( basenames.isEmpty() || ! WSL_Is_Available( false ) )
		return;

	const QString script = QDir( QDir::tempPath() ).filePath( QStringLiteral( "aqemu-kill-qemu.py" ) );
	{
		QFile py( script );
		if( py.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
		{
			py.write(
				"import os, signal, sys\n"
				"needles = [n.encode() for n in sys.argv[1:] if n]\n"
				"for name in os.listdir('/proc'):\n"
				"    if not name.isdigit():\n"
				"        continue\n"
				"    pid = int(name)\n"
				"    if pid <= 1 or pid == os.getpid():\n"
				"        continue\n"
				"    try:\n"
				"        cmd = open('/proc/%s/cmdline' % name, 'rb').read().replace(b'\\0', b' ')\n"
				"    except OSError:\n"
				"        continue\n"
				"    if b'qemu-system' not in cmd:\n"
				"        continue\n"
				"    if needles and not any(n in cmd for n in needles):\n"
				"        continue\n"
				"    try:\n"
				"        os.kill(pid, signal.SIGKILL)\n"
				"    except OSError:\n"
				"        pass\n" );
		}
	}
	const QString wsl_script = Windows_Path_To_WSL( QDir::toNativeSeparators( script ) );
	if( wsl_script.isEmpty() )
		return;

	QSettings wsl_set;
	const QString distro = wsl_set.value( QStringLiteral( "WSL_Launch/Distro" ),
		QString() ).toString().trimmed();
	QStringList wsl_args;
	if( ! distro.isEmpty() )
		wsl_args << QStringLiteral( "-d" ) << distro;
	wsl_args << QStringLiteral( "-u" ) << QStringLiteral( "root" )
	         << QStringLiteral( "-e" )
	         << QStringLiteral( "python3" )
	         << wsl_script
	         << basenames;

	QProcess wsl_killer;
	wsl_killer.start( WSL_Program(), wsl_args );
	if( ! wsl_killer.waitForFinished( 15000 ) )
	{
		wsl_killer.kill();
		wsl_killer.waitForFinished( 2000 );
		AQWarning( "Virtual_Machine::Kill_Orphan_QEMU_Using_Disks()",
		           QStringLiteral( "WSL QEMU cleanup timed out" ) );
	}
#elif defined(Q_OS_UNIX) && !defined(Q_OS_DARWIN)
	for( const QString &d : disks )
	{
		if( d.isEmpty() )
			continue;
		QProcess fuser;
		fuser.start( QStringLiteral( "fuser" ), QStringList() << d );
		if( fuser.waitForFinished( 2000 ) )
		{
			const QString out = QString::fromUtf8( fuser.readAllStandardOutput() ) +
			                    QString::fromUtf8( fuser.readAllStandardError() );
			const QStringList tokens = out.split( QRegularExpression( QStringLiteral( "\\s+" ) ), QString::SkipEmptyParts );
			for( const QString &tok : tokens )
			{
				bool ok = false;
				pid_t pid = tok.toInt( &ok );
				if( ! ok || pid <= 1 )
					continue;
				QFile cmdFile( QStringLiteral( "/proc/%1/cmdline" ).arg( pid ) );
				if( cmdFile.open( QIODevice::ReadOnly ) )
				{
					const QString cmdline = QString::fromUtf8( cmdFile.readAll() );
					cmdFile.close();
					if( cmdline.contains( QLatin1String( "qemu-system" ), Qt::CaseInsensitive ) )
					{
						kill( pid, SIGTERM );
					}
				}
			}
		}
	}
#else
	Q_UNUSED( disks );
#endif
}

void Virtual_Machine::Shutdown()
{
    /*if( State == VM::VMS_Saved )
        Set_State( VM::VMS_Power_Off, true );
    else*/
	if( QMP && QMP->Is_Connected() )
		QMP->System_Powerdown();
	else
		Send_Emulator_Command( "system_powerdown\n" );
}

void Virtual_Machine::Reset()
{
	if( State == VM::VMS_Saved )
	{
		Start_Snapshot_Tag = "";
		Set_State( VM::VMS_Power_Off, true );
		Start();
	}
	else if( QMP && QMP->Is_Connected() )
	{
		QMP->System_Reset();
	}
	else
	{
		Send_Emulator_Command( "system_reset\n" );
	}
}

void Virtual_Machine::Save_VM_State()
{
	Save_VM_State( "aqemu_save", true );
}

void Virtual_Machine::Save_VM_State( const QString &tag, bool quit )
{
	Show_VM_Save_Window();
	Quit_Before_Save = quit;
	
	if( Settings.value("Use_Screenshot_for_OS_Logo", "yes").toString() == "yes" )
	{
		QString scrn_file = AQ_File_Beside_VM( VM_XML_File_Path, Get_FS_Compatible_VM_Name( Machine_Name ) );
		if( Take_Screenshot(scrn_file, 64, 64) ) Screenshot_Path = scrn_file;
	}
	
	Send_Emulator_Command( qPrintable("savevm " + tag + "\n") );
	
	connect( this, SIGNAL(Ready_StdOut(const QString&)),
			 this, SLOT(Suspend_Finished(const QString&)) );
}

void Virtual_Machine::Load_VM_State( const QString &tag )
{
	Show_VM_Load_Window();
	
	connect( this, SIGNAL(Ready_StdOut(const QString&)),
			 this, SLOT(Resume_Finished(const QString&)) );
	
	Send_Emulator_Command( qPrintable("loadvm " + tag + "\n") );
}

bool Virtual_Machine::Start_Snapshot( const QString &tag )
{
	Start_Snapshot_Tag = tag;
	
	return Start();
}

void Virtual_Machine::Delete_Snapshot( const QString &tag )
{
	Send_Emulator_Command( qPrintable("delvm " + tag + "\n") );
}

const QString &Virtual_Machine::Get_UID() const
{
	return UID;
}

void Virtual_Machine::Set_UID( const QString &uid )
{
	UID = uid;
}

void Virtual_Machine::Show_Emu_Ctl_Win()
{
	Emu_Ctl->show();
	Emu_Ctl->raise();
	Emu_Ctl->activateWindow();
}

void Virtual_Machine::Show_Monitor_Window()
{
    Emu_Ctl->Show_Monitor();
}

void Virtual_Machine::Hide_Emu_Ctl_Win()
{
	Emu_Ctl->Set_Show_Close_Warning( false );
	Emu_Ctl->close();
}

void Virtual_Machine::Update_Removable_Devices_List()
{
	Removable_Devices_List.clear();
	Update_Removable_Devices_Mode = true;
	
	Send_Emulator_Command( "info block\n" );
}

const QString &Virtual_Machine::Get_Removable_Devices_List() const
{
	return Removable_Devices_List;
}

void Virtual_Machine::Show_Error_Log_Window()
{
	if( ! QEMU_Error_Win )
	{
		QWidget *parent = QApplication::activeWindow();
		QEMU_Error_Win = new Error_Log_Window( parent );
		QEMU_Error_Win->setAttribute( Qt::WA_QuitOnClose, false );
	}

	QEMU_Error_Win->setWindowTitle( tr( "QEMU Error Log" ) + " (" + Machine_Name + ")" );
	QEMU_Error_Win->setWindowModality( Qt::NonModal );
	QEMU_Error_Win->show();
	QEMU_Error_Win->raise();
	QEMU_Error_Win->activateWindow();
}

void Virtual_Machine::Show_QEMU_Error( const QString &err_str )
{
	if( err_str.simplified().isEmpty() )
		return;

	if( ! QEMU_Error_Win )
	{
		QWidget *parent = QApplication::activeWindow();
		QEMU_Error_Win = new Error_Log_Window( parent );
		QEMU_Error_Win->setAttribute( Qt::WA_QuitOnClose, false );
	}

	QEMU_Error_Win->Add_to_Log( err_str );

	if( AQ_Debug_Control_Active() ||
	    Settings.value( "No_Show_Error_Log_Forever", "no" ).toString() == "yes" ||
	    QEMU_Error_Win->No_Show_Before_AQEMU_Restart() == true ||
	    QEMU_Error_Win->No_Show_Before_VM_Restart() == true ||
	    QEMU_Error_Win->No_Show_Deprecated_Options_Error() == true )
	{
		AQDebug( "void Virtual_Machine::Show_QEMU_Error( const QString &err_str )",
		         "Error Log Window Not Shown" );
		return;
	}

	Show_Error_Log_Window();
}

void Virtual_Machine::Hide_QEMU_Error_Log()
{
    if ( QEMU_Error_Win )
    {
    	QEMU_Error_Win->close();
    }
}

void Virtual_Machine::Show_VM_Load_Window()
{
	QDesktopWidget *des_widget = new QDesktopWidget();
	QRect re = des_widget->screenGeometry( des_widget->primaryScreen() );
	
	Load_VM_Window = new QWidget();
	
	QLabel *load_label;
	
	Load_VM_Window->setWindowTitle( tr("Loading...") );
	load_label = new QLabel( tr("Loading Virtual Machine. Please wait...") );
	
	QHBoxLayout *h_layout = new QHBoxLayout();
	h_layout->addWidget( load_label );
	Load_VM_Window->setLayout( h_layout );
	
	Load_VM_Window->move( re.height() / 2, re.width() / 2 );
	Load_VM_Window->show();
}

void Virtual_Machine::Hide_VM_Load_Window()
{
	if( ! Dont_Reinit )
	{
		AQDebug( "void Virtual_Machine::Hide_VM_Load_Window()",
				 "emit Loading_Complete()" );
		//emit Loading_Complete();
	}
	
    if ( Load_VM_Window )
    {
    	Load_VM_Window->close();
        delete Load_VM_Window;
    }
}

void Virtual_Machine::Show_VM_Save_Window()
{
	QDesktopWidget *des_widget = new QDesktopWidget();
	QRect re = des_widget->screenGeometry( des_widget->primaryScreen() );
	
	//Load_VM_Window = new QWidget();
	Save_VM_Window = new QWidget();
	
	QLabel *save_label;
	
	Save_VM_Window->setWindowTitle( tr("Saving...") );
	save_label = new QLabel( tr("Saving Virtual Machine. Please wait...") );
	
	QHBoxLayout *h_layout = new QHBoxLayout();
	h_layout->addWidget( save_label );
	Save_VM_Window->setLayout( h_layout );
	
	Save_VM_Window->move( re.height() / 2, re.width() / 2 );
	Save_VM_Window->show();
}

void Virtual_Machine::Hide_VM_Save_Window()
{
    if ( Save_VM_Window )
    {
    	Save_VM_Window->close();
        delete Save_VM_Window;
    }
}

bool Virtual_Machine::Take_Screenshot( const QString &file_name, int width, int height )
{
	if( ! (State == VM::VMS_Running || State == VM::VMS_Pause) )
	{
		AQError( "bool Virtual_Machine::Take_Screenshot( const QString &file_name, int width, int height )",
				 "VM Not Running, Cannot Create Screenshot!" );
		return false;
	}
	
	Execute_Emu_Ctl_Command( "screendump \"" + file_name + "\"" );
	
	#ifdef Q_OS_WIN32
	Sleep( 100 );
	#else
	QTest::qWait( 100 );
	#endif

	QImage im = QImage();
	
	bool load_ok = false;
	
	// Time for creating screenshot
	for( int wx = 0; wx < 10; ++wx )
	{
		if( im.load(file_name) )
		{
			load_ok = true;
			break;
		}
		
		#ifdef Q_OS_WIN32
		Sleep( 100 );
		#else
		QTest::qWait( 100 );
		#endif
	}
	
	// Loading Complete?
	if( load_ok == false)
	{
		AQError( "bool Virtual_Machine::Take_Screenshot( const QString &file_name, int width, int height )",
				 "Cannot Load Screenshot File!" );
		return false;
	}
	
	// delete tmp file
	if( ! QFile::remove(file_name) )
	{
		AQError( "bool Virtual_Machine::Take_Screenshot( const QString &file_name, int width, int height )",
				 "Cannot Remove Temp Screenshot File!" );
		return false;
	}
	
	// Default save format
	QString fmt = Settings.value( "Screenshot_Save_Format", "PNG" ).toString();
	
	// OS Icon Mode?
	if( width > 0 && height > 0 )
	{
		im = im.scaled( width, height, Qt::KeepAspectRatio, Qt::SmoothTransformation );
		fmt = "PNG";
		
		// 64x64 Mode
		QImage im2 = QImage( width, height, QImage::Format_ARGB32 );
		im2.fill( Qt::transparent );
		
		QSize ms = im2.size() - im.size();
		ms /= 2;
		
		QPainter myp;
		
		myp.begin( &im2 );
		myp.drawImage( QPoint(ms.width(),ms.height()), im );
		
		myp.end();
		
		im = im2;
	}
	
	bool save_ok = false;
	
	if( fmt == "JPEG" )
		save_ok = im.save( file_name, fmt.toLatin1(), Settings.value("Jpeg_Quality", 75).toInt() );
	else
		save_ok = im.save( file_name, fmt.toLatin1() );
	
	if( save_ok )
	{
		return true;
	}
	else
	{
		AQError( "bool Virtual_Machine::Take_Screenshot( const QString &file_name, int width, int height )",
				 "Cannot Save Image!" );
		return false;
	}
}

VM::Machine_Accelerator Virtual_Machine::Get_Machine_Accelerator() const
{
	return Machine_Accelerator;
}

void Virtual_Machine::Set_Machine_Accelerator( VM::Machine_Accelerator accel )
{
	Machine_Accelerator = accel;
}

const Emulator &Virtual_Machine::Get_Emulator() const
{
	return Current_Emulator;
}

void Virtual_Machine::Set_Emulator( const Emulator &emul )
{
	Current_Emulator = emul;
	Update_Current_Emulator_Devices();
}

void Virtual_Machine::Update_Current_Emulator_Devices()
{
	// Apply Emulator Devices List
	if( Current_Emulator.Get_Force_Version() || Current_Emulator.Get_Check_Version() )
	{
		switch( Current_Emulator.Get_Version() )
		{
			case VM::QEMU_2_0:
			case VM::QEMU_2_1:
			case VM::QEMU_2_2:
			case VM::QEMU_2_3:
			case VM::QEMU_2_4:
			case VM::QEMU_2_5:
			case VM::QEMU_2_6:
			case VM::QEMU_7_0:
			case VM::QEMU_8_0:
			case VM::QEMU_9_0:
			case VM::QEMU_10_0:
			case VM::QEMU_11_0:
			case VM::QEMU_11_1:
				Current_Emulator_Devices = System_Info::Emulator_QEMU_2_0[ Computer_Type ];
				break;
				
            /*
			case VM::KVM_2_0:
				Current_Emulator_Devices = System_Info::Emulator_KVM_2_0[ Computer_Type ];
				break; */ //tobgle //FIXME?
	
			default:
				AQError( "void Update_Current_Emulator_Devices()", "Emulator Version Invalid!" );
				break;
		}
	}
	else
	{
		Current_Emulator_Devices = Current_Emulator.Get_Devices()[ Computer_Type ];
	}
	
	// Predefined fallback if devices list does not contain this computer type
	if( Current_Emulator_Devices.System.QEMU_Name.isEmpty() && ! Computer_Type.isEmpty() )
	{
		Current_Emulator_Devices.System.QEMU_Name = Computer_Type;
	}
	System_Info::Normalize_Virt_Arch_Devices( Current_Emulator_Devices );
	QEMU_Probe_Catalog::Merge_Into( Current_Emulator_Devices );

	// Loading Info Complete?
	if( Current_Emulator_Devices.System.QEMU_Name.isEmpty() )
	{
		AQError( "void Update_Current_Emulator_Devices()",
				 QString("Cannot Load Info About This Emulator! Computer_Type: '%1', QEMU_2_0 count: %2, contains target: %3")
				 .arg(Computer_Type)
				 .arg(System_Info::Emulator_QEMU_2_0.count())
				 .arg(System_Info::Emulator_QEMU_2_0.contains(Computer_Type) ? "yes" : "no") );
	}
}

const Available_Devices *Virtual_Machine::Get_Current_Emulator_Devices() const
{
	if( Current_Emulator_Devices.System.QEMU_Name.isEmpty() )
	{
		AQError( "const Virtual_Machine::Available_Devices *Get_Current_Emulator_Devices() const",
				 "Cannot get valid devices!" );
		return new Available_Devices();
	}
	
	return &Current_Emulator_Devices;
}

QString Virtual_Machine::Get_Current_Emulator_Binary_Path( const QString &names ) const
{
	QStringList want;
	const QStringList nl = names.split( " ", QString::SkipEmptyParts );
	for( int i = 0; i < nl.count(); ++i )
	{
		const QString canon = AQ_Canonical_QEMU_Binary_Name( nl.at( i ) );
		if( ! canon.isEmpty() && ! want.contains( canon ) )
			want << canon;
	}
	if( want.isEmpty() )
		return QString();

	QMap<QString, QString> bin_list = Current_Emulator.Get_Binary_Files();
	for( int i = 0; i < want.count(); ++i )
	{
		const QString path = bin_list.value( want.at( i ) );
		if( path.isEmpty() || ! QFile::exists( path ) )
			continue;
		if( ! AQ_Store_May_Use_QEMU_Path( path ) )
			continue;
		return path;
	}

	for( int i = 0; i < want.count(); ++i )
	{
		const QString bundled = AQ_Bundled_QEMU_Binary( want.at( i ) );
		if( ! bundled.isEmpty() )
			return bundled;
	}

	return QString();
}

VM::VM_State Virtual_Machine::Get_State() const
{
	return State;
}

QString Virtual_Machine::Get_State_Text() const
{
    switch (State)
	{
		case VM::VMS_Running:
			return tr("Running");
			
		case VM::VMS_Power_Off:
			return tr("Power Off");
			
		case VM::VMS_Pause:
			return tr("Pause");
			
		case VM::VMS_Saved:
			return tr("Saved");
			
		default:
			return tr("Error!");
	}	
}

void Virtual_Machine::Set_State( VM::VM_State s, bool real_poewer_off )
{
	if( State == s )
		return;

	if( State == VM::VMS_Saved && s == VM::VMS_Power_Off )
	{
		if( ! real_poewer_off ) return;
	}
	
	Old_State = State;
	
	State = s;
	emit State_Changed( this, State );
}

const QString &Virtual_Machine::Get_Machine_Name() const
{
	return Machine_Name;
}

void Virtual_Machine::Set_Machine_Name( const QString &name )
{
	if( name.isEmpty() )
		AQError( "void Virtual_Machine::Set_Machine_Name( const QString &name )",
				 "File name is empty!" );
	else Machine_Name = name;
}

const QString &Virtual_Machine::Get_Icon_Path() const
{
	return Icon_Path;
}

void Virtual_Machine::Set_Icon_Path( const QString &file_name )
{
	if( file_name.isEmpty() )
		AQError( "void Virtual_Machine::Set_Icon_Path( const QString &file_name )",
				 "File name is empty!" );
	else
		Icon_Path = file_name;
}

const QString &Virtual_Machine::Get_Screenshot_Path() const
{
	return Screenshot_Path;
}

void Virtual_Machine::Set_Screenshot_Path( const QString &file_name )
{
	Screenshot_Path = file_name;
}

bool Virtual_Machine::Get_Remove_RAM_Size_Limitation() const
{
	return Remove_RAM_Size_Limitation;
}

void Virtual_Machine::Set_Remove_RAM_Size_Limitation( bool on )
{
	Remove_RAM_Size_Limitation = on;
}

int Virtual_Machine::Get_Memory_Size() const
{
	return Memory_Size;
}

void Virtual_Machine::Set_Memory_Size( int megs )
{
    if( megs > 0 ) Memory_Size = megs;
	else
	{
		AQError( "void Virtual_Machine::Set_Memory_Size( int megs )",
				 "Memory size " + QString::number(megs) + " invalid!" );
	}
}

const QString &Virtual_Machine::Get_Computer_Type() const
{
	return Computer_Type;
}

void Virtual_Machine::Set_Computer_Type( const QString &type )
{
	Computer_Type = type;
}

const QString &Virtual_Machine::Get_Machine_Type() const
{
	return Machine_Type;
}

void Virtual_Machine::Set_Machine_Type( const QString &type )
{
	Machine_Type = type;
}

const QString &Virtual_Machine::Get_CPU_Type() const
{
	return CPU_Type;
}

void Virtual_Machine::Set_CPU_Type( const QString &type )
{
	CPU_Type = type;
}

VM::SMP_Options Virtual_Machine::Get_SMP() const
{
	return SMP;
}

void Virtual_Machine::Set_SMP( const VM::SMP_Options &smp )
{
	SMP = smp;
}

int Virtual_Machine::Get_SMP_CPU_Count() const
{
	return SMP.SMP_Count;
}

void Virtual_Machine::Set_SMP_CPU_Count( int count )
{
	SMP.SMP_Count = count;
}

const QString &Virtual_Machine::Get_Keyboard_Layout() const
{
	return Keyboard_Layout;
}

void Virtual_Machine::Set_Keyboard_Layout( const QString &kl )
{
	Keyboard_Layout = kl;
}

VM::Sound_Cards Virtual_Machine::Get_Audio_Cards() const
{
	return Audio_Card;
}

void Virtual_Machine::Set_Audio_Cards( VM::Sound_Cards card )
{
	Audio_Card = card;
}

const QString &Virtual_Machine::Get_Video_Card() const
{
	return Video_Card;
}

void Virtual_Machine::Set_Video_Card( const QString &card )
{
	Video_Card = System_Info::Sanitize_Video_Card( Computer_Type, card, Machine_Type );
}

bool Virtual_Machine::Is_Legacy_Windows_Text_Mode_Guest() const
{
	const QString n = Machine_Name;
	static const char *const needles[] = {
		"Windows XP", "Windows 2000", "Windows 95", "Windows 98", "Windows ME",
		"Windows NT", "Windows 3.", "Windows 1.", "Windows 2.",
		"MS-DOS", "PC DOS", "DR-DOS",
		"Server 2000", "Server 2003",
		"OS/2", "OS2", "eComStation", "ArcaOS",
		"ReactOS"
	};
	for( size_t i = 0; i < sizeof( needles ) / sizeof( needles[0] ); ++i )
	{
		if( n.contains( QLatin1String( needles[i] ), Qt::CaseInsensitive ) )
			return true;
	}
	return false;
}

bool Virtual_Machine::Is_Windows_XP_Family() const
{
	const QString n = Machine_Name;
	return n.contains( QLatin1String( "Windows XP" ), Qt::CaseInsensitive ) ||
	       n.contains( QLatin1String( "Windows 2000" ), Qt::CaseInsensitive ) ||
	       n.contains( QLatin1String( "Server 2000" ), Qt::CaseInsensitive ) ||
	       n.contains( QLatin1String( "Server 2003" ), Qt::CaseInsensitive );
}

bool Virtual_Machine::Prefer_Native_VGA_Window() const
{
#ifdef Q_OS_WIN32
	// Reims / Inferno frames are shown via AQEMU embed (VNC), not QEMU SDL/GTK.
	if( Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
		return false;
	if( AQ_Is_Apple_SoC_VM( this ) )
		return false;
#endif
	const QString mode = Display_Window_Mode.trimmed().toLower();
	if( mode != QLatin1String( "native" ) )
		return false;

#ifdef Q_OS_WIN32
	// spice-app is not a window here: the spice server exits with
	// "Failed to open SPICE sockets". Without gtk or sdl, show the guest
	// in AQEMU over a normal SPICE TCP port.
	{
		const QString bin = Get_Current_Emulator_Binary_Path( Computer_Type );
		const QStringList avail = AQ_QEMU_List_Display_Backends( bin );
		const bool has_window =
			avail.contains( QLatin1String( "sdl" ) ) ||
			avail.contains( QLatin1String( "gtk" ) );
		const QString db = Display_Backend.trimmed().toLower();
		if( ! has_window || db == QLatin1String( "spice-app" ) )
			return false;
	}
#endif

	return true;
}

void Virtual_Machine::Ensure_Windows_XP_Family_Defaults()
{
	if( ! Is_Windows_XP_Family() )
		return;

	// Match wizard + proven Windows_XP.aqemu settings.
	if( Video_Card.compare( QLatin1String( "std" ), Qt::CaseInsensitive ) != 0 )
		Set_Video_Card( QStringLiteral( "std" ) );

	if( SMP.SMP_Count != 1 )
		Set_SMP_CPU_Count( 1 );

	if( CPU_Type.trimmed().isEmpty() ||
	    CPU_Type.contains( QLatin1String( "host" ), Qt::CaseInsensitive ) ||
	    CPU_Type.contains( QLatin1String( "max" ), Qt::CaseInsensitive ) ||
	    CPU_Type.contains( QLatin1String( "qemu64" ), Qt::CaseInsensitive ) ||
	    CPU_Type.contains( QLatin1String( "qemu32" ), Qt::CaseInsensitive ) )
		Set_CPU_Type( QStringLiteral( "pentium3" ) );

	Use_ACPI( false );
	Use_Check_FDD_Boot_Sector( false );

	// WHPX (and HVF/NVMM) disable SMM. QEMU 9.1+ then hides VGA text RAM
	// (0xa0000) ? XP setup blacks out after "inspecting hardware" over VNC/SPICE
	// (gitlab.com/qemu-project/qemu/-/issues/2608). Pure TCG keeps SMM/text mode.
	Use_Force_TCG( true );
	Set_Machine_Accelerator( VM::TCG );

	if( Mouse_Type.trimmed().isEmpty() ||
	    Mouse_Type.contains( QLatin1String( "tablet" ), Qt::CaseInsensitive ) ||
	    Mouse_Type.contains( QLatin1String( "virtio" ), Qt::CaseInsensitive ) )
	{
		Set_Mouse_Type( QStringLiteral( "ps2" ) );
		Set_Mouse_USB_Controller( QStringLiteral( "uhci" ) );
		Set_Mouse_USB_Version( 1 );
	}

	// XP setup has no VirtIO drivers - disk must be IDE or setup sees "no hard disks".
	if( HDA.Get_Enabled() )
	{
		VM_Native_Storage_Device native = HDA.Get_Native_Device();
		native.Use_Interface( true );
		native.Set_Interface( VM::DI_IDE );
		if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
		{
			native.Use_File_Path( true );
			native.Set_File_Path( HDA.Get_File_Name() );
		}
		HDA.Set_Native_Device( native );
	}

	const QString vapic = QStringLiteral( "-global apic.vapic=off" );
	QString args = Additional_Args.trimmed();
	if( ! args.contains( QLatin1String( "apic.vapic=off" ), Qt::CaseInsensitive ) )
	{
		if( args.isEmpty() )
			Set_Additional_Args( vapic );
		else
			Set_Additional_Args( args + QLatin1Char( ' ' ) + vapic );
	}
}

void Virtual_Machine::Ensure_OS2_Family_Defaults()
{
	const QString n = Machine_Name;
	const bool os2 =
		n.contains( QLatin1String( "OS/2" ), Qt::CaseInsensitive ) ||
		n.contains( QLatin1String( "OS2" ), Qt::CaseInsensitive ) ||
		n.contains( QLatin1String( "eComStation" ), Qt::CaseInsensitive ) ||
		n.contains( QLatin1String( "ArcaOS" ), Qt::CaseInsensitive );
	if( ! os2 )
		return;

	Use_ACPI( false );
	Use_Check_FDD_Boot_Sector( false );
	Use_Force_TCG( true );
	Set_Machine_Accelerator( VM::TCG );
	if( SMP.SMP_Count != 1 )
		Set_SMP_CPU_Count( 1 );
	if( CPU_Type.trimmed().isEmpty() ||
	    CPU_Type.contains( QLatin1String( "host" ), Qt::CaseInsensitive ) ||
	    CPU_Type.contains( QLatin1String( "max" ), Qt::CaseInsensitive ) )
		Set_CPU_Type( QStringLiteral( "pentium3" ) );
	Set_Mouse_Type( QStringLiteral( "ps2" ) );
	if( Video_Card.trimmed().isEmpty() )
		Set_Video_Card( QStringLiteral( "cirrus" ) );

	// LVM.DLL Error 9 during Warp install is typical with VirtIO disks.
	if( HDA.Get_Enabled() )
	{
		VM_Native_Storage_Device native = HDA.Get_Native_Device();
		native.Use_Interface( true );
		native.Set_Interface( VM::DI_IDE );
		if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
		{
			native.Use_File_Path( true );
			native.Set_File_Path( HDA.Get_File_Name() );
		}
		HDA.Set_Native_Device( native );
	}
}

void Virtual_Machine::Ensure_ReactOS_Defaults()
{
	if( ! Machine_Name.contains( QLatin1String( "ReactOS" ), Qt::CaseInsensitive ) )
		return;

	// Official wiki install line: qemu-system-i386, IDE drives, ~1G RAM.
	Use_Check_FDD_Boot_Sector( false );
	Use_Local_Time( true );
	Use_Force_TCG( true );
	Set_Machine_Accelerator( VM::TCG );
	if( SMP.SMP_Count != 1 )
		Set_SMP_CPU_Count( 1 );
	if( CPU_Type.trimmed().isEmpty() ||
	    CPU_Type.contains( QLatin1String( "host" ), Qt::CaseInsensitive ) ||
	    CPU_Type.contains( QLatin1String( "max" ), Qt::CaseInsensitive ) )
		Set_CPU_Type( QStringLiteral( "pentium3" ) );
	if( Machine_Type.trimmed().isEmpty() )
		Set_Machine_Type( QStringLiteral( "pc" ) );
	// std = Bochs VESA; cirrus needs a separate NT driver (wiki CL-54xx page).
	Set_Video_Card( QStringLiteral( "std" ) );
	Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
	Set_Mouse_USB_Controller( QStringLiteral( "uhci" ) );
	Set_Mouse_USB_Version( 1 );
	Use_USB_Hub( true );
	if( Memory_Size < 1024 )
		Set_Memory_Size( 1024 );

	// Single AC97 only - HDA / multiple cards can prevent boot (Installing ReactOS wiki).
	VM::Sound_Cards audio;
	audio.Audio_AC97 = true;
	Set_Audio_Cards( audio );

	if( HDA.Get_Enabled() )
	{
		// Plain -hda matching reactos.org/wiki/QEMU. Native -drive options
		// (especially discard=unmap) have left the qcow2 at ~200KB after
		// "successful" format, then setup hits a breakpoint ASSERT.
		VM_Native_Storage_Device blank;
		HDA.Set_Native_Device( blank );
	}

	// Prefer e1000 (inbox since 0.4.12); leave other cards alone if user set one.
	if( Network_Cards.count() > 0 )
	{
		const QString m = Network_Cards[0].Get_Card_Model();
		if( m.isEmpty() ||
		    m.contains( QLatin1String( "virtio" ), Qt::CaseInsensitive ) )
		{
			VM_Net_Card card = Network_Cards[0];
			card.Set_Card_Model( QStringLiteral( "e1000" ) );
			Set_VM_Network_Card( 0, card );
		}
	}
}

const QString &Virtual_Machine::Get_Display_Resolution() const
{
	return Display_Resolution;
}

void Virtual_Machine::Set_Display_Resolution( const QString &res )
{
	Display_Resolution = res.trimmed().isEmpty() ? QStringLiteral( "native" ) : res.trimmed();
}

const QString &Virtual_Machine::Get_Mouse_Type() const
{
	return Mouse_Type;
}

void Virtual_Machine::Set_Mouse_Type( const QString &type )
{
	const QString t = type.trimmed().toLower();
	Mouse_Type = t.isEmpty() ? QStringLiteral( "ps2" ) : t;
}

const QString &Virtual_Machine::Get_Mouse_USB_Controller() const
{
	return Mouse_USB_Controller;
}

void Virtual_Machine::Set_Mouse_USB_Controller( const QString &ctrl )
{
	const QString c = ctrl.trimmed().toLower();
	Mouse_USB_Controller = c.isEmpty() ? QStringLiteral( "auto" ) : c;
}

int Virtual_Machine::Get_Mouse_USB_Version() const
{
	return Mouse_USB_Version;
}

void Virtual_Machine::Set_Mouse_USB_Version( int ver )
{
	if( ver == 1 || ver == 2 )
		Mouse_USB_Version = ver;
	else
		Mouse_USB_Version = 0;
}

const QString &Virtual_Machine::Get_SPICE_Agent_Mouse() const
{
	return SPICE_Agent_Mouse;
}

void Virtual_Machine::Set_SPICE_Agent_Mouse( const QString &mode )
{
	const QString m = mode.trimmed().toLower();
	if( m == "on" || m == "off" )
		SPICE_Agent_Mouse = m;
	else
		SPICE_Agent_Mouse = QStringLiteral( "default" );
}

const QString &Virtual_Machine::Get_Additional_Args() const
{
	return Additional_Args;
}

void Virtual_Machine::Set_Additional_Args( const QString &aa )
{
	Additional_Args = aa;
}

bool Virtual_Machine::Get_Only_User_Args() const
{
	return Only_User_Args;
}

void Virtual_Machine::Set_Only_User_Args( bool use )
{
	Only_User_Args = use;
}

bool Virtual_Machine::Get_Use_User_Emulator_Binary() const
{
	return Use_User_Emulator_Binary;
}

void Virtual_Machine::Set_Use_User_Emulator_Binary( bool use )
{
	Use_User_Emulator_Binary = use;
}

const QList<VM::Boot_Order> &Virtual_Machine::Get_Boot_Order_List() const
{
	return Boot_Order_List;
}

void Virtual_Machine::Set_Boot_Order_List( QList<VM::Boot_Order> &list )
{
	Boot_Order_List = list;
}

bool Virtual_Machine::Get_Show_Boot_Menu() const
{
	return Show_Boot_Menu;
}

void Virtual_Machine::Set_Show_Boot_Menu( bool use )
{
	Show_Boot_Menu = use;
}

bool Virtual_Machine::Get_Show_Boot_Logo() const
{
	return Show_Boot_Logo;
}

void Virtual_Machine::Set_Show_Boot_Logo( bool use )
{
	Show_Boot_Logo = use;
}

int Virtual_Machine::Get_Boot_Menu_Seconds() const
{
	return Boot_Menu_Seconds;
}

void Virtual_Machine::Set_Boot_Menu_Seconds( int seconds )
{
	if( seconds < 0 )
		seconds = 0;
	if( seconds > 60 )
		seconds = 60;
	Boot_Menu_Seconds = seconds;
}

bool Virtual_Machine::Get_Always_Boot_To_Firmware_Setup() const
{
	return Always_Boot_To_Firmware_Setup;
}

void Virtual_Machine::Set_Always_Boot_To_Firmware_Setup( bool use )
{
	Always_Boot_To_Firmware_Setup = use;
}

bool Virtual_Machine::Get_Boot_To_Firmware_Setup_Once() const
{
	return Boot_To_Firmware_Setup_Once;
}

void Virtual_Machine::Set_Boot_To_Firmware_Setup_Once( bool use )
{
	Boot_To_Firmware_Setup_Once = use;
}

bool Virtual_Machine::Wants_Boot_To_Firmware_Setup() const
{
	return Always_Boot_To_Firmware_Setup || Boot_To_Firmware_Setup_Once;
}

bool Virtual_Machine::Use_Fullscreen_Mode() const
{
	return Fullscreen;
}

void Virtual_Machine::Use_Fullscreen_Mode( bool use )
{
	Fullscreen = use;
}

bool Virtual_Machine::Use_ACPI() const
{
	return ACPI;
}

void Virtual_Machine::Use_ACPI( bool use )
{
	ACPI = use;
}

bool Virtual_Machine::Use_Local_Time() const
{
	return Local_Time;
}

void Virtual_Machine::Use_Local_Time( bool use )
{
	Local_Time = use;
}

bool Virtual_Machine::Use_Snapshot_Mode() const
{
	return Snapshot_Mode;
}

void Virtual_Machine::Use_Snapshot_Mode( bool use )
{
	Snapshot_Mode = use;
}

bool Virtual_Machine::Use_Win2K_Hack() const
{
	return Win2K_Hack;
}

void Virtual_Machine::Use_Win2K_Hack( bool use )
{
	Win2K_Hack = use;
}

bool Virtual_Machine::Use_Start_CPU() const
{
	return Start_CPU;
}

void Virtual_Machine::Use_Start_CPU( bool start )
{
	Start_CPU = start;
}

bool Virtual_Machine::Use_No_Reboot() const
{
	return No_Reboot;
}

void Virtual_Machine::Use_No_Reboot( bool use )
{
	No_Reboot = use;
}

bool Virtual_Machine::Use_No_Shutdown() const
{
	return No_Shutdown;
}

void Virtual_Machine::Use_No_Shutdown( bool use )
{
	No_Shutdown = use;
}

bool Virtual_Machine::Use_Check_FDD_Boot_Sector() const
{
	return Check_FDD_Boot_Sector;
}

void Virtual_Machine::Use_Check_FDD_Boot_Sector( bool use )
{
	Check_FDD_Boot_Sector = use;
}

const VM_Storage_Device &Virtual_Machine::Get_FD0() const
{
	return FD0;
}

void Virtual_Machine::Set_FD0( const VM_Storage_Device &floppy )
{
	FD0 = floppy;
}

const VM_Storage_Device &Virtual_Machine::Get_FD1() const
{
	return FD1;
}

void Virtual_Machine::Set_FD1( const VM_Storage_Device &floppy )
{
	FD1 = floppy;
}

const VM_Storage_Device &Virtual_Machine::Get_CD_ROM() const
{
	return CD_ROM;
}

void Virtual_Machine::Set_CD_ROM( const VM_Storage_Device &cdrom )
{
	CD_ROM = cdrom;
}

const VM_HDD &Virtual_Machine::Get_HDA() const
{
	return HDA;
}

void Virtual_Machine::Set_HDA( const VM_HDD &hdd )
{
	HDA = hdd;
}

const VM_HDD &Virtual_Machine::Get_HDB() const
{
	return HDB;
}

void Virtual_Machine::Set_HDB( const VM_HDD &hdd )
{
	HDB = hdd;
}

const VM_HDD &Virtual_Machine::Get_HDC() const
{
	return HDC;
}

void Virtual_Machine::Set_HDC( const VM_HDD &hdd )
{
	HDC = hdd;
}

const VM_HDD &Virtual_Machine::Get_HDD() const
{
	return HDD;
}

void Virtual_Machine::Set_HDD( const VM_HDD &hdd )
{
	HDD = hdd;
}

const QList<VM_Snapshot> &Virtual_Machine::Get_Snapshots() const
{
	return Snapshots;
}

void Virtual_Machine::Set_Snapshots( const QList<VM_Snapshot> &list )
{
	Snapshots.clear();
	
	for( int sx = 0; sx < list.count(); ++sx )
	{
		Snapshots.append( VM_Snapshot(list[sx]) );
	}
}

void Virtual_Machine::Add_Snapshot( const QString &tag, const QString &name, const QString &desc )
{
	VM_Snapshot tmp;
	
	tmp.Set_Tag( tag );
	tmp.Set_Name( name );
	tmp.Set_Description( desc );
	
	Snapshots.append( tmp );
}

void Virtual_Machine::Add_Snapshot( const VM_Snapshot &snapshot )
{
	Snapshots.append( VM_Snapshot(snapshot) );
}

void Virtual_Machine::Set_Snapshot( int index, const VM_Snapshot &s )
{
	if( index >= 0 && index < Snapshots.count() )
	{
		Snapshots[ index ] = VM_Snapshot( s );
	}
	else
	{
		AQError( "void Virtual_Machine::Set_Snapshot( int index, const VM_Snapshot &s )",
				 "Index == " + QString::number(index) );
	}
}

const QList<VM_Native_Storage_Device> &Virtual_Machine::Get_Storage_Devices_List() const
{
	return Storage_Devices;
}

const QList<VM_Shared_Folder> &Virtual_Machine::Get_Shared_Folders_List() const
{
	return Shared_Folders;
}

void Virtual_Machine::Set_Storage_Devices_List( const QList<VM_Native_Storage_Device> &list )
{
	Storage_Devices.clear();
	
	for( int ix = 0; ix < list.count(); ++ix )
	{
        Storage_Devices.append( VM_Native_Storage_Device(list[ix]) );
	}
}

void Virtual_Machine::Set_Shared_Folders_List( const QList<VM_Shared_Folder> &list )
{
	Shared_Folders.clear();
	
	for( int ix = 0; ix < list.count(); ++ix )
	{
		Shared_Folders.append( VM_Shared_Folder(list[ix]) );
	}
}

const VM_Native_Storage_Device &Virtual_Machine::Get_Storage_Device( int index ) const
{
	if( index < 0 || index > Storage_Devices.count() )
	{
		// FIXME message
        VM_Native_Storage_Device *empty_dev = new VM_Native_Storage_Device();
		return *empty_dev;
	}
	
	return Storage_Devices[ index ];
}

void Virtual_Machine::Set_Storage_Device( int index, const VM_Native_Storage_Device &device )
{
	if( index < 0 || index > Storage_Devices.count() )
	{
		// FIXME message
		return;
	}
	
	Storage_Devices[ index ] = device;
}

const QString &Virtual_Machine::Get_SMB_Directory() const
{
	return SMB_Directory;
}

void Virtual_Machine::Set_SMB_Directory( const QString &dir )
{
	SMB_Directory = dir;
}

const QString &Virtual_Machine::Get_TFTP_Prefix() const
{
	return TFTP_Prefix;
}

void Virtual_Machine::Set_TFTP_Prefix( const QString &p )
{
	TFTP_Prefix = p;
}

const QList<VM_Net_Card> &Virtual_Machine::Get_Network_Cards() const
{
	return Network_Cards;
}

void Virtual_Machine::Set_Network_Cards( const QList<VM_Net_Card> &cards )
{
	Network_Cards = cards;
}

const QList<VM_Net_Card_Native> &Virtual_Machine::Get_Network_Cards_Nativ() const
{
	return Network_Cards_Nativ;
}

void Virtual_Machine::Set_Network_Cards_Nativ( const QList<VM_Net_Card_Native> &cards )
{
	Network_Cards_Nativ = cards;
}

const VM_Net_Card &Virtual_Machine::Get_Network_Card( int index ) const
{
	if( index >= 0 && index < Network_Cards.count() )
	{
		return Network_Cards[ index ];
	}
	else
	{
		AQError( "VM_Net_Card *Virtual_Machine::Get_Network_Card( int index ) const",
				 "Invalid Index!" );
		return *(new VM_Net_Card());
	}
}

void Virtual_Machine::Set_VM_Network_Card( int index, const VM_Net_Card &nc )
{
	if( index >= 0 && index <= 8 && index < Network_Cards.count() )
	{
		Network_Cards[ index ] = nc;
	}
	else
	{
		AQError( "void Virtual_Machine::Set_VM_Network_Card( int index, VM_Net_Card *nc )",
				 "Invalid Index!" );
	}
}

bool Virtual_Machine::Add_Network_Card( const VM_Net_Card &nc )
{
	if( Network_Cards.count() < 9 )
	{
		Network_Cards.append( VM_Net_Card(nc) );
		return true;
	}
	else
	{
		return false;
	}
}

bool Virtual_Machine::Delete_Network_Card( int ix )
{
	if( ix >= 0 && ix <= 8 )
	{
		Network_Cards.removeAt( ix );
		return true;
	}
	else
	{
		return false;
	}
}

void Virtual_Machine::Clear_Network_Cards_List()
{
	Network_Cards.clear();
}

int Virtual_Machine::Get_Network_Cards_Count() const
{
	return Network_Cards.count();
}

const VM_Redirection &Virtual_Machine::Get_Network_Redirection( int index ) const
{
	if( index >= 0 && index < Network_Redirections.count() )
	{
		return Network_Redirections[ index ];
	}
	else
	{
		AQError( "VM_Redirection *Virtual_Machine::Get_Network_Redirection( int index ) const",
				 "Invalid Index!" );
		return *(new VM_Redirection());
	}
}

void Virtual_Machine::Set_Network_Redirection( int index, const VM_Redirection &r )
{
	if( index >= 0 && index < Network_Redirections.count() )
	{
		Network_Redirections[ index ] = r;
	}
	else
	{
		AQError( "void Virtual_Machine::Set_Network_Redirection( int index, VM_Redirection *r )",
				 "Invalid Index!" );
	}
}

void Virtual_Machine::Add_Network_Redirection( const VM_Redirection &r )
{
	Network_Redirections.append( VM_Redirection(r) );
}

bool Virtual_Machine::Delete_Network_Redirection( int ix )
{
	if( ix >= 0 && ix < Network_Redirections.count() )
	{
		Network_Redirections.removeAt( ix );
		return true;
	}
	else
	{
		return false;
	}
}

int Virtual_Machine::Get_Network_Redirections_Count() const
{
	return Network_Redirections.count();
}

bool Virtual_Machine::Get_Use_Network() const
{
	return Use_Network;
}

void Virtual_Machine::Set_Use_Network( bool use )
{
	Use_Network = use;
}

bool Virtual_Machine::Use_Native_Network() const
{
    return Native_Network;
}

void Virtual_Machine::Use_Native_Network( bool use )
{
    Native_Network = use;
}

bool Virtual_Machine::Get_Use_Redirections() const
{
	return Use_Redirections;
}

void Virtual_Machine::Set_Use_Redirections( bool r )
{
	Use_Redirections = r;
}

const QList<VM_Port> &Virtual_Machine::Get_Serial_Ports() const
{
	return Serial_Ports;
}

void Virtual_Machine::Set_Serial_Ports( const QList<VM_Port> &list )
{
	Serial_Ports = list;
}

const QList<VM_Port> &Virtual_Machine::Get_Parallel_Ports() const
{
	return Parallel_Ports;
}

void Virtual_Machine::Set_Parallel_Ports( const QList<VM_Port> &list )
{
	Parallel_Ports = list;
}
/*
// FIXME WARNING! THIS FUNCTION INCOMPLETE
QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )
{
	// Find Device Name by vendor_id:device_id
	Send_Emulator_Command( "info usbhost\n" );
	QTest::qSleep(200);
	
	QString info_usbhost_res = QEMU_Process->readAll();
	
	if( info_usbhost_res.isEmpty() )
	{
		AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
				 "info_usbhost_res.isEmpty()" );
		return "";
	}
	
	QStringList usbhost_dev_list = info_usbhost_res.split( "\n", QString::SkipEmptyParts );
	
	AQWarning( "IW", "Data: " + info_usbhost_res );
	AQWarning( "IW", "End" );
	
	if( usbhost_dev_list.count() <= 0 )
	{
		AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
				 "usbhost_dev_list.count() <= 0" );
		return "";
	}
	
	// Valid String is: "Class 00: USB device ab12:34cd, USB UPS"
	QRegExp usbhost_dev_reg = QRegExp( ".+([\\da-fA-F]{,4}:[\\da-fA-F]{,4}),\\s+(.+)" );
	
	QString dev_name = "";
	
	for( int ix = 0; ix < usbhost_dev_list.count(); ++ix )
	{
		if( ! usbhost_dev_reg.exactMatch(usbhost_dev_list[ix]) )
		{
			AQDebug( "CM1", usbhost_dev_list[ix] );
			continue;
		}
		
		QStringList info_lines = usbhost_dev_reg.capturedTexts();
		
		if( info_lines.count() <= 1 )
		{
			AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
					 "info_lines.count() <= 1" );
			return "";
		}
		
		// info_lines[1] == ab12:34cd
		// info_lines[2] == USB UPS
		if( info_lines[1] == id )
		{
			dev_name = info_lines[2];
			break;
		}
	}
	
	if( dev_name.isEmpty() )
	{
		AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
				 "dev_name.isEmpty()" );
		return "";
	}
	
	AQWarning( "id == " + id, "name == " + dev_name );
	
	// Find Bus.Address by Device Name
	Send_Emulator_Command( "info usb\n" );
	QTest::qSleep(200);
	QString info_usb_res = QEMU_Process->readAll();
	
	if( info_usb_res.isEmpty() )
	{
		AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
				 "info_usb_res is Empty" );
		return "";
	}
	
	QStringList usb_dev_list = info_usb_res.split( "\n", QString::SkipEmptyParts );
	
	if( usb_dev_list.count() <= 0 )
	{
		AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
				 "usb_dev_list.count() <= 0" );
		return "";
	}
	
	// Valid String is: "Device 0.0, Speed 1.5 Mb/s, Product USB UPS"
	QRegExp usb_dev_reg = QRegExp( "\\s*Device\\s+([\\d]+[.][\\d]+),\\s+Speed\\s+[\\d]+[.][\\d]+\\sMb/s,\\sProduct\\s+(.+)" );
	
	for( int ix = 0; ix < usb_dev_list.count(); ++ix )
	{
		if( ! usb_dev_reg.exactMatch(usb_dev_list[ix]) )
		{
			AQDebug( "CM2", usb_dev_list[ix] );
			continue;
		}
		
		QStringList info_lines = usb_dev_reg.capturedTexts();
		
		if( info_lines.count() <= 1 )
		{
			AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
					 "info_lines.count() <= 1" );
			return "";
		}
		
		// info_lines[1] == 0.0
		// info_lines[2] == USB UPS
		if( info_lines[2] == dev_name )
		{
			AQDebug( "Found: ", info_lines[ 1 ] );
			return info_lines[ 1 ]; // OK. This is Bus.Adr
		}
	}
	
	AQError( "QString Virtual_Machine::Get_USB_Bus_Address( const QString &id )",
			 "Not Found!" );
	
	return "";
}

/*
bool Virtual_Machine::Use_USB_Hub() const
{
	return USB_Hub;
}

void Virtual_Machine::Use_USB_Hub( bool use )
{
	USB_Hub = use;
}

int Virtual_Machine::Get_USB_Ports_Count() const
{
	return USB_Ports.count();
}

const VM_USB &Virtual_Machine::Get_USB_Port( int index ) const
{
	if( index >= 0 && index < USB_Ports.count() )
	{
		return USB_Ports[ index ];
	}
	else
	{
		AQError( "VM_USB *Virtual_Machine::Get_USB_Port( int index ) const",
				 "Index Invalid!" );
		
		return *(new VM_USB());
	}
}

void Virtual_Machine::Set_USB_Port( int index, const VM_USB &u )
{
	if( index >= 0 && index < USB_Ports.count() )
	{
		USB_Ports[ index ] = VM_USB( u );
	}
}
*/
bool Virtual_Machine::Use_USB_Hub() const
{
	return USB_Hub;
}

void Virtual_Machine::Use_USB_Hub( bool use )
{
	USB_Hub = use;
}

QString Virtual_Machine::Get_Primary_USB_Bus() const
{
	const bool modern_usb =
		Computer_Type.contains( "aarch64", Qt::CaseInsensitive ) ||
		Computer_Type.contains( "qemu-system-arm", Qt::CaseInsensitive ) ||
		Machine_Type.contains( "q35", Qt::CaseInsensitive ) ||
		Machine_Type.contains( "virt", Qt::CaseInsensitive ) ||
		USB_Hub;

	if( modern_usb )
		return QStringLiteral( "aqemu_usb_hub.0" );

	if( Current_Emulator_Devices.PSO_Device_USB_EHCI )
		return QStringLiteral( "xhci.0" );

	return QString();
}

void Virtual_Machine::Add_USB_Port( const VM_USB &u )
{
	USB_Ports.append( VM_USB(u) );
}

bool Virtual_Machine::Delete_USB_Port( int index )
{
	if( index >= 0 && index < USB_Ports.count() )
	{
		USB_Ports.removeAt( index );
		return true;
	}
	else
	{
		return false;
	}
}

const QList<VM_USB> &Virtual_Machine::Get_USB_Ports() const
{
	return USB_Ports;
}

void Virtual_Machine::Set_USB_Ports( const QList<VM_USB> &list )
{
	USB_Ports.clear();
	
	for( int ix = 0; ix < list.count(); ++ix )
	{
		USB_Ports.append( VM_USB(list[ix]) );
	}
}

bool Virtual_Machine::Get_Use_Linux_Boot() const
{
	return Linux_Boot;
}

void Virtual_Machine::Set_Use_Linux_Boot( bool use )
{
	Linux_Boot = use;
}

const QString &Virtual_Machine::Get_bzImage_Path() const
{
	return bzImage_Path;
}

void Virtual_Machine::Set_bzImage_Path( const QString &path )
{
	bzImage_Path = path;
}

const QString &Virtual_Machine::Get_Initrd_Path() const
{
	return Initrd_Path;
}

void Virtual_Machine::Set_Initrd_Path( const QString &path )
{
	Initrd_Path = path;
}

const QString &Virtual_Machine::Get_DeviceTree_Path() const
{
	return DeviceTree_Path;
}

void Virtual_Machine::Set_DeviceTree_Path( const QString &path )
{
	DeviceTree_Path = path;
}

const QString &Virtual_Machine::Get_App_Kernel_Path() const
{
	return App_Kernel_Path;
}

void Virtual_Machine::Set_App_Kernel_Path( const QString &path )
{
	App_Kernel_Path = path;
}

const QString &Virtual_Machine::Get_Kernel_ComLine() const
{
	return Kernel_ComLine;
}

void Virtual_Machine::Set_Kernel_ComLine( const QString &cl )
{
	Kernel_ComLine = cl;
}

bool Virtual_Machine::Get_Use_ROM_File() const
{
	return Use_ROM_File;
}

void Virtual_Machine::Set_Use_ROM_File( bool use )
{
	Use_ROM_File = use;
}

const QString &Virtual_Machine::Get_ROM_File() const
{
	return ROM_File;
}

void Virtual_Machine::Set_ROM_File( const QString &path )
{
	ROM_File = path;
}

bool Virtual_Machine::Use_MTDBlock_File() const
{
	return MTDBlock;
}

void Virtual_Machine::Use_MTDBlock_File( bool use )
{
	MTDBlock = use;
}

const QString &Virtual_Machine::Get_MTDBlock_File() const
{
	return MTDBlock_File;
}

void Virtual_Machine::Set_MTDBlock_File( const QString &file )
{
	MTDBlock_File = file;
}

bool Virtual_Machine::Use_SecureDigital_File() const
{
	return SecureDigital;
}

void Virtual_Machine::Use_SecureDigital_File( bool use )
{
	SecureDigital = use;
}

const QString &Virtual_Machine::Get_SecureDigital_File() const
{
	return SecureDigital_File;
}

void Virtual_Machine::Set_SecureDigital_File( const QString &file )
{
	SecureDigital_File = file;
}

bool Virtual_Machine::Use_PFlash_File() const
{
	return PFlash;
}

void Virtual_Machine::Use_PFlash_File( bool use )
{
	PFlash = use;
}

const QString &Virtual_Machine::Get_PFlash_File() const
{
	return PFlash_File;
}

void Virtual_Machine::Set_PFlash_File( const QString &file )
{
	PFlash_File = file;
}

bool Virtual_Machine::Use_UEFI() const
{
	return UEFI;
}

void Virtual_Machine::Use_UEFI( bool use )
{
	UEFI = use;
}

const QString &Virtual_Machine::Get_UEFI_CODE_File() const
{
	return UEFI_CODE_File;
}

void Virtual_Machine::Set_UEFI_CODE_File( const QString &file )
{
	UEFI_CODE_File = file;
}

const QString &Virtual_Machine::Get_UEFI_VARS_File() const
{
	return UEFI_VARS_File;
}

void Virtual_Machine::Set_UEFI_VARS_File( const QString &file )
{
	UEFI_VARS_File = file;
}

bool Virtual_Machine::Use_VirtIO_RNG() const
{
	return VirtIO_RNG;
}

void Virtual_Machine::Use_VirtIO_RNG( bool use )
{
	VirtIO_RNG = use;
}

bool Virtual_Machine::Use_VirtIO_Balloon() const
{
	return VirtIO_Balloon;
}

void Virtual_Machine::Use_VirtIO_Balloon( bool use )
{
	VirtIO_Balloon = use;
}

bool Virtual_Machine::Use_VirtIO_Keyboard() const
{
	return VirtIO_Keyboard;
}

void Virtual_Machine::Use_VirtIO_Keyboard( bool use )
{
	VirtIO_Keyboard = use;
}

VM::Win11_Lifecycle_Mode Virtual_Machine::Get_Win11_Lifecycle_Mode() const
{
	return Win11_Lifecycle_Mode;
}

void Virtual_Machine::Set_Win11_Lifecycle_Mode( VM::Win11_Lifecycle_Mode mode )
{
	Win11_Lifecycle_Mode = mode;
}

bool Virtual_Machine::Use_Force_TCG() const
{
	return Force_TCG;
}

void Virtual_Machine::Use_Force_TCG( bool use )
{
	Force_TCG = use;
}

bool Virtual_Machine::Use_Pass_Through_Gamepads() const
{
	return Pass_Through_Gamepads;
}

void Virtual_Machine::Use_Pass_Through_Gamepads( bool use )
{
	Pass_Through_Gamepads = use;
}

const QStringList &Virtual_Machine::Get_Gamepad_Filter_IDs() const
{
	return Gamepad_Filter_IDs;
}

void Virtual_Machine::Set_Gamepad_Filter_IDs( const QStringList &ids )
{
	Gamepad_Filter_IDs = ids;
}

bool Virtual_Machine::Use_Emulate_USB_Gamepad() const
{
	return Emulate_USB_Gamepad;
}

void Virtual_Machine::Use_Emulate_USB_Gamepad( bool use )
{
	Emulate_USB_Gamepad = use;
}

bool Virtual_Machine::Use_No_Defaults() const
{
	return No_Defaults;
}

void Virtual_Machine::Use_No_Defaults( bool use )
{
	No_Defaults = use;
}

const QString &Virtual_Machine::Get_RTC_Clock() const
{
	return RTC_Clock;
}

void Virtual_Machine::Set_RTC_Clock( const QString &clock )
{
	RTC_Clock = clock.trimmed().toLower();
	if( RTC_Clock.isEmpty() )
		RTC_Clock = QStringLiteral( "host" );
}

const QString &Virtual_Machine::Get_Display_Backend() const
{
	return Display_Backend;
}

void Virtual_Machine::Set_Display_Backend( const QString &backend )
{
	Display_Backend = backend.trimmed().toLower();
}

bool Virtual_Machine::Use_IOThread() const
{
	return Use_IOThread_Flag;
}

void Virtual_Machine::Use_IOThread( bool use )
{
	Use_IOThread_Flag = use;
}

const QString &Virtual_Machine::Get_Mem_Path() const
{
	return Mem_Path;
}

void Virtual_Machine::Set_Mem_Path( const QString &path )
{
	Mem_Path = path;
}

bool Virtual_Machine::Use_Mem_Prealloc() const
{
	return Mem_Prealloc;
}

void Virtual_Machine::Use_Mem_Prealloc( bool use )
{
	Mem_Prealloc = use;
}

const QString &Virtual_Machine::Get_UUID() const
{
	return UUID;
}

void Virtual_Machine::Set_UUID( const QString &uuid )
{
	UUID = uuid.trimmed();
}

const QString &Virtual_Machine::Get_BIOS_File() const
{
	return BIOS_File;
}

void Virtual_Machine::Set_BIOS_File( const QString &path )
{
	BIOS_File = path;
}

const QString &Virtual_Machine::Get_Machine_Extra_Props() const
{
	return Machine_Extra_Props;
}

void Virtual_Machine::Set_Machine_Extra_Props( const QString &props )
{
	Machine_Extra_Props = props.trimmed();
}

bool Virtual_Machine::Use_Modern_Netdev() const
{
	return Modern_Netdev;
}

void Virtual_Machine::Use_Modern_Netdev( bool use )
{
	Modern_Netdev = use;
}

bool Virtual_Machine::Use_NUMA() const { return Use_NUMA_Flag; }
void Virtual_Machine::Use_NUMA( bool use ) { Use_NUMA_Flag = use; }
int Virtual_Machine::Get_NUMA_Nodes() const { return NUMA_Nodes; }
void Virtual_Machine::Set_NUMA_Nodes( int nodes ) { NUMA_Nodes = qMax( 2, nodes ); }

const QString &Virtual_Machine::Get_Watchdog_Model() const { return Watchdog_Model; }
void Virtual_Machine::Set_Watchdog_Model( const QString &model ) { Watchdog_Model = model.trimmed(); }
const QString &Virtual_Machine::Get_Watchdog_Action() const { return Watchdog_Action; }
void Virtual_Machine::Set_Watchdog_Action( const QString &action )
{
	Watchdog_Action = action.trimmed().isEmpty() ? QStringLiteral( "reset" ) : action.trimmed();
}

const QString &Virtual_Machine::Get_TPM_Type() const { return TPM_Type; }
void Virtual_Machine::Set_TPM_Type( const QString &type )
{
	TPM_Type = type.trimmed().toLower();
	if( TPM_Type.isEmpty() ) TPM_Type = QStringLiteral( "none" );
}
const QString &Virtual_Machine::Get_TPM_Path() const { return TPM_Path; }
void Virtual_Machine::Set_TPM_Path( const QString &path ) { TPM_Path = path; }

bool Virtual_Machine::Use_Secret_Object() const { return Use_Secret_Object_Flag; }
void Virtual_Machine::Use_Secret_Object( bool use ) { Use_Secret_Object_Flag = use; }
const QString &Virtual_Machine::Get_Secret_ID() const { return Secret_ID; }
void Virtual_Machine::Set_Secret_ID( const QString &id )
{
	Secret_ID = id.trimmed().isEmpty() ? QStringLiteral( "sec0" ) : id.trimmed();
}
const QString &Virtual_Machine::Get_Secret_Data() const { return Secret_Data; }
void Virtual_Machine::Set_Secret_Data( const QString &data ) { Secret_Data = data; }
const QString &Virtual_Machine::Get_Secret_File() const { return Secret_File; }
void Virtual_Machine::Set_Secret_File( const QString &path ) { Secret_File = path; }

const QString &Virtual_Machine::Get_Incoming_URI() const { return Incoming_URI; }
void Virtual_Machine::Set_Incoming_URI( const QString &uri ) { Incoming_URI = uri.trimmed(); }

bool Virtual_Machine::Use_Modern_Chardev() const { return Modern_Chardev; }
void Virtual_Machine::Use_Modern_Chardev( bool use ) { Modern_Chardev = use; }
bool Virtual_Machine::Use_Blockdev() const { return Use_Blockdev_Flag; }
void Virtual_Machine::Use_Blockdev( bool use ) { Use_Blockdev_Flag = use; }
const QString &Virtual_Machine::Get_Blockdev_Extra_Lines() const { return Blockdev_Extra_Lines; }
void Virtual_Machine::Set_Blockdev_Extra_Lines( const QString &lines ) { Blockdev_Extra_Lines = lines; }

bool Virtual_Machine::Use_SMBIOS_Type0() const { return Use_SMBIOS_Type0_Flag; }
void Virtual_Machine::Use_SMBIOS_Type0( bool use ) { Use_SMBIOS_Type0_Flag = use; }
const QString &Virtual_Machine::Get_SMBIOS_Vendor() const { return SMBIOS_Vendor; }
void Virtual_Machine::Set_SMBIOS_Vendor( const QString &v ) { SMBIOS_Vendor = v; }
const QString &Virtual_Machine::Get_SMBIOS_Version() const { return SMBIOS_Version; }
void Virtual_Machine::Set_SMBIOS_Version( const QString &v ) { SMBIOS_Version = v; }
const QString &Virtual_Machine::Get_SMBIOS_Date() const { return SMBIOS_Date; }
void Virtual_Machine::Set_SMBIOS_Date( const QString &v ) { SMBIOS_Date = v; }
bool Virtual_Machine::Use_SMBIOS_Type1() const { return Use_SMBIOS_Type1_Flag; }
void Virtual_Machine::Use_SMBIOS_Type1( bool use ) { Use_SMBIOS_Type1_Flag = use; }
const QString &Virtual_Machine::Get_SMBIOS_Manufacturer() const { return SMBIOS_Manufacturer; }
void Virtual_Machine::Set_SMBIOS_Manufacturer( const QString &v ) { SMBIOS_Manufacturer = v; }
const QString &Virtual_Machine::Get_SMBIOS_Product() const { return SMBIOS_Product; }
void Virtual_Machine::Set_SMBIOS_Product( const QString &v ) { SMBIOS_Product = v; }
const QString &Virtual_Machine::Get_SMBIOS_Type1_Version() const { return SMBIOS_Type1_Version; }
void Virtual_Machine::Set_SMBIOS_Type1_Version( const QString &v ) { SMBIOS_Type1_Version = v; }
const QString &Virtual_Machine::Get_SMBIOS_Serial() const { return SMBIOS_Serial; }
void Virtual_Machine::Set_SMBIOS_Serial( const QString &v ) { SMBIOS_Serial = v; }
const QString &Virtual_Machine::Get_SMBIOS_File() const { return SMBIOS_File; }
void Virtual_Machine::Set_SMBIOS_File( const QString &path ) { SMBIOS_File = path.trimmed(); }
const QString &Virtual_Machine::Get_FW_CFG_Lines() const { return FW_CFG_Lines; }
void Virtual_Machine::Set_FW_CFG_Lines( const QString &lines ) { FW_CFG_Lines = lines; }
const QString &Virtual_Machine::Get_Audiodev_Backend() const { return Audiodev_Backend; }
void Virtual_Machine::Set_Audiodev_Backend( const QString &backend ) { Audiodev_Backend = backend.trimmed(); }
int Virtual_Machine::Get_Audiodev_Timer_Period() const { return Audiodev_Timer_Period; }
void Virtual_Machine::Set_Audiodev_Timer_Period( int us ) { Audiodev_Timer_Period = us < 0 ? 0 : us; }
bool Virtual_Machine::Get_Audio_Use_Host_Defaults() const { return Audio_Use_Host_Defaults; }
void Virtual_Machine::Set_Audio_Use_Host_Defaults( bool use ) { Audio_Use_Host_Defaults = use; }
const QString &Virtual_Machine::Get_HDA_Codec() const { return HDA_Codec; }
void Virtual_Machine::Set_HDA_Codec( const QString &codec ) { HDA_Codec = codec.trimmed(); }
const QString &Virtual_Machine::Get_Audio_Options() const { return Audio_Options; }
void Virtual_Machine::Set_Audio_Options( const QString &options ) { Audio_Options = options; }
const QString &Virtual_Machine::Get_Lab_Options() const { return Lab_Options; }
void Virtual_Machine::Set_Lab_Options( const QString &options ) { Lab_Options = options; }
int Virtual_Machine::Get_VirtIO_Sound_Jacks() const { return VirtIO_Sound_Jacks; }
void Virtual_Machine::Set_VirtIO_Sound_Jacks( int n ) { VirtIO_Sound_Jacks = n; }
int Virtual_Machine::Get_VirtIO_Sound_Streams() const { return VirtIO_Sound_Streams; }
void Virtual_Machine::Set_VirtIO_Sound_Streams( int n ) { VirtIO_Sound_Streams = n; }
int Virtual_Machine::Get_VirtIO_Sound_Chmaps() const { return VirtIO_Sound_Chmaps; }
void Virtual_Machine::Set_VirtIO_Sound_Chmaps( int n ) { VirtIO_Sound_Chmaps = n; }
bool Virtual_Machine::Use_NUMA_Memdev() const { return Use_NUMA_Memdev_Flag; }
void Virtual_Machine::Use_NUMA_Memdev( bool use ) { Use_NUMA_Memdev_Flag = use; }
const QString &Virtual_Machine::Get_ICount() const { return ICount; }
void Virtual_Machine::Set_ICount( const QString &icount ) { ICount = icount.trimmed(); }
const QString &Virtual_Machine::Get_Sandbox() const { return Sandbox; }
void Virtual_Machine::Set_Sandbox( const QString &sandbox ) { Sandbox = sandbox.trimmed(); }


const QString &Virtual_Machine::Get_Display_Window_Mode() const
{
	return Display_Window_Mode;
}

void Virtual_Machine::Set_Display_Window_Mode( const QString &mode )
{
	const QString m = mode.trimmed().toLower();
	if( m == QLatin1String( "embedded" ) || m == QLatin1String( "native" ) )
		Display_Window_Mode = m;
	else
		Display_Window_Mode = QStringLiteral( "auto" );
}

bool Virtual_Machine::Use_Intel_MacOS_Profile() const
{
	return Intel_MacOS_Profile;
}

void Virtual_Machine::Use_Intel_MacOS_Profile( bool use )
{
	Intel_MacOS_Profile = use;
}

bool Virtual_Machine::Use_Apple_SMC() const
{
	return Use_Apple_SMC_Flag;
}

void Virtual_Machine::Use_Apple_SMC( bool use )
{
	Use_Apple_SMC_Flag = use;
}

const QString &Virtual_Machine::Get_Apple_SMC_OSK() const
{
	return Apple_SMC_OSK;
}

void Virtual_Machine::Set_Apple_SMC_OSK( const QString &osk )
{
	Apple_SMC_OSK = osk.trimmed();
}

const QString &Virtual_Machine::Get_OpenCore_Boot_Path() const
{
	return OpenCore_Boot_Path;
}

void Virtual_Machine::Set_OpenCore_Boot_Path( const QString &path )
{
	OpenCore_Boot_Path = AQ_Normalize_File_Path( path );
}

const QString &Virtual_Machine::Get_Mac_Recovery_Image_Path() const
{
	return Mac_Recovery_Image_Path;
}

void Virtual_Machine::Set_Mac_Recovery_Image_Path( const QString &path )
{
	Mac_Recovery_Image_Path = AQ_Normalize_File_Path( path );
}

bool Virtual_Machine::Use_Launch_Via_WSL() const
{
	return Launch_Via_WSL;
}

void Virtual_Machine::Use_Launch_Via_WSL( bool use )
{
	Launch_Via_WSL = use;
}

bool Virtual_Machine::Use_WSL_Runtime() const
{
	if( WSL_Runtime_Active )
		return WSL_Runtime;
	return Launch_Via_WSL;
}

void Virtual_Machine::Clear_WSL_Runtime()
{
	WSL_Runtime_Active = false;
	WSL_Runtime = false;
}

bool Virtual_Machine::Use_GPU_Passthrough() const
{
	return GPU_Passthrough;
}

void Virtual_Machine::Use_GPU_Passthrough( bool use )
{
	GPU_Passthrough = use;
}

const QString &Virtual_Machine::Get_GPU_PCI_Address() const
{
	return GPU_PCI_Address;
}

void Virtual_Machine::Set_GPU_PCI_Address( const QString &bdf )
{
	GPU_PCI_Address = bdf.trimmed();
}

const QString &Virtual_Machine::Get_GPU_Audio_PCI_Address() const
{
	return GPU_Audio_PCI_Address;
}

void Virtual_Machine::Set_GPU_Audio_PCI_Address( const QString &bdf )
{
	GPU_Audio_PCI_Address = bdf.trimmed();
}

const QString &Virtual_Machine::Get_GPU_ROM_File() const
{
	return GPU_ROM_File;
}

void Virtual_Machine::Set_GPU_ROM_File( const QString &path )
{
	GPU_ROM_File = AQ_Normalize_File_Path( path );
}

bool Virtual_Machine::Use_GPU_Passthrough_Multifunction() const
{
	return GPU_Passthrough_Multifunction;
}

void Virtual_Machine::Use_GPU_Passthrough_Multifunction( bool use )
{
	GPU_Passthrough_Multifunction = use;
}

bool Virtual_Machine::Use_Apple_SoC_Profile() const { return Apple_SoC_Profile; }
void Virtual_Machine::Use_Apple_SoC_Profile( bool use ) { Apple_SoC_Profile = use; }
const QString &Virtual_Machine::Get_Apple_Trustcache_Path() const { return Apple_Trustcache_Path; }
void Virtual_Machine::Set_Apple_Trustcache_Path( const QString &path ) { Apple_Trustcache_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_Ticket_Path() const { return Apple_Ticket_Path; }
void Virtual_Machine::Set_Apple_Ticket_Path( const QString &path ) { Apple_Ticket_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_SEP_FW_Path() const { return Apple_SEP_FW_Path; }
void Virtual_Machine::Set_Apple_SEP_FW_Path( const QString &path ) { Apple_SEP_FW_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_SEP_ROM_Path() const { return Apple_SEP_ROM_Path; }
void Virtual_Machine::Set_Apple_SEP_ROM_Path( const QString &path ) { Apple_SEP_ROM_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_SecureROM_Path() const { return Apple_SecureROM_Path; }
void Virtual_Machine::Set_Apple_SecureROM_Path( const QString &path ) { Apple_SecureROM_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_IPSW_Path() const { return Apple_IPSW_Path; }
void Virtual_Machine::Set_Apple_IPSW_Path( const QString &path ) { Apple_IPSW_Path = AQ_Normalize_File_Path( path ); }
const QString &Virtual_Machine::Get_Apple_Initrd_Path() const { return Apple_Initrd_Path; }
void Virtual_Machine::Set_Apple_Initrd_Path( const QString &path ) { Apple_Initrd_Path = AQ_Normalize_File_Path( path ); }
int Virtual_Machine::Get_Apple_Nand_Size_GiB() const
{
	return Apple_Nand_Size_GiB > 0 ? Apple_Nand_Size_GiB : AQ_Default_Apple_SoC_Nand_GiB();
}
void Virtual_Machine::Set_Apple_Nand_Size_GiB( int gib )
{
	Apple_Nand_Size_GiB = AQ_Clamp_Apple_SoC_Nand_GiB( gib );
}
bool Virtual_Machine::Use_Apple_KASLR_Off() const { return Apple_KASLR_Off; }
void Virtual_Machine::Use_Apple_KASLR_Off( bool use ) { Apple_KASLR_Off = use; }
const QString &Virtual_Machine::Get_Apple_USB_Conn_Type() const { return Apple_USB_Conn_Type; }
void Virtual_Machine::Set_Apple_USB_Conn_Type( const QString &type ) { Apple_USB_Conn_Type = type.trimmed(); }
const QString &Virtual_Machine::Get_Apple_USB_Conn_Addr() const { return Apple_USB_Conn_Addr; }
void Virtual_Machine::Set_Apple_USB_Conn_Addr( const QString &addr ) { Apple_USB_Conn_Addr = addr.trimmed(); }
int Virtual_Machine::Get_Apple_USB_Conn_Port() const { return Apple_USB_Conn_Port; }
void Virtual_Machine::Set_Apple_USB_Conn_Port( int port ) { Apple_USB_Conn_Port = port; }
QString Virtual_Machine::Get_Apple_SoC_Image_Path( const QString &name ) const
{
	return Apple_SoC_Image_Paths.value( name );
}
void Virtual_Machine::Set_Apple_SoC_Image_Path( const QString &name, const QString &path )
{
	if( name.trimmed().isEmpty() )
		return;
	if( path.trimmed().isEmpty() )
		Apple_SoC_Image_Paths.remove( name );
	else
		Apple_SoC_Image_Paths.insert( name, AQ_Normalize_File_Path( path ) );
}

bool Virtual_Machine::Use_KVM() const
{
	return Enable_KVM;
}

void Virtual_Machine::Use_KVM( bool use )
{
	Enable_KVM = use;
}

bool Virtual_Machine::Use_KVM_IRQChip() const
{
	return KVM_IRQChip;
}

void Virtual_Machine::Use_KVM_IRQChip( bool use )
{
	KVM_IRQChip = use;
}

bool Virtual_Machine::Use_No_KVM_Pit() const
{
	return No_KVM_Pit;
}

void Virtual_Machine::Use_No_KVM_Pit( bool use )
{
	No_KVM_Pit = use;
}

bool Virtual_Machine::Use_KVM_No_Pit_Reinjection() const
{
	return KVM_No_Pit_Reinjection;
}

void Virtual_Machine::Use_KVM_No_Pit_Reinjection( bool use )
{
	KVM_No_Pit_Reinjection = use;
}

bool Virtual_Machine::Use_KVM_Nesting() const
{
	return KVM_Nesting;
}

void Virtual_Machine::Use_KVM_Nesting( bool use )
{
	KVM_Nesting = use;
}

bool Virtual_Machine::Use_KVM_Shadow_Memory() const
{
	return KVM_Shadow_Memory;
}

void Virtual_Machine::Use_KVM_Shadow_Memory( bool use )
{
	KVM_Shadow_Memory = use;
}

int Virtual_Machine::Get_KVM_Shadow_Memory_Size() const
{
	return KVM_Shadow_Memory_Size;
}

void Virtual_Machine::Set_KVM_Shadow_Memory_Size( int size )
{
	KVM_Shadow_Memory_Size = size;
}

const VM_Init_Graphic_Mode &Virtual_Machine::Get_Init_Graphic_Mode() const
{
	return Init_Graphic_Mode;
}

void Virtual_Machine::Set_Init_Graphic_Mode( const VM_Init_Graphic_Mode &mode )
{
	Init_Graphic_Mode = mode;
}

bool Virtual_Machine::Use_No_Frame() const
{
	return No_Frame;
}

void Virtual_Machine::Use_No_Frame( bool use )
{
	No_Frame = use;
}

bool Virtual_Machine::Use_Alt_Grab() const
{
	return Alt_Grab;
}

void Virtual_Machine::Use_Alt_Grab( bool use )
{
	Alt_Grab = use;
}

bool Virtual_Machine::Use_No_Quit() const
{
	return No_Quit;
}

void Virtual_Machine::Use_No_Quit( bool use )
{
	No_Quit = use;
}

bool Virtual_Machine::Use_Portrait() const
{
	return Portrait;
}

void Virtual_Machine::Use_Portrait( bool use )
{
	Portrait = use;
}

bool Virtual_Machine::Use_Show_Cursor() const
{
	return Show_Cursor;
}

void Virtual_Machine::Use_Show_Cursor( bool use )
{
	Show_Cursor = use;
}

bool Virtual_Machine::Use_Curses() const
{
	return Curses;
}

void Virtual_Machine::Use_Curses( bool use )
{
	Curses = use;
}

bool Virtual_Machine::Use_RTC_TD_Hack() const
{
	return RTC_TD_Hack;
}

void Virtual_Machine::Use_RTC_TD_Hack( bool use )
{
	RTC_TD_Hack = use;
}

bool Virtual_Machine::Use_Start_Date() const
{
	return Start_Date;
}

void Virtual_Machine::Use_Start_Date( bool use )
{
	Start_Date = use;
}

const QDateTime &Virtual_Machine::Get_Start_Date() const
{
	return Start_DateTime;
}

void Virtual_Machine::Set_Start_Date( const QDateTime &dt )
{
	Start_DateTime = dt;
}

const VM_SPICE &Virtual_Machine::Get_SPICE() const
{
	return SPICE;
}

void Virtual_Machine::Set_SPICE( const VM_SPICE &spice )
{
	SPICE = spice;
}

bool Virtual_Machine::Use_VNC() const
{
	return VNC;
}

void Virtual_Machine::Use_VNC( bool use )
{
	VNC = use;
}

bool Virtual_Machine::Get_VNC_Socket_Mode() const
{
	return VNC_Socket_Mode;
}

void Virtual_Machine::Set_VNC_Socket_Mode( bool use )
{
	VNC_Socket_Mode = use;
}

const QString &Virtual_Machine::Get_VNC_Unix_Socket_Path() const
{
	return VNC_Unix_Socket_Path;
}

void Virtual_Machine::Set_VNC_Unix_Socket_Path( const QString &path )
{
	VNC_Unix_Socket_Path = path;
}

int Virtual_Machine::Get_VNC_Display_Number() const
{
	return VNC_Display_Number;
}

void Virtual_Machine::Set_VNC_Display_Number( int num )
{
	VNC_Display_Number = num;
}

bool Virtual_Machine::Use_VNC_Password() const
{
	return VNC_Password;
}

void Virtual_Machine::Use_VNC_Password( bool use )
{
	VNC_Password = use;
}

void Virtual_Machine::Set_VNC_Password( const QString &pas )
{
	Execute_Emu_Ctl_Command( pas );
}

bool Virtual_Machine::Use_VNC_TLS() const
{
	return VNC_TLS;
}

void Virtual_Machine::Use_VNC_TLS( bool use )
{
	VNC_TLS = use;
}

bool Virtual_Machine::Use_VNC_x509() const
{
	return VNC_x509;
}

void Virtual_Machine::Use_VNC_x509( bool use )
{
	VNC_x509 = use;
}

const QString &Virtual_Machine::Get_VNC_x509_Folder_Path() const
{
	return VNC_x509_Folder_Path;
}

void Virtual_Machine::Set_VNC_x509_Folder_Path( const QString &path )
{
	VNC_x509_Folder_Path = path;
}

bool Virtual_Machine::Use_VNC_x509verify() const
{
	return VNC_x509verify;
}

void Virtual_Machine::Use_VNC_x509verify( bool use )
{
	VNC_x509verify = use;
}

const QString &Virtual_Machine::Get_VNC_x509verify_Folder_Path() const
{
	return VNC_x509verify_Folder_Path;
}

void Virtual_Machine::Set_VNC_x509verify_Folder_Path( const QString &path )
{
	VNC_x509verify_Folder_Path = path;
}

int Virtual_Machine::Get_Embedded_Display_Port() const
{
	return Embedded_Display_Port;
}

void Virtual_Machine::Set_Embedded_Display_Port( int port )
{
	Embedded_Display_Port = port;
}

void Virtual_Machine::Append_Apple_SoC_QEMU_Log( const QString &chunk )
{
	if( chunk.isEmpty() || ! Apple_SoC_Log_File || ! Apple_SoC_Log_File->isOpen() )
		return;
	// Keep the file open for the whole run (avoid open/close per chunk).
	// Flush so Notepad/WSL see live content on NTFS.
	Apple_SoC_Log_File->write( chunk.toUtf8() );
	Apple_SoC_Log_File->flush();
}

void Virtual_Machine::Begin_Apple_SoC_QEMU_Log()
{
	if( Apple_SoC_Log_File )
	{
		Apple_SoC_Log_File->close();
		delete Apple_SoC_Log_File;
		Apple_SoC_Log_File = nullptr;
	}

	const QString path = AQ_Apple_SoC_QEMU_Log_Path( this );
	QDir().mkpath( QFileInfo( path ).absolutePath() );
	Apple_SoC_Log_File = new QFile( path );
	if( ! Apple_SoC_Log_File->open( QIODevice::WriteOnly | QIODevice::Truncate |
	                                QIODevice::Text | QIODevice::Unbuffered ) )
	{
		AQWarning( "Virtual_Machine::Begin_Apple_SoC_QEMU_Log",
		           "Cannot write " + path );
		delete Apple_SoC_Log_File;
		Apple_SoC_Log_File = nullptr;
		return;
	}
	QByteArray header;
	header += "==== AQEMU Apple SoC / Inferno QEMU log ====\n";
	header += "Started: " + QDateTime::currentDateTime().toString( Qt::ISODate ).toUtf8() + "\n";
	header += "VM: " + Get_Machine_Name().toUtf8() + "\n";
	header += "XML: " + Get_VM_XML_File_Path().toUtf8() + "\n";
	header += "Log: " + QDir::toNativeSeparators( path ).toUtf8() + "\n";
	header += "============================================\n\n";
	Apple_SoC_Log_File->write( header );
	Apple_SoC_Log_File->flush();
	AQDebug( "Virtual_Machine::Begin_Apple_SoC_QEMU_Log",
	         "Writing Inferno QEMU output to " + QDir::toNativeSeparators( path ) );
}

void Virtual_Machine::End_Apple_SoC_QEMU_Log( int exitCode, QProcess::ExitStatus exitStatus )
{
	if( ! AQ_Is_Apple_SoC_VM( this ) )
		return;
	QString footer;
	footer += QStringLiteral( "\n==== QEMU session end ====\n" );
	footer += QStringLiteral( "Ended: %1\n" )
		.arg( QDateTime::currentDateTime().toString( Qt::ISODate ) );
	footer += QStringLiteral( "exitCode=%1 exitStatus=%2 userPowerOff=%3\n" )
		.arg( exitCode )
		.arg( exitStatus == QProcess::CrashExit ? QStringLiteral( "CrashExit" )
		                                        : QStringLiteral( "NormalExit" ) )
		.arg( User_Requested_Power_Off ? QStringLiteral( "yes" ) : QStringLiteral( "no" ) );
	footer += QStringLiteral( "==========================\n" );
	Append_Apple_SoC_QEMU_Log( footer );
	if( Apple_SoC_Log_File )
	{
		Apple_SoC_Log_File->flush();
		Apple_SoC_Log_File->close();
		delete Apple_SoC_Log_File;
		Apple_SoC_Log_File = nullptr;
	}
}

void Virtual_Machine::Parse_StdOut()
{
	QString convOutput = "";

	if( sender() == QEMU_Process )
	{
		convOutput = QEMU_Process->readAllStandardOutput();
		QEMU_Stdout_History.append( convOutput );
		Append_Apple_SoC_QEMU_Log( convOutput );
	}
	else if( sender() == Monitor_Socket )
	{
		convOutput = Monitor_Socket->readAll();
	}
	else
	{
		#ifndef Q_OS_WIN32
		if( Use_Monitor_TCP == false )
		{
			convOutput = QEMU_Process->readAllStandardOutput();
			QEMU_Stdout_History.append( convOutput );
			Append_Apple_SoC_QEMU_Log( convOutput );
		}
		else
		#endif
			convOutput = Monitor_Socket->readAll();
	}

    // For whatever reason qemu doesn't write all errors to stderr,
    // which means we unfortunately need to filter output to stdout
    // for errors. This is extremely bad design by qemu.
    QRegularExpression re("Option .* not supported", QRegularExpression::CaseInsensitiveOption);
    if ( re.match(convOutput).hasMatch() )
    {
        Show_QEMU_Error( convOutput );
    }

	QStringList splitOutput = convOutput.split( "[K" );
	QString cleanOutput = splitOutput.last().remove( QRegExp("\[[KD].") );
	
	emit Clean_Console( cleanOutput );
	emit Ready_StdOut( cleanOutput );
	//Last_Output.append( convOutput );
	//Output_Parts = Last_Output.split( "(qemu)" );
	
	// Find devices list?
	if( Update_Removable_Devices_Mode )
	{
		if( cleanOutput.contains("(qemu) ") )
		{
			Update_Removable_Devices_Mode = false;
			Removable_Devices_List += cleanOutput;
			emit Ready_Removable_Devices_List();
		}
		else
		{
			Removable_Devices_List += cleanOutput;
		}
	}
}

void Virtual_Machine::Parse_StdErr()
{
	// FIXME in monitor tcp mode no possible get error strings
	QString convOutput = QEMU_Process->readAllStandardError();
	QEMU_Stderr_History.append( convOutput );
	Append_Apple_SoC_QEMU_Log( convOutput );
	if( ! convOutput.isEmpty() &&
	    Computer_Type.contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive ) )
	{
		QFile reims_log( QDir( AQEMU_User_Data_Dir() ).filePath( QStringLiteral( "reims-vgpu.log" ) ) );
		if( reims_log.open( QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text ) )
		{
			QTextStream out( &reims_log );
			out << convOutput;
		}
	}

	emit Clean_Console( convOutput );
	emit Ready_StdErr( convOutput );

	// Do not pop the error dialog on every stderr chunk while QEMU is running.
	// Modern QEMU prints non-fatal warnings here. The dialog is shown from
	// QEMU_Finished() when the process exits with an error.
}

void Virtual_Machine::Send_Emulator_Command( const QString &text )
{
	#ifndef Q_OS_WIN32
	if( Use_Monitor_TCP == false )
	{
		QEMU_Process->write( qPrintable(text) );
	}
	else
	#endif
	{
		if( Monitor_Socket->state() != QAbstractSocket::ConnectedState )
		{
			AQError( "void Virtual_Machine::Send_Emulator_Command( const QString &text )",
					 "Monitor socket not connected!" );
		}
		else
		{
			Monitor_Socket->write( qPrintable(text) );
		}
	}
}

void Virtual_Machine::QEMU_Started()
{
	AQDebug( "void Virtual_Machine::QEMU_Started()",
			 "QEMU Start" );
	
	if( Start_CPU )
	{
		Set_State( VM::VMS_Running );
	}
	
	if( ! Load_Mode )
	{
		AQDebug( "void Virtual_Machine::QEMU_Started()",
				 "emit Loading_Complete()" );
		emit Loading_Complete();
	}
	
	if( ! Settings.value("Run_Before_QEMU", "").toString().isEmpty() )
	{
		QProcess *before_proc = new QProcess();
		before_proc->start( Settings.value("Run_Before_QEMU", "").toString() );
		if( before_proc->state() == QProcess::NotRunning )
			AQWarning( "Virtual_Machine::QEMU_Started()",
			           "Run_Before_QEMU failed to start: " + before_proc->errorString() );
	}
	
	// Connect monitor?
	#ifndef Q_OS_WIN32
	if( Use_Monitor_TCP == true )
	#endif
	{
		Monitor_Socket->connectToHost( Monitor_Hostname, Monitor_Port, QIODevice::ReadWrite );
	}

	// QMP for embedded session (media hotswap / power)
	if( Settings.value( "Embedded_Session", "yes" ).toString() == "yes" && QMP_Port > 0 )
	{
		if( ! QMP )
			QMP = new QMP_Client( this );
		QMP_Connect_Attempts = 0;
		// Brief delay so QEMU binds the QMP server (non-blocking retries)
		QTimer::singleShot( 400, this, SLOT(Connect_Embedded_QMP()) );
	}

	if( Firmware_Setup_Need_Esc_Fallback && Firmware_Setup_Esc_Remaining > 0 )
		QTimer::singleShot( 700, this, SLOT(Firmware_Setup_Send_Esc()) );

#ifdef Q_OS_WIN
	// Some Windows QEMU builds block in ConnectNamedPipe until a client
	// opens the guest-agent pipe. That wait happens before -vnc is opened
	// and before the SPICE handshake can finish. Connect both pipes now
	// so startup can continue, then release them for the session channels.
	Guest_Pipe_Unblock_Attempts = 0;
	if( ! Guest_Agent_Socket.isEmpty() && ! Guest_Files_Socket.isEmpty() )
		QTimer::singleShot( 50, this, SLOT(Unblock_Windows_Guest_Pipes()) );
#endif

	emit QEMU_Start();
}

static QString AQ_Local_Pipe_Name( const QString &qemu_path )
{
	const QString prefix = QStringLiteral( "\\\\.\\pipe\\" );
	if( qemu_path.startsWith( prefix, Qt::CaseInsensitive ) )
		return qemu_path.mid( prefix.size() );
	return qemu_path;
}

static bool AQ_Connect_Local_Pipe( const QString &qemu_path )
{
	if( qemu_path.isEmpty() )
		return false;
	QLocalSocket sock;
	sock.connectToServer( AQ_Local_Pipe_Name( qemu_path ) );
	if( ! sock.waitForConnected( 150 ) )
		return false;
	sock.disconnectFromServer();
	if( sock.state() != QLocalSocket::UnconnectedState )
		sock.waitForDisconnected( 150 );
	return true;
}

void Virtual_Machine::Unblock_Windows_Guest_Pipes()
{
#ifndef Q_OS_WIN
	return;
#else
	if( State != VM::VMS_Running && State != VM::VMS_Pause )
		return;
	if( Guest_Agent_Socket.isEmpty() || Guest_Files_Socket.isEmpty() )
		return;

	++Guest_Pipe_Unblock_Attempts;
	const bool agent_ok = AQ_Connect_Local_Pipe( Guest_Agent_Socket );
	const bool files_ok = agent_ok && AQ_Connect_Local_Pipe( Guest_Files_Socket );
	if( files_ok )
	{
		AQDebug( "Virtual_Machine::Unblock_Windows_Guest_Pipes()",
		         QStringLiteral( "Released guest channel pipes after %1 attempt(s)" )
		             .arg( Guest_Pipe_Unblock_Attempts ) );
		return;
	}
	if( Guest_Pipe_Unblock_Attempts < 40 )
		QTimer::singleShot( 100, this, SLOT(Unblock_Windows_Guest_Pipes()) );
#endif
}

void Virtual_Machine::Firmware_Setup_Send_Esc()
{
	if( ! Firmware_Setup_Need_Esc_Fallback || Firmware_Setup_Esc_Remaining <= 0 )
	{
		Firmware_Setup_Need_Esc_Fallback = false;
		Firmware_Setup_Esc_Remaining = 0;
		return;
	}
	if( State != VM::VMS_Running && State != VM::VMS_Pause )
	{
		Firmware_Setup_Need_Esc_Fallback = false;
		Firmware_Setup_Esc_Remaining = 0;
		return;
	}

	bool sent = false;
	if( QMP && QMP->Is_Connected() )
		sent = QMP->Human_Monitor( QStringLiteral( "sendkey esc" ) );
	if( ! sent && Monitor_Socket && Monitor_Socket->state() == QAbstractSocket::ConnectedState )
	{
		Send_Emulator_Command( QStringLiteral( "sendkey esc\n" ) );
		sent = true;
	}

	--Firmware_Setup_Esc_Remaining;
	if( Firmware_Setup_Esc_Remaining > 0 )
		QTimer::singleShot( sent ? 600 : 400, this, SLOT(Firmware_Setup_Send_Esc()) );
	else
		Firmware_Setup_Need_Esc_Fallback = false;
}

void Virtual_Machine::Connect_Embedded_QMP()
{
	if( ! QMP || QMP_Port <= 0 )
		return;

	if( QMP->Is_Connected() )
	{
		QMP_Connect_Attempts = 0;
		return;
	}

	if( QMP_Connect_Attempts >= 20 )
	{
		AQWarning( "Virtual_Machine::Connect_Embedded_QMP()",
		           QString( "QMP connect to 127.0.0.1:%1 failed (retry from session UI)." ).arg( QMP_Port ) );
		QMP_Connect_Attempts = 0;
		return;
	}

	++QMP_Connect_Attempts;
	if( ! QMP->Is_Connecting() )
		QMP->Connect_Async( QStringLiteral( "127.0.0.1" ), static_cast<quint16>( QMP_Port ) );
	QTimer::singleShot( 300, this, SLOT(Connect_Embedded_QMP()) );
}

void Virtual_Machine::QEMU_Finished( int exitCode, QProcess::ExitStatus exitStatus )
{
	Clear_WSL_Runtime();
	AQDebug( "void Virtual_Machine::QEMU_Finished( int exitCode, QProcess::ExitStatus exitStatus )" ,
			 "QEMU Finished" );

	// Drain any remaining QEMU output before deciding what to show the user.
	// Fast failures (e.g. missing -netdev user) otherwise leave an empty dialog.
	if( QEMU_Process )
	{
		QEMU_Process->setReadChannel( QProcess::StandardError );
		const QByteArray err_left = QEMU_Process->readAllStandardError();
		if( ! err_left.isEmpty() )
		{
			const QString err_s = QString::fromLocal8Bit( err_left );
			QEMU_Stderr_History.append( err_s );
			Append_Apple_SoC_QEMU_Log( err_s );
		}
		const QByteArray out_left = QEMU_Process->readAllStandardOutput();
		if( ! out_left.isEmpty() )
		{
			const QString out_s = QString::fromLocal8Bit( out_left );
			QEMU_Stdout_History.append( out_s );
			Append_Apple_SoC_QEMU_Log( out_s );
		}
	}

	End_Apple_SoC_QEMU_Log( exitCode, exitStatus );
	
	emit QEMU_End();
	
	Start_Snapshot_Tag = "";
	Set_State( VM::VMS_Power_Off );

	const bool failed = ( exitStatus == QProcess::CrashExit ) || ( exitCode != 0 );
	const bool unexpected_apple =
		! failed && ! User_Requested_Power_Off && AQ_Is_Apple_SoC_VM( this );

	// Inferno intentionally exits(0) after a completed restore so host-side
	// filesystem patches can run, then the user boots without -initrd.
	const QString apple_out =
		( QEMU_Stderr_History + QLatin1Char( '\n' ) + QEMU_Stdout_History );
	const bool restore_done_exit =
		unexpected_apple &&
		AQ_Apple_SoC_Root_Has_GPT( this ) &&
		( apple_out.contains( QLatin1String( "Detected potentially-completed restore" ),
		                      Qt::CaseInsensitive ) ||
		  ( apple_out.contains( QLatin1String( "Auto Boot: false" ), Qt::CaseInsensitive ) &&
		    apple_out.contains( QLatin1String( "-restore rd=md0" ), Qt::CaseInsensitive ) &&
		    apple_out.contains( QLatin1String( "Boot Mode: 1" ), Qt::CaseInsensitive ) &&
		    apple_out.contains( QLatin1String( "Boot Mode: 0" ), Qt::CaseInsensitive ) ) );

	const bool restore_ramdisk_exit =
		unexpected_apple &&
		! Get_Apple_Initrd_Path().trimmed().isEmpty() &&
		! AQ_Apple_SoC_Root_Has_GPT( this );

	if( restore_ramdisk_exit )
	{
		AQDebug( "void Virtual_Machine::QEMU_Finished",
			 "Inferno exited after a restore ramdisk boot without a GPT on root "
			 "(restore did not finish). Not treating this as a QEMU crash." );
	}
	else if( restore_done_exit )
	{
		const QString root_path = QDir::toNativeSeparators(
			QFileInfo( Get_VM_XML_File_Path() ).absolutePath() +
			QLatin1Char( '/' ) +
			QFileInfo( Get_VM_XML_File_Path() ).completeBaseName() +
			QStringLiteral( "_inferno/root" ) );
		const QString msg = tr(
			"Inferno shut down after restore stage 1 (exit 0). That is expected.\n\n"
			"REQUIRED before SpringBoard will appear:\n"
			"Apply filesystem patches to the iOS guest root disk "
			"(not the Ubuntu companion).\n"
			"Root image:\n%1\n\n"
			"Use VM -> Apple -> Apply iOS filesystem patches... "
			"(or the button in Apple SoC Restore / MACHINE tab).\n"
			"After patches succeed, Restore ramdisk is cleared automatically; "
			"then Power On and wait for data migration / setup.\n\n"
			"Without fs patches the VNC panel stays black." )
			.arg( root_path );
		AQDebug( "void Virtual_Machine::QEMU_Finished", msg );

		QMessageBox box( QMessageBox::Information,
			tr( "iOS restore finished - apply filesystem patches" ),
			msg,
			QMessageBox::NoButton,
			QApplication::activeWindow() );
		QPushButton *btnPatch = box.addButton(
			tr( "Apply filesystem patches..." ), QMessageBox::AcceptRole );
		box.addButton( QMessageBox::Close );
		box.exec();
		Show_QEMU_Error( apple_out.trimmed() );
		if( box.clickedButton() == btnPatch )
			AQ_Show_Apple_SoC_FS_Patch_Window( this, QApplication::activeWindow() );
	}
	else if( ( failed || unexpected_apple ) && ! User_Requested_Power_Off )
	{
		const QString raw_out =
			( QEMU_Stderr_History + QLatin1Char( '\n' ) + QEMU_Stdout_History ).trimmed();
		const QString log_path = QDir::toNativeSeparators( AQ_Apple_SoC_QEMU_Log_Path( this ) );

		if( AQ_Is_Apple_SoC_VM( this ) )
		{
			// Inferno prints pages of "info:" kernel-patch lines on stderr. Keep those
			// in the Error Log, but never feed them to a modal QMessageBox (that freezes
			// the Error Log underneath so Copy/OK appear dead).
			QString summary;
			if( exitCode == 139 || exitCode == -11 )
			{
				summary = tr(
					"qemu-system-applesoc crashed (SIGSEGV / exit 139) after starting.\n\n"
					"This is a QEMU process crash, not a GUI \"error list\" of kernel patches.\n"
					"The info:/warning: lines are Inferno applying research-kernel patches.\n"
					"ALSA / \"Failed to create voice\" on WSL is harmless.\n\n"
					"Check qemu-boot.log for Boot Mode / Auto Boot / Boot Args.\n"
					"Try Power On again. If it keeps crashing: start the companion "
					"(USB remote 127.0.0.1:8030) first, or clear MACHINE USB remote "
					"for a plain boot test.\n\n"
					"Full log:\n%1" )
					.arg( log_path );
			}
			else
			{
				const bool loader_only =
					apple_out.contains( QLatin1String( "Memory Size:" ), Qt::CaseInsensitive ) &&
					apple_out.contains( QLatin1String( "Boot Mode: 0" ), Qt::CaseInsensitive ) &&
					! apple_out.contains( QLatin1String( "panic" ), Qt::CaseInsensitive );
				bool ended_at_loader = false;
				if( loader_only )
				{
					const QStringList lines = apple_out.split( QLatin1Char( '\n' ) );
					for( int li = lines.size() - 1; li >= 0; --li )
					{
						const QString line = lines.at( li ).trimmed();
						if( line.isEmpty() )
							continue;
						ended_at_loader = line.contains( QLatin1String( "Memory Size:" ),
						                                 Qt::CaseInsensitive );
						break;
					}
				}
				if( ended_at_loader )
				{
					const QString usb_type = Get_Apple_USB_Conn_Type().trimmed().toLower();
					QString usb_line;
					if( usb_type.isEmpty() || usb_type == QLatin1String( "ipv4" ) )
					{
						const int usb_port = Get_Apple_USB_Conn_Port() > 0
							? Get_Apple_USB_Conn_Port() : 8030;
						QString usb_addr = Get_Apple_USB_Conn_Addr().trimmed();
						if( usb_addr.isEmpty() )
							usb_addr = QStringLiteral( "127.0.0.1" );
						bool usb_checked = false;
						const bool usb_up = AQ_Apple_SoC_IPv4_USB_Is_Listening( usb_port, &usb_checked );
						if( ! usb_checked )
						{
							usb_line = tr( "The USB listener on %1:%2 could not be checked." )
								.arg( usb_addr ).arg( usb_port );
						}
						else if( ! usb_up )
						{
							usb_line = tr( "Nothing is listening on %1:%2. Power On the companion first." )
								.arg( usb_addr ).arg( usb_port );
						}
						else
						{
							usb_line = tr( "Something is listening on %1:%2. The loader still exited before the kernel printed anything." )
								.arg( usb_addr ).arg( usb_port );
						}
					}
					else
					{
						usb_line = tr( "USB mode is %1. The loader still exited before the kernel printed anything." )
							.arg( usb_type );
					}
					summary = tr(
						"The Inferno loader exited 0 before the kernel printed anything.\n\n"
						"%1\n\n"
						"Full log:\n%2" )
						.arg( usb_line, log_path );
				}
				else
				{
					summary = tr(
						"Apple SoC / iOS QEMU stopped (exit %1).\n\n"
						"Usual causes: companion USB remote not up, guest/SEP panic, "
						"or restore waiting on idevicerestore.\n\n"
						"Full log:\n%2" )
						.arg( exitCode )
						.arg( log_path );
				}
			}

			AQError( exitStatus == QProcess::CrashExit ? "QEMU Crashed!"
			                                           : "QEMU return value != 0",
			         summary );
			// Short modal FIRST (never dump raw_out  that freezes Error Log clicks).
			AQGraphic_Warning( tr( "iOS / Apple SoC stopped" ), summary );
			if( ! raw_out.isEmpty() )
				Show_QEMU_Error(
					tr( "=== Summary ===\n%1\n\n=== QEMU output ===\n%2" )
						.arg( summary, raw_out ) );
			else
				Show_QEMU_Error( summary );
		}
		else
		{
			QString error = QEMU_Stderr_History.trimmed();
			if( error.isEmpty() )
			{
				if( exitCode == 137 || exitCode == -9 || exitCode == 9 )
				{
					error = tr( "QEMU was terminated forcibly by the system (signal 9 / SIGKILL).\n\n"
					            "This commonly occurs when the host operating system runs out of physical memory "
					            "(Out Of Memory / OOM killer). The virtual machine '%1' is allocated %2 MB of RAM.\n\n"
					            "If this termination was caused by memory pressure, consider reducing the VM's assigned RAM in General settings." )
					        .arg( Machine_Name ).arg( Memory_Size );
				}
				else if( exitStatus == QProcess::CrashExit )
				{
					error = tr( "QEMU crashed or was terminated unexpectedly (exit code %1)." )
						.arg( exitCode );
				}
				else if( exitCode != 0 )
				{
					error = tr( "QEMU exited with code %1." ).arg( exitCode );
				}
				else if( ! QEMU_Stdout_History.trimmed().isEmpty() &&
				         ! QEMU_Stdout_History.contains( "monitor - type 'help'" ) )
				{
					error = QEMU_Stdout_History.trimmed();
				}
			}
			AQError( exitStatus == QProcess::CrashExit ? "QEMU Crashed!"
			                                           : "QEMU return value != 0",
			         error );
			Show_QEMU_Error( error );
			AQGraphic_Error( "Virtual_Machine::QEMU_Finished",
			                 ( exitCode == 137 || exitCode == -9 || exitCode == 9 ) ? tr( "Out of Memory" )
			                 : ( exitStatus == QProcess::CrashExit ? tr( "QEMU crashed" ) : tr( "QEMU failed to start" ) ),
			                 error, false );
		}
	}
	else
	{
		AQDebug( "void Virtual_Machine::QEMU_Finished( int exitCode, QProcess::ExitStatus exitStatus )",
				 "QEMU Closed" );
	}
	User_Requested_Power_Off = false;

    // Add VM USB devices to used USB list
    if( USB_Ports.count() > 0 )
    {
	    foreach( VM_USB usb_dev, USB_Ports ) System_Info::Delete_From_Used_USB_List( usb_dev );
    }

	if( ! Settings.value("Run_After_QEMU", "").toString().isEmpty() )
	{
		QProcess *after_proc = new QProcess();
		after_proc->start( Settings.value("Run_After_QEMU", "").toString() );
	}

	if( QMP )
	{
		QMP->Disconnect();
	}
	QMP_Port = 0;
	Serial_Console_Port = 0;
	Guest_Agent_Socket.clear();
	Guest_Files_Socket.clear();
	Embedded_Spice_Port = 0;
	Embedded_VNC_Port = 0;
}

void Virtual_Machine::Resume_Finished( const QString &returned_text )
{
	AQDebug( "void Virtual_Machine::Resume_Finished( const QString &returned_text )",
			 QString("Data: \"%1\"").arg(returned_text) );
	
	if( returned_text.contains("(qemu)") )
	{
		disconnect( this, SIGNAL(Ready_StdOut(const QString&)),
					this, SLOT(Resume_Finished(const QString&)) );
		
		Dont_Reinit = true;
		
		Hide_VM_Load_Window();
	}
	
    // might need to reconnect the usb tablet here...
}

void Virtual_Machine::Suspend_Finished( const QString &returned_text )
{
	AQDebug( "void Virtual_Machine::Suspend_Finished( const QString &returned_text )",
			 QString("Data: \"%1\"").arg(returned_text) );
	
	if( returned_text.simplified() == "(qemu)" )
	{
		disconnect( this, SIGNAL(Ready_StdOut(const QString&)),
					this,SLOT(Suspend_Finished(const QString&)) );
		
		Hide_VM_Save_Window();
		
		if( Quit_Before_Save )
		{
			Send_Emulator_Command( "quit\n" );
			Hide_Emu_Ctl_Win();
			Set_State( VM::VMS_Saved );
		}
		
		if( ! Save_VM() )
			AQError( "void Virtual_Machine::Save_VM_State( const QString &tag )",
					 "Saving Not Complete!" );
	}
	else if( returned_text.contains("No block device can accept snapshots") )
	{
		disconnect( this, SIGNAL(Ready_StdOut(const QString&)),
					this,SLOT(Suspend_Finished(const QString&)) );
		
		Hide_VM_Save_Window();
		AQGraphic_Warning( tr("Error!"),
						   tr("You must add HDD image in QCOW2 format to save virtual machine!") );
	}
}

void Virtual_Machine::Started_Booting( const QString &text )
{
	if( text.contains("VNC") || text.contains("Server") )
	{
		disconnect( this, SIGNAL(Ready_StdOut(const QString&) ),
				    this, SLOT(Started_Booting(const QString&)) );
		
		AQDebug( "void Virtual_Machine::Started_Booting( const QString &text )",
				 "emit Loading_Complete()" );
		emit Loading_Complete();
		Hide_VM_Load_Window();
	}
}

void Virtual_Machine::Execute_Emu_Ctl_Command( const QString &com )
{
	Send_Emulator_Command( qPrintable(com + "\n") );
	
	AQDebug( "void Virtual_Machine::Execute_Emu_Ctl_Command( const QString &com )",
			 "Run: " + com );
}

class Setting_Or_Preview_Helper
{
    public:
        Setting_Or_Preview_Helper(bool _preview)
        {
            preview = _preview;
        }

        bool either(bool settings)
        {
            if ( preview )
                return true;

            if ( settings )
                return true;

            return false;
        }

        bool setting(bool settings)
        {
            if ( preview )
                return false;

            if ( settings )
                return true;

            return false;
        }

        bool preview;
};

QString Virtual_Machine::GenerateHTMLInfoText(int info_mode)
{
    QTextEdit textedit;

    #define INFO_TEXT_INDENT 25

    if( info_mode != 0 && info_mode < 3)
    {
        // This is for the Tab Info background color
        QPalette qpal;
        textedit.setHtml( "<html><head><meta name=\"qrichtext\" content=\"1\" /><style type=\"text/css\">p, li { white-space: pre-wrap; }</style></head>"
                                         "<body style=\" font-family:'Sans Serif'; font-size:9pt; font-weight:400; font-style:normal; text-decoration:none;\">"
                                         "<p style=\"-qt-paragraph-type:empty; margin-top:0px; margin-bottom:0px; margin-left:0px; margin-right:0px; -qt-block-indent:0; text-indent:0px;\"></p></body></html>" );

        QTextCursor cursor = textedit.textCursor();
        QTextCharFormat format = QTextCharFormat();

        QTextCharFormat bold_format = format;
        bold_format.setFontWeight( QFont::Bold );

        if ( calculateContrast(qApp->palette().color(QPalette::Window),qApp->palette().color(QPalette::Link)) > 3.0 )
            bold_format.setForeground( qpal.color(QPalette::Link) );
        else
            bold_format.setForeground( qpal.color(QPalette::WindowText) );

        QTextTableFormat table_format;

        table_format.setAlignment( Qt::AlignLeft );
        table_format.setCellPadding( 0 );
        table_format.setCellSpacing( 0 );

        QVector<QTextLength> constraints;
        constraints << QTextLength( QTextLength::FixedLength, INFO_TEXT_INDENT ) << QTextLength( QTextLength::FixedLength, 220 );
        table_format.setColumnWidthConstraints(constraints);

        if( info_mode == 1 ) cursor.insertText( tr("You must create a new virtual machine"), bold_format );
        else if( info_mode == 2 ) cursor.insertText( tr("This VM uses the emulator \"%1\" that is not installed.\n"
                                                        "The VM cannot work!").arg( (Get_Machine_Accelerator() == VM::TCG) ? "TCG" : "KVM" ), bold_format );

        cursor.insertBlock();

        return textedit.toHtml();
    }

    Setting_Or_Preview_Helper soph(info_mode == 3 );

    // This is for the Tab Info background color
    QPalette qpal;
    textedit.setHtml( "<html><head><meta name=\"qrichtext\" content=\"1\" /><style type=\"text/css\">p, li { white-space: pre-wrap; }</style></head>"
                                     "<body style=\" font-family:'Sans Serif'; font-size:9pt; font-weight:400; font-style:normal; text-decoration:none;\">"
                                     "<p style=\"-qt-paragraph-type:empty; margin-top:0px; margin-bottom:0px; margin-left:0px; margin-right:0px; -qt-block-indent:0; text-indent:0px;\"></p></body></html>" );

    QTextCursor cursor = textedit.textCursor();
    QTextCharFormat format = QTextCharFormat();
    QTextFrame *topFrame = cursor.currentFrame();

    // Use Scrennshot in Save Mode
    if( Settings.value("Info/Show_Screenshot_in_Save_Mode", "no").toString() == "yes" )
    {
        // Find Full Size Screenshot
        QString img_path = AQ_File_Beside_VM( Get_VM_XML_File_Path(),
                Get_FS_Compatible_VM_Name( Get_Machine_Name() ) + QStringLiteral( "_screenshot" ) );

        if( ! QFile::exists(img_path) )
        {
            AQDebug( "void Main_Window::Update_Info_Text( int info_mode )",
                     "Screenshot Path is Empty!" );
        }
        else
        {
            /*cursor.insertHtml( "<img width=\"" +
                               QString::number(width() - ui.Machines_List->width() -50) +
                               "\" src=\"" + img_path + "\">" );*/
            cursor.insertHtml( "<img width=\"100%\" src=\"" + img_path + "\">" );

            return textedit.toHtml();
        }
    }

    QTextCharFormat bold_format = format;
    bold_format.setFontWeight( QFont::Bold );
    if ( calculateContrast(qApp->palette().color(QPalette::Window),qApp->palette().color(QPalette::Link)) > 3.0 )
        bold_format.setForeground( qpal.color(QPalette::Link) );
    else
        bold_format.setForeground( qpal.color(QPalette::WindowText) );

    QTextTableFormat table_format;

    table_format.setAlignment( Qt::AlignLeft );
    table_format.setCellPadding( 0 );
    table_format.setCellSpacing( 0 );

    QVector<QTextLength> constraints;
    constraints << QTextLength( QTextLength::FixedLength, INFO_TEXT_INDENT )
                << QTextLength( QTextLength::FixedLength, 220 )
                << QTextLength( QTextLength::VariableLength, 250 );
    table_format.setColumnWidthConstraints(constraints);

    // Vairables
    QTextTable *table;
    QTextFrame *frame;
    QTextFrameFormat frame_format;
    QTextTableCell cell;
    QTextCursor cell_cursor;

    // Machine State
    if( soph.either( Settings.value("Info/Machine_Details", "yes").toString() == "yes" ) )
    {

        cursor.insertText( tr("Machine"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );
        frame = cursor.currentFrame();

        frame_format = frame->frameFormat();
        frame_format.setBorder( 0 );
        frame->setFrameFormat( frame_format );

        if( soph.either ( Settings.value("Info/Machine_Name", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Name:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Get_Machine_Name(), format );
            table->insertRows( table->rows(), 1 );
        }

        if ( ! soph.preview )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("State:"), format );

            QString state_text = Get_State_Text();

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( state_text, format );
            table->insertRows( table->rows(), 1 );
        }
    }
    else
    {
        // this code is mainly here to prevent a segfault
        // it's a temporary hack, since all of the code in this method
        // should really be refactored/rewritten.

        table = cursor.insertTable( 1, 3, table_format );
        frame = cursor.currentFrame();

        frame_format = frame->frameFormat();
        frame_format.setBorder( 0 );
        frame->setFrameFormat( frame_format );
    }

    // General Tab
    if( Settings.value("Info/Machine_Accelerator", "yes").toString() == "yes" ||
        Settings.value("Info/Emulator_Version", "no").toString() == "yes" ||
        Settings.value("Info/Computer_Type", "yes").toString() == "yes" ||
        Settings.value("Info/Machine_Type", "no").toString() == "yes" ||
        Settings.value("Info/Boot_Priority", "yes").toString() == "yes" ||
        Settings.value("Info/CPU_Type", "no").toString() == "yes" ||
        Settings.value("Info/Number_of_CPU", "yes").toString() == "yes" ||
        Settings.value("Info/Video_Card", "yes").toString() == "yes" ||
        Settings.value("Info/Keyboard_Layout", "no").toString() == "yes" ||
        Settings.value("Info/Memory_Size", "yes").toString() == "yes" ||
        Settings.value("Info/Use_Sound", "yes").toString() == "yes" ||
        Settings.value("Info/Fullscreen", "yes").toString() == "yes" ||
        Settings.value("Info/Snapshot", "yes").toString() == "yes" ||
        Settings.value("Info/Localtime", "yes").toString() == "yes" ||
        soph.preview )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("General"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        if( soph.either( Settings.value("Info/Machine_Accelerator", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Accelerator:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText(
                VM::Accel_Display_Name( Get_Machine_Accelerator(), Launch_Via_WSL ),
                format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either( Settings.value("Info/Computer_Type", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Architecture:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            QString name;
            if ( Get_Current_Emulator_Devices()->System.QEMU_Name == Get_Computer_Type() &&
                 ! Get_Current_Emulator_Devices()->System.Caption.isEmpty() )
            {
                name = Get_Current_Emulator_Devices()->System.Caption;
            }
            if ( Get_Computer_Type().isEmpty() )
                name = tr("Default");

            cell_cursor.insertText( name, format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either( Settings.value("Info/Machine_Type", "no").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Machine Type:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            QString name;
            for ( int i = 0; i < Get_Current_Emulator_Devices()->Machine_List.count(); i++ )
            {
                if ( Get_Current_Emulator_Devices()->Machine_List.at(i).QEMU_Name == Get_Machine_Type() &&
                     ! Get_Current_Emulator_Devices()->Machine_List.at(i).Caption.isEmpty() )
                {
                    name = Get_Current_Emulator_Devices()->Machine_List.at(i).Caption;
                }
            }
            if ( Get_Machine_Type().isEmpty() )
                name = tr("Default");

            cell_cursor.insertText( name, format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either ( Settings.value("Info/Boot_Priority", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Boot Priority:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( VM::Boot_Order_To_String_List(Get_Boot_Order_List()).join("/"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either ( Settings.value("Info/CPU_Type", "no").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("CPU Type:"), format );

            QString name;
            for ( int i = 0; i < Get_Current_Emulator_Devices()->CPU_List.count(); i++ )
            {
                if ( Get_Current_Emulator_Devices()->CPU_List.at(i).QEMU_Name == Get_CPU_Type() &&
                     ! Get_Current_Emulator_Devices()->CPU_List.at(i).Caption.isEmpty() )
                {
                    name = Get_Current_Emulator_Devices()->CPU_List.at(i).Caption;
                }
            }
            if ( Get_CPU_Type().isEmpty() )
                name = tr("Default");

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( name, format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either ( Settings.value("Info/Number_of_CPU", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Number of CPU:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( QString::number(Get_SMP_CPU_Count()), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either ( Settings.value("Info/Video_Card", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Video Card:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            QString name;
            for ( int i = 0; i < Get_Current_Emulator_Devices()->Video_Card_List.count(); i++ )
            {
                if ( Get_Current_Emulator_Devices()->Video_Card_List.at(i).QEMU_Name == Get_Video_Card() &&
                     ! Get_Current_Emulator_Devices()->Video_Card_List.at(i).Caption.isEmpty() )
                {
                    name = Get_Current_Emulator_Devices()->Video_Card_List.at(i).Caption;
                }
            }
            if ( Get_Video_Card().isEmpty() )
                name = tr("Default");

            cell_cursor.insertText( name, format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either( Settings.value("Info/Keyboard_Layout", "no").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Keyboard Layout:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Get_Keyboard_Layout(), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either( Settings.value("Info/Memory_Size", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Memory Size:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( QString::number(Get_Memory_Size()), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.either ( Settings.value("Info/Use_Sound", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Sound:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if( Get_Audio_Cards().isEnabled() )
            {
                cell_cursor.insertText( tr("Yes"), format );
            }
            else
            {
                cell_cursor.insertText( tr("No"), format );
            }

            table->insertRows( table->rows(), 1 );
        }

        if( soph.setting( Settings.value("Info/Fullscreen", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Fullscreen Mode:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Fullscreen_Mode() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.setting( Settings.value("Info/Snapshot", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Snapshot Mode:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Snapshot_Mode() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( soph.setting( Settings.value("Info/Localtime", "yes").toString() == "yes" ) )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Local Time:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Local_Time() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }
    }

    // FDD/CD/HDD
    if( ( soph.either( Settings.value("Info/Show_FDD", "yes").toString() == "yes" ) &&
            (Get_FD0().Get_Enabled() ||
             Get_FD1().Get_Enabled() ||
             Get_Storage_Devices_List().count() > 0)) ||

        ( soph.either( Settings.value("Info/Show_CD", "yes").toString() == "yes" ) &&
            (Get_CD_ROM().Get_Enabled() ||
             Get_Storage_Devices_List().count() > 0)) ||

        ( soph.either( Settings.value("Info/Show_HDD", "yes").toString() == "yes" ) &&
            (Get_HDA().Get_Enabled() ||
             Get_HDB().Get_Enabled() ||
             Get_HDC().Get_Enabled() ||
             Get_HDD().Get_Enabled() ||
             Get_Storage_Devices_List().count() > 0)) )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("Devices"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        if( true /*Settings.value("Use_Device_Manager", "no").toString() == "yes"*/ )
        {
            QFileInfo fi;

            if( soph.either ( Settings.value("Info/Show_FDD", "yes").toString() == "yes" ) )
            {
                if( Get_FD0().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Floppy 1:"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();

                    fi = QFileInfo( Get_FD0().Get_File_Name() );

                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }

                if( Get_FD1().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Floppy 2:"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_FD1().Get_File_Name() );

                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }
            }

            if( soph.either ( Settings.value("Info/Show_CD", "yes").toString() == "yes" ) )
            {
                if( Get_CD_ROM().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("CD/DVD-ROM:"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_CD_ROM().Get_File_Name() );

                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }
            }

            if( soph.either ( Settings.value("Info/Show_HDD", "yes").toString() == "yes" ) )
            {
                if( Get_HDA().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Primary Master (HDA):"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_HDA().Get_File_Name() );
                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }

                if( Get_HDB().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Primary Slave (HDB):"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_HDB().Get_File_Name() );
                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }

                if( Get_HDC().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Secondary Master (HDC):"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_HDC().Get_File_Name() );
                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }

                if( Get_HDD().Get_Enabled() )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Secondary Slave (HDD):"), format );

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    fi = QFileInfo( Get_HDD().Get_File_Name() );
                    cell_cursor.insertText( fi.fileName(), format );
                    table->insertRows( table->rows(), 1 );
                }

                for( int sx = 0; sx < Get_Storage_Devices_List().count(); ++sx )
                {
                    const VM_Native_Storage_Device &dev = Get_Storage_Devices_List()[sx];
                    if( dev.Use_File_Path() && ! dev.Get_File_Path().isEmpty() )
                    {
                        cell = table->cellAt( table->rows()-1, 1 );
                        cell_cursor = cell.firstCursorPosition();
                        if( dev.Use_Media() && dev.Get_Media() == VM::DM_CD_ROM )
                            cell_cursor.insertText( tr("Optical Drive %1:").arg(sx + 1), format );
                        else
                            cell_cursor.insertText( tr("Storage Device %1:").arg(sx + 1), format );

                        cell = table->cellAt( table->rows()-1, 2 );
                        cell_cursor = cell.firstCursorPosition();
                        fi = QFileInfo( dev.Get_File_Path() );
                        cell_cursor.insertText( fi.fileName(), format );
                        table->insertRows( table->rows(), 1 );
                    }
                }
            }
        }
    }

    // Network
    if( soph.either( Settings.value("Info/Network_Cards", "yes").toString() == "yes" ) &&
        ((Use_Native_Network() == false && Get_Network_Cards_Count() > 0) ||
         (Use_Native_Network() == true  && Get_Network_Cards_Nativ().count() > 0)) )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("Network"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        if( Get_Use_Network() == false )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Network:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }
        else
        {
            if( Use_Native_Network() == false )
            {
                for( int nx = 0; nx < Get_Network_Cards_Count(); ++nx )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Card: ") + QString::number(nx+1), format );

                    QString con_mode = "";

                    switch( Get_Network_Card(nx).Get_Net_Mode() )
                    {
                        case VM::Net_Mode_Usermode:
                            con_mode = tr("User mode network stack");
                            break;

                        case VM::Net_Mode_Tuntap:
                            con_mode = tr("TUN/TAP Interface");
                            break;

                        case VM::Net_Mode_Tuntapfd:
                            con_mode = tr("TUN/TAP Interface");
                            break;

                        case VM::Net_Mode_Tcplisten:
                            con_mode = tr("TCP Socket");
                            break;

                        case VM::Net_Mode_Tcpfd:
                            con_mode = tr("TCP Socket");
                            break;

                        case VM::Net_Mode_Tcpconnect:
                            con_mode = tr("VLAN");
                            break;

                        case VM::Net_Mode_Multicast:
                            con_mode = tr("UDP multicast socket");
                            break;

                        case VM::Net_Mode_Multicastfd:
                            con_mode = tr("UDP multicast socket");
                            break;

                        default:
                            con_mode = tr("No Connection");
                            break;
                    }

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( con_mode, format );
                    table->insertRows( table->rows(), 1 );
                }
            }
            else
            {
                QList<VM_Net_Card_Native> Native_Cards = Get_Network_Cards_Nativ();

                for( int ix = 0; ix < Native_Cards.count(); ix++ )
                {
                    cell = table->cellAt( table->rows()-1, 1 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( tr("Item %1").arg(ix+1), format );

                    QString con_mode = "";

                    switch( Native_Cards[ix].Get_Network_Type() )
                    {
                        case VM::Net_Mode_Native_NIC:
                            con_mode = tr( "NIC" );
                            break;

                        case VM::Net_Mode_Native_User:
                            con_mode = tr( "User" );
                            break;

                        case VM::Net_Mode_Native_Chanel:
                            con_mode = tr( "Channel" );
                            break;

                        case VM::Net_Mode_Native_TAP:
                            con_mode = tr( "TAP" );
                            break;

                        case VM::Net_Mode_Native_Socket:
                            con_mode = tr( "Socket" );
                            break;

                        case VM::Net_Mode_Native_MulticastSocket:
                            con_mode = tr( "Multicast Socket" );
                            break;

                        case VM::Net_Mode_Native_VDE:
                            con_mode = tr( "VDE" );
                            break;

                        case VM::Net_Mode_Native_Dump:
                            con_mode = tr( "Dump" );
                            break;

                        default:
                            con_mode = tr( "Unknown Type Item" );
                            break;
                    }

                    cell = table->cellAt( table->rows()-1, 2 );
                    cell_cursor = cell.firstCursorPosition();
                    cell_cursor.insertText( con_mode, format );
                    table->insertRows( table->rows(), 1 );
                }
            }
        }
    }

    // Network Redirections
    if( soph.setting ( Settings.value("Info/Redirections", "no").toString() == "yes" ) )
    {
        if( Get_Use_Redirections() ||
            Get_Network_Redirections_Count() < 1 )
        {
            for( int rx = 0; rx < Get_Network_Redirections_Count(); ++rx )
            {
                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Redirection ") + QString::number(rx+1) + ":", format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText(
                        Get_Network_Redirection(rx).Get_Protocol() + " " +
                        QString::number(Get_Network_Redirection(rx).Get_Host_Port()) + ":" +
                        Get_Network_Redirection(rx).Get_Guest_IP() + ":" +
                        QString::number(Get_Network_Redirection(rx).Get_Guest_Port()), format );
                table->insertRows( table->rows(), 1 );
            }
        }
        else
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Redirections:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }
    }

    // Ports Tab
    if( ( soph.setting( Settings.value("Info/Serial_Port", "yes").toString() == "yes" ) && Get_Serial_Ports().count() > 0) ||
        ( soph.setting( Settings.value("Info/Parallel_Port", "yes").toString() == "yes" ) && Get_Parallel_Ports().count() > 0) ||
        ( soph.setting( Settings.value("Info/USB_Port", "yes").toString() == "yes" ) && Get_USB_Ports().count() > 0) )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("Ports"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        if( Settings.value("Info/Serial_Port", "yes").toString() == "yes" )
        {
            for( int ix = 0; ix < Get_Serial_Ports().count(); ix++ )
            {
                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Serial Port %1:").arg(ix), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();

                switch( Get_Serial_Ports()[ix].Get_Port_Redirection() )
                {
                    case VM::PR_Default:
                        cell_cursor.insertText( tr("Default"), format );
                        break;

                    case VM::PR_vc:
                        cell_cursor.insertText( tr("vc"), format );
                        break;

                    case VM::PR_pty:
                        cell_cursor.insertText( tr("pty"), format );
                        break;

                    case VM::PR_none:
                        cell_cursor.insertText( tr("none"), format );
                        break;

                    case VM::PR_null:
                        cell_cursor.insertText( tr("null"), format );
                        break;

                    case VM::PR_dev:
                        cell_cursor.insertText( tr("dev"), format );
                        break;

                    case VM::PR_host_port:
                        cell_cursor.insertText( tr("host_port"), format );
                        break;

                    case VM::PR_file:
                        cell_cursor.insertText( tr("file"), format );
                        break;

                    case VM::PR_stdio:
                        cell_cursor.insertText( tr("stdio"), format );
                        break;

                    case VM::PR_pipe:
                        cell_cursor.insertText( tr("pipe"), format );
                        break;

                    case VM::PR_udp:
                        cell_cursor.insertText( tr("udp"), format );
                        break;

                    case VM::PR_tcp:
                        cell_cursor.insertText( tr("tcp"), format );
                        break;

                    case VM::PR_telnet:
                        cell_cursor.insertText( tr("telnet"), format );
                        break;

                    case VM::PR_unix:
                        cell_cursor.insertText( tr("unix"), format );
                        break;

                    default:
                        cell_cursor.insertText( tr("Default"), format );
                        break;
                }

                table->insertRows( table->rows(), 1 );
            }
        }

        if( Settings.value("Info/Parallel_Port", "yes").toString() == "yes" )
        {
            for( int ix = 0; ix < Get_Parallel_Ports().count(); ix++ )
            {
                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Parallel Port %1:").arg(ix), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();

                switch( Get_Parallel_Ports()[ix].Get_Port_Redirection() )
                {
                case VM::PR_Default:
                    cell_cursor.insertText( tr("Default"), format );
                    break;

                case VM::PR_vc:
                    cell_cursor.insertText( tr("vc"), format );
                    break;

                case VM::PR_pty:
                    cell_cursor.insertText( tr("pty"), format );
                    break;

                case VM::PR_none:
                    cell_cursor.insertText( tr("none"), format );
                    break;

                case VM::PR_null:
                    cell_cursor.insertText( tr("null"), format );
                    break;

                case VM::PR_dev:
                    cell_cursor.insertText( tr("dev"), format );
                    break;

                case VM::PR_host_port:
                    cell_cursor.insertText( tr("host_port"), format );
                    break;

                case VM::PR_file:
                    cell_cursor.insertText( tr("file"), format );
                    break;

                case VM::PR_stdio:
                    cell_cursor.insertText( tr("stdio"), format );
                    break;

                case VM::PR_pipe:
                    cell_cursor.insertText( tr("pipe"), format );
                    break;

                case VM::PR_udp:
                    cell_cursor.insertText( tr("udp"), format );
                    break;

                case VM::PR_tcp:
                    cell_cursor.insertText( tr("tcp"), format );
                    break;

                case VM::PR_telnet:
                    cell_cursor.insertText( tr("telnet"), format );
                    break;

                case VM::PR_unix:
                    cell_cursor.insertText( tr("unix"), format );
                    break;

                default:
                    cell_cursor.insertText( tr("Default"), format );
                    break;
                }

                table->insertRows( table->rows(), 1 );
            }
        }

        if( Settings.value("Info/USB_Port", "yes").toString() == "yes" )
        {
            for( int ix = 0; ix < Get_USB_Ports().count(); ix++ )
            {
                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("USB Port %1:").arg(ix), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( Get_USB_Ports()[ix].Get_Manufacturer_Name() + " " +
                                        Get_USB_Ports()[ix].Get_Product_Name(), format );
                table->insertRows( table->rows(), 1 );
            }
        }
    }

    // Other Tab
    if( ( Settings.value("Info/Linux_Boot", "no").toString() == "yes" ||
        Settings.value("Info/ROM_File", "no").toString() == "yes" ||
        Settings.value("Info/MTDBlock", "no").toString() == "yes" ||
        Settings.value("Info/SD_Image", "no").toString() == "yes" ||
        Settings.value("Info/PFlash", "no").toString() == "yes" ||
        Settings.value("Info/VNC", "no").toString() == "yes" ||
        Settings.value("Info/SPICE", "no").toString() == "yes" ||
        Settings.value("Info/Acceleration", "no").toString() == "yes" ) && ! soph.preview )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("Other"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        // Acceleration
        if( Settings.value("Info/Acceleration", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Acceleration:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            //FIXME //or remove?
            cell_cursor.insertText( tr("Use If Possible"), format );

            table->insertRows( table->rows(), 1 );
        }

        // VNC
        if( Settings.value("Info/VNC", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("VNC Port:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if ( Use_VNC() )
                cell_cursor.insertText( QString::number( Get_VNC_Display_Number() + 5900 ) , format );
            else
                cell_cursor.insertText( QString::number( Settings.value("First_VNC_Port", "5910").toInt() + Get_Embedded_Display_Port() ) , format );

            table->insertRows( table->rows(), 1 );
        }

        // SPICE
        if( Settings.value("Info/SPICE", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("SPICE Port:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( QString::number(Get_SPICE().Get_Port()) , format );
            table->insertRows( table->rows(), 1 );
        }

        // Linux Boot
        if( Settings.value("Info/Linux_Boot", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Use Linux Boot:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Get_Use_Linux_Boot() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );

            if( Get_Use_Linux_Boot() )
            {
                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Kernel bzImage:"), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();
                QFileInfo lb_tmp = QFileInfo( Get_bzImage_Path() );
                cell_cursor.insertText( lb_tmp.fileName(), format );
                table->insertRows( table->rows(), 1 );

                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Initrd File:"), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();
                lb_tmp = QFileInfo( Get_Initrd_Path() );
                cell_cursor.insertText( lb_tmp.fileName(), format );
                table->insertRows( table->rows(), 1 );

                cell = table->cellAt( table->rows()-1, 1 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( tr("Kernel ComLine:"), format );

                cell = table->cellAt( table->rows()-1, 2 );
                cell_cursor = cell.firstCursorPosition();
                cell_cursor.insertText( Get_Kernel_ComLine() , format );
                table->insertRows( table->rows(), 1 );
            }
        }

        QFileInfo im_info;

        // ROM File
        if( Settings.value("Info/ROM_File", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("ROM File:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if( Get_Use_ROM_File() )
            {
                im_info = QFileInfo( Get_ROM_File() );
                cell_cursor.insertText( im_info.fileName(), format );
            }
            else
            {
                cell_cursor.insertText( tr("No"), format );
            }

            table->insertRows( table->rows(), 1 );
        }

        // On-Board Flash Image
        if( Settings.value("Info/MTDBlock", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("On-Board Flash Image:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if( Use_MTDBlock_File() )
            {
                im_info = QFileInfo( Get_MTDBlock_File() );
                cell_cursor.insertText( im_info.fileName(), format );
            }
            else
            {
                cell_cursor.insertText( tr("No"), format );
            }

            table->insertRows( table->rows(), 1 );
        }

        // SD Card Image
        if( Settings.value("Info/SD_Image", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("SD Card Image:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if( Use_SecureDigital_File() )
            {
                im_info = QFileInfo( Get_SecureDigital_File() );
                cell_cursor.insertText( im_info.fileName(), format );
            }
            else
            {
                cell_cursor.insertText( tr("No"), format );
            }

            table->insertRows( table->rows(), 1 );
        }

        // Parallel Flash Image
        if( Settings.value("Info/PFlash", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Parallel Flash Image:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();

            if( Use_PFlash_File() )
            {
                im_info = QFileInfo( Get_PFlash_File() );
                cell_cursor.insertText( im_info.fileName(), format );
            }
            else
            {
                cell_cursor.insertText( tr("No"), format );
            }

            table->insertRows( table->rows(), 1 );
        }
    }

    // Advanced Tab
    if( ( Settings.value("Info/RTC_TD_Hack", "no").toString() == "yes" ||
        Settings.value("Info/Win2K_Hack", "no").toString() == "yes" ||
        Settings.value("Info/No_Shutdown", "no").toString() == "yes" ||
        Settings.value("Info/No_Reboot", "no").toString() == "yes" ||
        Settings.value("Info/Start_CPU", "no").toString() == "yes" ||
        Settings.value("Info/Check_Boot_on_FDD", "no").toString() == "yes" ||
        Settings.value("Info/ACPI", "no").toString() == "yes" ||
        (Settings.value("Info/Start_Date", "no").toString() == "yes" && Use_Start_Date()) ||
        Settings.value("Info/No_Frame", "no").toString() == "yes" ||
        Settings.value("Info/Alt_Grab", "no").toString() == "yes" ||
        Settings.value("Info/No_Quit", "no").toString() == "yes" ||
        Settings.value("Info/Portrait", "no").toString() == "yes" ||
        Settings.value("Info/Curses", "no").toString() == "yes" ||
        Settings.value("Info/Show_Cursor", "no").toString() == "yes" ||
        (Settings.value("Info/Init_Graphical_Mode", "no").toString() == "yes" && Get_Init_Graphic_Mode().Get_Enabled() ) )
        && ! soph.preview )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("Advanced"), bold_format );
        cursor.insertBlock();

        table = cursor.insertTable( 1, 3, table_format );

        frame = cursor.currentFrame();
        frame->setFrameFormat( frame_format );

        if( Settings.value("Info/RTC_TD_Hack", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("RTC TD Hack:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_RTC_TD_Hack() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Win2K_Hack", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Windows 2000 Hack:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Win2K_Hack() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/No_Shutdown", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No Shutdown:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_No_Shutdown() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/No_Reboot", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No Reboot:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_No_Reboot() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Start_CPU", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Start CPU at Startup:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Start_CPU() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Check_Boot_on_FDD", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Check Boot Sector on FDD:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Check_FDD_Boot_Sector() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/ACPI", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Enable ACPI:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_ACPI() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Start_Date", "no").toString() == "yes" &&
            Use_Start_Date() )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Start Date:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Get_Start_Date().toString(), format );
            table->insertRows( table->rows(), 1 );
        }

        // Advanced -> QEMU Window Options
        if( Settings.value("Info/No_Frame", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No Frame:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_No_Frame() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Alt_Grab", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Alt Grab:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Alt_Grab() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/No_Quit", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("No Quit:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_No_Quit() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Portrait", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Portrait Mode:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Portrait() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Curses", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Curses:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Curses() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Show_Cursor", "no").toString() == "yes" )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Show Cursor:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( Use_Show_Cursor() ? tr("Yes") : tr("No"), format );
            table->insertRows( table->rows(), 1 );
        }

        if( Settings.value("Info/Init_Graphical_Mode", "no").toString() == "yes" &&
            Get_Init_Graphic_Mode().Get_Enabled() )
        {
            cell = table->cellAt( table->rows()-1, 1 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( tr("Initial Graphical Mode:"), format );

            cell = table->cellAt( table->rows()-1, 2 );
            cell_cursor = cell.firstCursorPosition();
            cell_cursor.insertText( QString("%1x%2x%3").arg(Get_Init_Graphic_Mode().Get_Width())
                                                       .arg(Get_Init_Graphic_Mode().Get_Height())
                                                       .arg(Get_Init_Graphic_Mode().Get_Depth()) , format );
            table->insertRows( table->rows(), 1 );
        }
    }

    // Show_QEMU_Arguments
    if( soph.setting ( Settings.value("Info/Show_QEMU_Args", "no").toString() == "yes" ) )
    {
        cursor.setPosition( topFrame->lastPosition() );
        cursor.insertText( tr("QEMU Arguments"), bold_format );
        cursor.insertBlock();

        QTextTableFormat table_format2;

        table_format2.setAlignment( Qt::AlignLeft );
        table_format2.setCellPadding( 0 );
        table_format2.setCellSpacing( 0 );

        QVector<QTextLength> constraints2;
        constraints2 << QTextLength( QTextLength::FixedLength, INFO_TEXT_INDENT )
                     << QTextLength( QTextLength::VariableLength, 500 )
                     << QTextLength( QTextLength::FixedLength, 10 );
        table_format2.setColumnWidthConstraints( constraints2 );

        QTextTable *table2 = cursor.insertTable( 1, 3, table_format2 );

        frame = cursor.currentFrame();
        QTextFrameFormat frame_format2 = frame->frameFormat();
        frame_format2.setBorder( 0 );
        frame->setFrameFormat( frame_format2 );

        cell = table2->cellAt( table2->rows()-1, 1 );
#ifdef Q_OS_WIN
        cell_cursor.insertText( Build_QEMU_Args_For_Tab_Info().join(" ").replace(" -"," ^\n    -"), format );
#else
        cell_cursor.insertText( Build_QEMU_Args_For_Tab_Info().join(" ").replace(" -"," \\\n    -"), format );
#endif
    }

    // Move the cursor to the top
    textedit.moveCursor(QTextCursor::Start);
    textedit.ensureCursorVisible();

    return textedit.toHtml();
}

//===========================================================================
