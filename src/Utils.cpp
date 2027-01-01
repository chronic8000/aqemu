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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include "QEMU_Probe_Catalog.h"
#include "Debug_Control.h"
#include <QDateTime>
#include <QMessageBox>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QCoreApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QTranslator>
#include <QRegExp>
#include <QRegularExpression>
#include <QHash>
#include <QSet>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>
#include <QTextStream>
#include <QObject>
#include <QSysInfo>
#include <QTemporaryDir>

#include <cmath>
#include <cstring>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

#ifdef Q_OS_WIN
#include <iostream>
#include <windows.h>
HANDLE Console_HANDLE = GetStdHandle( STD_OUTPUT_HANDLE );
#else
#include <QDebug>
#include <iostream>
#endif

#include "Utils.h"
#include "WHPX_Host.h"
#include "Audio_Host.h"
#include "System_Info.h"
#include "WSL_Launch.h"

static uint Messages_Index = 0;

static bool Save_Messages_To_Log = true;
static QString Log_Path = "";

static bool Use_Stdout;
static bool Stdout_Debug;
static bool Stdout_Warning;
static bool Stdout_Error;

static bool Show_User_Graphic_Warning = true;

static QStringList Recent_CD_Images;
static QStringList Recent_FDD_Images;

Disable_User_Graphic_Warning::Disable_User_Graphic_Warning()
{
    Show_User_Graphic_Warning = false;
}
Disable_User_Graphic_Warning::~Disable_User_Graphic_Warning()
{
    Show_User_Graphic_Warning = true;
}

void AQDebugStdCout(const QString& s)
{
    std::cout << s.toLatin1().constData() << std::endl;
}

void AQEMU_Startup_Log( const char *stage )
{
	if( ! stage )
		return;
#if defined(AQEMU_ENABLE_CONSOLE) || defined(DEBUG)
	std::cout << "[AQEMU] " << stage << std::endl;
	std::cout.flush();
#ifdef Q_OS_WIN
	if( Console_HANDLE != INVALID_HANDLE_VALUE )
		SetConsoleTextAttribute( Console_HANDLE, 7 );
#endif
#endif
	// Persist for GUI launches without a console (PR #7 / Qodo)
	if( Save_Messages_To_Log )
		AQSave_To_Log( QStringLiteral( "Startup" ), QStringLiteral( "AQEMU" ),
			       QString::fromUtf8( stage ) );
}

void AQEMU_Startup_Log( const QByteArray &stage )
{
	AQEMU_Startup_Log( stage.constData() );
}

void AQEMU_Startup_Log( const QString &stage )
{
	const QByteArray utf8 = stage.toUtf8();
	AQEMU_Startup_Log( utf8.constData() );
}

void AQDebug( const QString &sender, const QString &mes )
{
	if( Use_Stdout && Stdout_Debug )
	{
	#ifdef Q_OS_WIN32
		SetConsoleTextAttribute( Console_HANDLE, 10 );
		std::cout << QString( "\nAQEMU Debug [%1] >>>\nSender: %2\nMessage: %3" )
							  .arg(Messages_Index).arg(sender).arg(mes).toStdString();
	#else
		AQDebugStdCout( QString(
			"\n\33[32mAQEMU Debug\33[0m [%1] >>>\n\33[32mSender:\33[0m %2\n\33[32mMessage:\33[0m %3")
			.arg(Messages_Index).arg(sender).arg(mes));
	#endif
	}
	
	if( Save_Messages_To_Log && Stdout_Debug )
		AQSave_To_Log( "Debug", sender, mes );
	
	Messages_Index++;
}

void AQWarning( const QString &sender, const QString &mes )
{
	if( Use_Stdout && Stdout_Warning )
	{
	#ifdef Q_OS_WIN32
		SetConsoleTextAttribute( Console_HANDLE, 14 );
		std::cout << QString( "\nAQEMU Warning [%1] >>>\nSender: %2\nMessage: %3" )
							  .arg(Messages_Index).arg(sender).arg(mes).toStdString();
	#else
		AQDebugStdCout( QString(
			"\n\33[34mAQEMU Warning\33[0m [%1] >>>\n\33[34mSender:\33[0m %2\n\33[34mMessage:\33[0m %3")
			.arg(Messages_Index).arg(sender).arg(mes));
	#endif
	}
	
	if( Save_Messages_To_Log && Stdout_Warning )
		AQSave_To_Log( "Warning", sender, mes );
	
	Messages_Index++;
}

void AQError( const QString &sender, const QString &mes )
{
	if( Use_Stdout && Stdout_Error )
	{
	#ifdef Q_OS_WIN32
		SetConsoleTextAttribute( Console_HANDLE, 12 );
		std::cout << QString( "\nAQEMU Error [%1] >>>\nSender: %2\nMessage: %3" )
							  .arg(Messages_Index).arg(sender).arg(mes).toStdString();
	#else
		AQDebugStdCout( QString(
			"\n\33[31mAQEMU Error\33[0m [%1] >>>\n\33[31mSender:\33[0m %2\n\33[31mMessage:\33[0m %3")
			.arg(Messages_Index).arg(sender).arg(mes));
	#endif
	}
	
	if( Save_Messages_To_Log && Stdout_Error )
		AQSave_To_Log( "Error", sender, mes );
	
	Messages_Index++;
}

void AQGraphic_Warning( const QString &caption, const QString &mes )
{
    if ( Show_User_Graphic_Warning == false || AQ_Debug_Control_Active() )
        return;

	QMessageBox::warning( NULL, caption, mes, QMessageBox::Ok );
}

void AQGraphic_Warning( const QString &sender, const QString &caption, const QString &mes, bool fatal )
{
    if ( Show_User_Graphic_Warning == false || AQ_Debug_Control_Active() )
    {
        AQWarning( sender, mes );
        return;
    }

	if( fatal )
	{
		QMessageBox::warning( NULL, caption,
					QString("Sender: %1\nMessage: %2\n").arg(sender).arg(mes) +
					QObject::tr("This Fatal Error. Recomend Close AQEMU."),
					QMessageBox::Ok );
	}
	else
	{
		QMessageBox::warning( NULL, caption,
					QString("Sender: %1\nMessage: %2").arg(sender).arg(mes),
					QMessageBox::Ok );
	}
	
	if( Save_Messages_To_Log )
		AQSave_To_Log( "Warning", sender, mes );
}

void AQGraphic_Error( const QString &sender, const QString &caption, const QString &mes, bool fatal )
{
	if( AQ_Debug_Control_Active() )
	{
		AQError( sender, mes );
		return;
	}

	if( fatal )
	{
		QMessageBox::critical( NULL, caption,
					QString("Sender: %1\nMessage: %2\n").arg(sender).arg(mes) +
					QObject::tr("Fatal error. It's recommended to close AQEMU"),
					QMessageBox::Ok );
	}
	else
	{
		QMessageBox::critical( NULL, caption,
					QString("Sender: %1\nMessage: %2").arg(sender).arg(mes),
					QMessageBox::Ok );
	}
	
	if( Save_Messages_To_Log )
		AQSave_To_Log( "Error", sender, mes );
}

void AQUse_Log( bool use )
{
	Save_Messages_To_Log = use;
}

void AQUse_Debug_Output( bool use, bool d, bool w, bool e )
{
	Use_Stdout = use;
	Stdout_Debug = d;
	Stdout_Warning = w;
	Stdout_Error = e;
}

void AQLog_Path( const QString& path )
{
	Log_Path = path;
}

static QString AQEMU_With_Trailing_Sep( QString path )
{
	path = QDir::cleanPath( path );
	path = QDir::toNativeSeparators( path );
	if( ! path.endsWith( QLatin1Char( '/' ) ) && ! path.endsWith( QLatin1Char( '\\' ) ) )
		path += QDir::separator();
	return path;
}

QString AQEMU_User_Data_Dir()
{
	QString root = QStandardPaths::writableLocation( QStandardPaths::AppLocalDataLocation );
	if( root.isEmpty() )
	{
		#ifdef Q_OS_WIN
		#ifdef AQEMU_STORE_BUILD
		root = QDir::homePath() + QStringLiteral( "/AppData/Local/aqemu-store/AQEMU" );
		#else
		root = QDir::homePath() + QStringLiteral( "/AppData/Local/aqemu/AQEMU" );
		#endif
		#else
		root = QDir::homePath() + QStringLiteral( "/.local/share/AQEMU" );
		#endif
	}
	root = AQEMU_With_Trailing_Sep( root );
	QDir().mkpath( root );
	return root;
}

QString AQEMU_Default_VM_Directory()
{
	// New installs: put VMs where users can see and back them up (VirtualBox-style).
	// App settings/logs stay under AppLocalData via AQEMU_User_Data_Dir().
	// Existing VM_Directory values in QSettings are left alone.
#ifdef Q_OS_WIN
	QString docs = QStandardPaths::writableLocation( QStandardPaths::DocumentsLocation );
	if( docs.isEmpty() )
		docs = QDir::homePath();
	const QString vms = AQEMU_With_Trailing_Sep(
		docs + QStringLiteral( "/Virtual Machines/AQEMU" ) );
#else
	const QString vms = AQEMU_With_Trailing_Sep(
		QDir::homePath() + QStringLiteral( "/Virtual Machines/AQEMU" ) );
#endif
	QDir().mkpath( vms );
	QDir().mkpath( vms + QStringLiteral( "os_templates" ) );
	return vms;
}

static bool AQ_File_Is_Boot_Splash( const QString &path )
{
	QFile f( path );
	if( ! f.open( QIODevice::ReadOnly ) )
		return false;
	if( f.size() < 54 )
		return false;
	return f.read( 2 ) == QByteArray( "BM", 2 );
}

QString AQ_Ensure_Boot_Splash_File()
{
	// Prefer the picture shipped next to the source or the installed data dir.
	QStringList candidates;
	const QString app = QCoreApplication::applicationDirPath();
	candidates << QDir( app ).filePath( QStringLiteral( "bootsplash.bmp" ) );
	candidates << QDir( app ).filePath( QStringLiteral( "resources/bootsplash.bmp" ) );
	candidates << QDir( app + QStringLiteral( "/../resources" ) ).filePath( QStringLiteral( "bootsplash.bmp" ) );
	candidates << QDir( app + QStringLiteral( "/../../resources" ) ).filePath( QStringLiteral( "bootsplash.bmp" ) );
	candidates << QDir( QDir::currentPath() ).filePath( QStringLiteral( "resources/bootsplash.bmp" ) );
	candidates << QDir( QDir::currentPath() ).filePath( QStringLiteral( "bootsplash.bmp" ) );

	QSettings settings;
	const QString data = settings.value( QStringLiteral( "AQEMU_Data_Folder" ) ).toString();
	if( ! data.isEmpty() )
	{
		candidates << QDir( data ).filePath( QStringLiteral( "bootsplash.bmp" ) );
		candidates << QDir( data + QStringLiteral( "/.." ) ).filePath( QStringLiteral( "bootsplash.bmp" ) );
	}
	const QStringList share = QStandardPaths::standardLocations( QStandardPaths::GenericDataLocation );
	for( const QString &root : share )
		candidates << QDir( root ).filePath( QStringLiteral( "aqemu/bootsplash.bmp" ) );

	for( const QString &candidate : candidates )
	{
		const QString clean = QDir::cleanPath( candidate );
		if( AQ_File_Is_Boot_Splash( clean ) )
			return clean;
	}

	QFile res( QStringLiteral( ":/bootsplash.bmp" ) );
	if( ! res.open( QIODevice::ReadOnly ) )
		return QString();
	const QByteArray data_bytes = res.readAll();
	res.close();
	if( data_bytes.size() < 54 || ! data_bytes.startsWith( "BM" ) )
		return QString();

	const QString dest = QDir( AQEMU_User_Data_Dir() ).filePath( QStringLiteral( "bootsplash.bmp" ) );
	QFile cur( dest );
	if( cur.open( QIODevice::ReadOnly ) )
	{
		const QByteArray have = cur.readAll();
		cur.close();
		if( have == data_bytes )
			return dest;
	}
	QFile out( dest );
	if( ! out.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
		return QString();
	if( out.write( data_bytes ) != data_bytes.size() )
	{
		out.close();
		QFile::remove( dest );
		return QString();
	}
	out.close();
	return dest;
}

QString AQEMU_Default_Log_Path()
{
	return QDir::toNativeSeparators( AQEMU_User_Data_Dir() + QStringLiteral( "aqemu.log" ) );
}

bool AQEMU_Path_Is_Install_Dir( const QString &path )
{
	if( path.isEmpty() )
		return false;
	const QString native = QDir::toNativeSeparators( QDir::cleanPath( path ) );
	const QString app_dir = QDir::toNativeSeparators(
		QDir::cleanPath( QCoreApplication::applicationDirPath() ) );
	if( ! app_dir.isEmpty() &&
	    ( native.compare( app_dir, Qt::CaseInsensitive ) == 0 ||
	      native.startsWith( app_dir + QDir::separator(), Qt::CaseInsensitive ) ) )
		return true;
	if( native.contains( QLatin1String( "WindowsApps" ), Qt::CaseInsensitive ) )
		return true;
	return false;
}

bool AQ_Is_Store_Build()
{
#ifdef AQEMU_STORE_BUILD
	return true;
#else
	return false;
#endif
}

bool AQ_Path_Is_Msys_Tree( const QString &path )
{
	const QString n = QDir::fromNativeSeparators( path ).toLower();
	return n.contains( QLatin1String( "/msys64/" ) ) ||
	       n.startsWith( QLatin1String( "/msys64" ) ) ||
	       n.contains( QLatin1String( "c:/msys64" ) );
}

static QString AQ_Env_Path( const char *name )
{
	const QByteArray value = qgetenv( name );
	if( value.isEmpty() )
		return QString();
	return QDir::fromNativeSeparators( QString::fromLocal8Bit( value ) ).trimmed();
}

static void AQ_Add_Unique_Path( QStringList &paths, const QString &raw )
{
	const QString cleaned = QDir::cleanPath( QDir::fromNativeSeparators( raw.trimmed() ) );
	if( cleaned.isEmpty() || cleaned == QLatin1String( "." ) )
		return;
	for( int i = 0; i < paths.size(); ++i )
	{
		if( paths.at( i ).compare( cleaned, Qt::CaseInsensitive ) == 0 )
			return;
	}
	paths << cleaned;
}

QStringList AQ_Msys_Roots()
{
	QStringList roots;
	const QString prefix = AQ_Env_Path( "MSYSTEM_PREFIX" );
	if( ! prefix.isEmpty() )
		AQ_Add_Unique_Path( roots, QFileInfo( prefix ).absolutePath() );
	const QString configured = AQ_Env_Path( "MSYS2_ROOT" );
	if( ! configured.isEmpty() )
		AQ_Add_Unique_Path( roots, configured );
	if( roots.isEmpty() && QDir( QStringLiteral( "C:/msys64" ) ).exists() )
		AQ_Add_Unique_Path( roots, QStringLiteral( "C:/msys64" ) );
	return roots;
}

QString AQ_Msys_Bin_Path()
{
	const QStringList subs = QStringList()
		<< QStringLiteral( "clangarm64/bin" )
		<< QStringLiteral( "clang64/bin" )
		<< QStringLiteral( "ucrt64/bin" )
		<< QStringLiteral( "mingw64/bin" );
	QStringList bins;
	const QStringList roots = AQ_Msys_Roots();
	for( int r = 0; r < roots.size(); ++r )
	{
		for( int s = 0; s < subs.size(); ++s )
		{
			const QString dir = roots.at( r ) + QLatin1Char( '/' ) + subs.at( s );
			if( QDir( dir ).exists() )
				AQ_Add_Unique_Path( bins, dir );
		}
	}
	QStringList native;
	for( int i = 0; i < bins.size(); ++i )
		native << QDir::toNativeSeparators( bins.at( i ) );
	return native.join( QLatin1Char( ';' ) );
}

QStringList AQ_Windows_Program_Dirs()
{
	QStringList dirs;
#ifdef Q_OS_WIN
	AQ_Add_Unique_Path( dirs, AQ_Env_Path( "ProgramW6432" ) );
	AQ_Add_Unique_Path( dirs, AQ_Env_Path( "ProgramFiles" ) );
	AQ_Add_Unique_Path( dirs, AQ_Env_Path( "ProgramFiles(x86)" ) );
	if( dirs.isEmpty() )
	{
		AQ_Add_Unique_Path( dirs, QStringLiteral( "C:/Program Files" ) );
		AQ_Add_Unique_Path( dirs, QStringLiteral( "C:/Program Files (x86)" ) );
	}
#endif
	return dirs;
}

QStringList AQ_Windows_Qemu_Dirs()
{
	QStringList dirs;
	const QStringList programs = AQ_Windows_Program_Dirs();
	for( int i = 0; i < programs.size(); ++i )
		AQ_Add_Unique_Path( dirs, programs.at( i ) + QStringLiteral( "/qemu" ) );
	return dirs;
}

static void AQ_Append_Msys_Qemu_Share( QStringList &candidates, const QStringList &names )
{
	const QStringList envs = QStringList()
		<< QStringLiteral( "ucrt64" )
		<< QStringLiteral( "clang64" )
		<< QStringLiteral( "clangarm64" )
		<< QStringLiteral( "mingw64" );
	const QStringList roots = AQ_Msys_Roots();
	for( int r = 0; r < roots.size(); ++r )
	{
		for( int e = 0; e < envs.size(); ++e )
		{
			const QString share = roots.at( r ) + QLatin1Char( '/' ) + envs.at( e ) + QStringLiteral( "/share/qemu/" );
			for( int n = 0; n < names.size(); ++n )
				candidates << share + names.at( n );
		}
	}
}

bool AQ_Store_May_Use_QEMU_Path( const QString &path )
{
	if( ! AQ_Is_Store_Build() )
		return true;
	if( path.trimmed().isEmpty() || AQ_Path_Is_Msys_Tree( path ) )
		return false;
	const QString app = QDir::fromNativeSeparators(
		QDir::cleanPath( QCoreApplication::applicationDirPath() ) ).toLower();
	const QString n = QDir::fromNativeSeparators( QDir::cleanPath( path ) ).toLower();
	return ! app.isEmpty() && ( n == app || n.startsWith( app + QLatin1Char( '/' ) ) );
}

QString AQ_Canonical_QEMU_Binary_Name( const QString &name )
{
	QString n = name.trimmed();
	if( n.endsWith( QLatin1String( ".exe" ), Qt::CaseInsensitive ) )
		n.chop( 4 );
	const int slash = n.lastIndexOf( QLatin1Char( '/' ) );
	if( slash >= 0 )
		n = n.mid( slash + 1 );
	const int bslash = n.lastIndexOf( QLatin1Char( '\\' ) );
	if( bslash >= 0 )
		n = n.mid( bslash + 1 );
	if( n == QLatin1String( "qemu" ) || n == QLatin1String( "qemu-system-x86" ) )
		return QStringLiteral( "qemu-system-i386" );
	return n;
}

QString AQ_Bundled_QEMU_Binary( const QString &system_name )
{
	const QString name = AQ_Canonical_QEMU_Binary_Name( system_name );
	if( name.isEmpty() || name == QLatin1String( "qemu" ) )
		return QString();
	const QString dir = AQ_Get_Bundled_QEMU_Dir();
	if( dir.isEmpty() )
		return QString();
#ifdef Q_OS_WIN32
	const QString exe = QDir( dir ).filePath( name + QStringLiteral( ".exe" ) );
#else
	const QString exe = QDir( dir ).filePath( name );
#endif
	if( QFile::exists( exe ) && AQ_Store_May_Use_QEMU_Path( exe ) )
		return exe;
	return QString();
}

QString AQ_QEMU_Process_Work_Dir()
{
	const QString dir = AQEMU_With_Trailing_Sep( AQEMU_User_Data_Dir() + QStringLiteral( "qemu-run" ) );
	QDir().mkpath( dir );
	return QDir::toNativeSeparators( dir );
}

void AQEMU_Ensure_Writable_User_Paths( QSettings &settings )
{
	QString vm_dir = settings.value( QStringLiteral( "VM_Directory" ), QString() ).toString().trimmed();
	#ifdef Q_OS_WIN
	// Store / Windows: default VMs under Documents\Virtual Machines\AQEMU (never next to the exe / WindowsApps).
	// A Store install must not keep using a developer tree such as C:\msys64\home\...
	if( vm_dir.isEmpty() || AQEMU_Path_Is_Install_Dir( vm_dir ) ||
	    vm_dir == QLatin1String( "~" ) ||
	    ( AQ_Is_Store_Build() && AQ_Path_Is_Msys_Tree( vm_dir ) ) )
	{
		vm_dir = AQEMU_Default_VM_Directory();
		settings.setValue( QStringLiteral( "VM_Directory" ), vm_dir );
	}
	else
	{
		vm_dir = AQEMU_With_Trailing_Sep( vm_dir );
		settings.setValue( QStringLiteral( "VM_Directory" ), vm_dir );
		QDir().mkpath( vm_dir );
		QDir().mkpath( vm_dir + QStringLiteral( "os_templates" ) );
	}

	settings.setValue( QStringLiteral( "Log/Log_Path" ), AQEMU_Default_Log_Path() );
	settings.setValue( QStringLiteral( "Log/Save_In_File" ), QStringLiteral( "yes" ) );
	#else
	if( vm_dir.isEmpty() || vm_dir == QLatin1String( "~" ) )
	{
		vm_dir = AQEMU_With_Trailing_Sep(
			QDir::homePath() + QStringLiteral( "/.aqemu" ) );
		settings.setValue( QStringLiteral( "VM_Directory" ), vm_dir );
		QDir().mkpath( vm_dir );
		QDir().mkpath( vm_dir + QStringLiteral( "os_templates" ) );
	}
	#endif
}

void AQSave_To_Log( const QString &mes_type, const QString &sender, const QString &mes )
{
	if( Log_Path.isEmpty() ) return;

	QFile log_file( Log_Path );
	
	if( ! log_file.open(QIODevice::Append | QIODevice::Text) )
	{
		// Disable before reporting — avoids recursive AQError → AQSave_To_Log loops
		// when the path is under a read-only Store/MSIX install dir.
		AQUse_Log( false );
		Log_Path.clear();
		fprintf( stderr, "AQEMU: cannot open log file for write: %s\n",
			 qPrintable( log_file.fileName() ) );
	}
	else
	{
		QTextStream out( &log_file );
		out << "Type: " << mes_type << " Num: " << Messages_Index << "\nDate: "
			<< QDateTime::currentDateTime().toString("yyyy.MM.dd hh:mm:ss zzz")
			<< "\nSender: " << sender << "\nMessage: " << mes << "\n\n";
	}
}

QString Get_QEMU_IMG_Path()
{
	QSettings settings;
	QString configured = settings.value( "QEMU-IMG_Path", "" ).toString().trimmed();

#ifdef Q_OS_WIN32
	const QString exe_suffix = ".exe";
#else
	const QString exe_suffix = "";
#endif

	auto path_ok = []( const QString &p ) -> bool {
		return ! p.isEmpty() && QFile::exists( p ) && QFileInfo( p ).isFile();
	};

	if( path_ok( configured ) && AQ_Store_May_Use_QEMU_Path( configured ) )
		return QDir::toNativeSeparators( configured );

	// Bare name like "qemu-img" is not usable on Windows without PATH — rediscover.
	QStringList candidates;

	// Bundled next to aqemu (AQEMU_BUNDLE_QEMU / submodule install)
	const QString app_dir = QCoreApplication::applicationDirPath();
	candidates << app_dir + QDir::separator() + "qemu-img" + exe_suffix;
	candidates << app_dir + QDir::separator() + "qemu" + QDir::separator() + "qemu-img" + exe_suffix;
	const QString bundled_dir = AQ_Get_Bundled_QEMU_Dir();
	if( ! bundled_dir.isEmpty() )
		candidates << bundled_dir + QStringLiteral( "qemu-img" ) + exe_suffix;

	// Next to any configured emulator binary
	const Emulator &emul = Get_Default_Emulator();
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	for( QMap<QString, QString>::const_iterator it = bins.constBegin(); it != bins.constEnd(); ++it )
	{
		if( it.value().isEmpty() )
			continue;
		QFileInfo fi( it.value() );
		if( fi.exists() )
			candidates << fi.absolutePath() + "/qemu-img" + exe_suffix;
	}

	if( ! AQ_Is_Store_Build() )
	{
		const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
		for( int i = 0; i < qemu_dirs.size(); ++i )
			candidates << qemu_dirs.at( i ) + "/qemu-img" + exe_suffix;
		candidates
			<< "/usr/bin/qemu-img"
			<< "/usr/local/bin/qemu-img"
			<< "qemu-img" + exe_suffix
			<< "qemu-img";
	}

	for( int i = 0; i < candidates.size(); ++i )
	{
		QString c = QDir::toNativeSeparators( candidates[i] );
		if( path_ok( c ) && AQ_Store_May_Use_QEMU_Path( c ) )
		{
			settings.setValue( "QEMU-IMG_Path", c );
			AQDebug( "QString Get_QEMU_IMG_Path()", "Using qemu-img: " + c );
			return c;
		}
	}

	AQWarning( "QString Get_QEMU_IMG_Path()",
			   "qemu-img not found; falling back to configured value: " + configured );
	if( ! configured.isEmpty() )
		return configured;
	return QString( "qemu-img" ) + exe_suffix;
}

QStringList Probe_QEMU_IMG_Formats()
{
	static QString cached_path;
	static QStringList cached_formats;

	const QString img = Get_QEMU_IMG_Path();
	if( img == cached_path && ! cached_formats.isEmpty() )
		return cached_formats;

	QStringList formatsList;
	QProcess proc;
	proc.start( img, QStringList( QStringLiteral( "-h" ) ) );
	if( ! proc.waitForStarted( 3000 ) )
	{
		AQError( "Probe_QEMU_IMG_Formats()", "Cannot start qemu-img!" );
		return formatsList;
	}
	if( ! proc.waitForFinished( 5000 ) )
	{
		AQError( "Probe_QEMU_IMG_Formats()", "qemu-img timed out!" );
		proc.kill();
		return formatsList;
	}

	QString allText = QString::fromLocal8Bit( proc.readAllStandardError() );
	allText += QString::fromLocal8Bit( proc.readAllStandardOutput() );
	if( allText.isEmpty() )
		return formatsList;

	// Old: "Supported formats: a b c"  New (QEMU 8+): "Supported image formats:\n  a b\n  c d"
	int marker = allText.indexOf( QStringLiteral( "Supported image formats:" ), 0, Qt::CaseInsensitive );
	if( marker < 0 )
		marker = allText.indexOf( QStringLiteral( "Supported formats:" ), 0, Qt::CaseInsensitive );
	if( marker < 0 )
	{
		AQError( "Probe_QEMU_IMG_Formats()", "Cannot find Supported formats section" );
		return formatsList;
	}

	QString section = allText.mid( marker );
	// Stop at next blank-line paragraph that looks like footer, or "See <"
	const int seeAt = section.indexOf( QStringLiteral( "See <" ), 0, Qt::CaseInsensitive );
	if( seeAt > 0 )
		section = section.left( seeAt );
	section.replace( QRegExp( QStringLiteral( "Supported image formats:\\s*" ), Qt::CaseInsensitive ), QString() );
	section.replace( QRegExp( QStringLiteral( "Supported formats:\\s*" ), Qt::CaseInsensitive ), QString() );

	formatsList = section.split( QRegExp( QStringLiteral( "\\s+" ) ), QString::SkipEmptyParts );
	formatsList.removeDuplicates();

	// Drop protocol/filter drivers — not useful as create/attach file formats
	static const QSet<QString> skip = QSet<QString>()
		<< "blkdebug" << "blklogwrites" << "blkverify" << "compress"
		<< "copy-before-write" << "copy-on-read" << "file" << "ftp" << "ftps"
		<< "host_device" << "http" << "https" << "nbd" << "null-aio" << "null-co"
		<< "preallocate" << "quorum" << "replication" << "snapshot-access"
		<< "throttle";
	QStringList cleaned;
	for( int i = 0; i < formatsList.count(); ++i )
	{
		const QString f = formatsList.at( i ).trimmed().toLower();
		if( f.isEmpty() || skip.contains( f ) )
			continue;
		if( f.startsWith( QLatin1Char( '<' ) ) || f.startsWith( QLatin1String( "http" ) ) )
			continue;
		cleaned << f;
	}
	cleaned.removeDuplicates();
	cleaned.sort( Qt::CaseInsensitive );
	formatsList = cleaned;

	if( formatsList.isEmpty() )
	{
		formatsList << "qcow2" << "qcow" << "vmdk" << "raw" << "vpc" << "vhdx"
			<< "qed" << "vdi" << "luks" << "parallels" << "bochs" << "cloop" << "dmg";
		formatsList.sort( Qt::CaseInsensitive );
	}

	cached_path = img;
	cached_formats = formatsList;
	return formatsList;
}

QString Preferred_QEMU_IMG_Format( const QStringList &formats )
{
	if( formats.contains( QStringLiteral( "qcow2" ), Qt::CaseInsensitive ) )
		return QStringLiteral( "qcow2" );
	if( formats.contains( QStringLiteral( "qcow" ), Qt::CaseInsensitive ) )
		return QStringLiteral( "qcow" );
	if( ! formats.isEmpty() )
		return formats.first();
	return QStringLiteral( "qcow2" );
}

QString Disk_Image_File_Filter( bool include_optical, bool include_floppy )
{
	QStringList exts;
	auto add = [&exts]( const QString &e ) {
		const QString x = e.toLower();
		if( ! exts.contains( x ) )
			exts << x;
	};

	const QStringList formats = Probe_QEMU_IMG_Formats();
	for( int i = 0; i < formats.count(); ++i )
	{
		const QString f = formats.at( i ).toLower();
		if( f == QLatin1String( "raw" ) )
		{
			add( "*.img" ); add( "*.raw" ); add( "*.bin" );
		}
		else if( f == QLatin1String( "vpc" ) )
		{
			add( "*.vhd" ); add( "*.vpc" );
		}
		else if( f == QLatin1String( "vhdx" ) )
			add( "*.vhdx" );
		else if( f == QLatin1String( "vmdk" ) )
			add( "*.vmdk" );
		else if( f == QLatin1String( "qcow2" ) )
			add( "*.qcow2" );
		else if( f == QLatin1String( "qcow" ) )
			add( "*.qcow" );
		else if( f == QLatin1String( "qed" ) )
			add( "*.qed" );
		else if( f == QLatin1String( "parallels" ) )
			add( "*.hdd" );
		else if( f == QLatin1String( "dmg" ) )
			add( "*.dmg" );
		else if( f == QLatin1String( "cloop" ) )
			add( "*.cloop" );
		else if( f == QLatin1String( "bochs" ) )
			add( "*.bochs" );
		else
			add( QStringLiteral( "*.%1" ).arg( f ) );
	}

	// Read-only / common hypervisor extras (qemu-doc §3.7.7.1)
	add( "*.vmdk" ); add( "*.vhd" ); add( "*.vhdx" ); add( "*.dmg" );
	add( "*.img" ); add( "*.raw" ); add( "*.qcow2" ); add( "*.qcow" );

	if( include_optical )
	{
		add( "*.iso" ); add( "*.cdr" ); add( "*.toast" );
	}
	if( include_floppy )
	{
		add( "*.ima" ); add( "*.vfd" ); add( "*.dsk" ); add( "*.img" );
	}

	QString joined = exts.join( QLatin1Char( ' ' ) );
	QString filter = QObject::tr( "Disk Images (%1)" ).arg( joined );
	if( include_optical )
		filter = QObject::tr( "Disk / CD / DVD Images (%1)" ).arg( joined )
			+ QStringLiteral( ";;" ) + QObject::tr( "ISO CD/DVD (*.iso *.cdr)" );
	if( include_floppy && ! include_optical )
		filter = QObject::tr( "Floppy Images (%1)" ).arg( joined );
	filter += QStringLiteral( ";;" ) + QObject::tr( "All Files (*)" );
	return filter;
}

QString QEMU_IMG_Format_Help_Text( const QStringList &formats )
{
	QString text = QObject::tr(
		"Formats available from your qemu-img:\n%1\n\n"
		"Common formats (QEMU documentation §3.7.7):\n\n"
		"raw — Simple raw disk; easily portable.\n\n"
		"qcow2 — Preferred QEMU format (sparse, snapshots, compression).\n\n"
		"qcow — Older QEMU format (compatibility).\n\n"
		"vmdk — VMware compatible.\n\n"
		"vpc — Virtual PC / Hyper-V VHD.\n\n"
		"vhdx — Hyper-V VHDX.\n\n"
		"qed — QEMU Enhanced Disk (legacy).\n\n"
		"Read-only / specialty: cloop, dmg (Apple), parallels, bochs.\n"
		"Attach existing images of any format QEMU can open; create uses formats qemu-img can write." )
		.arg( formats.isEmpty() ? QObject::tr( "(none probed — check QEMU-IMG path)" )
					: formats.join( QLatin1Char( ' ' ) ) );
	return text;
}

static bool AQ_Dir_Contains_QEMU( const QString &dir_path )
{
	if( dir_path.isEmpty() )
		return false;
	QFileInfo fi( dir_path );
	if( fi.isFile() )
	{
		QString name = fi.fileName().toLower();
		return name.startsWith( QStringLiteral( "qemu-system-" ) ) ||
		       name == QStringLiteral( "qemu.exe" ) ||
		       name == QStringLiteral( "qemu" );
	}
#ifdef Q_OS_WIN32
	const QString suf = QStringLiteral( ".exe" );
#else
	const QString suf;
#endif
	const QString d = QDir::toNativeSeparators( dir_path );
	const QString marker = d + QDir::separator() + QStringLiteral( "qemu-system-x86_64" ) + suf;
	const QString marker2 = d + QDir::separator() + QStringLiteral( "qemu-system-i386" ) + suf;
	const QString marker3 = d + QDir::separator() + QStringLiteral( "qemu-system-aarch64" ) + suf;
	const QString marker4 = d + QDir::separator() + QStringLiteral( "qemu-system-applesoc" ) + suf;
	const QString marker5 = d + QDir::separator() + QStringLiteral( "qemu-system-reims3d" );
	const QString marker6 = d + QDir::separator() + QStringLiteral( "qemu" ) + suf;
	return QFile::exists( marker ) || QFile::exists( marker2 ) || QFile::exists( marker3 ) ||
	       QFile::exists( marker4 ) || QFile::exists( marker5 ) || QFile::exists( marker6 );
}

QString AQ_Get_Bundled_QEMU_Dir()
{
	const QString app_dir = QDir::cleanPath( QCoreApplication::applicationDirPath() );
	QStringList probes = QStringList()
		<< app_dir
		<< ( app_dir + QDir::separator() + QStringLiteral( "qemu" ) )
		<< ( app_dir + QDir::separator() + QStringLiteral( "bin" ) )
		<< QDir::cleanPath( app_dir + QStringLiteral( "/.." ) )
		<< QDir::cleanPath( app_dir + QStringLiteral( "/../qemu" ) );

	for( int i = 0; i < probes.count(); ++i )
	{
		const QString d = QDir::toNativeSeparators( probes[i] );
		if( AQ_Dir_Contains_QEMU( d ) )
		{
			return d.endsWith( QDir::separator() ) ? d : ( d + QDir::separator() );
		}
	}
	return QString();
}

bool AQ_Has_Bundled_QEMU()
{
	return ! AQ_Get_Bundled_QEMU_Dir().isEmpty();
}

QString AQ_Get_System_QEMU_Dir()
{
	QStringList probes;
#ifdef Q_OS_WIN32
	probes << AQ_Windows_Qemu_Dirs();
#else
	probes << QStringLiteral( "/usr/bin" )
	       << QStringLiteral( "/usr/local/bin" );
#endif
	for( int i = 0; i < probes.count(); ++i )
	{
		const QString d = QDir::toNativeSeparators( probes[i] );
		if( AQ_Dir_Contains_QEMU( d ) )
		{
			return d.endsWith( QDir::separator() ) ? d : ( d + QDir::separator() );
		}
	}
	return QString();
}

bool AQ_Has_System_QEMU()
{
	return ! AQ_Get_System_QEMU_Dir().isEmpty();
}

QString AQ_Get_Default_QEMU_Dir()
{
	QString bundled = AQ_Get_Bundled_QEMU_Dir();
	if( ! bundled.isEmpty() )
		return bundled;
	return AQ_Get_System_QEMU_Dir();
}

QString AQ_Find_Reims_GOP_ROM()
{
	const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
	// The Reims build installs the UEFI GOP as ReimsVgpu.rom (PCI option ROM).
	const QStringList candidates = QStringList()
		<< ( app + QStringLiteral( "/share/reims-vgpu-gop.rom" ) )
		<< ( app + QStringLiteral( "/share/ReimsVgpu.rom" ) )
		<< ( app + QStringLiteral( "/resources/reims-vgpu-gop.rom" ) )
		<< ( app + QStringLiteral( "/resources/ReimsVgpu.rom" ) )
		<< ( app + QStringLiteral( "/reims-vgpu-gop.rom" ) )
		<< ( app + QStringLiteral( "/ReimsVgpu.rom" ) )
		<< ( app + QStringLiteral( "/../resources/reims-vgpu-gop.rom" ) );
	for( const QString &c : candidates )
	{
		if( QFile::exists( c ) )
			return QDir::cleanPath( c );
	}
	return QString();
}

QString AQ_Find_Reims_GOP_EFI()
{
	const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
	const QStringList candidates = QStringList()
		<< ( app + QStringLiteral( "/share/reims-vgpu-efi.efi" ) )
		<< ( app + QStringLiteral( "/resources/reims-vgpu-efi.efi" ) )
		<< ( app + QStringLiteral( "/reims-vgpu-efi.efi" ) )
		<< ( app + QStringLiteral( "/../resources/reims-vgpu-efi.efi" ) );
	for( const QString &c : candidates )
	{
		if( QFile::exists( c ) )
			return QDir::cleanPath( c );
	}
	return QString();
}

static QString Windows_Path_To_Mnt( const QString &windows_path )
{
	const QString p = AQ_Normalize_File_Path( windows_path );
	if( p.size() < 3 || p.at( 1 ) != QLatin1Char( ':' ) )
		return p;
	return QStringLiteral( "/mnt/%1%2" )
		.arg( p.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( p.mid( 2 ) ) );
}

bool AQ_Ensure_OpenCore_Reims_GOP( const QString &fat_img )
{
	const QString img = AQ_Normalize_File_Path( fat_img );
	const QString efi = AQ_Find_Reims_GOP_EFI();
	if( img.isEmpty() || efi.isEmpty() || ! QFile::exists( img ) )
		return false;

	const QString stamp = img + QStringLiteral( ".aqemu-reims-gop" );
	{
		QFile sf( stamp );
		if( sf.open( QIODevice::ReadOnly ) )
		{
			const QString prev = QString::fromUtf8( sf.readAll() ).trimmed();
			sf.close();
			if( prev == efi && QFileInfo( stamp ).lastModified() >= QFileInfo( efi ).lastModified() )
				return true;
		}
	}

#ifdef Q_OS_WIN32
	QTemporaryDir tmp;
	if( ! tmp.isValid() )
		return false;
	const QString host_plist = tmp.filePath( QStringLiteral( "config.plist" ) );
	const QString wsl_img = Windows_Path_To_Mnt( img );
	const QString wsl_efi = Windows_Path_To_Mnt( efi );
	const QString wsl_plist = Windows_Path_To_Mnt( host_plist );

	QProcess extract;
	extract.setProgram( QStringLiteral( "wsl" ) );
	extract.setArguments( QStringList()
		<< QStringLiteral( "-e" ) << QStringLiteral( "bash" ) << QStringLiteral( "-lc" )
		<< QStringLiteral(
			"set -e; export MTOOLS_SKIP_CHECK=1; "
			"mcopy -n -i \"%1\" ::/EFI/OC/config.plist \"%2\"; "
			"mcopy -o -i \"%1\" \"%3\" ::/EFI/OC/Drivers/reims-vgpu-efi.efi" )
			.arg( wsl_img, wsl_plist, wsl_efi ) );
	extract.start();
	if( ! extract.waitForFinished( 120000 ) || extract.exitCode() != 0 )
		return false;

	QFile pf( host_plist );
	if( ! pf.open( QIODevice::ReadOnly ) )
		return false;
	QString text = QString::fromUtf8( pf.readAll() );
	pf.close();
	if( text.isEmpty() )
		return false;

	if( ! text.contains( QLatin1String( "reims-vgpu-efi.efi" ), Qt::CaseInsensitive ) )
	{
		const QString entry = QStringLiteral(
			"\t\t\t<dict>\n"
			"\t\t\t\t<key>Arguments</key>\n"
			"\t\t\t\t<string></string>\n"
			"\t\t\t\t<key>Comment</key>\n"
			"\t\t\t\t<string>Reims vGPU UEFI GOP (BAR1 framebuffer)</string>\n"
			"\t\t\t\t<key>Enabled</key>\n"
			"\t\t\t\t<true/>\n"
			"\t\t\t\t<key>LoadEarly</key>\n"
			"\t\t\t\t<true/>\n"
			"\t\t\t\t<key>Path</key>\n"
			"\t\t\t\t<string>reims-vgpu-efi.efi</string>\n"
			"\t\t\t</dict>\n" );
		const QString marker = QStringLiteral( "<key>Drivers</key>" );
		const int key_pos = text.indexOf( marker );
		if( key_pos < 0 )
			return false;
		const int array_pos = text.indexOf( QLatin1String( "<array>" ), key_pos );
		if( array_pos < 0 )
			return false;
		const int insert_at = array_pos + QStringLiteral( "<array>" ).size();
		// Prefer inserting after newline following <array>
		int at = insert_at;
		if( at < text.size() && text.at( at ) == QLatin1Char( '\n' ) )
			++at;
		text.insert( at, entry );
	}

	if( ! pf.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
		return false;
	const QByteArray out = text.toUtf8();
	if( pf.write( out ) != out.size() )
	{
		pf.close();
		return false;
	}
	pf.close();

	QProcess inject;
	inject.setProgram( QStringLiteral( "wsl" ) );
	inject.setArguments( QStringList()
		<< QStringLiteral( "-e" ) << QStringLiteral( "bash" ) << QStringLiteral( "-lc" )
		<< QStringLiteral(
			"set -e; export MTOOLS_SKIP_CHECK=1; "
			"mcopy -o -i \"%1\" \"%2\" ::/EFI/OC/config.plist" )
			.arg( wsl_img, wsl_plist ) );
	inject.start();
	if( ! inject.waitForFinished( 120000 ) || inject.exitCode() != 0 )
		return false;
#else
	return false;
#endif

	QFile stamp_out( stamp );
	if( stamp_out.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
	{
		stamp_out.write( efi.toUtf8() );
		stamp_out.close();
	}
	return true;
}

QString AQ_Get_QEMU_Source_Mode()
{
	QSettings s;
	const QString m = s.value( QStringLiteral( "QEMU_Source" ), QString() ).toString().trimmed().toLower();
	if( m == QLatin1String( "bundled" ) || m == QLatin1String( "system" ) || m == QLatin1String( "custom" ) )
		return m;
	if( AQ_Has_Bundled_QEMU() )
		return QStringLiteral( "bundled" );
	if( AQ_Has_System_QEMU() )
		return QStringLiteral( "system" );
	return QStringLiteral( "custom" );
}

void AQ_Set_QEMU_Source_Mode( const QString &mode )
{
	QSettings s;
	const QString m = mode.trimmed().toLower();
	if( m == QLatin1String( "bundled" ) || m == QLatin1String( "system" ) )
		s.setValue( QStringLiteral( "QEMU_Source" ), m );
	else
		s.setValue( QStringLiteral( "QEMU_Source" ), QStringLiteral( "custom" ) );
}

bool AQ_Apply_QEMU_Dir_As_Default_Emulator( const QString &dir_in, const QString &display_name )
{
	QString path = QDir::toNativeSeparators( dir_in.trimmed() );
	if( path.isEmpty() )
		return false;

	QString dir = path;
	QFileInfo fi( path );
	if( fi.isFile() )
	{
		dir = fi.absolutePath();
	}
	if( ! ( dir.endsWith( QLatin1Char( '/' ) ) || dir.endsWith( QLatin1Char( '\\' ) ) ) )
		dir += QDir::separator();

	QMap<QString, QString> qemu_list = System_Info::Find_QEMU_Binary_Files( path );
	bool found = false;
	for( QMap<QString, QString>::const_iterator it = qemu_list.constBegin(); it != qemu_list.constEnd(); ++it )
	{
		if( ! it.value().isEmpty() && QFile::exists( it.value() ) )
		{
			found = true;
			break;
		}
	}
	if( ! found )
		return false;

	VM::Emulator_Version qemu_version = VM::Obsolete;
	for( QMap<QString, QString>::const_iterator it = qemu_list.constBegin(); it != qemu_list.constEnd(); ++it )
	{
		if( QFile::exists( it.value() ) )
		{
			qemu_version = System_Info::Get_Emulator_Version( it.value() );
			if( qemu_version != VM::Obsolete )
				break;
		}
	}
	if( qemu_version == VM::Obsolete )
		qemu_version = VM::QEMU_11_1;

	QMap<QString, Available_Devices> devList;
	for( QMap<QString, QString>::const_iterator it = qemu_list.constBegin(); it != qemu_list.constEnd(); ++it )
	{
		if( it.value().isEmpty() || ! QFile::exists( it.value() ) )
			continue;
		bool ok = false;
		Available_Devices tmpDev = System_Info::Get_Emulator_Info( it.value(), &ok, qemu_version, it.key() );
		if( ok )
			devList[ it.key() ] = tmpDev;
	}

	Remove_All_Emulators_Files();

	Emulator emul;
	QString name = display_name.trimmed();
	if( name.isEmpty() )
	{
		// Prefer real version label from first available binary
		for( QMap<QString, QString>::const_iterator it = qemu_list.constBegin(); it != qemu_list.constEnd(); ++it )
		{
			if( ! it.value().isEmpty() && QFile::exists( it.value() ) )
			{
				name = System_Info::Get_Emulator_Version_Label( it.value() );
				break;
			}
		}
		if( name.isEmpty() || name == QLatin1String( "QEMU" ) )
			name = Emulator_Version_To_String( qemu_version );
	}
	emul.Set_Name( name );
	emul.Set_Version( qemu_version );
	emul.Set_Path( dir );
	emul.Set_Devices( devList );
	emul.Set_Binary_Files( qemu_list );
	emul.Set_Check_Version( false );
	emul.Set_Check_Available_Options( false );
	emul.Set_Force_Version( false );
	emul.Set_Default( true );
	if( ! emul.Save() )
		return false;

#ifdef Q_OS_WIN32
	const QString suf = QStringLiteral( ".exe" );
#else
	const QString suf;
#endif
	QSettings settings;
	const QString img = dir + QStringLiteral( "qemu-img" ) + suf;
	if( QFile::exists( img ) )
		settings.setValue( QStringLiteral( "QEMU-IMG_Path" ), QDir::toNativeSeparators( img ) );

	Update_Emulators_List();
	return true;
}

bool Create_New_HDD_Image( bool encrypted, const QString &base_image,
						   const QString &file_name, const QString &format, VM::Device_Size size, bool verbose,
						   int cluster_size )
{
	// Ensure destination directory exists
	QFileInfo outInfo( file_name );
	if( ! outInfo.absolutePath().isEmpty() )
		QDir().mkpath( outInfo.absolutePath() );

	// Create command line
	QStringList args;
	args << "create";
	
	if( encrypted )
		args << "-e";
	
	if( ! base_image.isEmpty() )
		args << "-b" << base_image;
	
	args << "-f" << format;

	if( cluster_size > 0 && format.toLower() == "qcow2" )
		args << "-o" << QStringLiteral( "cluster_size=%1" ).arg( cluster_size );
	
	args << file_name;
	
	switch( size.Suffix )
	{
		case VM::Size_Suf_Mb: // MB
			args << QString::number( size.Size ) + "M";
			break;
			
		case VM::Size_Suf_Gb: // GB
			args << QString::number( size.Size ) + "G";
			break;
			
		default: // KG
			args << QString::number( size.Size );
			break;
	}
	
	// Start qemu-img process
	QProcess qemu_img;
	QString qemu_img_path = Get_QEMU_IMG_Path();
	qemu_img.start( qemu_img_path, args );
	
	if( ! qemu_img.waitForStarted(2000) )
	{
		AQGraphic_Error( "bool Create_New_HDD_Image( bool encrypted, const QString &base_image,"
						 "const QString &file_name, const QString &format, VM::Device_Size size, bool verbose )",
						 QObject::tr("Error!"),
						 QObject::tr("Cannot Start qemu-img! Image isn't Created!\nTried: %1")
							 .arg( qemu_img_path ) );
		return false;
	}
	
	if( ! qemu_img.waitForFinished(10000) )
	{
		AQGraphic_Error( "bool Create_New_HDD_Image( bool encrypted, const QString &base_image,"
						 "const QString &file_name, const QString &format, VM::Device_Size size, bool verbose )",
						 QObject::tr("Error!"), QObject::tr("qemu-img Cannot Finish! Image isn't Created!") );
		return false;
	}
	else
	{
		QByteArray err = qemu_img.readAllStandardError();
		QByteArray out = qemu_img.readAllStandardOutput();
		
		if( err.count() > 0 )
		{
			AQGraphic_Error( "bool Create_New_HDD_Image( bool encrypted, const QString &base_image,"
							 "const QString &file_name, const QString &format, VM::Device_Size size, bool verbose )",
							 QObject::tr("Error!"), QObject::tr("Cannot Create Image!\nInformation: ") + err );
		}
		
		QRegExp rx( "Format*ing*fmt*size*" );
		rx.setPatternSyntax( QRegExp::Wildcard );
		
		if( verbose )
		{
			if( rx.exactMatch( out ) )
			{
				QMessageBox::information( NULL, QObject::tr("Complete!"),
						QObject::tr("QEMU-IMG is Creates HDD Image.\nAdditional Information:\n") + out );
			}
			else
			{
				QMessageBox::information( NULL, QObject::tr("Warning!"),
						 QObject::tr("QEMU-IMG is Returned non Standard Message!.\nAdditional Information:\n") + out );
			}
		}
		
		return true;
	}
}

bool Create_New_HDD_Image( const QString &file_name, VM::Device_Size size, int cluster_size )
{
	QSettings settings;
	QString format = settings.value( "Default_HDD_Image_Format", "qcow2" ).toString();
	
	return Create_New_HDD_Image( false, "", file_name, format, size, false, cluster_size );
}

bool Format_HDD_Image( const QString &file_name, VM::Disk_Info info )
{
	if( file_name.isEmpty() )
	{
		AQError( "bool Format_HDD_Image( const QString &file_name )",
				 "File Name is Empty!" );
		
		return false;
	}
	
	VM_HDD tmp_hd = VM_HDD( true, file_name );
	tmp_hd.Set_Disk_Info( info );
	QString hd_format = tmp_hd.Get_Image_Format();
	
	if( hd_format.isEmpty() )
	{
		AQError( "bool Format_HDD_Image( const QString &file_name )",
				 "Format is Empty!" );
		
		return false;
	}
	
	return Create_New_HDD_Image( false, "", file_name, hd_format, tmp_hd.Get_Virtual_Size(), false );
}

QList<QString> Get_Templates_List()
{
	QList<QString> all_templates;
	QSettings settings;
	
	// VM Templates
	QDir sys_templates_dir( QDir::toNativeSeparators(settings.value("AQEMU_Data_Folder", "").toString() + "/os_templates/") );
	
	QFileInfoList sys_templates_list = sys_templates_dir.entryInfoList(
			QStringList("*.aqvmt"), QDir::Files, QDir::Unsorted );
	
	QDir user_templates_dir( QDir::toNativeSeparators(settings.value("VM_Directory", "").toString() + "/os_templates/") );
	
	QFileInfoList user_templates_list = user_templates_dir.entryInfoList(
			QStringList("*.aqvmt"), QDir::Files, QDir::Unsorted );
	
	for( int tx = 0; tx < sys_templates_list.count(); ++tx )
	{
		for( int ux = 0; ux < user_templates_list.count(); ++ux )
		{
			if( sys_templates_list[tx].completeBaseName() ==
						 user_templates_list[ux].completeBaseName() )
			{
				sys_templates_list.takeAt( tx ); // delete system template
				tx -= 1;
				ux = user_templates_list.count();
			}
		}
	}
	
	// OK. In Template Lists Only Unique Values
	for( int ix = 0; ix < sys_templates_list.count(); ++ix )
		all_templates.append( sys_templates_list[ix].absoluteFilePath() );
	
	for( int ix = 0; ix < user_templates_list.count(); ++ix )
		all_templates.append( user_templates_list[ix].absoluteFilePath() );
	
	// sort
	qSort( all_templates );
	
	return all_templates;
}


QString Get_FS_Compatible_VM_Name( const QString &name )
{
	//QRegExp vm_name_val = QRegExp( "[^a-zA-Z0-9_]" ); // old style
	QRegExp vm_name_val = QRegExp( "[^\\w\\.]" );
	
	QString tmp = name;
	tmp = tmp.replace( vm_name_val, "_" );
	
	return tmp.replace( "__", "_" );
}

QString Get_Complete_VM_File_Path( const QString &vm_name )
{
	//QRegExp vm_name_val = QRegExp( "[^a-zA-Z0-9_]" ); // old style
	QRegExp vm_name_val = QRegExp( "[^\\w]" );
	
	QString tmp = vm_name;
	tmp = tmp.replace( vm_name_val, "_" );
	
	QString new_name = tmp.replace( "__", "_" );
	QString tmp_str = new_name;
	
	QSettings settings;
	
	QString ret_str = settings.value("VM_Directory", "").toString() + tmp_str;
	
	if( ! ret_str.endsWith(".aqemu") )
		ret_str += ".aqemu";
	
	for( int ix = 0; QFile::exists(ret_str); ++ix )
		tmp_str = new_name + QString::number( ix );
	
	return ret_str;
}

QString AQ_File_Beside_VM( const QString &vm_xml_path, const QString &leaf )
{
	QFileInfo info( vm_xml_path );
	QString dir = info.absolutePath();
	if( vm_xml_path.trimmed().isEmpty() || dir.isEmpty() || dir == QLatin1String( "." ) )
	{
		QSettings settings;
		dir = settings.value( QStringLiteral( "VM_Directory" ),
			QDir::homePath() + QStringLiteral( "/.aqemu/" ) ).toString();
	}
	return QDir::toNativeSeparators( QDir( dir ).filePath( leaf ) );
}

QString Get_TR_Size_Suffix( VM::Device_Size suf )
{
	switch( suf.Suffix )
	{
		case VM::Size_Suf_Kb:
			return QObject::tr("Kb");
				
		case VM::Size_Suf_Mb:
			return QObject::tr("Mb");
				
		case VM::Size_Suf_Gb:
			return QObject::tr("Gb");
				
		default:
			return QObject::tr("Mb");
	}
}

QString AQ_Normalize_File_Path( const QString &path )
{
	QString p = path.trimmed();
	while( p.size() >= 2 )
	{
		const QChar a = p.at( 0 );
		const QChar b = p.at( p.size() - 1 );
		if( ( a == QLatin1Char( '"' ) && b == QLatin1Char( '"' ) ) ||
		    ( a == QLatin1Char( '\'' ) && b == QLatin1Char( '\'' ) ) )
		{
			p = p.mid( 1, p.size() - 2 ).trimmed();
			continue;
		}
		break;
	}
	return p;
}

bool AQ_Path_Is_Foreign_To_This_Host( const QString &path )
{
	const QString p = path.trimmed();
	if( p.isEmpty() )
		return false;
#ifndef Q_OS_WIN
	if( p.contains( QLatin1Char( '\\' ) ) )
		return true;
	if( p.size() >= 2 && p.at( 1 ) == QLatin1Char( ':' ) )
		return true;
#else
	if( p.startsWith( QLatin1Char( '/' ) ) && ! p.startsWith( QLatin1String( "//" ) ) )
		return true;
#endif
	return false;
}

bool AQ_Path_Usable_On_This_Host( const QString &path )
{
	const QString p = path.trimmed();
	if( p.isEmpty() || AQ_Path_Is_Foreign_To_This_Host( p ) )
		return false;
	return QFile::exists( p );
}

QString AQ_Qemu_Drive_File_Key( const QString &path )
{
	QString p = QDir::fromNativeSeparators( AQ_Normalize_File_Path( path ) );
	// QEMU treats ',' as option separator — escape as ',,'
	p.replace( QLatin1Char( ',' ), QLatin1String( ",," ) );
	// Prefer dotted form whenever the path is non-trivial (spaces, drive letters, etc.)
	if( p.contains( QLatin1Char( ' ' ) ) || p.contains( QLatin1Char( '=' ) ) ||
	    p.contains( QLatin1Char( ',' ) ) || p.contains( QLatin1Char( ':' ) ) )
		return QStringLiteral( "file.driver=file,file.filename=%1" ).arg( p );
	return QStringLiteral( "file=%1" ).arg( p );
}

bool AQ_Audio_Host_Can_Use( const QString &driver )
{
	const QString d = driver.trimmed().toLower();
#if defined(Q_OS_WIN)
	// These are Linux (or other-OS) host drivers. The Windows qemu-system
	// rejects them. WSL is a separate Linux process and does not use this check.
	if( d == QLatin1String( "alsa" ) || d == QLatin1String( "oss" )
	    || d == QLatin1String( "pa" ) || d == QLatin1String( "pipewire" )
	    || d == QLatin1String( "jack" ) || d == QLatin1String( "sndio" )
	    || d == QLatin1String( "coreaudio" ) )
		return false;
	// SDL is not in the Windows ARM64 QEMU build. DirectSound is, and a
	// virt+HDA start with -audiodev dsound stayed up on this host.
#if defined(_M_ARM64) || defined(__aarch64__)
	if( d == QLatin1String( "sdl" ) )
		return false;
#endif
	return true;
#elif defined(Q_OS_DARWIN)
	Q_UNUSED( d );
	return true;
#else
	const QString runtime = QString::fromLocal8Bit( qgetenv( "XDG_RUNTIME_DIR" ) );
	if( d == QLatin1String( "pa" ) )
	{
		// pactl on PATH is not a running server. QEMU fails if the socket is down.
		return ! runtime.isEmpty() && QFile::exists( runtime + QStringLiteral( "/pulse/native" ) );
	}
	if( d == QLatin1String( "pipewire" ) )
	{
		// Compiled into QEMU is not enough. This is the error "can't load
		// config client.conf" followed by "Could not create PipeWire context".
		const QString home = QDir::homePath();
		const bool conf = QFile::exists( QStringLiteral( "/usr/share/pipewire/client.conf" ) )
			|| QFile::exists( QStringLiteral( "/etc/pipewire/client.conf" ) )
			|| QFile::exists( home + QStringLiteral( "/.config/pipewire/client.conf" ) );
		const bool sock = ! runtime.isEmpty()
			&& QFile::exists( runtime + QStringLiteral( "/pipewire-0" ) );
		return conf && sock;
	}
	if( d == QLatin1String( "alsa" ) )
		return QDir( QStringLiteral( "/dev/snd" ) ).exists()
			|| ! QStandardPaths::findExecutable( QStringLiteral( "aplay" ) ).isEmpty();
	if( d == QLatin1String( "oss" ) )
		return QFile::exists( QStringLiteral( "/dev/dsp" ) );
	return true;
#endif
}

static QStringList AQ_Audio_Backend_Priority()
{
#ifdef Q_OS_WIN
	// Speakers. Spice is not here: it is legal only when the launch also
	// passes -spice, and the picker adds it in that case. DirectSound is
	// the Windows speaker backend on both x64 and ARM64. SDL is x64 only.
	QStringList order;
	order << QStringLiteral( "dsound" );
#if !defined(_M_ARM64) && !defined(__aarch64__)
	order << QStringLiteral( "sdl" );
#endif
	order << QStringLiteral( "none" );
	return order;
#elif defined(Q_OS_DARWIN)
	return QStringList()
		<< QStringLiteral( "coreaudio" )
		<< QStringLiteral( "sdl" )
		<< QStringLiteral( "pa" )
		<< QStringLiteral( "spice" )
		<< QStringLiteral( "oss" )
		<< QStringLiteral( "wav" )
		<< QStringLiteral( "none" );
#else
	// ALSA is the Linux host driver. Pulse and PipeWire come first only when
	// AQ_Audio_Host_Can_Use says that session is actually running them.
	return QStringList()
		<< QStringLiteral( "alsa" )
		<< QStringLiteral( "pa" )
		<< QStringLiteral( "pipewire" )
		<< QStringLiteral( "sdl" )
		<< QStringLiteral( "spice" )
		<< QStringLiteral( "oss" )
		<< QStringLiteral( "wav" )
		<< QStringLiteral( "none" );
#endif
}

QString AQ_Pick_Host_Audio_Backend( const QString &qemu_binary, const QString &preferred, bool allow_spice )
{
	const QStringList supported = AQ_Audio_Backend_Names( qemu_binary );
	const QString pref = preferred.trimmed().toLower();
	auto accept = [ &supported, allow_spice ]( const QString &driver ) -> bool
	{
		if( ! allow_spice && driver == QLatin1String( "spice" ) )
			return false;
		return supported.contains( driver ) && AQ_Audio_Host_Can_Use( driver );
	};

	if( ! pref.isEmpty() && accept( pref ) )
		return pref;

	QStringList priority = AQ_Audio_Backend_Priority();
	if( allow_spice )
	{
		const int none_at = priority.indexOf( QStringLiteral( "none" ) );
		priority.insert( none_at < 0 ? priority.count() : none_at, QStringLiteral( "spice" ) );
	}
	for( int i = 0; i < priority.count(); ++i )
	{
		const QString driver = priority.at( i );
		if( accept( driver ) )
			return driver;
	}

	for( int i = 0; i < supported.count(); ++i )
	{
		if( accept( supported.at( i ) ) )
			return supported.at( i );
	}

	return QStringLiteral( "none" );
}

bool AQ_Is_Apple_Partition_Map_Image( const QString &path )
{
	QFile f( AQ_Normalize_File_Path( path ) );
	if( ! f.open( QIODevice::ReadOnly ) )
		return false;
	const QByteArray sector0 = f.read( 2 );
	if( sector0 != QByteArrayLiteral( "ER" ) )
		return false;
	if( ! f.seek( 512 ) )
		return false;
	return f.read( 2 ) == QByteArrayLiteral( "PM" );
}

bool AQ_Is_Iso9660_Image( const QString &path )
{
	QFile f( AQ_Normalize_File_Path( path ) );
	if( ! f.open( QIODevice::ReadOnly ) )
		return false;
	// ISO9660 PVD starts at byte 32768; identifier "CD001" at +1.
	if( ! f.seek( 32769 ) )
		return false;
	return f.read( 5 ) == QByteArrayLiteral( "CD001" );
}

qint64 AQ_Apple_HFS_Partition_Offset( const QString &path )
{
	QFile f( AQ_Normalize_File_Path( path ) );
	if( ! f.open( QIODevice::ReadOnly ) )
		return -1;

	const QByteArray ddm = f.read( 512 );
	if( ddm.size() < 4 || ! ddm.startsWith( "ER" ) )
		return -1;

	quint16 block_size = 512;
	if( ddm.size() >= 4 )
	{
		const quint16 bs = ( quint8( ddm.at( 2 ) ) << 8 ) | quint8( ddm.at( 3 ) );
		if( bs == 512 || bs == 1024 || bs == 2048 )
			block_size = bs;
	}

	int map_count = 1;
	for( int i = 1; i <= map_count && i < 64; ++i )
	{
		if( ! f.seek( qint64( i ) * block_size ) )
			return -1;
		const QByteArray ent = f.read( block_size );
		if( ent.size() < 80 || ! ent.startsWith( "PM" ) )
			break;

		const auto be32 = [&ent]( int off ) -> quint32 {
			return ( quint32( quint8( ent.at( off ) ) ) << 24 ) |
			       ( quint32( quint8( ent.at( off + 1 ) ) ) << 16 ) |
			       ( quint32( quint8( ent.at( off + 2 ) ) ) << 8 ) |
			       quint32( quint8( ent.at( off + 3 ) ) );
		};

		if( i == 1 )
		{
			const int mc = int( be32( 4 ) );
			if( mc > 0 && mc < 64 )
				map_count = mc;
		}

		const quint32 part_start = be32( 8 );
		const QByteArray typ = ent.mid( 48, 32 );
		const int z = typ.indexOf( '\0' );
		const QByteArray typ_z = ( z >= 0 ) ? typ.left( z ) : typ;
		if( typ_z.startsWith( "Apple_HFS" ) ) // Apple_HFS / Apple_HFSX
			return qint64( part_start ) * qint64( block_size );
	}
	return -1;
}

QString AQ_Ensure_OpenCore_Boot_With_PartitionDxe( const QString &opencore_iso,
                                                   const QString &dest_boot_img )
{
	const QString iso = AQ_Normalize_File_Path( opencore_iso );
	const QString dest = AQ_Normalize_File_Path( dest_boot_img );
	if( iso.isEmpty() || dest.isEmpty() || ! QFile::exists( iso ) )
		return QString();

	QString dxe = QDir( QCoreApplication::applicationDirPath() )
	                  .filePath( QStringLiteral( "OpenPartitionDxe.efi" ) );
	if( ! QFile::exists( dxe ) )
	{
		// Dev-tree fallback next to the binary's ../../third_party
		dxe = QDir( QCoreApplication::applicationDirPath() )
		          .absoluteFilePath( QStringLiteral( "../third_party/opencore/OpenPartitionDxe.efi" ) );
	}
	if( ! QFile::exists( dxe ) )
		return QString();

	QFileInfo dest_info( dest );
	QFileInfo iso_info( iso );
	QFileInfo dxe_info( dxe );
	if( dest_info.exists() &&
	    dest_info.lastModified() >= iso_info.lastModified() &&
	    dest_info.lastModified() >= dxe_info.lastModified() &&
	    dest_info.size() > 1024 * 1024 )
		return dest;

	QDir().mkpath( QFileInfo( dest ).absolutePath() );

#ifdef Q_OS_WIN32
	// Prefer the already-tested WSL+mtools path (Windows hosts run Intel macOS via WSL/KVM).
	const QString wsl_iso = QStringLiteral( "/mnt/%1%2" )
		.arg( iso.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( iso.mid( 2 ) ) );
	const QString wsl_dest = QStringLiteral( "/mnt/%1%2" )
		.arg( dest.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( dest.mid( 2 ) ) );
	const QString wsl_dxe = QStringLiteral( "/mnt/%1%2" )
		.arg( dxe.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( dxe.mid( 2 ) ) );

	QProcess p;
	p.setProgram( QStringLiteral( "wsl" ) );
	p.setArguments( QStringList()
		<< QStringLiteral( "-e" ) << QStringLiteral( "bash" ) << QStringLiteral( "-lc" )
		<< QStringLiteral(
			"set -e; TMP=$(mktemp -d); "
			"7z e -y -o\"$TMP\" \"%1\" BOOT.img >/dev/null; "
			"cp \"$TMP/BOOT.img\" \"%2\"; "
			"export MTOOLS_SKIP_CHECK=1; "
			"mcopy -o -i \"%2\" \"%3\" ::/EFI/OC/Drivers/OpenPartitionDxe.efi; "
			"rm -rf \"$TMP\"" )
			.arg( wsl_iso, wsl_dest, wsl_dxe ) );
	p.start();
	if( ! p.waitForFinished( 120000 ) || p.exitCode() != 0 )
		return QString();
#else
	Q_UNUSED( iso );
	return QString();
#endif

	return QFile::exists( dest ) ? dest : QString();
}

bool AQ_Resolve_Display_Size( const QString &mode, int *out_w, int *out_h )
{
	if( ! out_w || ! out_h )
		return false;
	*out_w = 0;
	*out_h = 0;

	const QString m = mode.trimmed().toLower();
	if( m.isEmpty() || m == QLatin1String( "auto" ) )
		return false;

	int rw = 0, rh = 0;
	if( m == QLatin1String( "native" ) )
	{
		QScreen *screen = QGuiApplication::primaryScreen();
		if( ! screen )
			return false;
		const qreal dpr = screen->devicePixelRatio();
		const QSize logical = screen->size();
		rw = qRound( logical.width() * dpr );
		rh = qRound( logical.height() * dpr );
	}
	else
	{
		const QStringList parts = mode.split( QLatin1Char( 'x' ), QString::SkipEmptyParts );
		if( parts.size() != 2 )
			return false;
		bool okw = false, okh = false;
		rw = parts.at( 0 ).trimmed().toInt( &okw );
		rh = parts.at( 1 ).trimmed().toInt( &okh );
		if( ! okw || ! okh )
			return false;
	}

	// Soft clamp — extreme modes often fall back to 1280x800 in macOS guests.
	if( rw < 1024 ) rw = 1024;
	if( rh < 768 ) rh = 768;
	if( rw > 4096 ) rw = 4096;
	if( rh > 2160 ) rh = 2160;

	*out_w = rw;
	*out_h = rh;
	return true;
}

static bool AQ_Rewrite_OpenCore_Plist_Resolution( const QString &plist_path,
                                                   const QString &resolution_wxh )
{
	QFile f( plist_path );
	if( ! f.open( QIODevice::ReadOnly ) )
		return false;
	QByteArray data = f.readAll();
	f.close();
	if( data.isEmpty() )
		return false;

	const QByteArray res = resolution_wxh.toUtf8();
	QRegExp re_res( QStringLiteral( "(<key>Resolution</key>\\s*<string>)[^<]*(</string>)" ) );
	re_res.setMinimal( true );
	QString text = QString::fromUtf8( data );
	if( re_res.indexIn( text ) < 0 )
		return false;
	{
		const QString replaced = re_res.cap( 1 ) + QString::fromUtf8( res ) + re_res.cap( 2 );
		text.replace( re_res.pos( 0 ), re_res.matchedLength(), replaced );
	}

	// Prefer ForceResolution so OC does not silently pick Max/empty.
	QRegExp re_force( QStringLiteral(
		"(<key>ForceResolution</key>\\s*)<(true|false)\\s*/>" ) );
	re_force.setMinimal( true );
	if( re_force.indexIn( text ) >= 0 )
	{
		const QString replaced = re_force.cap( 1 ) + QStringLiteral( "<true/>" );
		text.replace( re_force.pos( 0 ), re_force.matchedLength(), replaced );
	}

	if( ! f.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
		return false;
	const QByteArray out = text.toUtf8();
	const bool ok = f.write( out ) == out.size();
	f.close();
	return ok;
}

bool AQ_Patch_OpenCore_FAT_Resolution( const QString &fat_img, const QString &resolution_wxh )
{
	const QString img = AQ_Normalize_File_Path( fat_img );
	const QString res = resolution_wxh.trimmed();
	if( img.isEmpty() || res.isEmpty() || ! QFile::exists( img ) )
		return false;

	const QString stamp = img + QStringLiteral( ".aqemu-resolution" );
	{
		QFile sf( stamp );
		if( sf.open( QIODevice::ReadOnly ) &&
		    QString::fromUtf8( sf.readAll() ).trimmed() == res )
			return true;
	}

#ifdef Q_OS_WIN32
	QTemporaryDir tmp;
	if( ! tmp.isValid() )
		return false;
	const QString host_plist = tmp.filePath( QStringLiteral( "config.plist" ) );
	const QString wsl_img = QStringLiteral( "/mnt/%1%2" )
		.arg( img.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( img.mid( 2 ) ) );
	const QString wsl_plist = QStringLiteral( "/mnt/%1%2" )
		.arg( host_plist.at( 0 ).toLower() )
		.arg( QDir::fromNativeSeparators( host_plist.mid( 2 ) ) );

	QProcess extract;
	extract.setProgram( QStringLiteral( "wsl" ) );
	extract.setArguments( QStringList()
		<< QStringLiteral( "-e" ) << QStringLiteral( "bash" ) << QStringLiteral( "-lc" )
		<< QStringLiteral(
			"set -e; export MTOOLS_SKIP_CHECK=1; "
			"mcopy -n -i \"%1\" ::/EFI/OC/config.plist \"%2\"" )
			.arg( wsl_img, wsl_plist ) );
	extract.start();
	if( ! extract.waitForFinished( 60000 ) || extract.exitCode() != 0 )
		return false;

	if( ! AQ_Rewrite_OpenCore_Plist_Resolution( host_plist, res ) )
		return false;

	QProcess inject;
	inject.setProgram( QStringLiteral( "wsl" ) );
	inject.setArguments( QStringList()
		<< QStringLiteral( "-e" ) << QStringLiteral( "bash" ) << QStringLiteral( "-lc" )
		<< QStringLiteral(
			"set -e; export MTOOLS_SKIP_CHECK=1; "
			"mcopy -o -i \"%1\" \"%2\" ::/EFI/OC/config.plist" )
			.arg( wsl_img, wsl_plist ) );
	inject.start();
	if( ! inject.waitForFinished( 60000 ) || inject.exitCode() != 0 )
		return false;
#else
	QTemporaryDir tmp;
	if( ! tmp.isValid() )
		return false;
	const QString host_plist = tmp.filePath( QStringLiteral( "config.plist" ) );
	QProcess extract;
	extract.start( QStringLiteral( "mcopy" ), QStringList()
		<< QStringLiteral( "-n" ) << QStringLiteral( "-i" ) << img
		<< QStringLiteral( "::/EFI/OC/config.plist" ) << host_plist );
	if( ! extract.waitForFinished( 60000 ) || extract.exitCode() != 0 )
	{
		// mtools may need MTOOLS_SKIP_CHECK
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert( QStringLiteral( "MTOOLS_SKIP_CHECK" ), QStringLiteral( "1" ) );
		extract.setProcessEnvironment( env );
		extract.start( QStringLiteral( "mcopy" ), QStringList()
			<< QStringLiteral( "-n" ) << QStringLiteral( "-i" ) << img
			<< QStringLiteral( "::/EFI/OC/config.plist" ) << host_plist );
		if( ! extract.waitForFinished( 60000 ) || extract.exitCode() != 0 )
			return false;
	}
	if( ! AQ_Rewrite_OpenCore_Plist_Resolution( host_plist, res ) )
		return false;
	QProcess inject;
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
	env.insert( QStringLiteral( "MTOOLS_SKIP_CHECK" ), QStringLiteral( "1" ) );
	inject.setProcessEnvironment( env );
	inject.start( QStringLiteral( "mcopy" ), QStringList()
		<< QStringLiteral( "-o" ) << QStringLiteral( "-i" ) << img
		<< host_plist << QStringLiteral( "::/EFI/OC/config.plist" ) );
	if( ! inject.waitForFinished( 60000 ) || inject.exitCode() != 0 )
		return false;
#endif

	QFile stamp_out( stamp );
	if( stamp_out.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
	{
		stamp_out.write( res.toUtf8() );
		stamp_out.close();
	}
	return true;
}

bool AQ_Is_Plausible_Apple_SMC_OSK( const QString &osk )
{
	const QString s = osk.trimmed();
	if( s.size() < 20 || s.size() > 128 )
		return false;

	const QString lower = s.toLower();
	// Reject Proxmox / QEMU network fragments people paste by mistake
	static const char *bad[] = {
		"bridge=", "net0", "net1", "e1000", "virtio", "vmbr", "vlan=",
		"firewall=", "model=", "macaddr=", "queues=", "rate="
	};
	for( const char *b : bad )
	{
		if( lower.contains( QLatin1String( b ) ) )
			return false;
	}

	// Real OSKs are mostly letters/digits with a few punctuation chars (e.g. () ).
	int weird = 0;
	for( const QChar &ch : s )
	{
		if( ch.isLetterOrNumber() || ch == QLatin1Char( '(' ) || ch == QLatin1Char( ')' ) ||
		    ch == QLatin1Char( '.' ) || ch == QLatin1Char( '-' ) || ch == QLatin1Char( '_' ) )
			continue;
		++weird;
	}
	return weird <= 4;
}

QString Get_Last_Dir_Path( const QString &path )
{
	QFileInfo info( AQ_Normalize_File_Path( path ) );
	QString dir = info.path();
	
	if( dir.isEmpty() ) return "/";
	else return dir;
}

bool It_Host_Device( const QString &path )
{
	#ifdef Q_OS_WIN
	// FIXME
	return false;
	#else
	if( path.startsWith("/dev/") ) return true;
	else return false;
	#endif
}

void Check_AQEMU_Permissions()
{
	QSettings settings;
	QFileInfo test_perm;
	
	#ifndef Q_OS_WIN
	// This Section For Unix Like OS.
	test_perm = QFileInfo( settings.fileName() );
	
	if( test_perm.exists() )
	{
		if( ! test_perm.isWritable() )
		{
			AQGraphic_Error( "void Check_AQEMU_Permissions()", QObject::tr("Error!"),
							 QObject::tr("AQEMU Config File is Read Only!\nCheck Permissions For File: ") +
							 settings.fileName(), true );
		}
	}
	#endif
	
	// Check VM Dir Permissions
	test_perm = QFileInfo( settings.value("VM_Directory", "~").toString() );
	
	if( test_perm.exists() )
	{
		if( ! test_perm.isWritable() )
		{
			AQGraphic_Error( "void Check_AQEMU_Permissions()", QObject::tr("Error!"),
							 QObject::tr("AQEMU VM Directory is Read Only!\nCheck Permissions For: ") +
							 settings.value("VM_Directory", "~").toString(), true );
		}
	}
	
	// Check VM Templates Dir Permissions
	test_perm = QFileInfo( settings.value("VM_Directory", "~").toString() + "os_templates" );
	
	if( test_perm.exists() )
	{
		if( ! test_perm.isWritable() )
		{
			AQGraphic_Error( "void Check_AQEMU_Permissions()", QObject::tr("Error!"),
							 QObject::tr("AQEMU VM Template Directory is Read Only!\nCheck Permissions For: ") +
							 settings.value("VM_Directory", "~").toString() + "os_templates", true );
		}
	}
	
	// Check AQEMU Log File Permissions
	if( ! settings.value("Log/Log_Path", "").toString().isEmpty() )
	{
		test_perm = QFileInfo( settings.value("Log/Log_Path", "").toString() );
		
		if( test_perm.exists() )
		{
			if( ! test_perm.isWritable() )
			{
				AQGraphic_Error( "void Check_AQEMU_Permissions()", QObject::tr("Error!"),
								 QObject::tr("AQEMU Log File is Read Only!\nCheck Permissions For File: ") +
								 settings.value("Log/Log_Path", "").toString(), false );
			}
		}
	}
}

VM::Emulator_Version String_To_Emulator_Version( const QString &str )
{
	if( str.startsWith( "QEMU 11.1" ) ) return VM::QEMU_11_1;
	else if( str.startsWith( "QEMU 11" ) ) return VM::QEMU_11_0;
	else if( str.startsWith( "QEMU 10" ) ) return VM::QEMU_10_0;
	else if( str.startsWith( "QEMU 9" ) ) return VM::QEMU_9_0;
	else if( str.startsWith( "QEMU 8" ) ) return VM::QEMU_8_0;
	else if( str.startsWith( "QEMU 7" ) ) return VM::QEMU_7_0;
	else if( str.startsWith( "QEMU 2" ) ) return VM::QEMU_2_0;
	else if( str == "Obsolete" ) return VM::Obsolete;
	else
	{
		return VM::QEMU_11_1;
	}
}

QString Emulator_Version_To_String( VM::Emulator_Version ver )
{
	switch( ver )
	{
		case VM::QEMU_11_1:
			return "QEMU 11.1+";
		case VM::QEMU_11_0:
			return "QEMU 11.0";
		case VM::QEMU_10_0:
			return "QEMU 10.x";
		case VM::QEMU_9_0:
			return "QEMU 9.x";
		case VM::QEMU_8_0:
			return "QEMU 8.x";
		case VM::QEMU_7_0:
			return "QEMU 7.x";
		case VM::QEMU_2_6:
		case VM::QEMU_2_5:
		case VM::QEMU_2_4:
		case VM::QEMU_2_3:
		case VM::QEMU_2_2:
		case VM::QEMU_2_1:
		case VM::QEMU_2_0:
			return "QEMU 2.x";
		case VM::Obsolete:
			return "Obsolete";
		default:
			return "QEMU 11.1+";
	}
}

static QList<Emulator> Emulators_List;
static QList<Emulator> Empty_Emul_List;
static Emulator Empty_Emul;

bool Update_Emulators_List()
{
	// Clear old emulator list
	Emulators_List.clear();
	
	// Get dir path
	QSettings settings;
	QFileInfo info( settings.fileName() );
	QString aqemuSettingsFolder = info.absoluteDir().absolutePath();
	if( ! (aqemuSettingsFolder.endsWith("/") || aqemuSettingsFolder.endsWith("\\")) )
		aqemuSettingsFolder = QDir::toNativeSeparators( aqemuSettingsFolder + "/" );
	
	if( ! QFile::exists(aqemuSettingsFolder) )
	{
		AQError( "bool Update_Emulators_List()",
				 QString("Cannot get path for save emulator! Folder \"%1\" not exists!").arg(aqemuSettingsFolder) );
		return false;
	}
	
	// Get all *.emulators files
	QDir emulDir( aqemuSettingsFolder );
	QStringList emulFiles = emulDir.entryList( QStringList("*.emulator"), QDir::Files, QDir::Name );
	
	if( AQ_Is_Store_Build() && ! emulFiles.isEmpty() )
	{
		bool foreign = false;
		for( int ex = 0; ex < emulFiles.count() && ! foreign; ++ex )
		{
			QFile emul_file( aqemuSettingsFolder + emulFiles[ex] );
			if( ! emul_file.open( QIODevice::ReadOnly ) )
			{
				foreign = true;
				break;
			}
			const QString text = QString::fromUtf8( emul_file.readAll() );
			if( AQ_Path_Is_Msys_Tree( text ) )
				foreign = true;
			QRegularExpression re( QStringLiteral( "([A-Za-z]:[\\\\/][^\\r\\n\"<>|]*qemu-system[^\\r\\n\"<>|]*)" ),
				QRegularExpression::CaseInsensitiveOption );
			QRegularExpressionMatchIterator it = re.globalMatch( text );
			while( it.hasNext() && ! foreign )
			{
				if( ! AQ_Store_May_Use_QEMU_Path( it.next().captured( 1 ) ) )
					foreign = true;
			}
		}
		if( foreign )
		{
			const QString bundled = AQ_Get_Bundled_QEMU_Dir();
			if( ! bundled.isEmpty() &&
			    AQ_Apply_QEMU_Dir_As_Default_Emulator( bundled, QObject::tr( "Built-in QEMU" ) ) )
			{
				AQ_Set_QEMU_Source_Mode( QStringLiteral( "bundled" ) );
				emulFiles = emulDir.entryList( QStringList( "*.emulator" ), QDir::Files, QDir::Name );
			}
		}
	}

	if( emulFiles.isEmpty() )
	{
		AQDebug( "bool Update_Emulators_List()", "No emulators configured, running auto-discovery..." );
		if( System_Info::Auto_Find_And_Save_Emulators() )
		{
			// Re-scan
			emulFiles = emulDir.entryList( QStringList("*.emulator"), QDir::Files, QDir::Name );
		}
	}
	
	if( emulFiles.isEmpty() )
	{
		AQWarning( "bool Update_Emulators_List()",
				   QString("No emulators found in \"%1\"").arg(aqemuSettingsFolder) );
		return false;
	}
	
	// Check default emulators
	bool qDef = false;
	
	// Load emulators
	for( int ex = 0; ex < emulFiles.count(); ++ex )
	{
		Emulator tmp;
		
		if( ! tmp.Load(aqemuSettingsFolder + emulFiles[ex]) )
		{
			AQError( "bool Update_Emulators_List()",
					 QString("Cannot load emulator from file: \"%1\"").arg(emulFiles[ex]) );
			continue;
		}
		
		// Default?
		if( tmp.Get_Default() )
		{
			if( qDef )
			{
				AQWarning( "bool Update_Emulators_List()",
						   "Default QEMU emulator already loaded." );
				tmp.Set_Default( false );
			}
			else qDef = true;
		}
		
		// Update available options?
		if( tmp.Get_Check_Available_Options() )
		{
			QMap<QString, QString> tmpBinFiles = tmp.Get_Binary_Files();
			QMap<QString, Available_Devices> tmpDevMap; // result
			
			for( QMap<QString, QString>::const_iterator it = tmpBinFiles.constBegin(); it != tmpBinFiles.constEnd(); ++it )
			{
				if( ! it.value().isEmpty() )
				{
					bool ok = false;
					Available_Devices tmpDev = System_Info::Get_Emulator_Info( it.value(), &ok, tmp.Get_Version(), it.key() );
					
					if( ! ok )
					{
						AQError( "bool Update_Emulators_List()",
								 "Cannot set new emulator available options!" );
						continue;
					}
					
					// Adding device
					tmpDevMap[ it.key() ] = tmpDev;
				}
			}
			
			// Set all devices
			tmp.Set_Devices( tmpDevMap );
		}
		
		// Check version?
		if( tmp.Get_Check_Version() )
		{
			// Get bin file path
			QString binFilePath = "";
			QMap<QString, QString> tmpBinFiles = tmp.Get_Binary_Files();
			for( QMap<QString, QString>::const_iterator it = tmpBinFiles.constBegin(); it != tmpBinFiles.constEnd(); ++it )
			{
				if( QFile::exists(it.value()) )
				{
					binFilePath = it.value();
					break;
				}
			}
			
			if( binFilePath.isEmpty() )
			{
				AQError( "bool Update_Emulators_List()",
						 QString("Cannot find exists emulator binary file for emulator \"%1\"!").arg(tmp.Get_Name()) );
			}
			
			// All OK, check version
			tmp.Set_Version( System_Info::Get_Emulator_Version(binFilePath) );
		}
		
		// Adding emulator
		Emulators_List << tmp;
	}
	
	// Emulator loaded?
	if( Emulators_List.isEmpty() )
	{
		AQWarning( "bool Update_Emulators_List()",
				   "No emulators loaded!" );
		return false;
	}
	
	// Check defaults
	if( qDef == false )
	{
		for( int ex = 0; ex < Emulators_List.count(); ++ex )
	    {
		    Emulators_List[ex].Set_Default( true );
		    break;
		}
	}

	// A QEMU 11 probe used to reject every binary whose help text loaded, then
	// save only the architectures whose probe failed. Rebuild that emulator
	// once the device list is missing binaries that are actually present.
	// Also rebuild when the emulator directory gained a qemu-system binary
	// after the saved list was written, so a newly bundled target such as
	// hexagon appears in the New VM wizard.
	static bool repairing_incomplete_emulator = false;
	if( ! repairing_incomplete_emulator )
	{
		for( int ex = 0; ex < Emulators_List.count(); ++ex )
		{
			if( ! Emulators_List[ex].Get_Default() )
				continue;
			const QMap<QString, QString> bins = Emulators_List[ex].Get_Binary_Files();
			const QMap<QString, Available_Devices> devices = Emulators_List[ex].Get_Devices();
			const QString dir = Emulators_List[ex].Get_Path();
			bool missing = false;
			for( QMap<QString, QString>::const_iterator it = bins.constBegin(); it != bins.constEnd(); ++it )
			{
				if( it.value().isEmpty() || ! QFile::exists( it.value() ) )
					continue;
				if( ! devices.contains( it.key() ) )
				{
					missing = true;
					break;
				}
			}
			if( ! missing && ! dir.isEmpty() )
			{
				const QMap<QString, QString> present = System_Info::Find_QEMU_Binary_Files( dir );
				for( QMap<QString, QString>::const_iterator it = present.constBegin(); it != present.constEnd(); ++it )
				{
					if( it.value().isEmpty() || ! QFile::exists( it.value() ) )
						continue;
					const QString saved = bins.value( it.key() );
					if( saved.isEmpty() || ! QFile::exists( saved ) )
					{
						missing = true;
						break;
					}
				}
			}
			if( missing )
			{
				const QString name = Emulators_List[ex].Get_Name();
				// Apply already reloads the emulator list. Do not call
				// Update_Emulators_List again: a binary whose probe failed
				// stays out of the device map, and another pass would rebuild
				// the same incomplete emulator forever.
				repairing_incomplete_emulator = true;
				if( ! dir.isEmpty() )
					AQ_Apply_QEMU_Dir_As_Default_Emulator( dir, name );
				repairing_incomplete_emulator = false;
			}
			break;
		}
	}
	
	// All OK
	return true;
}

const QList<Emulator> &Get_Emulators_List()
{
	if( Update_Emulators_List() ) return Emulators_List; // FIXME Update
	else
	{
		AQError( "QList<Emulator> Get_Emulators_List()",
				 "Cannot Update Emulators List" );
		return Empty_Emul_List;
	}
}

bool Remove_All_Emulators_Files()
{
	// Get emulators dir path
	QSettings settings;
	QFileInfo info( settings.fileName() );
	QString aqemuSettingsFolder = info.absoluteDir().absolutePath();
	aqemuSettingsFolder += aqemuSettingsFolder.endsWith( QDir::toNativeSeparators("/") )
						   ? ""
						   : QDir::toNativeSeparators( "/" );
	
	if( ! QFile::exists(aqemuSettingsFolder) )
	{
		AQError( "bool Remove_All_Emulators_Files()",
				 QString("Cannot get path for save emulator! Folder \"%1\" not exists!").arg(aqemuSettingsFolder) );
		return false;
	}
	else
	{
		// Get all *.emulators files
		QDir emulDir( aqemuSettingsFolder );
		QStringList emulFiles = emulDir.entryList( QStringList("*.emulator"), QDir::Files, QDir::Name );
		
		bool allFilesRemoved = true;
		for( int dx = 0; dx < emulFiles.count(); ++dx )
		{
			if( ! QFile::remove(aqemuSettingsFolder + emulFiles[dx]) )
			{
				AQError( "bool Remove_All_Emulators_Files()",
						 QString("Cannot delete file \"%1\"!").arg(emulFiles[dx]) );
				allFilesRemoved = false;
			}
		}
		
		return allFilesRemoved;
	}
}

const Emulator &Get_Default_Emulator()
{
	if( Emulators_List.count() <= 0 )
		AQError( "const Emulator &Get_Default_Emulator()",
				 "Emulator Count == 0" );
	else
	{
		for( int ix = 0; ix < Emulators_List.count(); ix++ )
		{
			if( Emulators_List[ix].Get_Default() )
		    {
				return Emulators_List[ ix ];
		    }
		}
	}
	
	AQWarning( "const Emulator &Get_Default_Emulator()",
			   "Cannot Find!" );
	return Empty_Emul;
}

const Emulator &Get_Emulator_By_Name( const QString &name )
{
	if( Emulators_List.count() <= 0 )
		AQError( "const Emulator Get_Emulator_By_Name( const QString &name )",
				 "Emulator Count == 0" );
	else
	{
		for( int ix = 0; ix < Emulators_List.count(); ix++ )
		{
			if( Emulators_List[ix].Get_Name() == name )
				return Emulators_List[ ix ];
		}
	}
	
	AQWarning( "const Emulator Get_Emulator_By_Name( const QString &name )",
			   "Cannot Find!" );
	return Empty_Emul;
}

int Get_Random( int min, int max )
{
	if( min < 0 || max > RAND_MAX || min > max )
	{
		return -1;
	}
	
	qsrand( QTime::currentTime().msec() );
	
	return int( qrand() / (RAND_MAX + 1.0) * (max + 1 - min) + min );
}

void Load_Recent_Images_List()
{
	QSettings settings;
	
	// CD
	int max_cd = settings.value( "CD_ROM_Existing_Images/Max", "5" ).toString().toInt();
	
	Recent_CD_Images.clear();
	
	for( int ix = 0; ix < max_cd; ++ix )
	{
		QString tmp = settings.value( "CD_ROM_Existing_Images/item" + QString::number(ix), "" ).toString();
		
		if( ! tmp.isEmpty() ) Recent_CD_Images << tmp;
	}
	
	// FDD
	int max_fdd = settings.value( "Floppy_Existing_Images/Max", "5" ).toString().toInt();
	
	Recent_FDD_Images.clear();
	
	for( int ix = 0; ix < max_fdd; ++ix )
	{
		QString tmp = settings.value( "Floppy_Existing_Images/item" + QString::number(ix), "" ).toString();
		
		if( ! tmp.isEmpty() ) Recent_FDD_Images << tmp;
	}
}

const QStringList &Get_CD_Recent_Images_List()
{
	return Recent_CD_Images;
}

void Add_To_Recent_CD_Files( const QString &path )
{
	QSettings settings;
	int max = settings.value( "CD_ROM_Existing_Images/Max", "5" ).toString().toInt();
	
	// This Unique Path?
	for( int fx = 0; fx < Recent_CD_Images.count() && fx < max; ++fx )
	{
		if( Recent_CD_Images[fx] == path )
		{
			AQDebug( "void Add_To_Recent_CD_Files( const QString &path )",
					 "CD-ROM Path Not Unique." );
			
			// Up it path in list
			if( fx < Recent_CD_Images.count()-1 )
			{
				// swap items
				QString tmp = Recent_CD_Images[ fx+1 ];
				Recent_CD_Images[ fx+1 ] = Recent_CD_Images[ fx ];
				Recent_CD_Images[ fx ] = tmp;
			}
			else return;
		}
	}
	
	// Add to List
	if( Recent_CD_Images.count() < max )
	{
		Recent_CD_Images << path;
		settings.setValue( "CD_ROM_Existing_Images/item" + QString::number(Recent_CD_Images.count()-1), path );
	}
	else
	{
		// Delete first element and add new to end
		for( int ix = 0; ix < Recent_CD_Images.count() -1 && ix < max -1; ++ix )
		{
			Recent_CD_Images[ ix ] = Recent_CD_Images[ ix +1 ];
		}
		
		Recent_CD_Images[ max -1 ] = path;
		
		// Save Items
		for( int ix = 0; ix < Recent_CD_Images.count(); ix++ )
		{
			settings.setValue( "CD_ROM_Existing_Images/item" + QString::number(ix), Recent_CD_Images[ix] );
		}
	}
}

const QStringList &Get_FDD_Recent_Images_List()
{
	return Recent_FDD_Images;
}

void Add_To_Recent_FDD_Files( const QString &path )
{
	QSettings settings;
	int max = settings.value( "Floppy_Existing_Images/Max", "5" ).toString().toInt();
	
	// This Unique Path?
	for( int fx = 0; fx < Recent_FDD_Images.count() && fx < max; ++fx )
	{
		if( Recent_FDD_Images[fx] == path )
		{
			AQDebug( "void Add_To_Recent_FDD_Files( const QString &path )",
					 "Floppy Path Not Unique." );
			
			// Up it path in list
			if( fx < Recent_FDD_Images.count()-1 )
			{
				// swap items
				QString tmp = Recent_FDD_Images[ fx+1 ];
				Recent_FDD_Images[ fx+1 ] = Recent_FDD_Images[ fx ];
				Recent_FDD_Images[ fx ] = tmp;
			}
			else return;
		}
	}
	
	// Add to List
	if( Recent_FDD_Images.count() < max )
	{
		Recent_FDD_Images << path;
		settings.setValue( "Floppy_Existing_Images/item" + QString::number(Recent_FDD_Images.count()-1), path );
	}
	else
	{
		// Delete first element and add new to end
		for( int ix = 0; ix < Recent_FDD_Images.count() -1 && ix < max -1; ++ix )
		{
			Recent_FDD_Images[ ix ] = Recent_FDD_Images[ ix +1 ];
		}
		
		Recent_FDD_Images[ max -1 ] = path;
		
		// Save Items
		for( int ix = 0; ix < Recent_FDD_Images.count(); ix++ )
		{
			settings.setValue( "Floppy_Existing_Images/item" + QString::number(ix), Recent_FDD_Images[ix] );
		}
	}
}

static bool Show_Error_Window;

bool Get_Show_Error_Window()
{
	return Show_Error_Window;
}

void Set_Show_Error_Window( bool show )
{
	Show_Error_Window = show;
}

#include <QCheckBox>
#include <QProgressDialog>
#include <QApplication>

void Checkbox_Dependend_Set_Enabled(QList<QWidget*>& children_to_enable, QCheckBox* checkbox, bool enabled)
{
    checkbox->setEnabled(enabled);

    if ( ! checkbox->isChecked() )
        enabled = false;

    for( int i = 0; i < children_to_enable.count(); i++)
        children_to_enable[i]->setEnabled(enabled);
}


//calculate contrast difference between two colors
//(typically a background and a foreground color)
//this code was based on the formula in this
//stackoverflow post: http://stackoverflow.com/a/302961/6427928
double calculateContrast(const QColor& col1, const QColor& col2)
{
    double l1, l2;

    l1 = ( 0.2126 * pow((double)col1.red()/255.0, 2.2) +
           0.7152 * pow((double)col1.green()/255.0, 2.2) +
           0.0722 * pow((double)col1.blue()/255.0, 2.2) );
    l2 = ( 0.2126 * pow((double)col2.red()/255.0, 2.2) +
           0.7152 * pow((double)col2.green()/255.0, 2.2) +
           0.0722 * pow((double)col2.blue()/255.0, 2.2) );

    return (l1 > l2) ? (l1 / l2) : (l2 / l1);
}

void AQ_Run_With_Busy_Dialog( QWidget *parent, const QString &message,
                              const std::function<void()> &work )
{
	QProgressDialog dlg( message, QString(), 0, 0, parent );
	dlg.setWindowTitle( QObject::tr( "Please wait" ) );
	dlg.setWindowModality( Qt::ApplicationModal );
	dlg.setMinimumDuration( 0 );
	dlg.setCancelButton( nullptr );
	dlg.setAutoClose( false );
	dlg.setAutoReset( false );
	dlg.show();
	QApplication::processEvents();
	if( work )
		work();
	dlg.close();
	QApplication::processEvents();
}

QString AQ_Normalize_CPU_Architecture( const QString &raw )
{
	const QString a = raw.trimmed().toLower();
	if( a.isEmpty() )
		return QString();
	// Custom AQEMU targets (normalize before qemu-system- strip / generic match)
	if( a.contains( QLatin1String( "reimsvgpu" ) ) || a.contains( QLatin1String( "reims3d" ) ) )
		return QStringLiteral( "x86_64" );
	if( a.contains( QLatin1String( "applesoc" ) ) )
		return QStringLiteral( "aarch64" );
	if( a == QLatin1String( "x86_64" ) || a == QLatin1String( "amd64" ) ||
	    a == QLatin1String( "x64" ) || a.contains( QLatin1String( "x86_64" ) ) )
		return QStringLiteral( "x86_64" );
	if( a == QLatin1String( "i386" ) || a == QLatin1String( "i686" ) ||
	    a == QLatin1String( "x86" ) || a == QLatin1String( "i586" ) )
		return QStringLiteral( "i386" );
	if( a == QLatin1String( "aarch64" ) || a == QLatin1String( "arm64" ) )
		return QStringLiteral( "aarch64" );
	if( a == QLatin1String( "arm" ) || a.startsWith( QLatin1String( "armv" ) ) )
		return QStringLiteral( "arm" );
	if( a.contains( QLatin1String( "ppc64" ) ) || a == QLatin1String( "powerpc64" ) )
		return QStringLiteral( "ppc64" );
	if( a.contains( QLatin1String( "ppc" ) ) || a.contains( QLatin1String( "powerpc" ) ) )
		return QStringLiteral( "ppc" );
	// Strip qemu-system- prefix if a binary name was passed
	if( a.startsWith( QLatin1String( "qemu-system-" ) ) )
		return AQ_Normalize_CPU_Architecture( a.mid( 12 ) );
	return a;
}

QString AQ_Get_Host_CPU_Architecture()
{
	static QString cached;
	if( ! cached.isEmpty() )
		return cached;

	cached = AQ_Normalize_CPU_Architecture( QSysInfo::currentCpuArchitecture() );
	if( cached.isEmpty() )
		cached = QStringLiteral( "x86_64" );
	return cached;
}

bool AQ_Guest_Matches_Host_Architecture( const QString &guest_target )
{
	const QString host = AQ_Get_Host_CPU_Architecture();
	const QString guest = AQ_Normalize_CPU_Architecture( guest_target );
	if( host.isEmpty() || guest.isEmpty() )
		return false;

	if( host == guest )
		return true;

	// 64-bit hosts can natively accelerate matching 32-bit guests of the same family
	if( host == QLatin1String( "x86_64" ) && guest == QLatin1String( "i386" ) )
		return true;
	if( host == QLatin1String( "aarch64" ) && guest == QLatin1String( "arm" ) )
		return true;
	if( host == QLatin1String( "ppc64" ) && guest == QLatin1String( "ppc" ) )
		return true;

	return false;
}

#ifdef Q_OS_WIN
static void AQ_Read_Windows_Build_Numbers( quint32 *build, quint32 *ubr )
{
	if( build )
		*build = 0;
	if( ubr )
		*ubr = 0;
	HKEY key = nullptr;
	if( RegOpenKeyExW( HKEY_LOCAL_MACHINE,
	                   L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
	                   0, KEY_READ | KEY_WOW64_64KEY, &key ) != ERROR_SUCCESS )
		return;
	wchar_t buf[64] = {};
	DWORD type = 0;
	DWORD size = sizeof( buf );
	if( RegQueryValueExW( key, L"CurrentBuildNumber", nullptr, &type,
	                      reinterpret_cast<LPBYTE>( buf ), &size ) == ERROR_SUCCESS &&
	    ( type == REG_SZ || type == REG_EXPAND_SZ ) && build )
		*build = static_cast<quint32>( QString::fromWCharArray( buf ).toUInt() );
	DWORD ubr_val = 0;
	size = sizeof( ubr_val );
	if( RegQueryValueExW( key, L"UBR", nullptr, &type,
	                      reinterpret_cast<LPBYTE>( &ubr_val ), &size ) == ERROR_SUCCESS &&
	    type == REG_DWORD && ubr )
		*ubr = static_cast<quint32>( ubr_val );
	RegCloseKey( key );
}
#endif

AQ_WHPX_Host_Status AQ_Host_WHPX_Status()
{
	AQ_WHPX_Host_Status st;
	st.host_arch = AQ_Get_Host_CPU_Architecture();
	st.host_is_aarch64 = ( st.host_arch == QLatin1String( "aarch64" ) );
	st.host_is_x86_64 =
		( st.host_arch == QLatin1String( "x86_64" ) || st.host_arch == QLatin1String( "i386" ) );
#ifndef Q_OS_WIN
	st.summary = QObject::tr( "WHPX is only available on Windows hosts." );
	st.advice = QObject::tr( "Use KVM on Linux or HVF on macOS." );
	return st;
#else
	static AQ_WHPX_Host_Status cached;
	static bool have_cache = false;
	if( have_cache )
		return cached;

	AQ_Read_Windows_Build_Numbers( &st.windows_build, &st.windows_ubr );

	HMODULE library = LoadLibraryW( L"WinHvPlatform.dll" );
	if( ! library )
	{
		st.summary = QObject::tr( "WinHvPlatform.dll was not found (Windows Hypervisor Platform)." );
		st.advice = QObject::tr(
			"Enable Optional Features → Windows Hypervisor Platform "
			"(and Virtual Machine Platform). Then reboot." );
		have_cache = true;
		cached = st;
		return cached;
	}
	st.dll_loaded = true;

	typedef HRESULT (WINAPI *GetCapabilityFn)( UINT32, void *, UINT32, UINT32 * );
	GetCapabilityFn get_capability = reinterpret_cast<GetCapabilityFn>(
		GetProcAddress( library, "WHvGetCapability" ) );
	if( ! get_capability )
	{
		FreeLibrary( library );
		st.summary = QObject::tr( "WHvGetCapability is missing from WinHvPlatform.dll." );
		st.advice = QObject::tr( "Update Windows, or reinstall Windows Hypervisor Platform." );
		have_cache = true;
		cached = st;
		return cached;
	}

	BOOL present = FALSE;
	UINT32 written = 0;
	const HRESULT present_hr = get_capability( 0, &present, sizeof( present ), &written );
	st.hypervisor_present = ( present_hr >= 0 && present );
	if( ! st.hypervisor_present )
	{
		FreeLibrary( library );
		st.summary = QObject::tr( "The Windows hypervisor is not present or not running." );
		st.advice = QObject::tr(
			"Enable Hyper-V / Virtual Machine Platform / Windows Hypervisor Platform "
			"in Optional Features, ensure virtualization is on in firmware, then reboot." );
		have_cache = true;
		cached = st;
		return cached;
	}

	if( st.host_is_aarch64 )
	{
		AQ_WHPX_Arm_Features features;
		const HRESULT features_hr = get_capability( 1, &features, sizeof( features ), &written );
		st.arm64_support = ( features_hr >= 0 && features.Arm64Support );
		FreeLibrary( library );
		if( ! st.arm64_support )
		{
			const bool build_hint =
				st.windows_build > 0 &&
				( st.windows_build < 26100u ||
				  ( st.windows_build == 26100u && st.windows_ubr < 3915u ) );
			st.summary = QObject::tr(
				"This ARM64 PC does not report WHPX Arm64Support "
				"(build %1.%2)." )
				.arg( st.windows_build ).arg( st.windows_ubr );
			st.advice = build_hint
				? QObject::tr(
					"Hardware acceleration for ARM64 guests needs Windows 11 24H2 "
					"build 26100.3915 or later with Arm64Support. "
					"Update Windows, then retry. Until then AQEMU uses TCG." )
				: QObject::tr(
					"Arm64Support is off even though the Windows build looks recent. "
					"Confirm Windows Hypervisor Platform is enabled and reboot. "
					"Until then AQEMU uses TCG." );
			have_cache = true;
			cached = st;
			return cached;
		}
		st.usable = true;
		st.summary = QObject::tr(
			"WHPX is ready on this ARM64 host (Arm64Support, build %1.%2)." )
			.arg( st.windows_build ).arg( st.windows_ubr );
		st.advice = QObject::tr(
			"Matching aarch64 guests can use WHPX. Cross-arch guests (x86) stay on TCG; "
			"Prism is not exposed to QEMU." );
	}
	else
	{
		FreeLibrary( library );
		st.usable = true;
		st.summary = QObject::tr(
			"WHPX is ready on this %1 host (build %2.%3)." )
			.arg( st.host_arch.isEmpty() ? QStringLiteral( "x86" ) : st.host_arch )
			.arg( st.windows_build ).arg( st.windows_ubr );
		st.advice = QObject::tr(
			"Matching x86_64 guests can use WHPX. ARM64 guests on this PC use TCG "
			"(no Arm64Support on x86 hosts)." );
	}

	have_cache = true;
	cached = st;
	return cached;
#endif
}

bool AQ_Host_WHPX_Usable()
{
	return AQ_Host_WHPX_Status().usable;
}

QString AQ_WHPX_Unavailable_Message( const QString &guest_qemu_name )
{
	const QString guest = AQ_Normalize_CPU_Architecture( guest_qemu_name );
	const AQ_WHPX_Host_Status st = AQ_Host_WHPX_Status();
#ifndef Q_OS_WIN
	Q_UNUSED( guest );
	return st.summary + QLatin1Char( '\n' ) + st.advice;
#else
	if( ! guest.isEmpty() && ! AQ_Guest_Matches_Host_Architecture( guest ) )
	{
		return QObject::tr(
			"WHPX cannot accelerate this %1 guest on a %2 PC. "
			"AQEMU will use software emulation (TCG).\n\n"
			"%3" )
			.arg( guest )
			.arg( st.host_arch )
			.arg( st.advice );
	}
	if( st.usable )
	{
		return QObject::tr(
			"WHPX is available on this PC, but this QEMU binary was built without it "
			"or cannot take WHPX for this guest. Falling back to TCG.\n\n%1" )
			.arg( st.summary );
	}
	return st.summary + QLatin1String( "\n\n" ) + st.advice + QLatin1String( "\n\n" ) +
		QObject::tr( "Falling back to software emulation (TCG)." );
#endif
}

static QStringList AQ_QEMU_List_Accels( const QString &qemu_binary )
{
	static QHash<QString, QStringList> cache;
	const QString key = QDir::toNativeSeparators( qemu_binary );
	if( key.isEmpty() || ! QFile::exists( key ) )
		return QStringList();
	if( cache.contains( key ) )
		return cache.value( key );

	QProcess probe;
	probe.setProcessChannelMode( QProcess::MergedChannels );
	probe.start( key, QStringList() << QStringLiteral( "-accel" ) << QStringLiteral( "help" ) );
	QStringList found;
	if( probe.waitForFinished( 5000 ) )
	{
		const QString out = QString::fromLocal8Bit( probe.readAll() );
		const QStringList lines = out.split( QRegularExpression( QStringLiteral( "[\\r\\n]+" ) ),
		                                     QString::SkipEmptyParts );
		for( int i = 0; i < lines.count(); ++i )
		{
			const QString token = lines.at( i ).trimmed().toLower();
			if( token == QLatin1String( "tcg" ) || token == QLatin1String( "whpx" ) ||
			    token == QLatin1String( "kvm" ) || token == QLatin1String( "xen" ) ||
			    token == QLatin1String( "hax" ) || token == QLatin1String( "hvf" ) )
				found << token;
		}
		if( found.isEmpty() )
		{
			if( out.contains( QRegularExpression( QStringLiteral( "\\btcg\\b" ), QRegularExpression::CaseInsensitiveOption ) ) )
				found << QStringLiteral( "tcg" );
			if( out.contains( QRegularExpression( QStringLiteral( "\\bwhpx\\b" ), QRegularExpression::CaseInsensitiveOption ) ) )
				found << QStringLiteral( "whpx" );
			if( out.contains( QRegularExpression( QStringLiteral( "\\bkvm\\b" ), QRegularExpression::CaseInsensitiveOption ) ) )
				found << QStringLiteral( "kvm" );
			if( out.contains( QRegularExpression( QStringLiteral( "\\bxen\\b" ), QRegularExpression::CaseInsensitiveOption ) ) )
				found << QStringLiteral( "xen" );
		}
	}
	else
		probe.kill();
	cache.insert( key, found );
	return found;
}

static bool AQ_Host_KVM_Usable()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_WIN)
	return access( "/dev/kvm", R_OK | W_OK ) == 0;
#else
	return false;
#endif
}

static bool AQ_Host_Xen_Present()
{
#ifdef Q_OS_LINUX
	return QFile::exists( QStringLiteral( "/dev/xen/evtchn" ) ) ||
	       QFile::exists( QStringLiteral( "/proc/xen/capabilities" ) );
#else
	return false;
#endif
}

bool AQ_QEMU_Has_WHPX( const QString &qemu_binary )
{
	return AQ_QEMU_List_Accels( qemu_binary ).contains( QStringLiteral( "whpx" ) );
}

AQ_Accel_Flags AQ_Accelerator_Availability( const QString &guest_qemu_name,
                                            const QString &qemu_binary,
                                            bool via_wsl )
{
	AQ_Accel_Flags flags;
	const QString raw = guest_qemu_name.trimmed().toLower();
	const bool apple_soc = raw.contains( QLatin1String( "applesoc" ) );
	const QString guest = AQ_Normalize_CPU_Architecture( guest_qemu_name );
	const bool family = AQ_Guest_Matches_Host_Architecture( guest );
	const bool tcg_only_binary =
		guest == QLatin1String( "i386" ) || guest == QLatin1String( "arm" );
	QStringList accels = AQ_QEMU_List_Accels( qemu_binary );
	bool probed = ! qemu_binary.trimmed().isEmpty() &&
	              QFile::exists( qemu_binary ) && ! accels.isEmpty();
	if( ! probed )
	{
		if( ! qemu_binary.trimmed().isEmpty() )
			QEMU_Probe_Catalog::Use_Binary_Path( qemu_binary );
		const QStringList catalog = QEMU_Probe_Catalog::Section_Tokens(
			guest_qemu_name, QStringLiteral( "accelerators" ) );
		if( ! catalog.isEmpty() )
		{
			accels = catalog;
			probed = true;
		}
	}

	flags.tcg = probed ? accels.contains( QStringLiteral( "tcg" ) ) : true;

	// via_wsl is the process that will start: Linux/WSL QEMU, or the Windows QEMU.
#ifdef Q_OS_WIN
	if( via_wsl )
	{
		flags.whpx = false;
		if( family && ! tcg_only_binary )
			flags.kvm = WSL_Has_KVM();
	}
	else if( family && ! tcg_only_binary && AQ_Host_WHPX_Usable() )
	{
		if( probed )
			flags.whpx = accels.contains( QStringLiteral( "whpx" ) );
	}
#else
	Q_UNUSED( via_wsl );
	if( family && ! tcg_only_binary )
		flags.kvm = AQ_Host_KVM_Usable();
#endif

	flags.xen = ! apple_soc && family && AQ_Host_Xen_Present();
	if( probed && ! accels.contains( QStringLiteral( "xen" ) ) )
		flags.xen = false;
	return flags;
}

QString AQ_Resolve_Accel_Id( const QString &stored_id,
                             const QString &guest_qemu_name,
                             const QString &qemu_binary,
                             bool via_wsl )
{
	const AQ_Accel_Flags flags =
		AQ_Accelerator_Availability( guest_qemu_name, qemu_binary, via_wsl );
	const QString id = stored_id.trimmed().toLower();
	if( id == QLatin1String( "tcg" ) || id.isEmpty() )
	{
		if( flags.tcg )
			return QStringLiteral( "tcg" );
	}
	else if( id == QLatin1String( "whpx" ) )
	{
		if( flags.whpx )
			return QStringLiteral( "whpx" );
	}
	else if( id == QLatin1String( "kvm" ) )
	{
		if( flags.kvm )
			return QStringLiteral( "kvm" );
	}
	else if( id == QLatin1String( "xen" ) )
	{
		if( flags.xen )
			return QStringLiteral( "xen" );
	}

	if( flags.whpx )
		return QStringLiteral( "whpx" );
	if( flags.kvm )
		return QStringLiteral( "kvm" );
	return QStringLiteral( "tcg" );
}

bool AQ_Native_Accel_Selectable( const QString &guest_qemu_name, const QString &qemu_binary, bool via_wsl )
{
	const AQ_Accel_Flags flags = AQ_Accelerator_Availability( guest_qemu_name, qemu_binary, via_wsl );
	return flags.whpx || flags.kvm;
}

bool AQ_Should_Prefer_Native_Accelerator( const QString &guest_target )
{
	const AQ_Accel_Flags flags = AQ_Accelerator_Availability( guest_target, QString(), false );
	return flags.whpx || flags.kvm;
}

QStringList AQ_QEMU_List_Display_Backends( const QString &qemu_binary )
{
	static QHash<QString, QStringList> cache;
	const QString key = QDir::toNativeSeparators( qemu_binary );
	if( key.isEmpty() || ! QFile::exists( key ) )
		return QStringList();
	if( cache.contains( key ) )
		return cache.value( key );

	QProcess p;
	p.setProcessChannelMode( QProcess::MergedChannels );
#ifdef Q_OS_WIN32
	// The ARM64 QEMU build needs clangarm64 on PATH. Without it the probe
	// dies before printing backends, and a saved spice-app display is launched.
	{
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		const QString binDir = QDir::toNativeSeparators( QFileInfo( key ).absolutePath() );
		const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
		const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
		const QString msysPaths = AQ_Msys_Bin_Path();
		env.insert( QStringLiteral( "PATH" ),
		            binDir + QLatin1Char( ';' ) + appDir + QLatin1Char( ';' ) +
		            msysPaths + QLatin1Char( ';' ) + curPath );
		p.setProcessEnvironment( env );
	}
#endif
	p.start( key, QStringList() << QStringLiteral( "-display" ) << QStringLiteral( "help" ) );
	if( ! p.waitForFinished( 5000 ) )
	{
		p.kill();
		p.waitForFinished( 1000 );
		cache.insert( key, QStringList() );
		return QStringList();
	}

	QStringList backends;
	const QString out = QString::fromLocal8Bit( p.readAll() );
	const QStringList lines = out.split( QRegularExpression( QStringLiteral( "[\\r\\n]+" ) ),
	                                     QString::SkipEmptyParts );
	bool in_list = false;
	for( int i = 0; i < lines.count(); ++i )
	{
		const QString line = lines.at( i ).trimmed();
		if( line.contains( QLatin1String( "Available display" ), Qt::CaseInsensitive ) )
		{
			in_list = true;
			continue;
		}
		if( ! in_list )
			continue;
		if( line.startsWith( QLatin1String( "Some display" ), Qt::CaseInsensitive ) ||
		    line.startsWith( QLatin1String( "For a short" ), Qt::CaseInsensitive ) )
			break;
		// Backend names are single tokens: none, gtk, sdl, …
		if( QRegularExpression( QStringLiteral( "^[A-Za-z0-9_-]+$" ) ).match( line ).hasMatch() )
			backends << line.toLower();
	}
	cache.insert( key, backends );
	return backends;
}

bool AQ_QEMU_Has_SPICE( const QString &qemu_binary )
{
	static QHash<QString, bool> cache;
	const QString key = QDir::toNativeSeparators( qemu_binary );
	if( key.isEmpty() || ! QFile::exists( key ) )
		return false;
	if( cache.contains( key ) )
		return cache.value( key );

	QProcess p;
	p.setProcessChannelMode( QProcess::MergedChannels );
#ifdef Q_OS_WIN32
	{
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		const QString binDir = QDir::toNativeSeparators( QFileInfo( key ).absolutePath() );
		const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
		const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
		const QString msysPaths = AQ_Msys_Bin_Path();
		env.insert( QStringLiteral( "PATH" ),
		            binDir + QLatin1Char( ';' ) + appDir + QLatin1Char( ';' ) +
		            msysPaths + QLatin1Char( ';' ) + curPath );
		p.setProcessEnvironment( env );
	}
#endif
	p.start( key, QStringList() << QStringLiteral( "-spice" ) << QStringLiteral( "help" ) );
	if( ! p.waitForFinished( 5000 ) )
	{
		p.kill();
		p.waitForFinished( 1000 );
		cache.insert( key, false );
		return false;
	}

	const QString out = QString::fromLocal8Bit( p.readAll() );
	const bool ok = out.contains( QLatin1String( "spice options" ), Qt::CaseInsensitive ) &&
	                ! out.contains( QLatin1String( "invalid option" ), Qt::CaseInsensitive );
	cache.insert( key, ok );
	return ok;
}

bool AQ_QEMU_Has_VNC( const QString &qemu_binary )
{
	static QHash<QString, bool> cache;
	const QString key = QDir::toNativeSeparators( qemu_binary );
	if( key.isEmpty() || ! QFile::exists( key ) )
		return false;
	if( cache.contains( key ) )
		return cache.value( key );

	QProcess p;
	p.setProcessChannelMode( QProcess::MergedChannels );
#ifdef Q_OS_WIN32
	{
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		const QString binDir = QDir::toNativeSeparators( QFileInfo( key ).absolutePath() );
		const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
		const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
		const QString msysPaths = AQ_Msys_Bin_Path();
		env.insert( QStringLiteral( "PATH" ),
		            binDir + QLatin1Char( ';' ) + appDir + QLatin1Char( ';' ) +
		            msysPaths + QLatin1Char( ';' ) + curPath );
		p.setProcessEnvironment( env );
	}
#endif
	p.start( key, QStringList() << QStringLiteral( "-vnc" ) << QStringLiteral( "help" ) );
	if( ! p.waitForFinished( 5000 ) )
	{
		p.kill();
		p.waitForFinished( 1000 );
		cache.insert( key, false );
		return false;
	}

	const QString out = QString::fromLocal8Bit( p.readAll() );
	const bool ok = out.contains( QLatin1String( "vnc options" ), Qt::CaseInsensitive ) &&
	                ! out.contains( QLatin1String( "invalid option" ), Qt::CaseInsensitive );
	cache.insert( key, ok );
	return ok;
}

bool AQ_QEMU_Accepts_TPMDev( const QString &qemu_binary )
{
	static QHash<QString, bool> cache;
	const QString key = QDir::toNativeSeparators( qemu_binary );
	if( key.isEmpty() || ! QFile::exists( key ) )
		return false;
	if( cache.contains( key ) )
		return cache.value( key );

	QProcess p;
	p.setProcessChannelMode( QProcess::MergedChannels );
#ifdef Q_OS_WIN32
	{
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		const QString binDir = QDir::toNativeSeparators( QFileInfo( key ).absolutePath() );
		const QString appDir = QDir::toNativeSeparators( QCoreApplication::applicationDirPath() );
		const QString curPath = env.value( QStringLiteral( "PATH" ), QString() );
		const QString msysPaths = AQ_Msys_Bin_Path();
		env.insert( QStringLiteral( "PATH" ),
		            binDir + QLatin1Char( ';' ) + appDir + QLatin1Char( ';' ) +
		            msysPaths + QLatin1Char( ';' ) + curPath );
		p.setProcessEnvironment( env );
	}
#endif
	// Help exits before any accelerator is opened.
	p.start( key, QStringList() << QStringLiteral( "-tpmdev" ) << QStringLiteral( "help" ) );
	if( ! p.waitForFinished( 5000 ) )
	{
		p.kill();
		p.waitForFinished( 1000 );
		cache.insert( key, false );
		return false;
	}

	const QString out = QString::fromLocal8Bit( p.readAll() );
	const bool ok = out.contains( QLatin1String( "emulator" ) ) &&
	                ! out.contains( QLatin1String( "invalid option" ) );
	cache.insert( key, ok );
	return ok;
}

QString AQ_QEMU_Pick_Native_Display( const QString &qemu_binary )
{
	const QStringList backends = AQ_QEMU_List_Display_Backends( qemu_binary );
	if( backends.contains( QLatin1String( "sdl" ) ) )
		return QStringLiteral( "sdl" );
	if( backends.contains( QLatin1String( "gtk" ) ) )
		return QStringLiteral( "gtk" );
	return QString();
}

static bool AQ_Looks_Like_QEMU_Data_Dir( const QString &dir )
{
	if( dir.isEmpty() || ! QDir( dir ).exists() )
		return false;
	const QString d = QDir::cleanPath( dir );
	// SeaBIOS (x86) or EDK2 (any arch) marks a usable firmware tree.
	return QFile::exists( d + QLatin1String( "/bios-256k.bin" ) ) ||
	       QFile::exists( d + QLatin1String( "/bios.bin" ) ) ||
	       QFile::exists( d + QLatin1String( "/edk2-x86_64-code.fd" ) ) ||
	       QFile::exists( d + QLatin1String( "/edk2-aarch64-code.fd" ) ) ||
	       QFile::exists( d + QLatin1String( "/edk2-arm-code.fd" ) );
}

static QStringList AQ_QEMU_Data_Probes( const QString &qemu_binary_path )
{
	QStringList probes;
	const QFileInfo bin( qemu_binary_path );
	if( bin.exists() )
	{
		const QString bin_dir = bin.absolutePath();
		probes << ( bin_dir + QLatin1String( "/share" ) )
		       << ( bin_dir + QLatin1String( "/share/qemu" ) )
		       << bin_dir
		       << ( bin_dir + QLatin1String( "/../share" ) )
		       << ( bin_dir + QLatin1String( "/../share/qemu" ) );
	}

	const QString bundled = AQ_Get_Bundled_QEMU_Dir();
	if( ! bundled.isEmpty() )
	{
		probes << ( bundled + QLatin1String( "share" ) )
		       << ( bundled + QLatin1String( "share/qemu" ) )
		       << bundled;
	}

	const QString app_dir = QCoreApplication::applicationDirPath();
	if( ! app_dir.isEmpty() )
	{
		probes << ( app_dir + QLatin1String( "/share" ) )
		       << ( app_dir + QLatin1String( "/share/qemu" ) );
	}
	return probes;
}

QStringList AQ_Get_QEMU_Data_Dirs( const QString &qemu_binary_path )
{
	const QStringList probes = AQ_QEMU_Data_Probes( qemu_binary_path );
	QString firmware;
	QString keymaps;
	for( int i = 0; i < probes.count(); ++i )
	{
		const QString cand = QDir::cleanPath( probes.at( i ) );
		if( AQ_Is_Store_Build() && AQ_Path_Is_Msys_Tree( cand ) )
			continue;
		if( firmware.isEmpty() && AQ_Looks_Like_QEMU_Data_Dir( cand ) )
			firmware = cand;
		if( keymaps.isEmpty() &&
		    QFile::exists( cand + QLatin1String( "/keymaps/en-us" ) ) )
			keymaps = cand;
	}

	QStringList dirs;
	if( ! firmware.isEmpty() )
		dirs << QDir::toNativeSeparators( firmware );
	if( ! keymaps.isEmpty() && QDir::cleanPath( keymaps ) != QDir::cleanPath( firmware ) )
		dirs << QDir::toNativeSeparators( keymaps );
	return dirs;
}

QString AQ_Get_QEMU_Data_Dir( const QString &qemu_binary_path )
{
	const QStringList dirs = AQ_Get_QEMU_Data_Dirs( qemu_binary_path );
	return dirs.isEmpty() ? QString() : dirs.first();
}

QString AQ_Find_QEMU_Binary_With_Native_Display( const QString &system_name,
                                                 const QString &preferred_path )
{
	QString exe = system_name.trimmed();
	if( exe.isEmpty() )
		exe = QStringLiteral( "qemu-system-i386" );
	if( ! exe.endsWith( QLatin1String( ".exe" ), Qt::CaseInsensitive ) )
	{
#ifdef Q_OS_WIN32
		exe += QLatin1String( ".exe" );
#endif
	}

	QStringList candidates;
	const QString mode = AQ_Get_QEMU_Source_Mode();
	const QString bundled_dir = AQ_Get_Bundled_QEMU_Dir();

	if( mode == QLatin1String( "custom" ) )
	{
		if( ! preferred_path.trimmed().isEmpty() )
			candidates << QDir::toNativeSeparators( preferred_path );
	}
	else if( mode == QLatin1String( "system" ) )
	{
		const QString sys_dir = AQ_Get_System_QEMU_Dir();
		if( ! sys_dir.isEmpty() )
			candidates << QDir::toNativeSeparators( sys_dir + exe );
		if( ! preferred_path.trimmed().isEmpty() )
			candidates << QDir::toNativeSeparators( preferred_path );
	}
	else
	{
		if( ! bundled_dir.isEmpty() )
			candidates << QDir::toNativeSeparators( bundled_dir + exe );
		if( ! preferred_path.trimmed().isEmpty() )
			candidates << QDir::toNativeSeparators( preferred_path );
	}

	if( mode != QLatin1String( "system" ) )
	{
		const QString app_dir = QCoreApplication::applicationDirPath();
		if( ! app_dir.isEmpty() )
			candidates << QDir::toNativeSeparators( app_dir + QLatin1Char( '/' ) + exe );
	}

#ifdef Q_OS_WIN32
	if( ! AQ_Is_Store_Build() )
	{
		const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
		for( int i = 0; i < qemu_dirs.size(); ++i )
			candidates << QDir::toNativeSeparators( qemu_dirs.at( i ) + QLatin1Char( '/' ) + exe );
	}
#endif

	for( int i = 0; i < candidates.count(); ++i )
	{
		const QString c = candidates.at( i );
		if( QFile::exists( c ) && AQ_Store_May_Use_QEMU_Path( c ) &&
		    ! AQ_QEMU_Pick_Native_Display( c ).isEmpty() )
			return c;
	}
	return preferred_path;
}

static QStringList UEFI_Install_Roots( const QString &qemu_binary_path )
{
	QStringList roots;
	const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
	roots << app
	      << QDir( app ).absoluteFilePath( QStringLiteral( "share/qemu" ) )
	      << QDir( app ).absoluteFilePath( QStringLiteral( "../share/qemu" ) );
	if( ! qemu_binary_path.trimmed().isEmpty() )
	{
		const QString bin = QFileInfo( qemu_binary_path ).absolutePath();
		roots << bin
		      << QDir( bin ).absoluteFilePath( QStringLiteral( "share/qemu" ) )
		      << QDir( bin ).absoluteFilePath( QStringLiteral( "../share/qemu" ) );
	}
	roots.removeDuplicates();
	return roots;
}

static void Append_Bundled_UEFI_CODE( QStringList &candidates, const QString &qemu_binary_path, bool x86 )
{
	const QStringList roots = UEFI_Install_Roots( qemu_binary_path );
	for( int i = 0; i < roots.size(); ++i )
	{
		const QString root = roots.at( i );
		if( x86 )
		{
			candidates << root + QStringLiteral( "/edk2-x86_64-code.fd" )
			           << root + QStringLiteral( "/OVMF_CODE_4M.fd" )
			           << root + QStringLiteral( "/OVMF_CODE.fd" )
			           << root + QStringLiteral( "/edk2-i386-code.fd" );
		}
		else
		{
			candidates << root + QStringLiteral( "/edk2-aarch64-code.fd" )
			           << root + QStringLiteral( "/QEMU_EFI.fd" )
			           << root + QStringLiteral( "/AAVMF_CODE.fd" );
		}
	}
}

static void Append_Bundled_UEFI_VARS( QStringList &candidates, const QString &qemu_binary_path, bool x86 )
{
	const QStringList roots = UEFI_Install_Roots( qemu_binary_path );
	for( int i = 0; i < roots.size(); ++i )
	{
		const QString root = roots.at( i );
		if( x86 )
		{
			candidates << root + QStringLiteral( "/edk2-i386-vars.fd" )
			           << root + QStringLiteral( "/OVMF_VARS_4M.fd" )
			           << root + QStringLiteral( "/OVMF_VARS.fd" );
		}
		else
		{
			candidates << root + QStringLiteral( "/edk2-arm-vars.fd" )
			           << root + QStringLiteral( "/AAVMF_VARS.fd" )
			           << root + QStringLiteral( "/QEMU_VARS.fd" );
		}
	}
}

static QString First_Existing_Path( const QStringList &candidates )
{
	for( int i = 0; i < candidates.count(); ++i )
	{
		if( QFile::exists( candidates[i] ) )
			return QDir::toNativeSeparators( candidates[i] );
	}
	return QString();
}

static bool UEFI_Arch_Is_X86( const QString &arch )
{
	const QString a = arch.trimmed().toLower();
	return a.contains( QLatin1String( "x86" ) ) || a.contains( QLatin1String( "amd64" ) ) ||
	       a == QLatin1String( "i386" ) || a == QLatin1String( "pc" );
}

QString Find_UEFI_Firmware_CODE( const QString &qemu_binary_path, const QString &arch )
{
	QStringList candidates;
	const bool x86 = UEFI_Arch_Is_X86( arch );
	// Bundled AQEMU firmware first, then distro / QEMU share paths (#107).
	Append_Bundled_UEFI_CODE( candidates, qemu_binary_path, x86 );

	#ifdef Q_OS_WIN32
	QString binDir;
	if( ! qemu_binary_path.isEmpty() )
		binDir = QFileInfo( qemu_binary_path ).absolutePath();

	if( ! binDir.isEmpty() )
	{
		if( x86 )
		{
			candidates << binDir + "/OVMF_CODE.fd"
			           << binDir + "/OVMF_CODE_4M.fd"
			           << binDir + "/edk2-x86_64-code.fd"
			           << binDir + "/share/OVMF_CODE.fd"
			           << binDir + "/share/OVMF_CODE_4M.fd"
			           << binDir + "/share/edk2-x86_64-code.fd"
			           << binDir + "/../share/qemu/OVMF_CODE.fd"
			           << binDir + "/../share/qemu/OVMF_CODE_4M.fd"
			           << binDir + "/../share/qemu/edk2-x86_64-code.fd"
			           << binDir + "/../share/edk2-x86_64-code.fd";
		}
		else
		{
			candidates << binDir + "/edk2-aarch64-code.fd"
			           << binDir + "/share/edk2-aarch64-code.fd"
			           << binDir + "/../share/qemu/edk2-aarch64-code.fd"
			           << binDir + "/../share/edk2-aarch64-code.fd"
			           << binDir + "/QEMU_EFI.fd"
			           << binDir + "/AAVMF_CODE.fd";
		}
	}
	const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
	if( x86 )
	{
		const QStringList names = QStringList()
			<< QStringLiteral( "share/OVMF_CODE.fd" )
			<< QStringLiteral( "share/OVMF_CODE_4M.fd" )
			<< QStringLiteral( "share/edk2-x86_64-code.fd" )
			<< QStringLiteral( "OVMF_CODE.fd" );
		for( int i = 0; i < qemu_dirs.size(); ++i )
		{
			for( int n = 0; n < names.size(); ++n )
				candidates << qemu_dirs.at( i ) + QLatin1Char( '/' ) + names.at( n );
		}
		AQ_Append_Msys_Qemu_Share( candidates, QStringList()
			<< QStringLiteral( "OVMF_CODE.fd" )
			<< QStringLiteral( "OVMF_CODE_4M.fd" )
			<< QStringLiteral( "edk2-x86_64-code.fd" ) );
	}
	else
	{
		const QStringList names = QStringList()
			<< QStringLiteral( "share/edk2-aarch64-code.fd" )
			<< QStringLiteral( "edk2-aarch64-code.fd" );
		for( int i = 0; i < qemu_dirs.size(); ++i )
		{
			for( int n = 0; n < names.size(); ++n )
				candidates << qemu_dirs.at( i ) + QLatin1Char( '/' ) + names.at( n );
		}
		AQ_Append_Msys_Qemu_Share( candidates, QStringList()
			<< QStringLiteral( "edk2-aarch64-code.fd" ) );
	}
	#else
	if( x86 )
	{
		candidates << "/usr/share/OVMF/OVMF_CODE.fd"
		           << "/usr/share/OVMF/OVMF_CODE_4M.fd"
		           << "/usr/share/OVMF/OVMF_CODE.secboot.fd"
		           << "/usr/share/qemu/OVMF_CODE.fd"
		           << "/usr/share/qemu/edk2-x86_64-code.fd"
		           << "/usr/share/edk2/x64/OVMF_CODE.fd"
		           << "/usr/share/edk2-ovmf/x64/OVMF_CODE.fd";
	}
	else
	{
		candidates << "/usr/share/AAVMF/AAVMF_CODE.no-secboot.fd"
		           << "/usr/share/AAVMF/AAVMF_CODE.fd"
		           << "/usr/share/qemu-efi-aarch64/QEMU_EFI.fd"
		           << "/usr/share/qemu/edk2-aarch64-code.fd"
		           << "/usr/share/edk2/aarch64/QEMU_EFI.fd"
		           << "/usr/share/OVMF/AAVMF_CODE.fd";
	}
	#endif

	return First_Existing_Path( candidates );
}

QString Find_UEFI_Firmware_VARS_Template( const QString &qemu_binary_path, const QString &arch )
{
	QStringList candidates;
	const bool x86 = UEFI_Arch_Is_X86( arch );
	Append_Bundled_UEFI_VARS( candidates, qemu_binary_path, x86 );

	#ifdef Q_OS_WIN32
	QString binDir;
	if( ! qemu_binary_path.isEmpty() )
		binDir = QFileInfo( qemu_binary_path ).absolutePath();

	if( ! binDir.isEmpty() )
	{
		if( x86 )
		{
			candidates << binDir + "/OVMF_VARS.fd"
			           << binDir + "/OVMF_VARS_4M.fd"
			           << binDir + "/edk2-i386-vars.fd"
			           << binDir + "/share/OVMF_VARS.fd"
			           << binDir + "/share/OVMF_VARS_4M.fd"
			           << binDir + "/share/edk2-i386-vars.fd"
			           << binDir + "/../share/qemu/OVMF_VARS.fd"
			           << binDir + "/../share/qemu/OVMF_VARS_4M.fd"
			           << binDir + "/../share/qemu/edk2-i386-vars.fd";
		}
		else
		{
			candidates << binDir + "/edk2-arm-vars.fd"
			           << binDir + "/share/edk2-arm-vars.fd"
			           << binDir + "/../share/qemu/edk2-arm-vars.fd"
			           << binDir + "/../share/edk2-arm-vars.fd"
			           << binDir + "/QEMU_VARS.fd"
			           << binDir + "/AAVMF_VARS.fd";
		}
	}
	const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
	if( x86 )
	{
		const QStringList names = QStringList()
			<< QStringLiteral( "share/OVMF_VARS.fd" )
			<< QStringLiteral( "share/OVMF_VARS_4M.fd" )
			<< QStringLiteral( "share/edk2-i386-vars.fd" )
			<< QStringLiteral( "OVMF_VARS.fd" );
		for( int i = 0; i < qemu_dirs.size(); ++i )
		{
			for( int n = 0; n < names.size(); ++n )
				candidates << qemu_dirs.at( i ) + QLatin1Char( '/' ) + names.at( n );
		}
		AQ_Append_Msys_Qemu_Share( candidates, QStringList()
			<< QStringLiteral( "OVMF_VARS.fd" )
			<< QStringLiteral( "OVMF_VARS_4M.fd" )
			<< QStringLiteral( "edk2-i386-vars.fd" ) );
	}
	else
	{
		const QStringList names = QStringList()
			<< QStringLiteral( "share/edk2-arm-vars.fd" )
			<< QStringLiteral( "edk2-arm-vars.fd" );
		for( int i = 0; i < qemu_dirs.size(); ++i )
		{
			for( int n = 0; n < names.size(); ++n )
				candidates << qemu_dirs.at( i ) + QLatin1Char( '/' ) + names.at( n );
		}
		AQ_Append_Msys_Qemu_Share( candidates, QStringList()
			<< QStringLiteral( "edk2-arm-vars.fd" ) );
	}
	#else
	if( x86 )
	{
		candidates << "/usr/share/OVMF/OVMF_VARS.fd"
		           << "/usr/share/OVMF/OVMF_VARS_4M.fd"
		           << "/usr/share/qemu/OVMF_VARS.fd"
		           << "/usr/share/qemu/edk2-i386-vars.fd"
		           << "/usr/share/edk2/x64/OVMF_VARS.fd"
		           << "/usr/share/edk2-ovmf/x64/OVMF_VARS.fd";
	}
	else
	{
		candidates << "/usr/share/AAVMF/AAVMF_VARS.fd"
		           << "/usr/share/qemu-efi-aarch64/QEMU_VARS.fd"
		           << "/usr/share/qemu/edk2-arm-vars.fd"
		           << "/usr/share/edk2/aarch64/QEMU_VARS.fd"
		           << "/usr/share/OVMF/AAVMF_VARS.fd";
	}
	#endif

	return First_Existing_Path( candidates );
}

static QStringList UEFI_Search_Dirs( const QString &qemu_binary_path )
{
	QStringList dirs;
	dirs << ( QCoreApplication::applicationDirPath() + QStringLiteral( "/share" ) );
	if( ! qemu_binary_path.isEmpty() )
	{
		const QString bin = QFileInfo( qemu_binary_path ).absolutePath();
		dirs << bin
		     << ( bin + QStringLiteral( "/share" ) )
		     << QDir( bin ).absoluteFilePath( QStringLiteral( "../share" ) )
		     << QDir( bin ).absoluteFilePath( QStringLiteral( "../share/qemu" ) );
	}
#ifdef Q_OS_WIN32
	const QStringList qemu_dirs = AQ_Windows_Qemu_Dirs();
	for( int i = 0; i < qemu_dirs.size(); ++i )
		dirs << ( qemu_dirs.at( i ) + QStringLiteral( "/share" ) );
#else
	dirs << QStringLiteral( "/usr/share/AAVMF" )
	     << QStringLiteral( "/usr/share/OVMF" )
	     << QStringLiteral( "/usr/share/qemu" )
	     << QStringLiteral( "/usr/share/edk2/aarch64" )
	     << QStringLiteral( "/usr/share/edk2/x64" );
#endif
	return dirs;
}

static QString First_Named_Firmware( const QStringList &dirs, const QStringList &names )
{
	for( int d = 0; d < dirs.size(); ++d )
	{
		for( int n = 0; n < names.size(); ++n )
		{
			const QString path = QDir( dirs.at( d ) ).filePath( names.at( n ) );
			const QFileInfo info( path );
			if( info.isFile() && info.size() > 0 )
				return info.absoluteFilePath();
		}
	}
	return QString();
}

QString Find_UEFI_Secure_CODE( const QString &qemu_binary_path, const QString &arch )
{
	const bool x86 = UEFI_Arch_Is_X86( arch );
	const QStringList names = x86
		? ( QStringList()
			<< QStringLiteral( "edk2-x86_64-secure-code.fd" )
			<< QStringLiteral( "OVMF_CODE.secboot.fd" )
			<< QStringLiteral( "OVMF_CODE_4M.secboot.fd" )
			<< QStringLiteral( "OVMF_CODE.ms.fd" ) )
		: ( QStringList()
			<< QStringLiteral( "AAVMF_CODE.ms.fd" )
			<< QStringLiteral( "AAVMF_CODE.secboot.fd" )
			<< QStringLiteral( "edk2-aarch64-secure-code.fd" ) );
	return First_Named_Firmware( UEFI_Search_Dirs( qemu_binary_path ), names );
}

QString Find_UEFI_Secure_VARS_Template( const QString &qemu_binary_path, const QString &arch )
{
	const bool x86 = UEFI_Arch_Is_X86( arch );
	// These names are the templates that already hold Microsoft production keys.
	// edk2-arm-vars.fd and edk2-i386-vars.fd are empty stores and are not listed.
	const QStringList names = x86
		? ( QStringList()
			<< QStringLiteral( "OVMF_VARS_4M.ms.fd" )
			<< QStringLiteral( "OVMF_VARS.ms.fd" )
			<< QStringLiteral( "OVMF_VARS.secboot.fd" ) )
		: ( QStringList()
			<< QStringLiteral( "AAVMF_VARS.ms.fd" )
			<< QStringLiteral( "edk2-arm-vars.ms.fd" ) );
	return First_Named_Firmware( UEFI_Search_Dirs( qemu_binary_path ), names );
}

bool Prepare_UEFI_VARS_File( const QString &dest_path, const QString &qemu_binary_path,
                             const QString &arch )
{
	if( dest_path.isEmpty() )
		return false;

	if( QFile::exists( dest_path ) )
		return true;

	QString tmpl = Find_UEFI_Firmware_VARS_Template( qemu_binary_path, arch );
	if( tmpl.isEmpty() )
	{
		AQError( "Prepare_UEFI_VARS_File", "UEFI VARS template not found" );
		return false;
	}
	
	QDir().mkpath( QFileInfo( dest_path ).absolutePath() );
	if( QFile::exists( dest_path ) )
		QFile::remove( dest_path );
	
	if( ! QFile::copy( tmpl, dest_path ) )
	{
		AQError( "Prepare_UEFI_VARS_File", "Failed to copy VARS template to " + dest_path );
		return false;
	}
	
	// Ensure VARS is writable
	QFile::setPermissions( dest_path,
		QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser |
		QFile::ReadGroup | QFile::ReadOther );
	
	return true;
}

static bool AQ_UEFI_Name_Looks_Secure( const QString &name )
{
	return name.contains( QLatin1String( "secboot" ), Qt::CaseInsensitive )
		|| name.contains( QLatin1String( ".ms." ), Qt::CaseInsensitive )
		|| name.contains( QLatin1String( "secure" ), Qt::CaseInsensitive );
}

QString AQ_UEFI_VARS_Template_For_Code( const QString &code_path, const QString &qemu_binary_path,
                                        const QString &arch )
{
	const QFileInfo code( code_path );
	if( ! code.exists() || code.size() <= 0 )
		return QString();
	const bool secboot = AQ_UEFI_Name_Looks_Secure( code_path );
	QStringList names;
	if( secboot )
	{
		const QString secure = Find_UEFI_Secure_VARS_Template( qemu_binary_path, arch );
		if( ! secure.isEmpty() )
			names << secure;
	}
	const QString tmpl = Find_UEFI_Firmware_VARS_Template( qemu_binary_path, arch );
	if( ! tmpl.isEmpty() )
		names << tmpl;
	const QDir dir = code.absoluteDir();
	const QFileInfoList files = dir.entryInfoList( QStringList() << QStringLiteral( "*.fd" ), QDir::Files );
	for( int i = 0; i < files.count(); ++i )
	{
		const QString name = files.at( i ).fileName();
		if( name.contains( QLatin1String( "VARS" ), Qt::CaseInsensitive )
		    || name.contains( QLatin1String( "vars" ), Qt::CaseInsensitive ) )
			names << files.at( i ).absoluteFilePath();
	}
	QString fallback;
	for( int i = 0; i < names.count(); ++i )
	{
		const QFileInfo info( names.at( i ) );
		if( ! info.exists() || info.size() <= 0 )
			continue;
		if( code.size() != info.size() )
			continue;
		const bool vars_sec = AQ_UEFI_Name_Looks_Secure( info.fileName() );
		if( secboot == vars_sec )
			return info.absoluteFilePath();
		if( fallback.isEmpty() )
			fallback = info.absoluteFilePath();
	}
	return fallback;
}

bool AQ_UEFI_Pair_Ready( const QString &code_path, const QString &vars_path, QString *error )
{
	const QFileInfo code( code_path );
	const QFileInfo vars( vars_path );
	if( ! code.exists() || code.size() <= 0 )
	{
		if( error )
			*error = QObject::tr( "UEFI CODE firmware was not found. AQEMU does not ship firmware. Choose a CODE image that matches this guest." );
		return false;
	}
	if( ! vars.exists() || vars.size() <= 0 )
	{
		if( error )
			*error = QObject::tr( "UEFI VARS was not created. A VARS template for this firmware was not found." );
		return false;
	}
	if( code.size() != vars.size() )
	{
		if( error )
		{
			*error = QObject::tr(
				"UEFI CODE (%1 bytes) and VARS (%2 bytes) sizes do not match. "
				"Use a matching AAVMF/OVMF pair (for example both 2 MiB or both 64 MiB pflash images)." )
				.arg( code.size() ).arg( vars.size() );
		}
		return false;
	}
	// Private per-VM VARS files keep a plain name (Machine_VARS.fd) even when
	// copied from an enrolled-keys template, so do not require "ms/secboot" in the VARS name.
	return true;
}

static bool AQ_UEFI_Guid_Is_Global( const uchar *guid )
{
	// EFI_GLOBAL_VARIABLE {8BE4DF61-93CA-11D2-AA0D-00E098032B8C} little-endian
	static const uchar kGlobal[16] = {
		0x61, 0xDF, 0xE4, 0x8B, 0xCA, 0x93, 0xD2, 0x11,
		0xAA, 0x0D, 0x00, 0xE0, 0x98, 0x03, 0x2B, 0x8C
	};
	return memcmp( guid, kGlobal, 16 ) == 0;
}

static bool AQ_UEFI_Name_Is_OsIndications( const uchar *name, quint32 name_size )
{
	static const char16_t kName[] = u"OsIndications";
	const quint32 expect = (quint32)( sizeof( kName ) ); // includes trailing NUL
	if( name_size != expect )
		return false;
	return memcmp( name, kName, expect ) == 0;
}

static bool AQ_UEFI_Patch_OsIndications_In_Store( QByteArray &buf )
{
	static const quint16 kVarData = 0x55AA;
	static const uchar kAdded = 0x3f;
	static const uchar kInDeleted = 0xfe;
	bool patched = false;

	auto try_at = [&]( int hdr_size, int name_off, int data_size_off, int guid_off ) -> void {
		for( int i = 0; i + hdr_size < buf.size(); ++i )
		{
			const uchar *p = reinterpret_cast<const uchar *>( buf.constData() + i );
			if( p[0] != 0xAA || p[1] != 0x55 )
				continue;
			const uchar state = p[2];
			if( state != kAdded && state != kInDeleted )
				continue;
			if( i + hdr_size > buf.size() )
				continue;
			quint32 name_size = 0;
			quint32 data_size = 0;
			memcpy( &name_size, p + name_off, 4 );
			memcpy( &data_size, p + data_size_off, 4 );
			if( name_size < 2 || name_size > 512 || data_size > 4096 )
				continue;
			if( i + hdr_size + (int)name_size + (int)data_size > buf.size() )
				continue;
			if( ! AQ_UEFI_Guid_Is_Global( p + guid_off ) )
				continue;
			if( ! AQ_UEFI_Name_Is_OsIndications( p + hdr_size, name_size ) )
				continue;
			if( data_size < 8 )
				continue;
			// Name then Data are contiguous; only the next header is 4-byte aligned.
			const int data_pos = i + hdr_size + (int)name_size;
			if( data_pos + 8 > buf.size() )
				continue;
			uchar *d = reinterpret_cast<uchar *>( buf.data() + data_pos );
			d[0] |= 0x01; // EFI_OS_INDICATIONS_BOOT_TO_FW_UI
			if( state == kInDeleted )
				buf[ i + 2 ] = (char)kAdded;
			patched = true;
			return;
		}
	};

	// VARIABLE_HEADER (32): NameSize@8 DataSize@12 Guid@16
	try_at( 32, 8, 12, 16 );
	if( patched )
		return true;
	// AUTHENTICATED_VARIABLE_HEADER (60): NameSize@36 DataSize@40 Guid@44
	try_at( 60, 36, 40, 44 );
	return patched;
}

static bool AQ_UEFI_Try_Virt_Fw_Vars( const QString &vars_path, QString *error )
{
	const QString tool = QStandardPaths::findExecutable( QStringLiteral( "virt-fw-vars" ) );
	if( tool.isEmpty() )
	{
		if( error )
			*error = QObject::tr( "OsIndications was not found in the VARS image and virt-fw-vars is not installed." );
		return false;
	}
	QProcess proc;
	proc.setProgram( tool );
	proc.setArguments( QStringList()
		<< QStringLiteral( "--input" ) << vars_path
		<< QStringLiteral( "--output" ) << vars_path
		<< QStringLiteral( "--set-boot-to-fw-ui" ) );
	proc.start();
	if( ! proc.waitForFinished( 15000 ) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0 )
	{
		if( error )
			*error = QObject::tr( "virt-fw-vars failed to set boot-to-firmware-UI:\n%1" )
				.arg( QString::fromLocal8Bit( proc.readAllStandardError() ) );
		return false;
	}
	return true;
}

bool AQ_UEFI_Request_Boot_To_FW_UI( const QString &vars_path, QString *error )
{
	if( vars_path.trimmed().isEmpty() || ! QFile::exists( vars_path ) )
	{
		if( error )
			*error = QObject::tr( "UEFI VARS file is missing." );
		return false;
	}
	QFile f( vars_path );
	if( ! f.open( QIODevice::ReadWrite ) )
	{
		if( error )
			*error = QObject::tr( "Cannot open UEFI VARS for writing:\n%1" ).arg( vars_path );
		return false;
	}
	QByteArray buf = f.readAll();
	if( buf.isEmpty() )
	{
		if( error )
			*error = QObject::tr( "UEFI VARS file is empty." );
		return false;
	}
	if( AQ_UEFI_Patch_OsIndications_In_Store( buf ) )
	{
		if( ! f.seek( 0 ) || f.write( buf ) != buf.size() || ! f.flush() )
		{
			if( error )
				*error = QObject::tr( "Failed to write OsIndications into VARS." );
			return false;
		}
		return true;
	}
	f.close();
	return AQ_UEFI_Try_Virt_Fw_Vars( vars_path, error );
}

QString Win11_OOBE_Bypass_Guest_Commands()
{
	return QStringLiteral(
		"rem === Win11 ARM OOBE: skip Microsoft account / \"An error occurred\" ===\r\n"
		"rem Open guest CMD with Shift+F10 (or AQEMU toolbar Send Shift+F10), then try in order:\r\n"
		"\r\n"
		"rem 1) Local-account OOBE URI (works on many 24H2+ builds):\r\n"
		"start ms-cxh:localonly\r\n"
		"\r\n"
		"rem 2) Classic BypassNRO + reboot (if step 1 does nothing):\r\n"
		"reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\OOBE\" /v BypassNRO /t REG_DWORD /d 1 /f\r\n"
		"shutdown /r /t 0\r\n"
		"\r\n"
		"rem 3) Optional: kill networking so OOBE offers offline path:\r\n"
		"ipconfig /release\r\n"
	);
}

QString Win11_UCPD_Guest_Commands()
{
	return QStringLiteral(
		"rem === Remove UCPD.sys (BVM fix for post-OOBE reboot / BSOD) ===\r\n"
		"rem Run in guest CMD (Shift+F10). Then reboot.\r\n"
		"\r\n"
		"takeown /f C:\\Windows\\System32\\drivers\\UCPD.sys\r\n"
		"icacls C:\\Windows\\System32\\drivers\\UCPD.sys /grant *S-1-5-32-544:F\r\n"
		"del /f /q C:\\Windows\\System32\\drivers\\UCPD.sys\r\n"
		"reg add \"HKLM\\SYSTEM\\CurrentControlSet\\Services\\UCPD\" /v Start /t REG_DWORD /d 4 /f\r\n"
		"shutdown /r /t 0\r\n"
	);
}

static QString Find_QEMU_NBD_Path()
{
	const QString img = Get_QEMU_IMG_Path();
	QFileInfo fi( img );
	QStringList candidates;
#ifdef Q_OS_WIN32
	const QString exe = QStringLiteral( ".exe" );
#else
	const QString exe;
#endif
	if( fi.exists() )
		candidates << fi.absolutePath() + QDir::separator() + "qemu-nbd" + exe;
	candidates
		<< QCoreApplication::applicationDirPath() + QDir::separator() + "qemu-nbd" + exe
		<< QStringLiteral( "/usr/bin/qemu-nbd" )
		<< QStringLiteral( "/usr/local/bin/qemu-nbd" )
		<< QStringLiteral( "qemu-nbd" ) + exe;

	for( const QString &c : candidates )
	{
		if( QFile::exists( c ) && QFileInfo( c ).isFile() && AQ_Store_May_Use_QEMU_Path( c ) )
			return QDir::toNativeSeparators( c );
	}
	return QString();
}

bool Remove_UCPD_From_Disk_Image( const QString &disk_path, QString *result_message )
{
	auto set_msg = [ result_message ]( const QString &m ) {
		if( result_message )
			*result_message = m;
	};

	if( disk_path.trimmed().isEmpty() || ! QFile::exists( disk_path ) )
	{
		set_msg( QObject::tr( "Disk image not found." ) );
		return false;
	}

#ifdef Q_OS_WIN32
	set_msg( QObject::tr(
		"Automatic UCPD.sys removal from the disk image needs Linux tools "
		"(qemu-nbd + NTFS mount), which are not available on this Windows host.\n\n"
		"Shut the VM down is optional — while OOBE is on screen, press Shift+F10 "
		"(or use Send Shift+F10) and paste the UCPD guest commands from the helper dialog." ) );
	return false;
#else
	const QString nbd_bin = Find_QEMU_NBD_Path();
	if( nbd_bin.isEmpty() )
	{
		set_msg( QObject::tr( "qemu-nbd not found next to qemu-img. Install qemu-utils." ) );
		return false;
	}

	// Prefer pkexec when not root so the helper can still work from the GUI.
	const bool need_elev = ( ::geteuid() != 0 );
	auto run_root = [ need_elev ]( const QString &prog, const QStringList &args,
								   QString *out, int timeout_ms = 60000 ) -> int {
		QProcess p;
		if( need_elev )
		{
			QStringList a;
			a << prog << args;
			p.start( QStringLiteral( "pkexec" ), a );
		}
		else
			p.start( prog, args );
		if( ! p.waitForFinished( timeout_ms ) )
		{
			p.kill();
			if( out ) *out = QObject::tr( "Command timed out: %1" ).arg( prog );
			return -1;
		}
		if( out )
			*out = QString::fromLocal8Bit( p.readAllStandardOutput() + p.readAllStandardError() ).trimmed();
		return p.exitCode();
	};

	QString err;
	run_root( QStringLiteral( "modprobe" ), QStringList() << QStringLiteral( "nbd" )
			  << QStringLiteral( "max_part=16" ), &err );

	QString nbd_dev;
	for( int i = 0; i < 16; ++i )
	{
		const QString candidate = QStringLiteral( "/dev/nbd%1" ).arg( i );
		if( ! QFile::exists( candidate ) )
			continue;
		QProcess lsblk;
		lsblk.start( QStringLiteral( "lsblk" ),
					 QStringList() << QStringLiteral( "-no" ) << QStringLiteral( "MOUNTPOINTS" ) << candidate );
		lsblk.waitForFinished( 5000 );
		const QString mounts = QString::fromLocal8Bit( lsblk.readAllStandardOutput() ).trimmed();
		if( mounts.isEmpty() )
		{
			nbd_dev = candidate;
			break;
		}
	}
	if( nbd_dev.isEmpty() )
	{
		set_msg( QObject::tr( "No free /dev/nbd* device found." ) );
		return false;
	}

	QString connect_out;
	const int connect_rc = run_root( nbd_bin,
		QStringList() << QStringLiteral( "--connect=" ) + nbd_dev << disk_path,
		&connect_out, 30000 );
	if( connect_rc != 0 )
	{
		set_msg( QObject::tr( "qemu-nbd connect failed:\n%1" ).arg( connect_out ) );
		return false;
	}

	auto disconnect_nbd = [ & ]() {
		QString dummy;
		run_root( nbd_bin, QStringList() << QStringLiteral( "--disconnect" ) << nbd_dev, &dummy, 15000 );
	};

	// Wait for partitions (Windows typically uses partition 3 or 4 for C:)
	QStringList part_candidates;
	for( int wait = 0; wait < 10; ++wait )
	{
		part_candidates.clear();
		for( int p = 1; p <= 8; ++p )
		{
			const QString part = nbd_dev + QStringLiteral( "p%1" ).arg( p );
			if( QFile::exists( part ) )
				part_candidates << part;
		}
		if( ! part_candidates.isEmpty() )
			break;
		QProcess::execute( QStringLiteral( "sleep" ), QStringList() << QStringLiteral( "1" ) );
	}
	if( part_candidates.isEmpty() )
	{
		disconnect_nbd();
		set_msg( QObject::tr( "No partitions appeared on %1 after connecting the disk." ).arg( nbd_dev ) );
		return false;
	}

	const QString mountpoint = QStringLiteral( "/tmp/aqemu-ucpd-%1" ).arg( QCoreApplication::applicationPid() );
	run_root( QStringLiteral( "mkdir" ), QStringList() << QStringLiteral( "-p" ) << mountpoint, &err );

	QString windows_root;
	QString mounted_part;
	for( const QString &part : part_candidates )
	{
		run_root( QStringLiteral( "umount" ), QStringList() << mountpoint, &err, 10000 );
		QString mout;
		int mrc = run_root( QStringLiteral( "mount" ),
			QStringList() << QStringLiteral( "-t" ) << QStringLiteral( "ntfs3" )
						  << QStringLiteral( "-o" ) << QStringLiteral( "rw,remove_hiberfile" )
						  << part << mountpoint,
			&mout, 20000 );
		if( mrc != 0 )
		{
			mrc = run_root( QStringLiteral( "mount" ),
				QStringList() << QStringLiteral( "-t" ) << QStringLiteral( "ntfs-3g" )
							  << QStringLiteral( "-o" ) << QStringLiteral( "rw,remove_hiberfile" )
							  << part << mountpoint,
				&mout, 20000 );
		}
		if( mrc != 0 )
			continue;

		if( QFile::exists( mountpoint + QStringLiteral( "/Windows/System32" ) ) )
		{
			windows_root = mountpoint;
			mounted_part = part;
			break;
		}
		run_root( QStringLiteral( "umount" ), QStringList() << mountpoint, &err, 10000 );
	}

	if( windows_root.isEmpty() )
	{
		run_root( QStringLiteral( "umount" ), QStringList() << mountpoint, &err, 10000 );
		disconnect_nbd();
		run_root( QStringLiteral( "rmdir" ), QStringList() << mountpoint, &err, 5000 );
		set_msg( QObject::tr(
			"Could not find a Windows partition (Windows\\System32) on this disk. "
			"Use the guest Shift+F10 UCPD commands instead." ) );
		return false;
	}

	const QString ucpd = windows_root + QStringLiteral( "/Windows/System32/drivers/UCPD.sys" );
	bool removed = false;
	if( QFile::exists( ucpd ) )
	{
		QString rm_out;
		const int rrc = run_root( QStringLiteral( "rm" ), QStringList() << QStringLiteral( "-f" ) << ucpd, &rm_out );
		removed = ( rrc == 0 && ! QFile::exists( ucpd ) );
		if( ! removed )
		{
			run_root( QStringLiteral( "umount" ), QStringList() << mountpoint, &err, 10000 );
			disconnect_nbd();
			run_root( QStringLiteral( "rmdir" ), QStringList() << mountpoint, &err, 5000 );
			set_msg( QObject::tr( "Failed to delete UCPD.sys:\n%1" ).arg( rm_out ) );
			return false;
		}
	}

	run_root( QStringLiteral( "umount" ), QStringList() << mountpoint, &err, 15000 );
	disconnect_nbd();
	run_root( QStringLiteral( "rmdir" ), QStringList() << mountpoint, &err, 5000 );

	if( removed )
		set_msg( QObject::tr( "Removed UCPD.sys from %1 (partition %2)." )
				 .arg( disk_path, mounted_part ) );
	else
		set_msg( QObject::tr( "UCPD.sys was already absent on %1." ).arg( disk_path ) );
	return true;
#endif
}

QString AQ_Resolve_Host_Tool( const QString &settings_key,
                             const QStringList &exe_names,
                             const QStringList &app_dir_relatives )
{
	const auto existing_file = []( const QString &path ) -> QString {
		if( path.isEmpty() )
			return QString();
		const QFileInfo fi( path );
		if( fi.exists() && fi.isFile() )
			return QDir::toNativeSeparators( fi.absoluteFilePath() );
		return QString();
	};

	QSettings s;
	const QString pref = s.value( settings_key ).toString().trimmed();
	if( ! pref.isEmpty() )
	{
		const QString as_file = existing_file( pref );
		if( ! as_file.isEmpty() )
			return as_file;
		const QFileInfo fi( pref );
		if( fi.exists() && fi.isDir() )
		{
			const QDir dir( fi.absoluteFilePath() );
			for( const QString &name : exe_names )
			{
				const QString hit = existing_file( dir.filePath( name ) );
				if( ! hit.isEmpty() )
					return hit;
			}
		}
	}

	const QDir app( QCoreApplication::applicationDirPath() );
	for( const QString &rel : app_dir_relatives )
	{
		const QString hit = existing_file( app.filePath( rel ) );
		if( ! hit.isEmpty() )
			return hit;
	}

	for( const QString &name : exe_names )
	{
		const QString found = QStandardPaths::findExecutable( name );
		const QString hit = existing_file( found );
		if( ! hit.isEmpty() )
			return hit;
	}
	return QString();
}

QStringList AQ_Translation_Dirs()
{
	QStringList dirs;
	auto add = [&dirs]( const QString &path ) {
		const QString clean = QDir::cleanPath( path );
		if( clean.isEmpty() || dirs.contains( clean ) )
			return;
		if( QDir( clean ).exists() )
			dirs << clean;
	};

	QSettings settings;
	const QString data = settings.value( QStringLiteral( "AQEMU_Data_Folder" ) ).toString();
	if( ! data.isEmpty() )
	{
		add( data );
		add( QDir( data ).filePath( QStringLiteral( "translations" ) ) );
	}
	add( QCoreApplication::applicationDirPath() );
	add( QDir( QCoreApplication::applicationDirPath() ).filePath( QStringLiteral( "translations" ) ) );
	const QString generic = QStandardPaths::writableLocation( QStandardPaths::GenericDataLocation );
	if( ! generic.isEmpty() )
	{
		add( QDir( generic ).filePath( QStringLiteral( "aqemu" ) ) );
		add( QDir( generic ).filePath( QStringLiteral( "aqemu/translations" ) ) );
	}
#ifndef Q_OS_WIN
	add( QStringLiteral( "/usr/share/aqemu" ) );
	add( QStringLiteral( "/usr/local/share/aqemu" ) );
#endif
	return dirs;
}

QStringList AQ_List_Translation_Catalogs()
{
	QStringList names;
	const QStringList dirs = AQ_Translation_Dirs();
	for( const QString &dir : dirs )
	{
		const QFileInfoList files = QDir( dir ).entryInfoList(
			QStringList() << QStringLiteral( "*.qm" ), QDir::Files, QDir::Name );
		for( const QFileInfo &fi : files )
		{
			const QString base = fi.completeBaseName();
			if( base.compare( QLatin1String( "English" ), Qt::CaseInsensitive ) == 0 )
				continue;
			if( base.compare( QLatin1String( "Russian" ), Qt::CaseInsensitive ) == 0 )
				continue;
			if( ! names.contains( base ) )
				names << base;
		}
	}
	return names;
}

QString AQ_Translation_Display_Name( const QString &catalog )
{
	const QString c = catalog.trimmed();
	if( c.compare( QLatin1String( "Chinese_Simplified" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "中文（简体）" );
	if( c.compare( QLatin1String( "Chinese_Traditional" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "中文（繁體）" );
	if( c.compare( QLatin1String( "Chinese_Hong_Kong" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "中文（香港）" );
	if( c.compare( QLatin1String( "French" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "Français" );
	if( c.compare( QLatin1String( "German" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "Deutsch" );
	if( c.compare( QLatin1String( "Ukrainian" ), Qt::CaseInsensitive ) == 0 )
		return QStringLiteral( "Українська" );
	return c;
}

bool AQ_Load_App_Translation( QTranslator *translator, const QString &language )
{
	if( ! translator )
		return false;
	const QString lang = language.trimmed();
	if( lang.isEmpty() || lang == QLatin1String( "en" ) ||
	    lang.compare( QLatin1String( "English" ), Qt::CaseInsensitive ) == 0 ||
	    lang.compare( QLatin1String( "Russian" ), Qt::CaseInsensitive ) == 0 )
		return false;

	const QStringList dirs = AQ_Translation_Dirs();
	for( const QString &dir : dirs )
	{
		if( translator->load( lang, dir ) || translator->load( lang + QStringLiteral( ".qm" ), dir ) )
			return true;
	}
	return false;
}

QString Get_Binary_Extension()
{
#ifdef Q_OS_WIN
	return QStringLiteral( ".exe" );
#else
	return QString();
#endif
}

bool Is_Native_KVM_Available()
{
#ifdef Q_OS_LINUX
	return QFile::exists( QStringLiteral( "/dev/kvm" ) ) && QFileInfo( QStringLiteral( "/dev/kvm" ) ).isWritable();
#else
	return false;
#endif
}

