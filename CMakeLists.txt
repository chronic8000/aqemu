# AQEMU CMake Project

# Authors:
# Andrey Rijov (AQEMU developer)
# Timothy Redaelli (Fix for build in a different folder)
# Tobias Gläßer (Qt5 port)

CMAKE_MINIMUM_REQUIRED( VERSION 3.5 FATAL_ERROR )

# Read single-source-of-truth project version from VERSION file
IF( EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" )
	FILE( STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" AQEMU_PROJECT_VERSION LIMIT_COUNT 1 )
	STRING( STRIP "${AQEMU_PROJECT_VERSION}" AQEMU_PROJECT_VERSION )
ENDIF()
IF( NOT AQEMU_PROJECT_VERSION )
	SET( AQEMU_PROJECT_VERSION "1.7.3.0" )
ENDIF()

PROJECT( AQEMU VERSION ${AQEMU_PROJECT_VERSION} LANGUAGES CXX )
ADD_DEFINITIONS( -DCURRENT_AQEMU_VERSION="${AQEMU_PROJECT_VERSION}" )

# Host platforms we ship and document. macOS guests under QEMU are fine;
# building AQEMU itself on macOS is not supported.
IF( APPLE )
	MESSAGE( FATAL_ERROR
		"AQEMU host builds are only supported on Linux (incl. Raspberry Pi) and Windows. "
		"macOS is not a supported build target. You can still run macOS as a QEMU guest from Linux/Windows." )
ENDIF()

# Available options
OPTION( DEBUG "Build with debug information" )
OPTION( WITHOUT_EMBEDDED_DISPLAY "Build without support Embedded VNC Display" )
OPTION( UPDATE_TRANSLATIONS "Update source translation files (WARNING: make clean will delete the source .ts files!)" )
OPTION( INSTALL_MAN "Install MAN page file" "ON" )
OPTION( PI3_OPTIMIZATIONS "Enable compiler optimizations for Raspberry Pi 3" OFF )
OPTION( PI4_OPTIMIZATIONS "Enable compiler and linker optimizations for Raspberry Pi 4" OFF )
OPTION( PI5_OPTIMIZATIONS "Enable compiler and linker optimizations for Raspberry Pi 5" OFF )
OPTION( RASPBERRY_PI_BUILD "Enable Raspberry Pi build target and optimizations" OFF )
OPTION( AQEMU_BUNDLE_QEMU "Prefer/copy QEMU from AQEMU_QEMU_PREFIX into the build tree" OFF )
OPTION( AQEMU_STORE_BUILD "Microsoft Store channel: separate settings and VM folder, bundled QEMU only" OFF )
OPTION( AQEMU_WITH_SPICE_GTK "Build embedded SPICE client via spice-client-glib (Linux/Pi/Windows)" OFF )
OPTION( AQEMU_ENABLE_CONSOLE "Enable console window and stdout logging on startup (Windows/GUI default: OFF)" OFF )
SET( AQEMU_QEMU_PREFIX "${CMAKE_SOURCE_DIR}/third_party/qemu-install" CACHE PATH "Prefix of a built QEMU bundle (bin/qemu-system-*)" )

IF( AQEMU_STORE_BUILD )
	ADD_DEFINITIONS( -DAQEMU_STORE_BUILD=1 )
	MESSAGE( STATUS "AQEMU channel: Microsoft Store (isolated settings, bundled QEMU only)" )
ELSE()
	MESSAGE( STATUS "AQEMU channel: developer / self-compiled" )
ENDIF()

IF( AQEMU_ENABLE_CONSOLE OR DEBUG )
	ADD_DEFINITIONS( -DAQEMU_ENABLE_CONSOLE=1 )
	MESSAGE( STATUS "AQEMU startup console logging: ENABLED" )
ELSE()
	MESSAGE( STATUS "AQEMU startup console logging: DISABLED (production/store mode)" )
ENDIF()

# Debug mode
IF( DEBUG )
	# Verbose compiler output
	SET( CMAKE_VERBOSE_MAKEFILE ON )
	
	# GCC
	ADD_DEFINITIONS( -Wall -g )
ENDIF( DEBUG )

# Raspberry Pi Optimizations (Pi 3, Pi 4, Pi 5)
IF( PI3_OPTIMIZATIONS )
	ADD_COMPILE_OPTIONS( -O3 -mcpu=cortex-a53 -mtune=cortex-a53 )
	MESSAGE( STATUS "Raspberry Pi 3 optimizations enabled (-mcpu=cortex-a53)" )
	SET( RASPBERRY_PI_BUILD ON )
ENDIF( PI3_OPTIMIZATIONS )

IF( PI4_OPTIMIZATIONS )
	ADD_COMPILE_OPTIONS( -O3 -mcpu=cortex-a72 -mtune=cortex-a72 )
	SET( CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-z,max-page-size=65536" )
	MESSAGE( STATUS "Raspberry Pi 4 optimizations enabled (-mcpu=cortex-a72, -z max-page-size=65536)" )
	SET( RASPBERRY_PI_BUILD ON )
ENDIF( PI4_OPTIMIZATIONS )

IF( PI5_OPTIMIZATIONS )
	# Optimize for Cortex-A76 and enable high-level optimizations
	ADD_COMPILE_OPTIONS( -O3 -mcpu=cortex-a76 -mtune=cortex-a76 )
	# Align ELF load segments to 64KB page boundaries to support 16KB kernels on Pi 5
	SET( CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-z,max-page-size=65536" )
	MESSAGE( STATUS "Raspberry Pi 5 optimizations enabled (-mcpu=cortex-a76, -z max-page-size=65536)" )
	SET( RASPBERRY_PI_BUILD ON )
ENDIF( PI5_OPTIMIZATIONS )

IF( RASPBERRY_PI_BUILD )
	ADD_DEFINITIONS( -DRASPBERRY_PI_BUILD=1 )
	MESSAGE( STATUS "Raspberry Pi target build configuration active" )
ENDIF( RASPBERRY_PI_BUILD )

# Windows on ARM (WoA / Snapdragon)
OPTION( WIN_ARM64_OPTIMIZATIONS "Enable optimizations for Windows on ARM (WoA / Snapdragon)" OFF )
IF( WIN32 )
	IF( WIN_ARM64_OPTIMIZATIONS OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64)" OR CMAKE_GENERATOR_PLATFORM MATCHES "^(ARM64|arm64)" )
		ADD_DEFINITIONS( -DWIN_ARM64=1 -D_ARM64_=1 )
		IF( CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" )
			ADD_COMPILE_OPTIONS( -O3 )
		ENDIF()
		MESSAGE( STATUS "Windows on ARM (WoA / Snapdragon) optimizations enabled" )
	ENDIF()
ENDIF( WIN32 )

# For finding VNC libs
SET( CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/resources/cmake/modules )

# Files
SET( aqemu_headers
    src/No_Boot_Device.h
    src/Highlighted_Label.h
    src/AQ_UI_Style.h
    src/Service.h
    src/Run_Guard.h
    src/QEMU_Docopt.h
    src/IP_Edit.h
    src/Dialog_Button_Box.h
	src/docopt/docopt.h
    	src/Settings_Widget.h
    	src/QDom.h
    	src/tinyxml2.h
	src/About_Window.h
	src/Add_New_Device_Window.h
	src/Add_Port_Window.h
	src/Add_USB_Port_Window.h
	src/Advanced_Settings_Window.h
	src/Boot_Device_Window.h
	src/Convert_HDD_Image_Window.h
	src/Copy_VM_Window.h
	src/Create_HDD_Image_Window.h
	src/Create_Template_Window.h
	src/Delete_VM_Files_Window.h
	src/Device_Manager_Widget.h
	src/Edit_Emulator_Version_Window.h
	src/Emulator_Control_Window.h
	src/Error_Log_Window.h
	src/First_Start_Wizard.h
	src/Folder_Sharing_Widget.h
	src/HDD_Image_Info.h
	src/Main_Window.h
	src/Monitor_Window.h
	src/Network_Widget.h
	src/Old_Network_Widget.h
	src/Ports_Tab_Widget.h
	src/Properties_Window.h
	src/Emulator_Options_Window.h
	src/Select_Icon_Window.h
	src/SMP_Settings_Window.h
	src/Snapshot_Properties_Window.h
	src/Snapshots_Window.h
	src/SPICE_Settings_Widget.h
	src/System_Info.h
	src/Utils.h
	src/VM.h
	src/VM_Devices.h
	src/VM_Wizard_Window.h
	src/Debug_Control.h
	src/VNC_Password_Window.h
	src/WSL_Wizard_Window.h
	src/WSL_Secure_Credentials.h
	src/iOS_Firmware_Tool_Window.h
	src/Apple_SoC_Support.h
	src/Apple_SoC_Restore_Window.h
	src/Apple_SoC_FS_Patch_Window.h
	src/Apple_SoC_Button_Pad.h
	src/Apple_SoC_Device_Tools_Window.h
	src/Inferno_Companion_Setup.h
	src/QMP_Client.h
	src/QEMU_Help_Browser.h
	src/Blockdev_Graph_Window.h
	src/Migrate_Progress_Dialog.h
	src/Embedded_Display/Guest_Display_View.h
	src/Embedded_Display/Spice_View.h
	src/VM_Session_Widget.h
	src/OVF_Parser.h
	src/Appliance_Import_Window.h
	src/Foreign_VM_Import.h
	src/Appliance_Export_Window.h
	src/SAN_Storage_Dialog.h
	src/Storage_Recovery.h
	src/Storage_Recovery_Window.h
	src/TrueNAS_Guest_API.h
	src/Storage_Guest_Tab.h
)

SET( aqemu_sources
    src/No_Boot_Device.cpp
    src/Highlighted_Label.cpp
    src/AQ_UI_Style.cpp
    src/Service.cpp
    src/Run_Guard.cpp
    src/QEMU_Docopt.cpp
    src/IP_Edit.cpp
    src/Dialog_Button_Box.cpp
	src/docopt/docopt.cpp
	src/Settings_Widget.cpp
    	src/QDom.cpp
    	src/tinyxml2.cpp
	src/About_Window.cpp
	src/Add_New_Device_Window.cpp
	src/Add_Port_Window.cpp
	src/Add_USB_Port_Window.cpp
	src/Advanced_Settings_Window.cpp
	src/Boot_Device_Window.cpp
	src/Convert_HDD_Image_Window.cpp
	src/Copy_VM_Window.cpp
	src/Create_HDD_Image_Window.cpp
	src/Create_Template_Window.cpp
	src/Delete_VM_Files_Window.cpp
	src/Device_Manager_Widget.cpp
	src/Edit_Emulator_Version_Window.cpp
	src/Emulator_Control_Window.cpp
	src/Error_Log_Window.cpp
	src/First_Start_Wizard.cpp
	src/Folder_Sharing_Widget.cpp
	src/HDD_Image_Info.cpp
	src/main.cpp
	src/Debug_Control.cpp
	src/Crash_Report.cpp
	src/Main_Window.cpp
	src/WSL_Wizard_Window.cpp
	src/Monitor_Window.cpp
	src/Network_Widget.cpp
	src/Old_Network_Widget.cpp
	src/Ports_Tab_Widget.cpp
	src/Properties_Window.cpp
	src/Emulator_Options_Window.cpp
	src/Select_Icon_Window.cpp
	src/SMP_Settings_Window.cpp
	src/Snapshot_Properties_Window.cpp
	src/Snapshots_Window.cpp
	src/SPICE_Settings_Widget.cpp
	src/System_Info.cpp
	src/QEMU_Probe_Catalog.cpp
	src/QEMU_Hardware_Browser.cpp
	src/Utils.cpp
	src/VM.cpp
	src/VM_Devices.cpp
	src/VM_Wizard_Window.cpp
	src/Guest_Capabilities.cpp
	src/Guest_Boot.cpp
	src/Guest_Files.cpp
	src/Guest_Agent.cpp
	src/Guest_File_Channel.cpp
	src/ISO_Guess.cpp
	src/iOS_Firmware_Tool_Window.cpp
	src/Apple_SoC_Support.cpp
	src/Apple_SoC_Restore_Window.cpp
	src/Apple_SoC_FS_Patch_Window.cpp
	src/Apple_SoC_Button_Pad.cpp
	src/Apple_SoC_Device_Tools_Window.cpp
	src/Inferno_Companion_Setup.cpp
	src/Storage_Browser_Window.cpp
	src/VM_Scanner_Window.cpp
	src/Serial_Console_Window.cpp
	src/URL_Fetch.cpp
	src/Remote_Host_Window.cpp
	src/Migrate_URI_Dialog.cpp
	src/WSL_Launch.cpp
	src/WSL_Secure_Credentials.cpp
	src/VNC_Password_Window.cpp
	src/QMP_Client.cpp
	src/QEMU_Help_Browser.cpp
	src/Blockdev_Graph_Window.cpp
	src/Migrate_Progress_Dialog.cpp
	src/Embedded_Display/Guest_Display_View.cpp
	src/Embedded_Display/Spice_View.cpp
	src/VM_Session_Widget.cpp
	src/OVF_Parser.cpp
	src/Appliance_Import_Window.cpp
	src/Foreign_VM_Import.cpp
	src/Appliance_Export_Window.cpp
	src/SAN_Storage_Dialog.cpp
	src/Storage_Recovery.cpp
	src/Physical_Drive.cpp
	src/Storage_Recovery_Window.cpp
	src/TrueNAS_Guest_API.cpp
	src/Storage_Guest_Tab.cpp
	src/Audio_Host.cpp
	src/Audio_Settings_Window.cpp
	src/Lab_150.cpp
	src/Start_Validation.cpp
)

SET( aqemu_ui
    src/No_Boot_Device.ui
	src/About_Window.ui
	src/Add_New_Device_Window.ui
	src/Add_Port_Window.ui
	src/Add_USB_Port_Window.ui
	src/Advanced_Settings_Window.ui
	src/Boot_Device_Window.ui
	src/Convert_HDD_Image_Window.ui
	src/Copy_VM_Window.ui
	src/Create_HDD_Image_Window.ui
	src/Create_Template_Window.ui
	src/Delete_VM_Files_Window.ui
	src/Device_Manager_Widget.ui
	src/Edit_Emulator_Version_Window.ui
	src/Emulator_Control_Window.ui
	src/Error_Log_Window.ui
	src/First_Start_Wizard.ui
	src/Folder_Sharing_Widget.ui
	src/Main_Window.ui
	src/Monitor_Window.ui
	src/Network_Widget.ui
	src/Old_Network_Widget.ui
	src/Ports_Tab_Widget.ui
	src/Properties_Window.ui
	src/Emulator_Options_Window.ui
	src/Select_Icon_Window.ui
	src/Settings_Window.ui
	src/SMP_Settings_Window.ui
	src/Snapshot_Properties_Window.ui
	src/Snapshots_Window.ui
	src/SPICE_Settings_Widget.ui
	src/VM_Wizard_Window.ui
	src/VNC_Password_Window.ui
	src/SAN_Storage_Dialog.ui
)

SET( aqemu_qrc 
    resources/shared_images.qrc
    resources/icons.qrc
)

SET( aqemu_man_page
    resources/docs/aqemu.1 )

# English.ts is the source catalog and is not shipped. Russian is not shipped.
# Chinese: Simplified (mainland/Singapore), Traditional Taiwan, Traditional Hong Kong.
SET( translation_ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/French.ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/German.ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/Ukrainian.ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/Chinese_Simplified.ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/Chinese_Traditional.ts
     ${CMAKE_CURRENT_SOURCE_DIR}/resources/translations/Chinese_Hong_Kong.ts )

# Find includes in corresponding build directories
set(CMAKE_INCLUDE_CURRENT_DIR ON)
# Instruct CMake to run moc automatically when needed.
set(CMAKE_AUTOMOC ON)
# Instruct CMake to run uic automatically when needed.
SET(CMAKE_AUTOUIC ON)
# Instruct CMake to run rcc automatically when needed.
SET(CMAKE_AUTORCC ON)

# Check Qt
FIND_PACKAGE( Qt5Core )
FIND_PACKAGE( Qt5Widgets )
FIND_PACKAGE( Qt5Network )
FIND_PACKAGE( Qt5Test )
FIND_PACKAGE( Qt5PrintSupport )
FIND_PACKAGE( Qt5DBus )

# Embedded VNC display
IF( NOT WITHOUT_EMBEDDED_DISPLAY )
	# Prefer WinLibs-built static LibVNC (no GnuTLS) over MSYS2 packages
	IF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/include/rfb/rfbclient.h" )
		SET( LIBVNCCLIENT_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/include" CACHE PATH "" FORCE )
		SET( LIBVNCSERVER_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/include" CACHE PATH "" FORCE )
		SET( LIBVNCCLIENT_LIBRARIES "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/lib/libvncclient.a" CACHE FILEPATH "" FORCE )
		SET( LIBVNCSERVER_LIBRARIES "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/lib/libvncserver.a" CACHE FILEPATH "" FORCE )
		SET( LIBVNCSERVER_FOUND TRUE CACHE INTERNAL "" FORCE )
		MESSAGE( STATUS "Using vendored LibVNCClient: ${LIBVNCCLIENT_LIBRARIES}" )
	ELSE()
		FIND_PACKAGE( LibVNCServer REQUIRED )
	ENDIF()
	
	SET( aqemu_headers ${aqemu_headers} src/Embedded_Display/Machine_View.h src/Embedded_Display/remoteview.h
										src/Embedded_Display/vncclientthread.h src/Embedded_Display/vncview.h )
	
	SET( aqemu_sources ${aqemu_sources} src/Embedded_Display/Machine_View.cpp src/Embedded_Display/remoteview.cpp
										src/Embedded_Display/vncclientthread.cpp src/Embedded_Display/vncview.cpp )
	
	ADD_DEFINITIONS( -DVNC_DISPLAY -DQTONLY )
ENDIF( NOT WITHOUT_EMBEDDED_DISPLAY )

FIND_PROGRAM( LRELEASE_EXECUTABLE NAMES lrelease lrelease-qt5 )
SET( qm_files )
IF( LRELEASE_EXECUTABLE )
	FOREACH( ts_file ${translation_ts} )
		GET_FILENAME_COMPONENT( ts_name ${ts_file} NAME_WE )
		SET( qm_file "${CMAKE_CURRENT_BINARY_DIR}/${ts_name}.qm" )
		ADD_CUSTOM_COMMAND(
			OUTPUT ${qm_file}
			COMMAND ${LRELEASE_EXECUTABLE} ${ts_file} -qm ${qm_file}
			DEPENDS ${ts_file}
			COMMENT "Releasing ${ts_name}.qm"
			VERBATIM )
		LIST( APPEND qm_files ${qm_file} )
	ENDFOREACH()
	MESSAGE( STATUS "Qt5 translations via ${LRELEASE_EXECUTABLE}: ${translation_ts}" )
ELSE()
	MESSAGE( STATUS "lrelease not found; language catalogs will not be built" )
ENDIF()

ADD_CUSTOM_TARGET( translations_target ALL DEPENDS ${qm_files} )

IF( COMMAND CMAKE_POLICY )
	CMAKE_POLICY( SET CMP0003 NEW )
ENDIF( COMMAND CMAKE_POLICY )

ADD_EXECUTABLE( aqemu
	${aqemu_sources}
	${ui_headers}
	${moc_srcs}
    ${aqemu_qrc}
)

# Build language catalogs with the app (Windows build dir is the runtime share).
ADD_DEPENDENCIES( aqemu translations_target )

target_include_directories(aqemu PUBLIC src/ )

IF( WIN32 AND AQEMU_STORE_BUILD )
	TARGET_SOURCES( aqemu PRIVATE src/Store_Trial.cpp )
	FIND_FILE( AQEMU_STORE_WINRT_HEADER Windows.Services.Store.h
		PATHS
			"$ENV{WindowsSdkDir}/Include"
			"$ENV{ProgramFiles\(x86\)}/Windows Kits/10/Include"
			"$ENV{ProgramW6432}/Windows Kits/10/Include"
		PATH_SUFFIXES
			"cppwinrt/winrt"
			"winrt"
	)
	IF( AQEMU_STORE_WINRT_HEADER )
		GET_FILENAME_COMPONENT( _winrt_dir "${AQEMU_STORE_WINRT_HEADER}" DIRECTORY )
		GET_FILENAME_COMPONENT( _winrt_parent "${_winrt_dir}" DIRECTORY )
		TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE "${_winrt_parent}" )
		TARGET_COMPILE_DEFINITIONS( aqemu PRIVATE AQEMU_HAVE_STORE_WINRT=1 )
		TARGET_LINK_LIBRARIES( aqemu PRIVATE WindowsApp )
		SET_SOURCE_FILES_PROPERTIES( src/Store_Trial.cpp PROPERTIES CXX_STANDARD 17 )
		MESSAGE( STATUS "Microsoft Store licence API: ${AQEMU_STORE_WINRT_HEADER}" )
	ELSE()
		MESSAGE( STATUS "Microsoft Store licence API headers were not found. Buy still opens the Store page." )
	ENDIF()
ENDIF()

# Require C++-11 standard
SET_PROPERTY(TARGET aqemu PROPERTY CXX_STANDARD 11)
SET_PROPERTY(TARGET aqemu PROPERTY CXX_STANDARD_REQUIRED ON)

TARGET_LINK_LIBRARIES( aqemu
	Qt5::Widgets
    Qt5::Network
    Qt5::Test
    Qt5::PrintSupport
    Qt5::DBus
)

ADD_EXECUTABLE( aqemu_storage_recovery_test
	tests/storage_recovery_test.cpp
	src/Storage_Recovery.cpp )
TARGET_INCLUDE_DIRECTORIES( aqemu_storage_recovery_test PRIVATE src )
SET_PROPERTY( TARGET aqemu_storage_recovery_test PROPERTY CXX_STANDARD 11 )
SET_PROPERTY( TARGET aqemu_storage_recovery_test PROPERTY CXX_STANDARD_REQUIRED ON )
TARGET_LINK_LIBRARIES( aqemu_storage_recovery_test Qt5::Core )

ADD_EXECUTABLE( aqemu_guest_boot_test
	tests/guest_boot_test.cpp
	src/Guest_Boot.cpp
	src/Guest_Capabilities.cpp
	src/QEMU_Probe_Catalog.cpp )

ADD_EXECUTABLE( aqemu_guest_files_test
	tests/guest_files_test.cpp
	src/Guest_Files.cpp )
TARGET_INCLUDE_DIRECTORIES( aqemu_guest_files_test PRIVATE src )
SET_PROPERTY( TARGET aqemu_guest_files_test PROPERTY CXX_STANDARD 11 )
SET_PROPERTY( TARGET aqemu_guest_files_test PROPERTY CXX_STANDARD_REQUIRED ON )
TARGET_LINK_LIBRARIES( aqemu_guest_files_test Qt5::Core Qt5::Gui )

ADD_EXECUTABLE( aqemu_whpx_host_test tests/whpx_host_test.cpp )
TARGET_INCLUDE_DIRECTORIES( aqemu_whpx_host_test PRIVATE src )
SET_PROPERTY( TARGET aqemu_whpx_host_test PROPERTY CXX_STANDARD 11 )
SET_PROPERTY( TARGET aqemu_whpx_host_test PROPERTY CXX_STANDARD_REQUIRED ON )

ADD_EXECUTABLE( aqemu_guest_agent_test
	tests/guest_agent_test.cpp
	src/Guest_Agent.cpp )
TARGET_INCLUDE_DIRECTORIES( aqemu_guest_agent_test PRIVATE src )
SET_PROPERTY( TARGET aqemu_guest_agent_test PROPERTY CXX_STANDARD 11 )
SET_PROPERTY( TARGET aqemu_guest_agent_test PROPERTY CXX_STANDARD_REQUIRED ON )
TARGET_LINK_LIBRARIES( aqemu_guest_agent_test Qt5::Core Qt5::Network )
TARGET_INCLUDE_DIRECTORIES( aqemu_guest_boot_test PRIVATE src )
SET_PROPERTY( TARGET aqemu_guest_boot_test PROPERTY CXX_STANDARD 11 )
SET_PROPERTY( TARGET aqemu_guest_boot_test PROPERTY CXX_STANDARD_REQUIRED ON )
TARGET_LINK_LIBRARIES( aqemu_guest_boot_test Qt5::Core )

IF( WIN32 )
	TARGET_LINK_LIBRARIES( aqemu advapi32 ole32 shell32 dsound dbghelp )
	TARGET_COMPILE_OPTIONS( aqemu PRIVATE -g )
	IF( CMAKE_CXX_COMPILER_ID MATCHES "Clang" )
		TARGET_COMPILE_OPTIONS( aqemu PRIVATE -gcodeview )
		SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " -fuse-ld=lld -Wl,--pdb,${CMAKE_BINARY_DIR}/aqemu.pdb" )
	ENDIF()
ELSE()
	SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " -rdynamic" )
ENDIF()
IF( WIN32 )
	IF( AQEMU_ENABLE_CONSOLE )
		SET_TARGET_PROPERTIES( aqemu PROPERTIES WIN32_EXECUTABLE FALSE )
		IF( MSVC )
			SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " /SUBSYSTEM:CONSOLE" )
		ELSE()
			SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " -mconsole" )
		ENDIF()
		MESSAGE( STATUS "AQEMU Windows subsystem: CONSOLE" )
	ELSE()
		SET_TARGET_PROPERTIES( aqemu PROPERTIES WIN32_EXECUTABLE TRUE )
		IF( MSVC )
			SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " /SUBSYSTEM:WINDOWS" )
		ELSE()
			SET_PROPERTY( TARGET aqemu APPEND_STRING PROPERTY LINK_FLAGS " -mwindows" )
		ENDIF()
		MESSAGE( STATUS "AQEMU Windows subsystem: WINDOWS (no console window)" )
	ENDIF()
ENDIF()

# MSYS2 bin directories for this build's CPU.
# ARM64 builds use clangarm64. x64 builds use ucrt64, clang64, and mingw64.
# Mixing them puts the wrong libusb/libglib next to aqemu.exe and Windows
# refuses to start it.
FUNCTION( aqemu_msys_bin_dirs OUT_VAR )
	IF( CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64" )
		SET( _subs "clangarm64" )
		SET( _match "(^|[\\\\/])clangarm64([\\\\/]|$)" )
	ELSE()
		SET( _subs "ucrt64;clang64;mingw64" )
		SET( _match "(^|[\\\\/])(ucrt64|clang64|mingw64)([\\\\/]|$)" )
	ENDIF()

	SET( _dirs "" )
	FOREACH( _raw "$ENV{MSYSTEM_PREFIX}" "$ENV{MINGW_PREFIX}" )
		IF( _raw AND EXISTS "${_raw}/bin" )
			STRING( TOLOWER "${_raw}" _low )
			IF( _low MATCHES "${_match}" )
				LIST( APPEND _dirs "${_raw}/bin" )
			ENDIF()
		ENDIF()
	ENDFOREACH()
	SET( _root "" )
	IF( DEFINED ENV{MSYS2_ROOT} AND NOT "$ENV{MSYS2_ROOT}" STREQUAL "" )
		SET( _root "$ENV{MSYS2_ROOT}" )
	ELSEIF( DEFINED ENV{MSYSTEM_PREFIX} AND NOT "$ENV{MSYSTEM_PREFIX}" STREQUAL "" )
		GET_FILENAME_COMPONENT( _root "$ENV{MSYSTEM_PREFIX}" DIRECTORY )
	ELSEIF( EXISTS "C:/msys64" )
		SET( _root "C:/msys64" )
	ENDIF()
	IF( _root )
		FOREACH( _sub ${_subs} )
			IF( EXISTS "${_root}/${_sub}/bin" )
				LIST( APPEND _dirs "${_root}/${_sub}/bin" )
			ENDIF()
		ENDFOREACH()
	ENDIF()
	IF( _dirs )
		LIST( REMOVE_DUPLICATES _dirs )
	ENDIF()
	SET( ${OUT_VAR} "${_dirs}" PARENT_SCOPE )
ENDFUNCTION()

# Embedded VNC display
IF( NOT WITHOUT_EMBEDDED_DISPLAY )
	IF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/include/rfb/rfbclient.h" )
		TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE "${CMAKE_SOURCE_DIR}/third_party/libvnc-install/include" )
		IF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/zlib-install/include/zlib.h" )
			TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE "${CMAKE_SOURCE_DIR}/third_party/zlib-install/include" )
		ENDIF()
	ELSEIF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/libvnc_inc/rfb/rfbclient.h" )
		TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE "${CMAKE_SOURCE_DIR}/third_party/libvnc_inc" )
	ELSE()
		TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE ${LIBVNCCLIENT_INCLUDE_DIR} ${LIBVNCSERVER_INCLUDE_DIR} )
	ENDIF()
	TARGET_LINK_LIBRARIES( aqemu ${LIBVNCCLIENT_LIBRARIES} )
	# Static libvncclient needs zlib (and ws2_32 on Windows)
	IF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/zlib-install/lib/libzlibstatic.a" )
		TARGET_LINK_LIBRARIES( aqemu "${CMAKE_SOURCE_DIR}/third_party/zlib-install/lib/libzlibstatic.a" )
	ENDIF()
	IF( WIN32 )
		TARGET_LINK_LIBRARIES( aqemu ws2_32 )
		aqemu_msys_bin_dirs( _vnc_dirs )
		FOREACH( _vnc_dir ${_vnc_dirs} )
			IF( EXISTS "${_vnc_dir}/libvncclient.dll" )
				ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
					COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_vnc_dir}/libvncclient.dll" "$<TARGET_FILE_DIR:aqemu>"
					COMMENT "Bundle libvncclient.dll next to aqemu.exe"
				)
				BREAK()
			ENDIF()
		ENDFOREACH()
	ENDIF()
ENDIF( NOT WITHOUT_EMBEDDED_DISPLAY )

# Optional spice-client-glib (Qt paints frames; no GtkWidget embed)
# Windows (WinLibs UCRT): install MSYS2 ucrt64 packages and point pkg-config at them:
#   pacman -S mingw-w64-ucrt-x86_64-spice-gtk mingw-w64-ucrt-x86_64-pkgconf
#   set PKG_CONFIG_PATH=%MSYSTEM_PREFIX%/lib/pkgconfig
IF( AQEMU_WITH_SPICE_GTK )
	FIND_PACKAGE( PkgConfig REQUIRED )
	# Prefer glib-only module; fall back to spice-client-gtk-3.0 (pulls glib as dep)
	PKG_CHECK_MODULES( SPICE_GLIB spice-client-glib-2.0 )
	IF( NOT SPICE_GLIB_FOUND )
		PKG_CHECK_MODULES( SPICE_GLIB REQUIRED spice-client-gtk-3.0 )
	ENDIF()
	TARGET_INCLUDE_DIRECTORIES( aqemu PRIVATE ${SPICE_GLIB_INCLUDE_DIRS} )
	TARGET_COMPILE_OPTIONS( aqemu PRIVATE ${SPICE_GLIB_CFLAGS_OTHER} )
	# Link by absolute path — do NOT add MSYS2 lib/ via LINK_DIRECTORIES
	# (that pulls the wrong mingw CRT when building with WinLibs).
	SET( _spice_libs_abs "" )
	FOREACH( _l ${SPICE_GLIB_LIBRARIES} )
		IF( IS_ABSOLUTE "${_l}" )
			LIST( APPEND _spice_libs_abs "${_l}" )
		ELSE()
			SET( _fl "_spice_find_${_l}" )
			FIND_LIBRARY( ${_fl} NAMES "${_l}" PATHS ${SPICE_GLIB_LIBRARY_DIRS} NO_DEFAULT_PATH )
			IF( ${_fl} )
				LIST( APPEND _spice_libs_abs "${${_fl}}" )
			ELSE()
				LIST( APPEND _spice_libs_abs "${_l}" )
			ENDIF()
		ENDIF()
	ENDFOREACH()
	TARGET_LINK_LIBRARIES( aqemu ${_spice_libs_abs} )
	# New name + legacy alias used by existing #ifdefs
	ADD_DEFINITIONS( -DAQEMU_HAVE_SPICE_GLIB -DAQEMU_HAVE_SPICE_GTK )
	MESSAGE( STATUS "SPICE client (spice-client-glib) enabled" )

	IF( WIN32 )
		# Resolve ucrt64 bin dir from pkg-config -L flags or default MSYS2 path
		SET( _spice_bin_dir "" )
		FOREACH( _libdir ${SPICE_GLIB_LIBRARY_DIRS} )
			GET_FILENAME_COMPONENT( _cand "${_libdir}/../bin" ABSOLUTE )
			IF( EXISTS "${_cand}" )
				SET( _spice_bin_dir "${_cand}" )
				BREAK()
			ENDIF()
		ENDFOREACH()
		IF( _spice_bin_dir )
			STRING( TOLOWER "${_spice_bin_dir}" _spice_low )
			IF( CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64" )
				IF( NOT _spice_low MATCHES "(^|[\\\\/])clangarm64([\\\\/]|$)" )
					SET( _spice_bin_dir "" )
				ENDIF()
			ELSEIF( NOT _spice_low MATCHES "(^|[\\\\/])(ucrt64|clang64|mingw64)([\\\\/]|$)" )
				SET( _spice_bin_dir "" )
			ENDIF()
		ENDIF()
		IF( NOT _spice_bin_dir )
			aqemu_msys_bin_dirs( _spice_bins )
			LIST( LENGTH _spice_bins _spice_bin_count )
			IF( _spice_bin_count GREATER 0 )
				LIST( GET _spice_bins 0 _spice_bin_dir )
			ENDIF()
		ENDIF()
		IF( _spice_bin_dir )
			FILE( GLOB _spice_seed "${_spice_bin_dir}/libspice-client-glib-*.dll" )
			LIST( GET _spice_seed 0 _spice_seed_dll )
			GET_FILENAME_COMPONENT( _spice_seed_name "${_spice_seed_dll}" NAME )
			# Also seed QEMU's spice-server DLL (bundled QEMU is linked against it on Windows)
			SET( _spice_extra_seeds "${_spice_seed_name}" )
			IF( EXISTS "${_spice_bin_dir}/libspice-server-1.dll" )
				LIST( APPEND _spice_extra_seeds "libspice-server-1.dll" )
			ENDIF()
			FOREACH( _seed ${_spice_extra_seeds} )
				ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
					COMMAND ${CMAKE_COMMAND} -E echo "Copying SPICE runtime DLLs (seed ${_seed}) from ${_spice_bin_dir}"
					COMMAND powershell -NoProfile -ExecutionPolicy Bypass
						-File "${CMAKE_SOURCE_DIR}/resources/cmake/CopySpiceRuntime.ps1"
						-BinDir "${_spice_bin_dir}"
						-DestDir "$<TARGET_FILE_DIR:aqemu>"
						-SeedDll "${_seed}"
					COMMENT "Bundle SPICE runtime DLLs (${_seed})"
				)
			ENDFOREACH()
			MESSAGE( STATUS "Will copy SPICE DLLs from ${_spice_bin_dir} next to aqemu" )
		ELSE()
			MESSAGE( WARNING "SPICE enabled but could not locate a matching MSYS bin for DLL copy" )
		ENDIF()
	ENDIF( WIN32 )
ENDIF( AQEMU_WITH_SPICE_GTK )

# Bundle QEMU binaries + firmware share next to aqemu when requested
IF( AQEMU_BUNDLE_QEMU )
	IF( EXISTS "${AQEMU_QEMU_PREFIX}/bin" )
		SET( _qemu_bin_dir "${AQEMU_QEMU_PREFIX}/bin" )
	ELSEIF( EXISTS "${AQEMU_QEMU_PREFIX}" )
		SET( _qemu_bin_dir "${AQEMU_QEMU_PREFIX}" )
	ELSE()
		MESSAGE( WARNING "AQEMU_BUNDLE_QEMU set but AQEMU_QEMU_PREFIX not found: ${AQEMU_QEMU_PREFIX}" )
		SET( _qemu_bin_dir "" )
	ENDIF()
	IF( _qemu_bin_dir )
		# Every qemu-system-* (all softmmu targets) + qemu-img / helpers
		FILE( GLOB _qemu_bins
			"${_qemu_bin_dir}/qemu-system-*"
			"${_qemu_bin_dir}/qemu-img*"
			"${_qemu_bin_dir}/qemu-edid*"
			"${_qemu_bin_dir}/qemu-io*"
			"${_qemu_bin_dir}/qemu-nbd*"
			"${_qemu_bin_dir}/qemu-storage-daemon*"
		)
		LIST( LENGTH _qemu_bins _qemu_bin_count )
		IF( _qemu_bin_count LESS 4 )
			MESSAGE( WARNING "AQEMU_BUNDLE_QEMU: only ${_qemu_bin_count} QEMU tool(s) under ${_qemu_bin_dir} — expected every softmmu qemu-system-*. Rebuild with scripts/build_qemu_windows_msys.sh / build_qemu_linux.sh" )
		ENDIF()
		FOREACH( _qb ${_qemu_bins} )
			ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_qb}" "$<TARGET_FILE_DIR:aqemu>/"
				COMMENT "Bundle QEMU: ${_qb}"
			)
		ENDFOREACH()
		# Firmware tree is mandatory for Store/portable embedded sessions (-display none).
		SET( _qemu_share "" )
		IF( EXISTS "${AQEMU_QEMU_PREFIX}/share/bios-256k.bin" )
			SET( _qemu_share "${AQEMU_QEMU_PREFIX}/share" )
		ELSEIF( EXISTS "${AQEMU_QEMU_PREFIX}/share/qemu/bios-256k.bin" )
			SET( _qemu_share "${AQEMU_QEMU_PREFIX}/share/qemu" )
		ELSEIF( EXISTS "${_qemu_bin_dir}/share/bios-256k.bin" )
			SET( _qemu_share "${_qemu_bin_dir}/share" )
		ENDIF()
		IF( _qemu_share )
			ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_directory "${_qemu_share}" "$<TARGET_FILE_DIR:aqemu>/share"
				COMMENT "Bundle QEMU firmware share/ from ${_qemu_share}"
			)
			MESSAGE( STATUS "Will copy QEMU firmware share from ${_qemu_share}" )
		ELSE()
			MESSAGE( WARNING "AQEMU_BUNDLE_QEMU: no share/bios-256k.bin under ${AQEMU_QEMU_PREFIX} — embedded VMs will fail to start" )
		ENDIF()
		# Copy the QEMU prefix runtime DLLs after the SPICE copy. A vendor
		# Windows QEMU fails with STATUS_ENTRYPOINT_NOT_FOUND if MSYS2 replaces
		# its glib, pixman, or libstdc++ beside aqemu.exe.
		FILE( GLOB _qemu_dlls "${_qemu_bin_dir}/*.dll" )
		# MSYS2 fills only names the QEMU prefix does not already provide.
		IF( WIN32 )
			aqemu_msys_bin_dirs( _msys_bins )
			FOREACH( _cand_msys ${_msys_bins} )
				IF( EXISTS "${_cand_msys}" )
					FILE( GLOB _msys_dlls
						"${_cand_msys}/libslirp*.dll"
						"${_cand_msys}/libusb-1.0*.dll"
						"${_cand_msys}/libusbredir*.dll"
					)
					FOREACH( _msys_dll ${_msys_dlls} )
						GET_FILENAME_COMPONENT( _msys_dll_name "${_msys_dll}" NAME )
						IF( NOT EXISTS "${_qemu_bin_dir}/${_msys_dll_name}" )
							LIST( APPEND _qemu_dlls "${_msys_dll}" )
						ENDIF()
					ENDFOREACH()
				ENDIF()
			ENDFOREACH()
		ENDIF()
		FOREACH( _qd ${_qemu_dlls} )
			ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_qd}" "$<TARGET_FILE_DIR:aqemu>/"
				COMMENT "Bundle QEMU runtime DLL: ${_qd}"
			)
		ENDFOREACH()
		MESSAGE( STATUS "Will copy ${_qemu_bin_count} QEMU binary(ies) from ${_qemu_bin_dir} next to aqemu" )
	ENDIF()
ENDIF( AQEMU_BUNDLE_QEMU )

# Linux Reims and Apple SoC ELFs. First launch copies wsl/<arch>/ into the user's WSL.
IF( WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/third_party/wsl-qemu" )
	FILE( GLOB _wsl_elfs
		"${CMAKE_SOURCE_DIR}/third_party/wsl-qemu/*/qemu-system-reims3d"
		"${CMAKE_SOURCE_DIR}/third_party/wsl-qemu/*/qemu-system-applesoc"
	)
	FOREACH( _elf ${_wsl_elfs} )
		GET_FILENAME_COMPONENT( _wsl_arch "${_elf}" DIRECTORY )
		GET_FILENAME_COMPONENT( _wsl_arch "${_wsl_arch}" NAME )
		GET_FILENAME_COMPONENT( _wsl_name "${_elf}" NAME )
		ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/wsl/${_wsl_arch}"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				"${_elf}" "$<TARGET_FILE_DIR:aqemu>/wsl/${_wsl_arch}/${_wsl_name}"
			COMMENT "Bundle Linux WSL QEMU ${_wsl_arch}/${_wsl_name}"
		)
	ENDFOREACH()
ENDIF()

# OpenPartitionDxe.efi — LongQT OpenCore ISO enables it in config but omits the file.
IF( EXISTS "${CMAKE_SOURCE_DIR}/third_party/opencore/OpenPartitionDxe.efi" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/third_party/opencore/OpenPartitionDxe.efi"
			"$<TARGET_FILE_DIR:aqemu>/OpenPartitionDxe.efi"
		COMMENT "Bundle OpenPartitionDxe.efi for Intel macOS OpenCore patch"
	)
ENDIF()

# Reims GOP firmware: option ROM + OpenCore EFI driver + OSX-KVM OVMF when present.
IF( EXISTS "${CMAKE_SOURCE_DIR}/resources/reims-vgpu-gop.rom" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/share"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/resources/reims-vgpu-gop.rom"
			"$<TARGET_FILE_DIR:aqemu>/share/reims-vgpu-gop.rom"
		COMMENT "Bundle reims-vgpu-gop.rom for Reims UEFI GOP"
	)
ENDIF()
IF( EXISTS "${CMAKE_SOURCE_DIR}/resources/reims-vgpu-efi.efi" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/share"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/resources/reims-vgpu-efi.efi"
			"$<TARGET_FILE_DIR:aqemu>/share/reims-vgpu-efi.efi"
		COMMENT "Bundle reims-vgpu-efi.efi for OpenCore Drivers"
	)
ENDIF()
IF( EXISTS "${CMAKE_SOURCE_DIR}/resources/OVMF_CODE_4M.fd" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/share"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/resources/OVMF_CODE_4M.fd"
			"$<TARGET_FILE_DIR:aqemu>/share/OVMF_CODE_4M.fd"
		COMMENT "Bundle OSX-KVM OVMF_CODE_4M.fd for Intel/Reims macOS"
	)
ELSEIF( EXISTS "${CMAKE_SOURCE_DIR}/scripts/OSX-KVM/OVMF_CODE_4M.fd" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/share"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/scripts/OSX-KVM/OVMF_CODE_4M.fd"
			"$<TARGET_FILE_DIR:aqemu>/share/OVMF_CODE_4M.fd"
		COMMENT "Bundle OSX-KVM OVMF_CODE_4M.fd for Intel/Reims macOS"
	)
ENDIF()

# About → Links. The page is also in icons.qrc; this copy covers packages that
# ship the build directory without going through the Qt resource.
ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/docs"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/resources/docs/links.html"
		"$<TARGET_FILE_DIR:aqemu>/docs/links.html"
	COMMENT "Bundle docs/links.html for Help → About"
)

# Inferno extras (FS-patch scripts, tickets notes) next to aqemu.exe for GUI tools
ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aqemu>/extras/Inferno"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/apply-fs-patches-wsl.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/apply-fs-patches-wsl.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/apply-launchd-only-wsl.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/apply-launchd-only-wsl.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/install-app-wsl.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/install-app-wsl.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/ios-host.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/ios-host.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/ios-restore.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/ios-restore.sh"
	COMMAND ${CMAKE_COMMAND}
		-DSRC=${CMAKE_SOURCE_DIR}/extras/Inferno/host-tools
		-DDST=$<TARGET_FILE_DIR:aqemu>/extras/Inferno/host-tools
		-P ${CMAKE_SOURCE_DIR}/extras/Inferno/copy-host-tools.cmake
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/aqemu-register"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/aqemu-register"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/com.aqemu.register.plist"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/com.aqemu.register.plist"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/README.txt"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/README.txt"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/iOS_Installation.md"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/iOS_Installation.md"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/create_apticket.py"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/create_apticket.py"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/create_septicket.py"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/create_septicket.py"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/force_create_fs_partitions.c"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/force_create_fs_partitions.c"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/patch_idevicerestore_cfs.py"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/patch_idevicerestore_cfs.py"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/build_force_cfs.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/build_force_cfs.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/seed-root-gpt.py"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/seed-root-gpt.py"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/format-seed-apfs.sh"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/format-seed-apfs.sh"
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/extras/Inferno/wipe-ios-nvme.ps1"
		"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/wipe-ios-nvme.ps1"
	COMMENT "Bundle extras/Inferno scripts, ticket helpers, and iOS install guide"
)
# companion-bin (idevice* tools) for optional scp into the Ubuntu companion
IF( EXISTS "${CMAKE_SOURCE_DIR}/extras/Inferno/companion-bin" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${CMAKE_SOURCE_DIR}/extras/Inferno/companion-bin"
			"$<TARGET_FILE_DIR:aqemu>/extras/Inferno/companion-bin"
		COMMENT "Bundle extras/Inferno/companion-bin for Device Tools"
	)
ENDIF()


# Full QEMU -M catalog for New VM Wizard (Platform / Architecture paths)
IF( EXISTS "${CMAKE_SOURCE_DIR}/docs/qemu_machine_catalog.json" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			"${CMAKE_SOURCE_DIR}/docs/qemu_machine_catalog.json"
			"$<TARGET_FILE_DIR:aqemu>/qemu_machine_catalog.json"
		COMMENT "Bundle qemu_machine_catalog.json for New VM Wizard"
	)
	INSTALL( FILES "${CMAKE_SOURCE_DIR}/docs/qemu_machine_catalog.json"
		DESTINATION share/aqemu )
ENDIF()

# Per-architecture full QEMU probe catalogs (Main Window VM config panel)
IF( EXISTS "${CMAKE_SOURCE_DIR}/qemu_probe_full_v3" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory
			"$<TARGET_FILE_DIR:aqemu>/qemu_probe_full_v3"
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${CMAKE_SOURCE_DIR}/qemu_probe_full_v3"
			"$<TARGET_FILE_DIR:aqemu>/qemu_probe_full_v3"
		COMMENT "Bundle qemu_probe_full_v3 for full VM config option lists"
	)
	INSTALL( DIRECTORY "${CMAKE_SOURCE_DIR}/qemu_probe_full_v3/"
		DESTINATION share/aqemu/qemu_probe_full_v3
		FILES_MATCHING PATTERN "*.json" )
ENDIF()
IF( EXISTS "${CMAKE_SOURCE_DIR}/qemu_probe_full_v3_x64" )
	ADD_CUSTOM_COMMAND( TARGET aqemu POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory
			"$<TARGET_FILE_DIR:aqemu>/qemu_probe_full_v3_x64"
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${CMAKE_SOURCE_DIR}/qemu_probe_full_v3_x64"
			"$<TARGET_FILE_DIR:aqemu>/qemu_probe_full_v3_x64"
		COMMENT "Bundle qemu_probe_full_v3_x64 for x64 QEMU option lists"
	)
	INSTALL( DIRECTORY "${CMAKE_SOURCE_DIR}/qemu_probe_full_v3_x64/"
		DESTINATION share/aqemu/qemu_probe_full_v3_x64
		FILES_MATCHING PATTERN "*.json" )
ENDIF()

# Install files
INSTALL( TARGETS aqemu DESTINATION bin )

INSTALL( FILES ${qm_files} DESTINATION share/aqemu )

FILE( GLOB os_icons "${CMAKE_CURRENT_SOURCE_DIR}/resources/os_icons/*.*" )
INSTALL( FILES ${os_icons} DESTINATION share/aqemu/os_icons )

INSTALL( FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/bootsplash.bmp" DESTINATION share/aqemu )

FILE( GLOB os_templates "${CMAKE_CURRENT_SOURCE_DIR}/resources/os_templates/*.*")
INSTALL( FILES ${os_templates} DESTINATION share/aqemu/os_templates )

FILE( GLOB links "${CMAKE_CURRENT_SOURCE_DIR}/resources/docs/links.html" )
INSTALL( FILES ${links} DESTINATION share/aqemu/docs )

FILE( GLOB pixmaps "${CMAKE_CURRENT_SOURCE_DIR}/resources/menu_data/*.png" )
INSTALL( FILES ${pixmaps} DESTINATION share/pixmaps )
INSTALL( FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/menu_data/aqemu.png" DESTINATION share/icons/hicolor/48x48/apps )
INSTALL( FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/aqemu_16.png"
    DESTINATION share/icons/hicolor/16x16/apps RENAME aqemu.png )
INSTALL( FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/aqemu_22.png"
    DESTINATION share/icons/hicolor/22x22/apps RENAME aqemu.png )

FOREACH(res 16 22 24 32 48 64 128 256)
    IF(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/aqemu_tray_${res}.png")
        INSTALL( FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/aqemu_tray_${res}.png"
            DESTINATION "share/icons/hicolor/${res}x${res}/apps" RENAME aqemu-tray.png )
    ENDIF()
ENDFOREACH()

FILE( GLOB app_menu "${CMAKE_CURRENT_SOURCE_DIR}/resources/menu_data/aqemu.desktop" )
INSTALL( FILES ${app_menu} DESTINATION share/applications )

FILE( GLOB app_menu "${CMAKE_CURRENT_SOURCE_DIR}/resources/menu_data/aqemu.appdata.xml" )
INSTALL( FILES ${app_menu} DESTINATION share/appdata )

# Create docs .bz2 files
MACRO( create_docs _sources )
	FOREACH( curFile ${ARGN} )
		GET_FILENAME_COMPONENT( _in ${curFile} ABSOLUTE )
		GET_FILENAME_COMPONENT( _basename ${curFile} NAME )
		
		SET( _out ${CMAKE_CURRENT_SOURCE_DIR}/${_basename}.bz2 )
		
		ADD_CUSTOM_COMMAND( OUTPUT ${_out} COMMAND bzip2 ARGS -zkf9 ${_in} DEPENDS ${_in} )
		
		SET( ${_sources} ${${_sources}} ${_out} )
	ENDFOREACH( curFile )
ENDMACRO( create_docs )

IF( NOT WIN32 )
	CREATE_DOCS( docs_bz2 AUTHORS CHANGELOG README.md TODO )
	ADD_CUSTOM_TARGET( docs ALL DEPENDS ${docs_bz2} )
	INSTALL( FILES ${docs_bz2} DESTINATION share/doc/aqemu )
ENDIF( NOT WIN32 )

# Compress and install MAN page file
IF( NOT MAN_PAGE_COMPRESSOR )
	MESSAGE( STATUS "MAN page will be installed is not packed." )
ELSEIF( MAN_PAGE_COMPRESSOR STREQUAL "gzip" )
	SET( COMPRESSOR_SUFFIX gz )
ELSEIF( MAN_PAGE_COMPRESSOR STREQUAL "bzip2" )
	SET( COMPRESSOR_SUFFIX bz2 )
ELSEIF( MAN_PAGE_COMPRESSOR STREQUAL "lzma" )
	SET( COMPRESSOR_SUFFIX lzma )
ELSE( NOT MAN_PAGE_COMPRESSOR )
	MESSAGE( STATUS "${MAN_PAGE_COMPRESSOR} not supported!" )
	MESSAGE( FATAL_ERROR "Correct values: gzip, bzip2, lzma" )
ENDIF( NOT MAN_PAGE_COMPRESSOR )

# Compress MAN file?
IF( INSTALL_MAN )
	IF( COMPRESSOR_SUFFIX )
		# Find gzip, bzip or lzma
		FIND_PROGRAM( COMPRESSOR_BIN NAMES ${MAN_PAGE_COMPRESSOR} )
		
		IF( ${COMPRESSOR_BIN} MATCHES COMPRESSOR_BIN-NOTFOUND )
			MESSAGE( STATUS "${MAN_PAGE_COMPRESSOR} - NOT FOUND!" )
			MESSAGE( FATAL_ERROR "Please install ${MAN_PAGE_COMPRESSOR} package!" )
		ENDIF( ${COMPRESSOR_BIN} MATCHES COMPRESSOR_BIN-NOTFOUND )
		
		# Compress
		EXECUTE_PROCESS( OUTPUT_FILE ${aqemu_man_page}.${COMPRESSOR_SUFFIX}
						COMMAND "${COMPRESSOR_BIN}" -9
						INPUT_FILE ${aqemu_man_page}
						WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} )
		
		# Install MAN
		INSTALL( FILES ${CMAKE_SOURCE_DIR}/${aqemu_man_page}.${COMPRESSOR_SUFFIX} DESTINATION share/man/man1 )
	ELSE( COMPRESSOR_SUFFIX )
		MESSAGE( STATUS "MAN_PAGE_COMPRESSOR flag not set. Available values: gzip, bzip2, lzma" )
		MESSAGE( STATUS "Will be installed not compressed MAN pages" )
		
	ENDIF( COMPRESSOR_SUFFIX )
ENDIF( INSTALL_MAN )

# CPack Packaging Configuration
SET( CPACK_GENERATOR "DEB" )
SET( CPACK_PACKAGE_NAME "aqemu" )
SET( CPACK_PACKAGE_VERSION "${AQEMU_PROJECT_VERSION}" )
SET( CPACK_PACKAGE_CONTACT "chronic8000" )
SET( CPACK_PACKAGE_DESCRIPTION_SUMMARY "AQEMU is a graphical user interface for the QEMU emulator." )
SET( CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON )
INCLUDE( CPack )


