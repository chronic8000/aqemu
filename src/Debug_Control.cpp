/****************************************************************************
** Off-by-default local control path for automated AQEMU debugging.
****************************************************************************/

#include "Debug_Control.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QWidget>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTextStream>
#include <QThread>
#include <QUuid>

#ifdef Q_OS_WIN32
#include <windows.h>
#include <stdio.h>
#endif

#include "Main_Window.h"
#include "VM.h"
#include "VM_Devices.h"
#include "VM_Wizard_Window.h"
#include "Utils.h"
#include "WSL_Launch.h"
#include "Service.h"
#include "Run_Guard.h"
#include "main.h"

namespace {

bool g_debug_control_active = false;

bool Debug_VM_Name_OK( const QString &name )
{
	if( ! name.startsWith( QLatin1String( "AQEMU_Debug_" ) ) )
		return false;
	if( name.contains( QLatin1Char( '/' ) ) || name.contains( QLatin1Char( '\\' ) ) ||
	    name.contains( QLatin1String( ".." ) ) )
		return false;
	return QFileInfo( name ).fileName() == name;
}

void Debug_Dismiss_Modals()
{
	const QWidgetList widgets = QApplication::topLevelWidgets();
	for( int i = 0; i < widgets.count(); ++i )
	{
		QWidget *w = widgets.at( i );
		if( ! w || ! w->isVisible() )
			continue;
		if( qobject_cast<QMessageBox *>( w ) || w->inherits( "Error_Log_Window" ) )
			w->close();
	}
}

void Debug_Attach_Console()
{
#ifdef Q_OS_WIN32
	if( AttachConsole( ATTACH_PARENT_PROCESS ) )
	{
		freopen( "CONOUT$", "w", stdout );
		freopen( "CONOUT$", "w", stderr );
		freopen( "CONIN$", "r", stdin );
	}
#endif
}

void Debug_Write_Text( const QString &path, const QString &text )
{
	QFile f( path );
	if( f.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
		f.write( text.toUtf8() );
	const QByteArray utf8 = text.toUtf8();
	fwrite( utf8.constData(), 1, static_cast<size_t>( utf8.size() ), stdout );
	fflush( stdout );
}

QString Boot_Device_Name( VM::Boot_Device d )
{
	switch( d )
	{
		case VM::Boot_From_FDA: return QStringLiteral( "Floppy" );
		case VM::Boot_From_FDB: return QStringLiteral( "FloppyB" );
		case VM::Boot_From_CDROM: return QStringLiteral( "CDROM" );
		case VM::Boot_From_HDD: return QStringLiteral( "HDD" );
		case VM::Boot_From_Network1: return QStringLiteral( "Network" );
		case VM::Boot_From_Network2: return QStringLiteral( "Network2" );
		case VM::Boot_From_Network3: return QStringLiteral( "Network3" );
		case VM::Boot_From_Network4: return QStringLiteral( "Network4" );
		case VM::Boot_None: return QStringLiteral( "None" );
		default: return QStringLiteral( "Unknown" );
	}
}

QString First_Enabled_Boot( const Virtual_Machine *vm )
{
	if( ! vm )
		return QString();
	const QList<VM::Boot_Order> &list = vm->Get_Boot_Order_List();
	for( int i = 0; i < list.count(); ++i )
	{
		if( list[i].Enabled )
			return Boot_Device_Name( list[i].Type );
	}
	return QStringLiteral( "None" );
}

QJsonObject Dump_VM_Fields( const Virtual_Machine *vm )
{
	QJsonObject o;
	if( ! vm )
		return o;
	o.insert( QStringLiteral( "name" ), vm->Get_Machine_Name() );
	o.insert( QStringLiteral( "xml" ), vm->Get_VM_XML_File_Path() );
	o.insert( QStringLiteral( "computer" ), vm->Get_Computer_Type() );
	o.insert( QStringLiteral( "machine" ), vm->Get_Machine_Type() );
	o.insert( QStringLiteral( "cpu" ), vm->Get_CPU_Type() );
	o.insert( QStringLiteral( "smp" ), vm->Get_SMP_CPU_Count() );
	o.insert( QStringLiteral( "ram_mb" ), vm->Get_Memory_Size() );
	o.insert( QStringLiteral( "video" ), vm->Get_Video_Card() );
	o.insert( QStringLiteral( "boot" ), First_Enabled_Boot( vm ) );
	o.insert( QStringLiteral( "boot_letters" ), vm->Get_X86_Boot_Order_Letters() );
	o.insert( QStringLiteral( "uefi" ), vm->Use_UEFI() );
	o.insert( QStringLiteral( "fd0_enabled" ), vm->Get_FD0().Get_Enabled() );
	o.insert( QStringLiteral( "fd0" ), vm->Get_FD0().Get_File_Name() );
	o.insert( QStringLiteral( "cd_enabled" ), vm->Get_CD_ROM().Get_Enabled() );
	o.insert( QStringLiteral( "cdrom" ), vm->Get_CD_ROM().Get_File_Name() );
	o.insert( QStringLiteral( "hda_enabled" ), vm->Get_HDA().Get_Enabled() );
	o.insert( QStringLiteral( "hda" ), vm->Get_HDA().Get_File_Name() );
	o.insert( QStringLiteral( "network" ), vm->Get_Use_Network() );
	if( vm->Get_Network_Cards_Count() > 0 )
		o.insert( QStringLiteral( "nic" ), vm->Get_Network_Card( 0 ).Get_Card_Model() );
	o.insert( QStringLiteral( "wsl" ), vm->Use_Launch_Via_WSL() );
	o.insert( QStringLiteral( "state" ), vm->Get_State_Text() );
	return o;
}

bool Create_Raw_Image( const QString &qemu_img, const QString &path, qint64 bytes, QString *error )
{
	if( QFile::exists( path ) )
		return true;
	QDir().mkpath( QFileInfo( path ).absolutePath() );
	if( qemu_img.isEmpty() || ! QFile::exists( qemu_img ) )
	{
		QFile f( path );
		if( ! f.open( QIODevice::WriteOnly ) )
		{
			if( error ) *error = QStringLiteral( "Cannot create image %1" ).arg( path );
			return false;
		}
		if( ! f.resize( bytes ) )
		{
			if( error ) *error = QStringLiteral( "Cannot size image %1" ).arg( path );
			return false;
		}
		return true;
	}
	QProcess p;
	p.start( qemu_img, QStringList()
		<< QStringLiteral( "create" )
		<< QStringLiteral( "-f" ) << QStringLiteral( "raw" )
		<< path
		<< QString::number( bytes ) );
	if( ! p.waitForFinished( 15000 ) || p.exitCode() != 0 )
	{
		if( error ) *error = QStringLiteral( "qemu-img failed for %1: %2" )
			.arg( path, QString::fromLocal8Bit( p.readAllStandardError() ) );
		return false;
	}
	return true;
}

bool Create_Qcow2_Image( const QString &qemu_img, const QString &path, const QString &size, QString *error )
{
	if( QFile::exists( path ) )
		return true;
	QDir().mkpath( QFileInfo( path ).absolutePath() );
	if( qemu_img.isEmpty() || ! QFile::exists( qemu_img ) )
	{
		if( error ) *error = QStringLiteral( "qemu-img not found" );
		return false;
	}
	QProcess p;
	p.start( qemu_img, QStringList()
		<< QStringLiteral( "create" )
		<< QStringLiteral( "-f" ) << QStringLiteral( "qcow2" )
		<< path
		<< size );
	if( ! p.waitForFinished( 20000 ) || p.exitCode() != 0 )
	{
		if( error ) *error = QStringLiteral( "qemu-img qcow2 failed: %1" )
			.arg( QString::fromLocal8Bit( p.readAllStandardError() ) );
		return false;
	}
	return true;
}

QString Find_Qemu_Img()
{
	const Emulator emul = Get_Default_Emulator();
	const QString dir = emul.Get_Path();
	const QStringList names = QStringList()
		<< QStringLiteral( "qemu-img.exe" )
		<< QStringLiteral( "qemu-img" );
	for( int i = 0; i < names.count(); ++i )
	{
		const QString p = QDir( dir ).filePath( names[i] );
		if( QFile::exists( p ) )
			return p;
	}
	const QString app = QCoreApplication::applicationDirPath();
	for( int i = 0; i < names.count(); ++i )
	{
		const QString p = QDir( app ).filePath( names[i] );
		if( QFile::exists( p ) )
			return p;
	}
	return QString();
}

class Debug_Session
{
	public:
		Main_Window *window;
		VM_Wizard_Window *wizard;
		QJsonArray log;

		Debug_Session()
			: window( nullptr ), wizard( nullptr )
		{}

		~Debug_Session()
		{
			if( wizard )
			{
				wizard->close();
				delete wizard;
				wizard = nullptr;
			}
		}

		QJsonObject Fail( const QString &op, const QString &msg ) const
		{
			QJsonObject o;
			o.insert( QStringLiteral( "op" ), op );
			o.insert( QStringLiteral( "ok" ), false );
			o.insert( QStringLiteral( "error" ), msg );
			return o;
		}

		QJsonObject Ok( const QString &op ) const
		{
			QJsonObject o;
			o.insert( QStringLiteral( "op" ), op );
			o.insert( QStringLiteral( "ok" ), true );
			return o;
		}

		QJsonObject Run_Op( const QJsonObject &cmd )
		{
			const QString op = cmd.value( QStringLiteral( "op" ) ).toString();
			if( op == QLatin1String( "ping" ) )
				return Op_Ping();
			if( op == QLatin1String( "list_vms" ) )
				return Op_List();
			if( op == QLatin1String( "open_wizard" ) )
				return Op_Open_Wizard();
			if( op == QLatin1String( "wizard_select_os" ) )
				return Op_Wizard_Select_OS( cmd );
			if( op == QLatin1String( "wizard_select_computer" ) )
				return Op_Wizard_Select_Computer( cmd );
			if( op == QLatin1String( "wizard_next" ) )
				return Op_Wizard_Next();
			if( op == QLatin1String( "wizard_back" ) )
				return Op_Wizard_Back();
			if( op == QLatin1String( "wizard_snapshot" ) )
				return Op_Wizard_Snapshot();
			if( op == QLatin1String( "wizard_preview" ) )
				return Op_Wizard_Preview();
			if( op == QLatin1String( "close_wizard" ) )
				return Op_Close_Wizard();
			if( op == QLatin1String( "wizard_walk" ) )
				return Op_Wizard_Walk( cmd );
			if( op == QLatin1String( "create_test_vm" ) )
				return Op_Create_Test_VM( cmd );
			if( op == QLatin1String( "select_vm" ) )
				return Op_Select_VM( cmd );
			if( op == QLatin1String( "ui_get" ) )
				return Op_UI_Get();
			if( op == QLatin1String( "ui_set" ) )
				return Op_UI_Set( cmd );
			if( op == QLatin1String( "apply_save" ) )
				return Op_Apply_Save();
			if( op == QLatin1String( "dump_saved" ) )
				return Op_Dump_Saved();
			if( op == QLatin1String( "dump_qemu" ) )
				return Op_Dump_QEMU();
			if( op == QLatin1String( "compare" ) )
				return Op_Compare();
			if( op == QLatin1String( "start_vm" ) )
				return Op_Start( cmd );
			if( op == QLatin1String( "wait" ) )
				return Op_Wait( cmd );
			if( op == QLatin1String( "stop_vm" ) )
				return Op_Stop();
			if( op == QLatin1String( "status" ) )
				return Op_Status();
			if( op == QLatin1String( "delete_test_vm" ) )
				return Op_Delete_Test_VM( cmd );
			return Fail( op, QStringLiteral( "Unknown op" ) );
		}

	private:
		Virtual_Machine *Current() const
		{
			return window ? window->Debug_Current_VM() : nullptr;
		}

		QJsonObject Op_Ping()
		{
			QJsonObject o = Ok( QStringLiteral( "ping" ) );
			o.insert( QStringLiteral( "version" ), QStringLiteral( CURRENT_AQEMU_VERSION ) );
			o.insert( QStringLiteral( "host_arch" ), AQ_Get_Host_CPU_Architecture() );
			o.insert( QStringLiteral( "app" ), QCoreApplication::applicationFilePath() );
			o.insert( QStringLiteral( "main_window" ), window != nullptr );
			o.insert( QStringLiteral( "vm_count" ), window ? window->Debug_VM_Count() : 0 );
			return o;
		}

		QJsonObject Op_List()
		{
			QJsonObject o = Ok( QStringLiteral( "list_vms" ) );
			o.insert( QStringLiteral( "vms" ), window ? window->Debug_List_VMs() : QJsonArray() );
			return o;
		}

		QJsonObject Op_Open_Wizard()
		{
			if( ! window )
				return Fail( QStringLiteral( "open_wizard" ), QStringLiteral( "Main window missing" ) );
			if( wizard )
			{
				wizard->close();
				delete wizard;
				wizard = nullptr;
			}
			QElapsedTimer t;
			t.start();
			wizard = new VM_Wizard_Window( window );
			wizard->Set_VM_List( window->Debug_VM_List() );
			const qint64 ctor_ms = t.elapsed();
			wizard->show();
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "open_wizard" ) );
			o.insert( QStringLiteral( "ctor_ms" ), ctor_ms );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Select_OS( const QJsonObject &cmd )
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_select_os" ), QStringLiteral( "Wizard not open" ) );
			const QString name = cmd.value( QStringLiteral( "name" ) ).toString();
			wizard->Select_Guest_OS( name );
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "wizard_select_os" ) );
			o.insert( QStringLiteral( "name" ), name );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Select_Computer( const QJsonObject &cmd )
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_select_computer" ), QStringLiteral( "Wizard not open" ) );
			const QString name = cmd.value( QStringLiteral( "name" ) ).toString();
			if( ! wizard->Debug_Select_Computer( name ) )
				return Fail( QStringLiteral( "wizard_select_computer" ), QStringLiteral( "Computer type not in combo: %1" ).arg( name ) );
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "wizard_select_computer" ) );
			o.insert( QStringLiteral( "name" ), name );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Next()
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_next" ), QStringLiteral( "Wizard not open" ) );
			wizard->Debug_Next();
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "wizard_next" ) );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Back()
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_back" ), QStringLiteral( "Wizard not open" ) );
			wizard->Debug_Back();
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "wizard_back" ) );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Snapshot()
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_snapshot" ), QStringLiteral( "Wizard not open" ) );
			QJsonObject o = Ok( QStringLiteral( "wizard_snapshot" ) );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Wizard_Preview()
		{
			if( ! wizard )
				return Fail( QStringLiteral( "wizard_preview" ), QStringLiteral( "Wizard not open" ) );
			const bool preview_ok = wizard->Debug_Preview_Finish();
			QJsonObject o = Ok( QStringLiteral( "wizard_preview" ) );
			o.insert( QStringLiteral( "finish_preview" ), preview_ok );
			o.insert( QStringLiteral( "snapshot" ), wizard->Debug_Snapshot() );
			return o;
		}

		QJsonObject Op_Close_Wizard()
		{
			if( wizard )
			{
				wizard->close();
				delete wizard;
				wizard = nullptr;
			}
			return Ok( QStringLiteral( "close_wizard" ) );
		}

		QJsonObject Walk_One_Route( const QString &kind, const QString &name )
		{
			QJsonObject row;
			row.insert( QStringLiteral( "kind" ), kind );
			row.insert( QStringLiteral( "name" ), name );
			wizard->Debug_Next();
			QApplication::processEvents();
			QString page = wizard->Debug_Page_Name();
			const bool confirmed = page == QLatin1String( "Architecture" )
				|| page == QLatin1String( "Confirm QEMU system" );
			if( confirmed )
			{
				const bool preview_ok = wizard->Debug_Preview_Finish();
				row.insert( QStringLiteral( "finish_preview" ), preview_ok );
			}
			const QJsonObject snap = wizard->Debug_Snapshot();
			row.insert( QStringLiteral( "snapshot" ), snap );
			page = snap.value( QStringLiteral( "page" ) ).toString();
			row.insert( QStringLiteral( "confirmed" ), confirmed );
			if( ! confirmed )
				row.insert( QStringLiteral( "stopped_on" ), page );
			for( int guard = 0; guard < 8; ++guard )
			{
				const QString now = wizard->Debug_Page_Name();
				if( now == QLatin1String( "Guest Operating System" )
				    || now == QLatin1String( "System / Machine Platform" )
				    || now == QLatin1String( "Select Machine" )
				    || now == QLatin1String( "CPU Architecture" ) )
					break;
				wizard->Debug_Back();
				QApplication::processEvents();
			}
			return row;
		}

		QJsonObject Op_Wizard_Walk( const QJsonObject &cmd )
		{
			Q_UNUSED( cmd );
			if( ! window )
				return Fail( QStringLiteral( "wizard_walk" ), QStringLiteral( "Main window missing" ) );

			QJsonArray routes;
			int confirmed = 0;
			int stopped = 0;

			auto open_fresh = [ this ]()
			{
				if( wizard )
				{
					wizard->close();
					delete wizard;
					wizard = nullptr;
				}
				wizard = new VM_Wizard_Window( window );
				wizard->Set_VM_List( window->Debug_VM_List() );
				wizard->show();
				QApplication::processEvents();
			};

			open_fresh();
			wizard->Debug_Choose_Method( QStringLiteral( "os" ) );
			wizard->Debug_Next();
			QApplication::processEvents();
			const QStringList os_leaves = wizard->Debug_OS_Leaves();
			for( int i = 0; i < os_leaves.count(); ++i )
			{
				wizard->Select_Guest_OS( os_leaves.at( i ) );
				QApplication::processEvents();
				QJsonObject row = Walk_One_Route( QStringLiteral( "os" ), os_leaves.at( i ) );
				if( row.value( QStringLiteral( "confirmed" ) ).toBool() )
					confirmed++;
				else
					stopped++;
				routes.append( row );
			}

			open_fresh();
			wizard->Debug_Choose_Method( QStringLiteral( "platform" ) );
			wizard->Debug_Next();
			QApplication::processEvents();
			const QStringList plat_leaves = wizard->Debug_Platform_Leaves();
			for( int i = 0; i < plat_leaves.count(); ++i )
			{
				if( ! wizard->Debug_Select_Platform( plat_leaves.at( i ) ) )
				{
					QJsonObject row;
					row.insert( QStringLiteral( "kind" ), QStringLiteral( "platform" ) );
					row.insert( QStringLiteral( "name" ), plat_leaves.at( i ) );
					row.insert( QStringLiteral( "confirmed" ), false );
					row.insert( QStringLiteral( "stopped_on" ), QStringLiteral( "platform leaf not found" ) );
					stopped++;
					routes.append( row );
					continue;
				}
				QApplication::processEvents();
				QJsonObject row = Walk_One_Route( QStringLiteral( "platform" ), plat_leaves.at( i ) );
				if( row.value( QStringLiteral( "confirmed" ) ).toBool() )
					confirmed++;
				else
					stopped++;
				routes.append( row );
			}

			open_fresh();
			wizard->Debug_Choose_Method( QStringLiteral( "arch" ) );
			wizard->Debug_Next();
			QApplication::processEvents();
			const QStringList arches = wizard->Debug_Arch_Names();
			for( int a = 0; a < arches.count(); ++a )
			{
				if( ! wizard->Debug_Select_Arch( arches.at( a ) ) )
					continue;
				wizard->Debug_Next();
				QApplication::processEvents();
				const QStringList machines = wizard->Debug_Arch_Machine_Leaves();
				for( int m = 0; m < machines.count(); ++m )
				{
					if( ! wizard->Debug_Select_Arch_Machine( machines.at( m ) ) )
						continue;
					QApplication::processEvents();
					const QString route_name = arches.at( a ) + QLatin1String( " / " ) + machines.at( m );
					QJsonObject row = Walk_One_Route( QStringLiteral( "arch" ), route_name );
					if( row.value( QStringLiteral( "confirmed" ) ).toBool() )
						confirmed++;
					else
						stopped++;
					routes.append( row );
				}
				wizard->Debug_Back();
				QApplication::processEvents();
			}

			if( wizard )
			{
				wizard->close();
				delete wizard;
				wizard = nullptr;
			}

			QJsonObject o = Ok( QStringLiteral( "wizard_walk" ) );
			o.insert( QStringLiteral( "route_count" ), routes.count() );
			o.insert( QStringLiteral( "confirmed" ), confirmed );
			o.insert( QStringLiteral( "stopped" ), stopped );
			o.insert( QStringLiteral( "routes" ), routes );
			return o;
		}

		QJsonObject Op_Create_Test_VM( const QJsonObject &cmd )
		{
			if( ! window )
				return Fail( QStringLiteral( "create_test_vm" ), QStringLiteral( "Main window missing" ) );

			QString name = cmd.value( QStringLiteral( "name" ) ).toString();
			if( name.isEmpty() )
				name = QStringLiteral( "AQEMU_Debug_BootTest" );
			if( ! Debug_VM_Name_OK( name ) )
				return Fail( QStringLiteral( "create_test_vm" ), QStringLiteral( "Debug VM name is not a safe file name" ) );

			const QString vm_dir = AQEMU_Default_VM_Directory();
			QDir().mkpath( vm_dir );
			const QString xml = QDir( vm_dir ).filePath( name + QStringLiteral( ".aqemu" ) );
			const QString hda = QDir( vm_dir ).filePath( name + QStringLiteral( "_HDA.qcow2" ) );
			const QString fda = QDir( vm_dir ).filePath( name + QStringLiteral( "_FD0.img" ) );
			const QString iso = cmd.value( QStringLiteral( "cdrom" ) ).toString();

			if( window->Debug_Select_VM( name ) )
			{
				QJsonObject o = Ok( QStringLiteral( "create_test_vm" ) );
				o.insert( QStringLiteral( "reused" ), true );
				o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( Current() ) );
				return o;
			}

			const QString qemu_img = Find_Qemu_Img();
			QString err;
			if( ! Create_Qcow2_Image( qemu_img, hda, QStringLiteral( "64M" ), &err ) )
				return Fail( QStringLiteral( "create_test_vm" ), err );
			if( ! Create_Raw_Image( qemu_img, fda, 1474560, &err ) )
				return Fail( QStringLiteral( "create_test_vm" ), err );

			Virtual_Machine *vm = new Virtual_Machine();
			vm->Set_Machine_Name( name );
			vm->Set_VM_XML_File_Path( xml );
			vm->Set_UID( QUuid::createUuid().toString() );

			QString computer = cmd.value( QStringLiteral( "computer" ) ).toString();
			if( computer.isEmpty() )
				computer = QStringLiteral( "qemu-system-x86_64" );
			vm->Set_Computer_Type( computer );

			QString machine = cmd.value( QStringLiteral( "machine" ) ).toString();
			if( machine.isEmpty() )
				machine = QStringLiteral( "pc" );
			vm->Set_Machine_Type( machine );
			vm->Set_CPU_Type( cmd.value( QStringLiteral( "cpu" ) ).toString( QStringLiteral( "qemu64" ) ) );
			vm->Set_SMP_CPU_Count( 1 );
			vm->Set_Memory_Size( cmd.value( QStringLiteral( "ram_mb" ) ).toInt( 256 ) );
			vm->Set_Video_Card( QStringLiteral( "std" ) );
			vm->Set_HDA( VM_HDD( true, hda ) );
			vm->Set_FD0( VM_Storage_Device( true, fda ) );
			vm->Set_Use_Network( true );
			VM_Net_Card nic;
			QString nic_model = cmd.value( QStringLiteral( "nic" ) ).toString();
			if( nic_model.isEmpty() )
				nic_model = QStringLiteral( "e1000" );
			nic.Set_Card_Model( nic_model );
			nic.Set_Net_Mode( VM::Net_Mode_Usermode );
			vm->Add_Network_Card( nic );
			if( ! iso.isEmpty() )
				vm->Set_CD_ROM( VM_Storage_Device( true, iso ) );
			else
				vm->Set_CD_ROM( VM_Storage_Device( false, QString() ) );

			vm->Use_Launch_Via_WSL( cmd.value( QStringLiteral( "wsl" ) ).toBool( false ) );
			vm->Use_Local_Time( true );

			QList<VM::Boot_Order> boot = VM::Expand_Boot_Order_List( QList<VM::Boot_Order>() );
			VM::Boot_Device want = VM::Boot_From_HDD;
			const QString boot_name = cmd.value( QStringLiteral( "boot" ) ).toString( QStringLiteral( "HDD" ) );
			if( boot_name.compare( QLatin1String( "Floppy" ), Qt::CaseInsensitive ) == 0 )
				want = VM::Boot_From_FDA;
			else if( boot_name.compare( QLatin1String( "CDROM" ), Qt::CaseInsensitive ) == 0 ||
			         boot_name.compare( QLatin1String( "CD-ROM" ), Qt::CaseInsensitive ) == 0 )
				want = VM::Boot_From_CDROM;
			else if( boot_name.compare( QLatin1String( "Network" ), Qt::CaseInsensitive ) == 0 )
				want = VM::Boot_From_Network1;
			VM::Set_Boot_Order_Single( boot, want );
			vm->Set_Boot_Order_List( boot );

			if( ! vm->Save_VM() )
			{
				delete vm;
				return Fail( QStringLiteral( "create_test_vm" ), QStringLiteral( "Save_VM failed" ) );
			}

			window->Add_VM_To_List( vm );
			QApplication::processEvents();

			QJsonObject o = Ok( QStringLiteral( "create_test_vm" ) );
			o.insert( QStringLiteral( "reused" ), false );
			o.insert( QStringLiteral( "qemu_img" ), qemu_img );
			o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( Current() ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			return o;
		}

		QJsonObject Op_Select_VM( const QJsonObject &cmd )
		{
			const QString name = cmd.value( QStringLiteral( "name" ) ).toString();
			if( ! window || ! window->Debug_Select_VM( name ) )
				return Fail( QStringLiteral( "select_vm" ), QStringLiteral( "VM not found: %1" ).arg( name ) );
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "select_vm" ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			return o;
		}

		QJsonObject Op_UI_Get()
		{
			if( ! window )
				return Fail( QStringLiteral( "ui_get" ), QStringLiteral( "Main window missing" ) );
			QJsonObject o = Ok( QStringLiteral( "ui_get" ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			return o;
		}

		QJsonObject Op_UI_Set( const QJsonObject &cmd )
		{
			if( ! window )
				return Fail( QStringLiteral( "ui_set" ), QStringLiteral( "Main window missing" ) );
			QString err;
			if( ! window->Debug_Set_UI( cmd, &err ) )
				return Fail( QStringLiteral( "ui_set" ), err );
			QApplication::processEvents();
			QJsonObject o = Ok( QStringLiteral( "ui_set" ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			return o;
		}

		QJsonObject Op_Apply_Save()
		{
			if( ! window )
				return Fail( QStringLiteral( "apply_save" ), QStringLiteral( "Main window missing" ) );
			QString err;
			if( ! window->Debug_Apply_And_Save( &err ) )
				return Fail( QStringLiteral( "apply_save" ), err );
			QJsonObject o = Ok( QStringLiteral( "apply_save" ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( Current() ) );
			return o;
		}

		QJsonObject Op_Dump_Saved()
		{
			Virtual_Machine *vm = Current();
			if( ! vm )
				return Fail( QStringLiteral( "dump_saved" ), QStringLiteral( "No VM selected" ) );
			Virtual_Machine loaded;
			if( ! loaded.Load_VM( vm->Get_VM_XML_File_Path() ) )
				return Fail( QStringLiteral( "dump_saved" ), QStringLiteral( "Reload of saved XML failed" ) );
			QJsonObject o = Ok( QStringLiteral( "dump_saved" ) );
			o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( &loaded ) );
			return o;
		}

		QJsonObject Op_Dump_QEMU()
		{
			Virtual_Machine *vm = Current();
			if( ! vm )
				return Fail( QStringLiteral( "dump_qemu" ), QStringLiteral( "No VM selected" ) );
			const QString bin = vm->Get_Current_Emulator_Binary_Path( vm->Get_Computer_Type() );
			const QStringList args = vm->Build_QEMU_Args();
			QJsonArray arr;
			for( int i = 0; i < args.count(); ++i )
				arr.append( args[i] );
			QJsonObject o = Ok( QStringLiteral( "dump_qemu" ) );
			o.insert( QStringLiteral( "binary" ), bin );
			o.insert( QStringLiteral( "args" ), arr );
			o.insert( QStringLiteral( "command" ), bin + QLatin1Char( ' ' ) + args.join( QLatin1Char( ' ' ) ) );
			o.insert( QStringLiteral( "has_boot_flag" ), args.contains( QStringLiteral( "-boot" ) ) );
			int boot_ix = args.indexOf( QStringLiteral( "-boot" ) );
			if( boot_ix >= 0 && boot_ix + 1 < args.count() )
				o.insert( QStringLiteral( "boot_arg" ), args[ boot_ix + 1 ] );
			bool cd_attached = false;
			for( int i = 0; i < args.count(); ++i )
			{
				if( args[i].contains( QLatin1String( "media=cdrom" ) ) ||
				    args[i].contains( QLatin1String( "aqemu-cdrom" ) ) ||
				    args[i].contains( QLatin1String( "scsi-cd" ) ) ||
				    args[i].contains( QLatin1String( "ide-cd" ) ) )
					cd_attached = true;
			}
			o.insert( QStringLiteral( "cd_attached" ), cd_attached );
			const int audio_ix = args.indexOf( QStringLiteral( "-audiodev" ) );
			if( audio_ix >= 0 && audio_ix + 1 < args.count() )
				o.insert( QStringLiteral( "audiodev" ), args[ audio_ix + 1 ] );
			const int machine_ix = args.indexOf( QStringLiteral( "-machine" ) );
			if( machine_ix >= 0 && machine_ix + 1 < args.count() )
				o.insert( QStringLiteral( "machine_arg" ), args[ machine_ix + 1 ] );
			const int display_ix = args.indexOf( QStringLiteral( "-display" ) );
			if( display_ix >= 0 && display_ix + 1 < args.count() )
				o.insert( QStringLiteral( "display" ), args[ display_ix + 1 ] );
			o.insert( QStringLiteral( "wsl" ), vm->Use_Launch_Via_WSL() );
			if( vm->Use_Launch_Via_WSL() )
			{
				const QStringList wsl = Rewrite_Args_For_WSL( args );
				QJsonArray warr;
				for( int i = 0; i < wsl.count(); ++i )
					warr.append( wsl[i] );
				o.insert( QStringLiteral( "wsl_args" ), warr );
			}
			return o;
		}

		QJsonObject Op_Compare()
		{
			Virtual_Machine *vm = Current();
			if( ! vm || ! window )
				return Fail( QStringLiteral( "compare" ), QStringLiteral( "No VM selected" ) );
			Virtual_Machine loaded;
			loaded.Load_VM( vm->Get_VM_XML_File_Path() );
			const QStringList args = vm->Build_QEMU_Args();
			QJsonObject o = Ok( QStringLiteral( "compare" ) );
			o.insert( QStringLiteral( "ui" ), window->Debug_Read_UI() );
			o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( &loaded ) );
			o.insert( QStringLiteral( "memory_after_args" ), Dump_VM_Fields( vm ) );
			QJsonArray arr;
			for( int i = 0; i < args.count(); ++i )
				arr.append( args[i] );
			o.insert( QStringLiteral( "args" ), arr );
			o.insert( QStringLiteral( "has_boot_flag" ), args.contains( QStringLiteral( "-boot" ) ) );
			int boot_ix = args.indexOf( QStringLiteral( "-boot" ) );
			if( boot_ix >= 0 && boot_ix + 1 < args.count() )
				o.insert( QStringLiteral( "boot_arg" ), args[ boot_ix + 1 ] );
			bool bootindex = false;
			for( int i = 0; i < args.count(); ++i )
			{
				if( args[i].contains( QLatin1String( "bootindex=" ) ) ||
				    args[i].contains( QLatin1String( "bootindexA=" ) ) ||
				    args[i].contains( QLatin1String( "bootindexB=" ) ) )
					bootindex = true;
			}
			o.insert( QStringLiteral( "has_bootindex" ), bootindex );
			return o;
		}

		QJsonObject Op_Wait( const QJsonObject &cmd )
		{
			int ms = cmd.value( QStringLiteral( "ms" ) ).toInt( 1000 );
			if( ms < 0 )
				ms = 0;
			if( ms > 120000 )
				ms = 120000;
			QElapsedTimer t;
			t.start();
			while( t.elapsed() < ms )
			{
				QApplication::processEvents( QEventLoop::AllEvents, 50 );
				Debug_Dismiss_Modals();
				QThread::msleep( 50 );
			}
			QJsonObject o = Ok( QStringLiteral( "wait" ) );
			o.insert( QStringLiteral( "ms" ), ms );
			Virtual_Machine *vm = Current();
			if( vm )
				o.insert( QStringLiteral( "state" ), vm->Get_State_Text() );
			return o;
		}

		QJsonObject Op_Start( const QJsonObject &cmd )
		{
			Virtual_Machine *vm = Current();
			if( ! vm )
				return Fail( QStringLiteral( "start_vm" ), QStringLiteral( "No VM selected" ) );
			const int timeout_ms = cmd.value( QStringLiteral( "timeout_ms" ) ).toInt( 12000 );
			QElapsedTimer t;
			t.start();
			const bool started = AQEMU_Service::get().call( QStringLiteral( "start" ), vm );
			while( t.elapsed() < timeout_ms )
			{
				QApplication::processEvents( QEventLoop::AllEvents, 50 );
				Debug_Dismiss_Modals();
				if( vm->Get_State() == VM::VMS_Running || vm->Get_State() == VM::VMS_In_Error )
					break;
				if( vm->Get_State() == VM::VMS_Power_Off && t.elapsed() > 1500 )
					break;
				QThread::msleep( 50 );
			}
			Debug_Dismiss_Modals();
			QJsonObject o;
			o.insert( QStringLiteral( "op" ), QStringLiteral( "start_vm" ) );
			o.insert( QStringLiteral( "started_call" ), started );
			o.insert( QStringLiteral( "elapsed_ms" ), t.elapsed() );
			o.insert( QStringLiteral( "state" ), vm->Get_State_Text() );
			const bool running = vm->Get_State() == VM::VMS_Running;
			const bool hung = ! running && t.elapsed() >= timeout_ms && vm->Get_State() != VM::VMS_In_Error;
			o.insert( QStringLiteral( "ok" ), running );
			o.insert( QStringLiteral( "hang" ), hung );
			o.insert( QStringLiteral( "launch_failed" ), ! running );
			const QString qemu_err = vm->Get_QEMU_Stderr_History().trimmed();
			if( ! qemu_err.isEmpty() )
				o.insert( QStringLiteral( "qemu_stderr" ), qemu_err.left( 2000 ) );
			if( hung )
				o.insert( QStringLiteral( "error" ), QStringLiteral( "Start timed out" ) );
			else if( ! running )
				o.insert( QStringLiteral( "error" ),
					qemu_err.isEmpty() ? QStringLiteral( "QEMU did not reach Running" ) : qemu_err.left( 500 ) );
			return o;
		}

		QJsonObject Op_Stop()
		{
			Virtual_Machine *vm = Current();
			if( ! vm )
				return Fail( QStringLiteral( "stop_vm" ), QStringLiteral( "No VM selected" ) );
			AQEMU_Service::get().call( QStringLiteral( "stop" ), vm );
			QElapsedTimer t;
			t.start();
			while( t.elapsed() < 8000 )
			{
				QApplication::processEvents( QEventLoop::AllEvents, 50 );
				if( vm->Get_State() != VM::VMS_Running && vm->Get_State() != VM::VMS_Pause )
					break;
				QThread::msleep( 50 );
			}
			if( vm->Get_State() == VM::VMS_Running || vm->Get_State() == VM::VMS_Pause )
				vm->Destroy_QEMU();
			QJsonObject o = Ok( QStringLiteral( "stop_vm" ) );
			o.insert( QStringLiteral( "state" ), vm->Get_State_Text() );
			o.insert( QStringLiteral( "elapsed_ms" ), t.elapsed() );
			return o;
		}

		QJsonObject Op_Status()
		{
			Virtual_Machine *vm = Current();
			QJsonObject o = Ok( QStringLiteral( "status" ) );
			o.insert( QStringLiteral( "saved" ), Dump_VM_Fields( vm ) );
			if( vm )
				o.insert( QStringLiteral( "state" ), vm->Get_State_Text() );
			return o;
		}

		QJsonObject Op_Delete_Test_VM( const QJsonObject &cmd )
		{
			QString name = cmd.value( QStringLiteral( "name" ) ).toString();
			if( name.isEmpty() )
				name = QStringLiteral( "AQEMU_Debug_BootTest" );
			if( ! Debug_VM_Name_OK( name ) )
				return Fail( QStringLiteral( "delete_test_vm" ), QStringLiteral( "Refusing to delete non-debug VM" ) );
			if( window )
				window->Debug_Select_VM( name );
			Virtual_Machine *vm = Current();
			if( vm && vm->Get_Machine_Name() == name )
			{
				if( vm->Get_State() == VM::VMS_Running )
					vm->Destroy_QEMU();
				window->Debug_Remove_Current_VM();
			}
			const QString vm_dir = AQEMU_Default_VM_Directory();
			QFile::remove( QDir( vm_dir ).filePath( name + QStringLiteral( ".aqemu" ) ) );
			QFile::remove( QDir( vm_dir ).filePath( name + QStringLiteral( "_HDA.qcow2" ) ) );
			QFile::remove( QDir( vm_dir ).filePath( name + QStringLiteral( "_FD0.img" ) ) );
			return Ok( QStringLiteral( "delete_test_vm" ) );
		}
};

} // namespace

bool AQ_Debug_Control_Requested( int argc, char *argv[] )
{
	for( int i = 1; i < argc; ++i )
	{
		if( QString::fromLocal8Bit( argv[i] ) == QLatin1String( "--debug-control" ) )
			return true;
	}
	return false;
}

void AQ_Debug_Control_Parse_Args( int argc, char *argv[],
                                  QString *script_path,
                                  QString *result_path )
{
	for( int i = 1; i < argc; ++i )
	{
		const QString a = QString::fromLocal8Bit( argv[i] );
		if( a == QLatin1String( "--debug-script" ) && i + 1 < argc && script_path )
			*script_path = QString::fromLocal8Bit( argv[++i] );
		else if( a == QLatin1String( "--debug-result" ) && i + 1 < argc && result_path )
			*result_path = QString::fromLocal8Bit( argv[++i] );
	}
}

bool AQ_Debug_Control_Active()
{
	return g_debug_control_active;
}

void AQ_Debug_Control_Set_Active( bool on )
{
	g_debug_control_active = on;
}

int AQ_Debug_Control_Run( AQEMU_Main *main_app,
                          const QString &script_path,
                          const QString &result_path )
{
	Q_UNUSED( main_app );
	Debug_Attach_Console();
	AQ_Debug_Control_Set_Active( true );

	QString result = result_path;
	if( result.isEmpty() )
		result = QDir::temp().filePath( QStringLiteral( "aqemu-debug-control.json" ) );

	QJsonObject root;
	root.insert( QStringLiteral( "ok" ), false );
	root.insert( QStringLiteral( "started_at" ), QDateTime::currentDateTime().toString( Qt::ISODate ) );

	if( script_path.isEmpty() || ! QFile::exists( script_path ) )
	{
		root.insert( QStringLiteral( "error" ),
			QStringLiteral( "Usage: aqemu --debug-control --debug-script FILE --debug-result FILE" ) );
		Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
		return 2;
	}

	QFile sf( script_path );
	if( ! sf.open( QIODevice::ReadOnly ) )
	{
		root.insert( QStringLiteral( "error" ), QStringLiteral( "Cannot read script" ) );
		Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
		return 2;
	}
	const QJsonDocument doc = QJsonDocument::fromJson( sf.readAll() );
	if( ! doc.isArray() )
	{
		root.insert( QStringLiteral( "error" ), QStringLiteral( "Script must be a JSON array of ops" ) );
		Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
		return 2;
	}

	Run_Guard guard( "Gmp[0Ab5598" );
	if( ! guard.tryToRun() )
	{
		root.insert( QStringLiteral( "error" ),
			QStringLiteral( "AQEMU is already running. Close the GUI before --debug-control." ) );
		Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
		return 3;
	}

	if( ! main_app || main_app->Debug_Load_Settings() != 0 )
	{
		root.insert( QStringLiteral( "error" ), QStringLiteral( "load_settings failed" ) );
		Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
		return 4;
	}

	Set_Show_Error_Window( false );

	QElapsedTimer main_timer;
	main_timer.start();
	Main_Window *window = new Main_Window;
	const qint64 main_ms = main_timer.elapsed();
	window->show();
	QApplication::processEvents();
	AQEMU_Service::get().setMainWindowPtr( window );

	Debug_Session session;
	session.window = window;

	QJsonArray results;
	bool all_ok = true;
	const QJsonArray ops = doc.array();
	for( int i = 0; i < ops.count(); ++i )
	{
		const QJsonObject cmd = ops.at( i ).toObject();
		QJsonObject one = session.Run_Op( cmd );
		results.append( one );
		if( ! one.value( QStringLiteral( "ok" ) ).toBool() )
			all_ok = false;
	}

	root.insert( QStringLiteral( "ok" ), all_ok );
	root.insert( QStringLiteral( "main_window_ms" ), main_ms );
	root.insert( QStringLiteral( "host_arch" ), AQ_Get_Host_CPU_Architecture() );
	root.insert( QStringLiteral( "results" ), results );
	root.insert( QStringLiteral( "finished_at" ), QDateTime::currentDateTime().toString( Qt::ISODate ) );

	if( session.wizard )
	{
		session.wizard->close();
		delete session.wizard;
		session.wizard = nullptr;
	}

	AQEMU_Service::get().stop_all();
	if( QList<Virtual_Machine*> *vms = window->Debug_VM_List() )
	{
		for( int i = 0; i < vms->count(); ++i )
		{
			if( vms->at( i ) )
				vms->at( i )->Destroy_QEMU();
		}
	}

	window->hide();
	delete window;
	AQEMU_Service::get().setMainWindowPtr( nullptr );

	Debug_Write_Text( result, QString::fromUtf8( QJsonDocument( root ).toJson( QJsonDocument::Indented ) ) );
	AQ_Debug_Control_Set_Active( false );
	return all_ok ? 0 : 1;
}
