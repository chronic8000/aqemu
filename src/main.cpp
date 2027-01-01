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

#include <QApplication>
#include <QCoreApplication>
#include <QResource>
#include <QMessageBox>
#include <QTranslator>
#include <QFileDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QTextStream>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QStandardPaths>
#ifndef Q_OS_WIN32
#include <QtDBus>
#endif

#ifdef Q_OS_LINUX
#include <unistd.h>
#include <sys/types.h>
#endif
#ifdef Q_OS_WIN32
#include <windows.h>
#include <io.h>
#include <stdio.h>
#else
#include <unistd.h>
#include <stdio.h>
#endif
#include <iostream>

#include "Utils.h"
#include "AQ_UI_Style.h"
#include "Main_Window.h"
#include "First_Start_Wizard.h"

#include "docopt/docopt.h"

#include "Run_Guard.h"

#include "main.h"
#include "Service.h"
#include "Crash_Report.h"
#include "Debug_Control.h"

const char USAGE[] =
R"(Usage: aqemu [options]
       aqemu start     ( <AQEMU_FILE> | <VM_Name> )
       aqemu stop      ( <AQEMU_FILE> | <VM_Name> )
       aqemu shutdown  ( <AQEMU_FILE> | <VM_Name> )
       aqemu pause     ( <AQEMU_FILE> | <VM_Name> )
       aqemu reset     ( <AQEMU_FILE> | <VM_Name> )
       aqemu save      ( <AQEMU_FILE> | <VM_Name> ) [ <Tag> ]
       aqemu load      ( <AQEMU_FILE> | <VM_Name> ) [ <Tag> ]
       aqemu monitor   ( <AQEMU_FILE> | <VM_Name> )
       aqemu error     ( <AQEMU_FILE> | <VM_Name> )
       aqemu control   ( <AQEMU_FILE> | <VM_Name> )
       aqemu status    [ <AQEMU_FILE> | <VM_Name> ]
       aqemu list

Frontend for qemu.

With no extra arguments given the main graphical user interface
of aqemu gets started.

Use the command arguments (start, ... , control) to control VMs.
All the commands except for start and load presume that the given
VM is already running.

For all commands you can give either the path to the aqemu file
or the name of the VM to specify on which VM to operate.

  Options:
      -h --help          Show this screen.
      --version          Show version.
      --test-crash       Write a local crash report and exit.

  Qt Options:
      --style THEME      Set theme/style.

  Examples:
    aqemu start "Obscure OS"
    aqemu stop "$HOME/.aqemu/Obscure OS.aqemu"
)";

AQEMU_Main::AQEMU_Main()
{
    settings = nullptr;
    application = nullptr;
    window = nullptr;
    settings_loaded = false;
}

AQEMU_Main::~AQEMU_Main()
{
    delete settings;
    delete window;
    delete application;
}

static QString g_run_log_path;
static QMutex g_run_log_mutex;

static void Append_Run_Log_Line( const QString &line )
{
    if( g_run_log_path.isEmpty() )
        return;

    QMutexLocker locker( &g_run_log_mutex );
    QFile log_file( g_run_log_path );
    if( ! log_file.open( QIODevice::Append | QIODevice::Text ) )
        return;

    QTextStream out( &log_file );
    out << line << "\n";
}

static void AQEMU_Qt_Message_Handler( QtMsgType type, const QMessageLogContext &context, const QString &msg )
{
    QString type_name = "Info";
    switch( type )
    {
        case QtDebugMsg: type_name = "QtDebug"; break;
        case QtWarningMsg: type_name = "QtWarning"; break;
        case QtCriticalMsg: type_name = "QtCritical"; break;
        case QtFatalMsg: type_name = "QtFatal"; break;
#if QT_VERSION >= QT_VERSION_CHECK(5, 5, 0)
        case QtInfoMsg: type_name = "QtInfo"; break;
#endif
    }

    QString sender = QString::fromLatin1( context.function ? context.function : "" );
    if( sender.isEmpty() )
        sender = QString::fromLatin1( context.category ? context.category : "qt" );

    Append_Run_Log_Line(
        QString( "[%1] %2 Sender: %3 Message: %4" )
            .arg( QDateTime::currentDateTime().toString( "yyyy.MM.dd hh:mm:ss zzz" ),
                  type_name,
                  sender,
                  msg ) );

    QByteArray local = msg.toLocal8Bit();
    fprintf( stderr, "%s\n", local.constData() );
    fflush( stderr );

    if( type == QtFatalMsg )
        abort();
}

int AQEMU_Main::Debug_Load_Settings()
{
    return load_settings();
}

int AQEMU_Main::main(int argc, char *argv[])
{
    AQ_Install_Crash_Handler();

    if( AQ_Debug_Control_Requested( argc, argv ) )
    {
        QString script_path;
        QString result_path;
        AQ_Debug_Control_Parse_Args( argc, argv, &script_path, &result_path );
        application = new AQ_Application( argc, argv );
        AQ_Install_Crash_Handler();
        AQ_Apply_App_Style( application );
        AQEMU_Service::get().setMain( this );
        AQEMU_Service::get().setMainWindow( true );
        AQEMU_Service::get().ensureInitialized();
        const int rc = AQ_Debug_Control_Run( this, script_path, result_path );
        return rc;
    }
#if defined(AQEMU_ENABLE_CONSOLE) || defined(DEBUG)
#ifdef Q_OS_WIN32
    if( _isatty( _fileno( stdout ) ) )
#else
    if( isatty( fileno( stdout ) ) )
#endif
    {
        std::cout << "AQEMU " << CURRENT_AQEMU_VERSION
                  << " - QEMU Virtual Machine Manager" << std::endl;
        std::cout.flush();
    }
#endif

    QString version = QString("aqemu ") + CURRENT_AQEMU_VERSION;
    std::map<std::string, docopt::value> args
        = docopt::docopt(USAGE,
                         { argv + 1, argv + argc },
                         true,               // show help if requested
                          qPrintable( version ) );  // version string
    AQEMU_Startup_Log( "docopt ok" );
    if( args.at( "--test-crash" ).asBool() )
        AQ_Test_Crash();

    // Create QApplication
    application = new AQ_Application( argc, argv );
    AQ_Install_Crash_Handler();
    AQ_Apply_App_Style( application );
    AQEMU_Startup_Log( "QApplication ok" );

    QString AQEMU_FILE;
    if ( args.at("<AQEMU_FILE>").isString() )
        AQEMU_FILE = QString::fromStdString(args.at("<AQEMU_FILE>").asString());

    AQEMU_Service& service = AQEMU_Service::get();
    service.setMain(this);

    if ( args.at("start").asBool() )
        service.call("start",AQEMU_FILE,false);
    else if ( args.at("stop").asBool() )
        service.call("stop",AQEMU_FILE,false);
    else if ( args.at("shutdown").asBool() )
        service.call("shutdown",AQEMU_FILE,false);
    else if ( args.at("reset").asBool() )
        service.call("reset",AQEMU_FILE,false);
    else if ( args.at("pause").asBool() )
        service.call("pause",AQEMU_FILE,false);
    else if ( args.at("save").asBool() )
        service.call("save",AQEMU_FILE,false);
    else if ( args.at("monitor").asBool() )
        service.call("monitor",AQEMU_FILE,false);
    else if ( args.at("error").asBool() )
        service.call("error",AQEMU_FILE,false);
    else if ( args.at("control").asBool() )
        service.call("control",AQEMU_FILE,false);
    else if ( args.at("status").asBool() )
        service.call("status",AQEMU_FILE,false);
    else if ( args.at("list").asBool() )
        service.call("list",false);

    if ( service.wasCalled() )
    {
        if ( service.isExternal() ) // called the already running service
        {
            return 0;
        }
        else if ( service.successfulInit() ) // became the service
        {
            if ( service.machineCount() < 1 )
                return 0;
            else
            {
                application->setQuitOnLastWindowClosed(false);
                return application->exec();
            }
        }
        else //something went wrong while initializing service
        {
            return 1;
        }
    }

    service.setMainWindow( true );
    // Register service/D-Bus without a noisy status probe (PR #7 / Qodo)
    service.ensureInitialized();

    int ret = main_window();

    // the main window is closed at this point
    if ( service.isActive() ) //but vms might still be running
    {
        delete window;
        window = nullptr;
        service.setMainWindow( false );
        application->setQuitOnLastWindowClosed(false);
        return application->exec();
    }
    return ret;
}

int AQEMU_Main::load_settings()
{
    if( settings_loaded )
    {
        AQEMU_Startup_Log( "settings: already loaded (skip)" );
        return 0;
    }

    AQEMU_Startup_Log( "settings: init" );
    init_qsettings();

    AQEMU_Ensure_Writable_User_Paths( *settings );
    log_settings();

    Set_Show_Error_Window( true );

    // Init emulators settings "data base"
    System_Info::Update_VM_Computers_List();
    AQEMU_Startup_Log( "settings: VM computer list ready" );

    int ret = root_warning();
    if ( ret != 0 )
        return ret;

    upgrade_settings();

    ret = find_data_folders();
    if ( ret != 0 )
    {
        AQEMU_Startup_Log( "settings: data folder lookup failed" );
        return ret;
    }
    AQEMU_Startup_Log( "settings: data folders ok" );

    register_qresource();

    first_start_wizard();
    AQEMU_Startup_Log( "settings: first-start wizard done" );

    load_language();

    vm_dir_exists_or_create();
    AQEMU_Startup_Log( "settings: VM directory ready" );

    // Check QEMU and KVM Versions
    Update_Emulators_List(); // FIXME
    AQEMU_Startup_Log( "settings: emulators list updated" );

    settings_loaded = true;
    return 0;
}

int AQEMU_Main::main_window()
{
    Run_Guard guard( "Gmp[0Ab5598" ); //unique random key
    const bool elevated_restart = QCoreApplication::arguments().contains(
	    QLatin1String( "--aqemu-elevated" ) );
    bool started = false;
    const int attempts = elevated_restart ? 40 : 1;
    for( int attempt = 0; attempt < attempts; ++attempt )
    {
	    if( guard.tryToRun() )
	    {
		    started = true;
		    break;
	    }
	    if( elevated_restart )
		    QThread::msleep( 250 );
    }
    if( ! started )
    {
        AQEMU_Startup_Log( "Run_Guard: another instance is already running" );
        std::cout << qPrintable(QObject::tr("AQEMU is already running. Only one main window can be used at one time.")) << std::endl;
        return 0;
    }
    AQEMU_Startup_Log( "Run_Guard ok" );

    // The first-start wizard is the only window. Closing it must not quit
    // the process before the main window exists.
    application->setQuitOnLastWindowClosed( false );

    int ret = load_settings();
    if ( ret != 0 )
    {
        AQEMU_Startup_Log( "load_settings failed" );
        return ret;
    }
    AQEMU_Startup_Log( "load_settings ok" );
    {
	    AQEMU_Startup_Log(
		    QStringLiteral( "Host CPU architecture: %1" ).arg( AQ_Get_Host_CPU_Architecture() ) );
    }

    // Show main window
    window = new Main_Window;
    AQEMU_Startup_Log( "Main_Window ok" );
    AQEMU_Service::get().setMainWindowPtr( window );
    window->show();
    application->setQuitOnLastWindowClosed( true );

    application->setWindowIcon(QIcon(":/aqemu.png"));

    return application->exec();
}

void AQEMU_Main::load_language()
{
    // Translator must outlive this function (tobimensch#46)
    if( settings->value("Language", "").toString() != "en" )
    {
        const QString lang = settings->value("Language", "").toString();
        if( AQ_Load_App_Translation( &appTranslator, lang ) )
            application->installTranslator( &appTranslator );
    }
}

void AQEMU_Main::first_start_wizard()
{
    // Is this the first start of AQEMU on this computer?
    if( AQ_Debug_Control_Active() )
        return;

    if( settings->value("First_Start", "yes").toString() == "yes" )
    {
        First_Start_Wizard first_start_win( NULL );

        if( first_start_win.exec() == QDialog::Accepted ) AQDebug( "int main( int argc, char *argv[] )", "First Start Wizard Complete" );
        else AQWarning( "int main( int argc, char *argv[] )", "First Start Wizard Canceled!" );
    }
}

void AQEMU_Main::register_qresource()
{
    // Load Images
    /*QString iconsThemeFile = "";

    iconsThemeFile = QDir::toNativeSeparators( settings->value("AQEMU_Data_Folder", "").toString() + "/icons.rcc" );

    if( ! QResource::registerResource(iconsThemeFile) )
    {
        AQGraphic_Error( "int main( int argc, char *argv[] )", QObject::tr("Error!"),
                         QObject::tr("Cannot Load AQEMU Icon Theme!\nFile \"%1\" Not Found!").arg(iconsThemeFile), false );
    }*/
}

void AQEMU_Main::init_qsettings()
{
    // Set QSettings Data.
    // AQEMU_STORE_BUILD (Microsoft Store / GitHub Actions MSIX) uses a different
    // organization so QSettings and the VM folder stay out of the self-compiled
    // tree (%APPDATA%\\aqemu and C:\\msys64). A plain cmake build keeps "aqemu".
#ifdef AQEMU_STORE_BUILD
    QCoreApplication::setOrganizationName( "aqemu-store" );
#else
    QCoreApplication::setOrganizationName( "aqemu" );
#endif
    QCoreApplication::setApplicationName( "AQEMU" );
    #ifdef Q_OS_WIN32
    QSettings::setDefaultFormat( QSettings::IniFormat );
    #endif
    settings = new QSettings();

#ifdef AQEMU_STORE_BUILD
    // First Store launch: reuse a VM folder from the developer ini when that
    // folder is a normal data path. Emulator binaries are not copied.
    if( ! settings->contains( QStringLiteral( "VM_Directory" ) ) )
    {
        QSettings legacy( QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral( "aqemu" ), QStringLiteral( "AQEMU" ) );
        const QString vm_dir = legacy.value( QStringLiteral( "VM_Directory" ) ).toString().trimmed();
        if( ! vm_dir.isEmpty() && vm_dir != QLatin1String( "~" ) &&
            ! AQ_Path_Is_Msys_Tree( vm_dir ) && ! AQEMU_Path_Is_Install_Dir( vm_dir ) )
            settings->setValue( QStringLiteral( "VM_Directory" ), vm_dir );
    }
#endif
}

void AQEMU_Main::upgrade_settings()
{
	// Upgrade AQEMU settings when the config file already exists.
	if( ! QFile::exists( settings->fileName() ) )
	{
		settings->setValue( QStringLiteral( "AQEMU_Config_Version" ), CURRENT_AQEMU_VERSION );
		AQEMU_Startup_Log( "settings: created new config" );
		return;
	}

	const QString conf_ver =
		settings->value( QStringLiteral( "AQEMU_Config_Version" ), CURRENT_AQEMU_VERSION )
			.toString();

	if( conf_ver == QLatin1String( CURRENT_AQEMU_VERSION ) )
	{
		AQDebug( "AQEMU_Main::upgrade_settings()",
			 QStringLiteral( "AQEMU Config Version: %1" ).arg( CURRENT_AQEMU_VERSION ) );
		AQEMU_Startup_Log(
			QStringLiteral( "settings: config version %1" ).arg( QLatin1String( CURRENT_AQEMU_VERSION ) ) );
		// Scrub any leftover WSL password from older builds.
		if( settings->contains( QStringLiteral( "WSL_Launch/Password" ) ) )
		{
			settings->remove( QStringLiteral( "WSL_Launch/Password" ) );
			settings->sync();
		}
		return;
	}

	if( conf_ver == QLatin1String( "0.5" ) )
	{
		AQDebug( "AQEMU_Main::upgrade_settings()",
			 "AQEMU Config Version: 0.5 — re-run First Start Wizard" );
		settings->setValue( QStringLiteral( "First_Start" ), QStringLiteral( "yes" ) );
		settings->setValue( QStringLiteral( "AQEMU_Config_Version" ), CURRENT_AQEMU_VERSION );
		settings->sync();
		AQEMU_Startup_Log( "settings: upgraded from 0.5" );
		return;
	}

	if( conf_ver == QLatin1String( "0.7.2" ) || conf_ver == QLatin1String( "0.7.3" ) ||
	    conf_ver == QLatin1String( "0.8" ) )
	{
		AQDebug( "AQEMU_Main::upgrade_settings()",
			 "AQEMU Config Version: 0.7.x/0.8 — searching for emulators" );

		QMessageBox::information( NULL, QObject::tr( "AQEMU emulators search" ),
			QObject::tr( "AQEMU will search for emulators after updating. Please wait." ),
			QMessageBox::Ok );

		First_Start_Wizard *first_start_win = new First_Start_Wizard( NULL );
		if( first_start_win->Find_Emulators() )
			AQDebug( "AQEMU_Main::upgrade_settings()",
				 "Find Emulators and Save Settings Complete" );
		else
			AQGraphic_Error( "AQEMU_Main::upgrade_settings()", QObject::tr( "Error!" ),
				QObject::tr( "Cannot Find any Emulators installed in your OS! "
					     "You should choose them In Advanced Settings!" ),
				false );
		delete first_start_win;

		settings->setValue( QStringLiteral( "AQEMU_Config_Version" ), CURRENT_AQEMU_VERSION );
		settings->sync();
		AQEMU_Startup_Log( "settings: upgraded from 0.7/0.8" );
		return;
	}

	// Normal minor upgrade (e.g. 0.9.8 → 0.9.9): keep user settings, stamp new version.
	// Do NOT wipe the config — that old branch treated every unknown version as broken.
	AQEMU_Startup_Log(
		QStringLiteral( "settings: upgrading %1 -> %2" )
			.arg( conf_ver, QLatin1String( CURRENT_AQEMU_VERSION ) ) );
	AQDebug( "AQEMU_Main::upgrade_settings()",
		 QStringLiteral( "Upgrading AQEMU config %1 -> %2 (settings preserved)" )
			 .arg( conf_ver, QStringLiteral( CURRENT_AQEMU_VERSION ) ) );
	settings->setValue( QStringLiteral( "AQEMU_Config_Version" ), CURRENT_AQEMU_VERSION );
	// Never keep legacy WSL sudo passwords on disk.
	settings->remove( QStringLiteral( "WSL_Launch/Password" ) );
	settings->sync();
}

int AQEMU_Main::find_data_folders()
{
    // Find Data Folder
    if( settings->value("AQEMU_Data_Folder", "").toString().isEmpty() )
    {
        QStringList dataDirs;
        
        // 1. App resources folder (development / relative to build binary)
        dataDirs << QDir::cleanPath(QCoreApplication::applicationDirPath() + "/resources/") + "/";
        dataDirs << QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../resources/") + "/";
        
        // 2. App binary folder (flat distribution)
        dataDirs << QDir::cleanPath(QCoreApplication::applicationDirPath()) + "/";
        
        // 3. Current working directory options
        const QString app_dir = QDir::cleanPath( QCoreApplication::applicationDirPath() );
        dataDirs << app_dir + "/resources/";
        dataDirs << app_dir + "/../resources/";
        dataDirs << app_dir + "/";
        dataDirs << QDir::cleanPath(QDir::currentPath() + "/resources/") + "/";
        dataDirs << QDir::cleanPath(QDir::currentPath()) + "/";
        
        #ifdef Q_OS_WIN
        // 4. Typical installation folders on Windows
        const QStringList program_dirs = AQ_Windows_Program_Dirs();
        for( int i = 0; i < program_dirs.size(); ++i )
        {
            dataDirs << program_dirs.at( i ) + "/AQEMU/resources/";
            dataDirs << program_dirs.at( i ) + "/AQEMU/";
        }
        #else
        // 5. Typical installation folders on Unix/Linux
        dataDirs << "/usr/share/aqemu/"
                 << "/usr/share/apps/aqemu/"
                 << "/usr/local/share/aqemu/";
        #endif

        // Find data dir
        for( int dx = 0; dx < dataDirs.count(); ++dx )
        {
            QDir dataDir( dataDirs[dx] );

            if( ( dataDir.exists("./os_icons") && dataDir.exists("./os_templates") ) ||
                ( QFileInfo::exists( dataDirs[dx] + "os_icons" ) && QFileInfo::exists( dataDirs[dx] + "os_templates" ) ) )
            {
                settings->setValue( "AQEMU_Data_Folder", QDir::toNativeSeparators(dataDirs[dx]) );
                AQDebug( "int main( int argc, char *argv[] )", "Use Data Folder: " + dataDirs[dx] );
                break;
            }
        }

        // Found?
        if( settings->value("AQEMU_Data_Folder", "").toString().isEmpty() )
        {
#ifdef Q_OS_WIN
            const QString defaultAppDir = QDir::toNativeSeparators( QDir::cleanPath( QCoreApplication::applicationDirPath() ) + "/" );
            if( QFileInfo::exists( defaultAppDir + "os_icons" ) || QFileInfo::exists( defaultAppDir + "resources/os_icons" ) )
            {
                settings->setValue( "AQEMU_Data_Folder", defaultAppDir );
                AQDebug( "int main( int argc, char *argv[] )", "Fallback AQEMU_Data_Folder: " + defaultAppDir );
            }
            else
            {
                AQWarning( "find_data_folders", "AQEMU data folders (os_icons/os_templates) not found in app directory" );
            }
#else
            AQWarning( "find_data_folders", "AQEMU data folders not found in /usr/share/aqemu or relative resource paths" );
#endif
        }
    }

    return 0;
}

void AQEMU_Main::log_settings()
{
    // Use Log?
    if( settings->value( "Log/Save_In_File", "yes" ).toString() == "yes" )
    {
        settings->setValue( "Log/Save_In_File", "yes" );
        AQUse_Log( true );

        QString log_path = settings->value("Log/Log_Path", "").toString();
        #ifdef Q_OS_WIN
        // Always AppData on Windows (Store-safe; never write next to the exe).
        log_path = AQEMU_Default_Log_Path();
        settings->setValue( "Log/Log_Path", log_path );
        #else
        if( log_path.isEmpty() )
        {
            log_path = AQEMU_Default_Log_Path();
            settings->setValue( "Log/Log_Path", log_path );
        }
        #endif
        QFileInfo log_info( log_path );
        QDir().mkpath( log_info.absolutePath() );

        // Fresh log per app launch so crash/debug evidence is easy to share.
        QFile reset_file( log_path );
        if( reset_file.open( QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate ) )
        {
            QTextStream out( &reset_file );
            out << "AQEMU " << CURRENT_AQEMU_VERSION << " run log\n";
            out << "Started: " << QDateTime::currentDateTime().toString( "yyyy.MM.dd hh:mm:ss zzz" ) << "\n\n";
            out << "User data: " << AQEMU_User_Data_Dir() << "\n";
            out << "VM directory: " << settings->value( "VM_Directory" ).toString() << "\n\n";
        }
        else
        {
            QString fallback = QStandardPaths::writableLocation(
                QStandardPaths::TempLocation ) + "/aqemu.log";
            fallback = QDir::toNativeSeparators( fallback );
            settings->setValue( "Log/Log_Path", fallback );
            log_path = fallback;
            QFile tmp( fallback );
            if( tmp.open( QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate ) )
            {
                QTextStream out( &tmp );
                out << "AQEMU " << CURRENT_AQEMU_VERSION << " run log (temp fallback)\n";
                out << "Started: " << QDateTime::currentDateTime().toString( "yyyy.MM.dd hh:mm:ss zzz" ) << "\n\n";
            }
        }
    }
    else AQUse_Log( false );

    // Log File Name
    AQLog_Path( settings->value("Log/Log_Path", "").toString() );
    g_run_log_path = settings->value("Log/Log_Path", "").toString();
    qInstallMessageHandler( AQEMU_Qt_Message_Handler );

    // Log Filter
#if defined(AQEMU_ENABLE_CONSOLE) || defined(DEBUG)
    const char *default_stdout_log = "yes";
#else
    const char *default_stdout_log = "no";
#endif
    AQUse_Debug_Output( settings->value("Log/Print_In_STDOUT", default_stdout_log).toString() == "yes",
                        settings->value("Log/Save_Debug", "no").toString() == "yes",
                        settings->value("Log/Save_Warning", "yes").toString() == "yes",
                        settings->value("Log/Save_Error", "yes").toString() == "yes" );
}

int AQEMU_Main::root_warning()
{
    // Check For First Start in root Mode
    #ifdef Q_OS_LINUX
    if( settings->value("First_Start", "yes").toString() == "yes" )
    {
        uid_t user_uid = getuid();

        if( user_uid == 0 )
        {
            int ret = QMessageBox::question( NULL, QObject::tr("Warning!"),
                                             QObject::tr("This is the first start of AQEMU with root privileges.\n"
                                                         "On some Linux distributions you may run into problems.\n"
                                                         "Close AQEMU?"),
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes );

            if( ret == QMessageBox::Yes ) return -1;
        }
    }
    #endif
    return 0;
}

void AQEMU_Main::vm_dir_exists_or_create()
{
    // VM Directory Exists?
    QDir vm_dir;
    QString configured = settings->value("VM_Directory", "").toString().trimmed();
    if( configured.isEmpty() )
    {
        configured = AQEMU_Default_VM_Directory();
        settings->setValue( "VM_Directory", configured );
    }
    if( ! vm_dir.exists(configured) )
    {
        if( vm_dir.mkpath( configured ) )
        {
            AQEMU_Startup_Log( QStringLiteral( "Created VM directory: %1" ).arg( configured ) );
        }
        else
        {
            AQWarning( "void AQEMU_Main::vm_dir_exists_or_create()",
                       QStringLiteral( "Failed to create VM directory: %1" ).arg( configured ) );
            const QString fallback = AQEMU_Default_VM_Directory();
            if( fallback != configured && vm_dir.mkpath( fallback ) )
            {
                configured = fallback;
                settings->setValue( "VM_Directory", configured );
                AQEMU_Startup_Log( QStringLiteral( "Fell back to default VM directory: %1" ).arg( configured ) );
            }
        }
    }
}

int main( int argc, char *argv[] )
{
#ifdef Q_OS_WIN32
	// Suppress blocking modal system error dialogs (e.g. missing DLL dialogs) during child process execution/probing
	SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX );
#endif
	AQ_Enable_High_Dpi();
	return AQEMU_Main().main(argc,argv);
}
