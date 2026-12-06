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
#include <QFileDialog>
#include <QGuiApplication>
#include <QScreen>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QToolButton>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QBoxLayout>
#include <QRadioButton>

#include "Advanced_Settings_Window.h"
#include "AQ_UI_Style.h"
#include "System_Info.h"
#include "Utils.h"
#include "WSL_Launch.h"
#include "WSL_Secure_Credentials.h"
#include "Emulator_Options_Window.h"
#include "First_Start_Wizard.h"
#include "Create_Template_Window.h"
#include "Settings_Widget.h"

Advanced_Settings_Window::Advanced_Settings_Window( QWidget *parent )
	: QDialog( parent )
{
	ui.setupUi( this );

	setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Preferred );
	// The helper deletes Tab_General's QGridLayout. ui.gridLayout is that
	// object; using it afterwards is a use-after-free inside Qt5Widgets
	// (Preferences crashes on ARM64 Windows, and sometimes on x64). New
	// sections go on the scroll page, which is what stays on screen.
	QWidget *generalPage = AQ_Make_Tab_Scrollable( ui.Tab_General );
	ui.gridLayout = nullptr;
	QBoxLayout *generalLay = generalPage
		? qobject_cast<QBoxLayout *>( generalPage->layout() ) : nullptr;

	auto add_to_general = [generalLay]( QWidget *w, bool at_top ) {
		if( ! generalLay || ! w )
			return;
		if( at_top )
		{
			generalLay->insertWidget( 0, w );
			return;
		}
		int at = generalLay->count();
		if( at > 0 )
		{
			QLayoutItem *last = generalLay->itemAt( at - 1 );
			if( last && last->spacerItem() )
				--at;
		}
		generalLay->insertWidget( at, w );
	};

    settings_widget = new Settings_Widget( ui.All_Tabs, QBoxLayout::TopToBottom, true, false );

	// QEMU source: built-in (portable) vs custom installation
	GB_QEMU_Source = nullptr;
	RB_QEMU_Built_In = nullptr;
	RB_QEMU_Custom = nullptr;
	Edit_QEMU_Custom_Path = nullptr;
	TB_QEMU_Custom_Browse = nullptr;
	TB_QEMU_Use_Built_In = nullptr;
	Label_QEMU_Built_In_Path = nullptr;
	{
		// Help sits above the group box so the frame/title never clips the edges.
		QLabel *help = new QLabel( tr(
			"Portable builds ship QEMU next to aqemu.exe — a separate install is optional. "
			"Or choose a custom folder that contains qemu-system-x86_64." ), ui.Tab_General );
		help->setWordWrap( true );
		help->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Minimum );
		help->setAlignment( Qt::AlignLeft | Qt::AlignTop );
		help->setContentsMargins( 2, 0, 2, 0 );

		GB_QEMU_Source = new QGroupBox( tr( "QEMU installation" ), ui.Tab_General );
		GB_QEMU_Source->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
		QVBoxLayout *srcLay = new QVBoxLayout( GB_QEMU_Source );
		srcLay->setContentsMargins( 12, 16, 12, 12 );
		srcLay->setSpacing( 8 );

		RB_QEMU_Built_In = new QRadioButton( tr( "Use built-in portable QEMU (recommended)" ) );
		RB_QEMU_System = new QRadioButton( tr( "Use system-installed QEMU" ) );
		RB_QEMU_Custom = new QRadioButton( tr( "Use a custom QEMU installation path" ) );
		srcLay->addWidget( RB_QEMU_Built_In );

		Label_QEMU_Built_In_Path = new QLabel();
		Label_QEMU_Built_In_Path->setWordWrap( true );
		Label_QEMU_Built_In_Path->setStyleSheet( QStringLiteral( "color: palette(mid);" ) );
		srcLay->addWidget( Label_QEMU_Built_In_Path );

		QHBoxLayout *applyLay = new QHBoxLayout();
		TB_QEMU_Use_Built_In = new QToolButton();
		TB_QEMU_Use_Built_In->setText( tr( "Apply built-in QEMU now" ) );
		applyLay->addWidget( TB_QEMU_Use_Built_In );
		applyLay->addStretch( 1 );
		srcLay->addLayout( applyLay );

		srcLay->addWidget( RB_QEMU_System );
		Label_QEMU_System_Path = new QLabel();
		Label_QEMU_System_Path->setWordWrap( true );
		Label_QEMU_System_Path->setStyleSheet( QStringLiteral( "color: palette(mid);" ) );
		srcLay->addWidget( Label_QEMU_System_Path );

		QHBoxLayout *applySysLay = new QHBoxLayout();
		TB_QEMU_Use_System = new QToolButton();
		TB_QEMU_Use_System->setText( tr( "Apply system QEMU now" ) );
		applySysLay->addWidget( TB_QEMU_Use_System );
		applySysLay->addStretch( 1 );
		srcLay->addLayout( applySysLay );

		srcLay->addWidget( RB_QEMU_Custom );
		QHBoxLayout *pathLay = new QHBoxLayout();
		pathLay->addWidget( new QLabel( tr( "QEMU folder:" ) ) );
		Edit_QEMU_Custom_Path = new QLineEdit();
		TB_QEMU_Custom_Browse = new QToolButton();
		TB_QEMU_Custom_Browse->setText( QStringLiteral( "..." ) );
		TB_QEMU_Custom_Browse->setToolTip( tr( "Browse for QEMU installation folder" ) );
		pathLay->addWidget( Edit_QEMU_Custom_Path, 1 );
		pathLay->addWidget( TB_QEMU_Custom_Browse );
		srcLay->addLayout( pathLay );

		if( generalLay )
		{
			generalLay->setContentsMargins( 8, 8, 8, 8 );
			generalLay->setSpacing( 8 );
		}

		QWidget *srcWrap = new QWidget( ui.Tab_General );
		srcWrap->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
		QVBoxLayout *wrapLay = new QVBoxLayout( srcWrap );
		wrapLay->setContentsMargins( 0, 4, 0, 0 );
		wrapLay->setSpacing( 6 );
		wrapLay->addWidget( help );
		wrapLay->addWidget( GB_QEMU_Source );
		// Row 0 of the old grid: full width, above the emulator table.
		add_to_general( srcWrap, true );

		const bool has_bundled = AQ_Has_Bundled_QEMU();
		const bool has_system = AQ_Has_System_QEMU();
		RB_QEMU_Built_In->setEnabled( has_bundled );
		TB_QEMU_Use_Built_In->setEnabled( has_bundled );
		if( has_bundled )
		{
			const QString bDir = AQ_Get_Bundled_QEMU_Dir();
			if( AQEMU_Path_Is_Install_Dir( bDir ) )
				Label_QEMU_Built_In_Path->setText( tr( "Using QEMU bundled with AQEMU" ) );
			else
				Label_QEMU_Built_In_Path->setText( tr( "Location: %1" ).arg( QDir::toNativeSeparators( bDir ) ) );
		}
		else
			Label_QEMU_Built_In_Path->setText( tr(
				"No built-in QEMU found next to aqemu. Use a system/custom installation, "
				"or reinstall the portable zip from GitHub Releases." ) );

		RB_QEMU_System->setEnabled( has_system );
		TB_QEMU_Use_System->setEnabled( has_system );
		if( has_system )
			Label_QEMU_System_Path->setText( tr( "Location: %1" ).arg( AQ_Get_System_QEMU_Dir() ) );
		else
			Label_QEMU_System_Path->setText( tr(
				"No system-installed QEMU found in standard directories (e.g. C:\\Program Files\\qemu or /usr/bin)." ) );

		const QString mode = AQ_Get_QEMU_Source_Mode();
		if( mode == QLatin1String( "bundled" ) && has_bundled )
			RB_QEMU_Built_In->setChecked( true );
		else if( mode == QLatin1String( "system" ) && has_system )
			RB_QEMU_System->setChecked( true );
		else if( ! has_bundled && has_system )
			RB_QEMU_System->setChecked( true );
		else if( has_bundled )
			RB_QEMU_Built_In->setChecked( true );
		else
			RB_QEMU_Custom->setChecked( true );

		const Emulator &def = Get_Default_Emulator();
		const bool saved_is_install = AQEMU_Path_Is_Install_Dir( def.Get_Path() );
		if( saved_is_install && has_bundled )
		{
			RB_QEMU_Built_In->setChecked( true );
			AQ_Set_QEMU_Source_Mode( QStringLiteral( "bundled" ) );
			Edit_QEMU_Custom_Path->clear();
		}
		else if( ! def.Get_Path().isEmpty() && ! saved_is_install )
			Edit_QEMU_Custom_Path->setText( QDir::toNativeSeparators( def.Get_Path() ) );
		else
			Edit_QEMU_Custom_Path->clear();

		connect( RB_QEMU_Built_In, SIGNAL(toggled(bool)), this, SLOT(On_QEMU_Source_Toggled(bool)) );
		connect( RB_QEMU_System, SIGNAL(toggled(bool)), this, SLOT(On_QEMU_Source_Toggled(bool)) );
		connect( RB_QEMU_Custom, SIGNAL(toggled(bool)), this, SLOT(On_QEMU_Source_Toggled(bool)) );
		connect( TB_QEMU_Custom_Browse, SIGNAL(clicked()), this, SLOT(On_QEMU_Custom_Browse_clicked()) );
		connect( TB_QEMU_Use_Built_In, SIGNAL(clicked()), this, SLOT(On_QEMU_Use_Built_In_clicked()) );
		connect( TB_QEMU_Use_System, SIGNAL(clicked()), this, SLOT(On_QEMU_Use_System_clicked()) );
		On_QEMU_Source_Toggled( true );
		Update_QEMU_Source_Banner();
	}

	// WSL / KVM launch (Windows host)
	CH_WSL_Launch_Enabled = nullptr;
	CB_WSL_Distro = nullptr;
	Edit_WSL_User = nullptr;
	Edit_WSL_Password = nullptr;
	CH_WSL_Remember_Password = nullptr;
	CB_WSL_Vulkan_Device = nullptr;
	CH_WSL_Reims_Host_Window = nullptr;
	Edit_WSL_Qemu_Binary = nullptr;
	Edit_WSL_AppleSoC_Binary = nullptr;
	Label_WSL_KVM_Status = nullptr;
	TB_WSL_Probe = nullptr;
#ifdef Q_OS_WIN32
	{
		QGroupBox *wslBox = new QGroupBox( tr( "WSL / KVM launch" ), ui.Tab_General );
		QVBoxLayout *wslLay = new QVBoxLayout( wslBox );
		CH_WSL_Launch_Enabled = new QCheckBox( tr( "Enable Launch via WSL/KVM (for Intel macOS and other VMs)" ) );
		CH_WSL_Launch_Enabled->setChecked( Settings.value( "WSL_Launch/Enabled", false ).toBool() );
		wslLay->addWidget( CH_WSL_Launch_Enabled );

		QHBoxLayout *distroLay = new QHBoxLayout();
		distroLay->addWidget( new QLabel( tr( "Distro:" ) ) );
		CB_WSL_Distro = new QComboBox();
		CB_WSL_Distro->setEditable( true );
		CB_WSL_Distro->addItem( "" );
		CB_WSL_Distro->addItems( WSL_Get_Installed_Distros() );
		const QString active_d = Settings.value( "WSL_Launch/Distro", "" ).toString();
		CB_WSL_Distro->setCurrentText( active_d );
		distroLay->addWidget( CB_WSL_Distro );
		wslLay->addLayout( distroLay );

		QHBoxLayout *userLay = new QHBoxLayout();
		userLay->addWidget( new QLabel( tr( "WSL Username:" ) ) );
		Edit_WSL_User = new QLineEdit( Settings.value( "WSL_Launch/Username", "" ).toString() );
		userLay->addWidget( Edit_WSL_User );
		wslLay->addLayout( userLay );

		QHBoxLayout *passLay = new QHBoxLayout();
		passLay->addWidget( new QLabel( tr( "WSL Password:" ) ) );
		Edit_WSL_Password = new QLineEdit();
		Edit_WSL_Password->setEchoMode( QLineEdit::Password );
		if( WSL_Has_Secure_Password() )
			Edit_WSL_Password->setPlaceholderText( tr( "Saved securely — enter to replace" ) );
		else
			Edit_WSL_Password->setPlaceholderText( tr( "Optional sudo fallback" ) );
		passLay->addWidget( Edit_WSL_Password );
		wslLay->addLayout( passLay );

		CH_WSL_Remember_Password = new QCheckBox(
			tr( "Remember password securely (Windows Credential Manager)" ) );
		CH_WSL_Remember_Password->setChecked(
			Settings.value( "WSL_Launch/Remember_Password", false ).toBool() && WSL_Has_Secure_Password() );
		CH_WSL_Remember_Password->setEnabled( WSL_Secure_Password_Available() );
		wslLay->addWidget( CH_WSL_Remember_Password );

		QHBoxLayout *vkLay = new QHBoxLayout();
		QLabel *vkLabel = new QLabel( tr( "Reims Vulkan GPU:" ) );
		vkLay->addWidget( vkLabel );
		CB_WSL_Vulkan_Device = new QComboBox();
		CB_WSL_Vulkan_Device->setEditable( true );
		CB_WSL_Vulkan_Device->addItem( tr( "Auto (first accelerated device)" ), QStringLiteral( "auto" ) );
		{
			const QStringList vk_gpus = WSL_List_Accelerated_Vulkan_GPUs( active_d );
			for( int i = 0; i < vk_gpus.size(); ++i )
				CB_WSL_Vulkan_Device->addItem( vk_gpus.at( i ), vk_gpus.at( i ) );
			if( vk_gpus.isEmpty() )
				CB_WSL_Vulkan_Device->addItem( tr( "(none — WSL only has llvmpipe)" ), QString() );
		}
		const QString saved_vk = Settings.value( "WSL_Launch/Vulkan_Device", "auto" ).toString();
		int vk_idx = CB_WSL_Vulkan_Device->findData( saved_vk );
		if( vk_idx < 0 )
			vk_idx = CB_WSL_Vulkan_Device->findText( saved_vk );
		if( vk_idx >= 0 )
			CB_WSL_Vulkan_Device->setCurrentIndex( vk_idx );
		else if( ! saved_vk.isEmpty() && saved_vk != QLatin1String( "auto" ) )
			CB_WSL_Vulkan_Device->setEditText( saved_vk );
		vkLay->addWidget( CB_WSL_Vulkan_Device );
		// Hidden until Reims ships (#42). Widgets stay so the saved value round-trips.
		vkLabel->setVisible( false );
		CB_WSL_Vulkan_Device->setVisible( false );
		wslLay->addLayout( vkLay );

		CH_WSL_Reims_Host_Window = new QCheckBox( tr(
			"Reims host window (experimental — can crash QEMU on Dozen/NVIDIA WSLg)" ) );
		CH_WSL_Reims_Host_Window->setChecked(
			Settings.value( "WSL_Launch/Reims_Host_Window", false ).toBool() );
		CH_WSL_Reims_Host_Window->setToolTip( tr(
			"Sets REIMS_VGPU_WINDOW=1.\n"
			"On Qualcomm this asks the Windows qemu-system-reims3d.exe for a native Vulkan window.\n"
			"On Intel/AMD/NVIDIA WSL it is a WSLg window. Mesa Dozen on NVIDIA WSLg often "
			"segfaults inside vkCreateDevice. Leave unchecked unless you are testing present. "
			"AQEMU's embedded viewer stays blank either way (-vga none)." ) );
		wslLay->addWidget( CH_WSL_Reims_Host_Window );
		CH_WSL_Reims_Host_Window->setVisible( false ); // Hidden until Reims ships (#42).

		QHBoxLayout *binLay = new QHBoxLayout();
		binLay->addWidget( new QLabel( tr( "QEMU binary in WSL:" ) ) );
		Edit_WSL_Qemu_Binary = new QLineEdit(
			Settings.value( "WSL_Launch/Qemu_Binary", "qemu-system-x86_64" ).toString() );
		binLay->addWidget( Edit_WSL_Qemu_Binary );
		wslLay->addLayout( binLay );

		QHBoxLayout *appleBinLay = new QHBoxLayout();
		appleBinLay->addWidget( new QLabel( tr( "Apple SoC binary in WSL:" ) ) );
		Edit_WSL_AppleSoC_Binary = new QLineEdit(
			Settings.value( "WSL_Launch/AppleSoC_Binary",
			                "/usr/local/bin/qemu-system-applesoc" ).toString() );
		appleBinLay->addWidget( Edit_WSL_AppleSoC_Binary );
		wslLay->addLayout( appleBinLay );

		QHBoxLayout *probeLay = new QHBoxLayout();
		TB_WSL_Probe = new QToolButton();
		TB_WSL_Probe->setText( tr( "Probe /dev/kvm" ) );
		Label_WSL_KVM_Status = new QLabel( tr( "Status: not probed" ) );
		probeLay->addWidget( TB_WSL_Probe );
		probeLay->addWidget( Label_WSL_KVM_Status, 1 );
		wslLay->addLayout( probeLay );

		QLabel *note = new QLabel( tr(
			"SPICE/QMP stay on 127.0.0.1 — requires WSL localhostForwarding.\n"
			"Apple SoC and Reims default to native Windows QEMU next to aqemu.exe. "
			"WSL is optional (Linux ELF, companion USB bridge, or Dozen fallback). "
			"KVM fixes prefer wsl -u root; an optional password can be saved in "
			"Windows Credential Manager (never AQEMU.ini).\n"
			"WSL Reims uses host Vulkan via WSLg D3D12 — if vulkaninfo only shows "
			"llvmpipe, install Mesa Dozen (dzn).\n"
			"Reims early boot: -display none + embedded VNC; avoid QEMU SDL/GTK on WSLg." ) );
		note->setWordWrap( true );
		wslLay->addWidget( note );

		// Below the emulator list (old grid rowCount), still inside the scroller.
		add_to_general( wslBox, false );

		connect( TB_WSL_Probe, SIGNAL(clicked()), this, SLOT(On_TB_WSL_Probe_clicked()) );
		connect( CB_WSL_Distro, SIGNAL(currentIndexChanged(int)), this, SLOT(On_CB_WSL_Distro_currentIndexChanged(int)) );
	}
#endif

	Edit_FW_Python = nullptr;
	Edit_FW_Pyimg4 = nullptr;
	Edit_FW_Img4 = nullptr;
	{
		QGroupBox *fwBox = new QGroupBox( tr( "iOS firmware tools" ), ui.Tab_General );
		QVBoxLayout *fwLay = new QVBoxLayout( fwBox );
		QLabel *fwHelp = new QLabel( tr(
			"Used by VM → Apple → iOS Firmware Tool. A path here is used when the file exists. "
			"Leave empty to search next to AQEMU, then the system PATH." ) );
		fwHelp->setWordWrap( true );
		fwLay->addWidget( fwHelp );

		auto add_fw_row = [this, fwLay]( const QString &label, const QString &key,
		                                 const QString &browse_title, QLineEdit **edit_out ) {
			QHBoxLayout *row = new QHBoxLayout();
			row->addWidget( new QLabel( label ) );
			QLineEdit *edit = new QLineEdit(
				Settings.value( key ).toString() );
			edit->setPlaceholderText( tr( "Empty = PATH" ) );
			QToolButton *browse = new QToolButton();
			browse->setText( QStringLiteral( "..." ) );
			browse->setToolTip( browse_title );
			row->addWidget( edit, 1 );
			row->addWidget( browse );
			fwLay->addLayout( row );
			*edit_out = edit;
			connect( browse, &QToolButton::clicked, this, [this, edit, browse_title]() {
				const QString start = edit->text().trimmed().isEmpty()
					? QString() : Get_Last_Dir_Path( edit->text() );
				const QString file = QFileDialog::getOpenFileName(
					this, browse_title, start,
#ifdef Q_OS_WIN32
					tr( "Executables (*.exe);;All Files (*)" )
#else
					tr( "All Files (*)" )
#endif
				);
				if( ! file.isEmpty() )
					edit->setText( QDir::toNativeSeparators( file ) );
			} );
		};

		add_fw_row( tr( "Python 3:" ), QStringLiteral( "Apple_SoC_Firmware/Python" ),
			tr( "Select Python 3 (python.exe or py.exe)" ), &Edit_FW_Python );
		add_fw_row( tr( "pyimg4:" ), QStringLiteral( "Apple_SoC_Firmware/pyimg4" ),
			tr( "Select pyimg4" ), &Edit_FW_Pyimg4 );
		add_fw_row( tr( "img4:" ), QStringLiteral( "Apple_SoC_Firmware/img4" ),
			tr( "Select img4 (img4lib)" ), &Edit_FW_Img4 );

		add_to_general( fwBox, false );
	}
	
	QHeaderView *hv = new QHeaderView( Qt::Vertical, ui.Emulators_Table );
	hv->setSectionResizeMode( QHeaderView::Fixed );
	ui.Emulators_Table->setVerticalHeader( hv );
	
	hv = new QHeaderView( Qt::Horizontal, ui.Emulators_Table );
	hv->setSectionResizeMode( QHeaderView::Stretch );
	ui.Emulators_Table->setHorizontalHeader( hv );
	
	// Minimum Size
	resize( minimumSizeHint().width(), minimumSizeHint().height() );
	
	// Execute Before Start QEMU
	ui.Edit_Before_Start_Command->setText( Settings.value("Run_Before_QEMU", "").toString() );
	
	// Execute After Stop QEMU
	ui.Edit_After_Stop_Command->setText( Settings.value("Run_After_QEMU", "").toString() );
	
	// Use Shared Folder For All Screenshots
	ui.CH_Screenshot_Folder->setChecked( Settings.value("Use_Screenshots_Folder", "no").toString() == "yes" );
	
	// Screenshots Shared Folder Path
	ui.Edit_Screenshot_Folder->setText( Settings.value("Screenshot_Folder_Path", "").toString() );
	
	// Screenshot save format
	QString fmt = Settings.value( "Screenshot_Save_Format", "PNG" ).toString();
	
	if( fmt == "PNG" ) ui.RB_Format_PNG->setChecked( true );
	else if( fmt == "JPEG" ) ui.RB_Format_Jpeg->setChecked( true );
	else ui.RB_Format_PPM->setChecked( true );
	
	// Jpeg Quality
	ui.HS_Jpeg_Quality->setValue( Settings.value("Jpeg_Quality", "75").toString().toInt() );
	
	// Additional CDROM
	int cdrom_count = Settings.value( "Additional_CDROM_Devices/Count", "0" ).toString().toInt();
	
	for( int ix = 0; ix < cdrom_count; ix++ )
	{
		ui.CDROM_List->addItem( Settings.value("Additional_CDROM_Devices/Device" + QString::number(ix), "").toString() );
	}
	
	// Information in Info Tab
//	ui.CH_Show_Tab_Info->setChecked( Settings.value("Info/Show_Tab_Info", "yes").toString() == "yes" );
	ui.CH_Show_QEMU_Args->setChecked( Settings.value("Info/Show_QEMU_Args", "no").toString() == "yes" );
	ui.CH_Show_Screenshot_in_Save_Mode->setChecked( Settings.value("Info/Show_Screenshot_in_Save_Mode", "no").toString() == "yes" );
	
	ui.CH_Machine_Details->setChecked( Settings.value("Info/Machine_Details", "yes").toString() == "yes" );
	
	ui.CH_Machine_Name->setChecked( Settings.value("Info/Machine_Name", "yes").toString() == "yes" );
	ui.CH_Machine_Accelerator->setChecked( Settings.value("Info/Machine_Accelerator", "yes").toString() == "yes" );
	ui.CH_Computer_Type->setChecked( Settings.value("Info/Computer_Type", "yes").toString() == "yes" );
	ui.CH_Machine_Type->setChecked( Settings.value("Info/Machine_Type", "no").toString() == "yes" );
	ui.CH_Boot_Priority->setChecked( Settings.value("Info/Boot_Priority", "yes").toString() == "yes" );
	ui.CH_CPU_Type->setChecked( Settings.value("Info/CPU_Type", "no").toString() == "yes" );
	ui.CH_Number_of_CPU->setChecked( Settings.value("Info/Number_of_CPU", "yes").toString() == "yes" );
	ui.CH_Video_Card->setChecked( Settings.value("Info/Video_Card", "yes").toString() == "yes" );
	ui.CH_Keyboard_Layout->setChecked( Settings.value("Info/Keyboard_Layout", "no").toString() == "yes" );
	
	ui.CH_Memory_Size->setChecked( Settings.value("Info/Memory_Size", "yes").toString() == "yes" );
	ui.CH_Use_Sound->setChecked( Settings.value("Info/Use_Sound", "yes").toString() == "yes" );
	
	ui.CH_Fullscreen->setChecked( Settings.value("Info/Fullscreen", "yes").toString() == "yes" );
	ui.CH_Snapshot->setChecked( Settings.value("Info/Snapshot", "yes").toString() == "yes" );
	ui.CH_Localtime->setChecked( Settings.value("Info/Localtime", "yes").toString() == "yes" );
	
	ui.CH_Show_FDD->setChecked( Settings.value("Info/Show_FDD", "yes").toString() == "yes" );
	ui.CH_Show_CD->setChecked( Settings.value("Info/Show_CD", "yes").toString() == "yes" );
	ui.CH_Show_HDD->setChecked( Settings.value("Info/Show_HDD", "yes").toString() == "yes" );
	
	ui.CH_Network_Cards->setChecked( Settings.value("Info/Network_Cards", "yes").toString() == "yes" );
	ui.CH_Redirections->setChecked( Settings.value("Info/Redirections", "no").toString() == "yes" );
	
	ui.CH_Serial_Port->setChecked( Settings.value("Info/Serial_Port", "yes").toString() == "yes" );
	ui.CH_Parallel_Port->setChecked( Settings.value("Info/Parallel_Port", "yes").toString() == "yes" );
	ui.CH_USB_Port->setChecked( Settings.value("Info/USB_Port", "yes").toString() == "yes" );
	
	ui.CH_Win2K_Hack->setChecked( Settings.value("Info/Win2K_Hack", "no").toString() == "yes" );
	ui.CH_RTC_TD_Hack->setChecked( Settings.value("Info/RTC_TD_Hack", "no").toString() == "yes" );
	ui.CH_No_Shutdown->setChecked( Settings.value("Info/No_Shutdown", "no").toString() == "yes" );
	ui.CH_No_Reboot->setChecked( Settings.value("Info/No_Reboot", "no").toString() == "yes" );
	ui.CH_Start_CPU->setChecked( Settings.value("Info/Start_CPU", "no").toString() == "yes" );
	ui.CH_Check_Boot_on_FDD->setChecked( Settings.value("Info/Check_Boot_on_FDD", "no").toString() == "yes" );
	ui.CH_ACPI->setChecked( Settings.value("Info/ACPI", "no").toString() == "yes" );
	ui.CH_Start_Date->setChecked( Settings.value("Info/Start_Date", "no").toString() == "yes" );
	
	ui.CH_No_Frame->setChecked( Settings.value("Info/No_Frame", "no").toString() == "yes" );
	ui.CH_Alt_Grab->setChecked( Settings.value("Info/Alt_Grab", "no").toString() == "yes" );
	ui.CH_No_Quit->setChecked( Settings.value("Info/No_Quit", "no").toString() == "yes" );
	ui.CH_Portrait->setChecked( Settings.value("Info/Portrait", "no").toString() == "yes" );
	ui.CH_Curses->setChecked( Settings.value("Info/Curses", "no").toString() == "yes" );
	ui.CH_Show_Cursor->setChecked( Settings.value("Info/Show_Cursor", "no").toString() == "yes" );
	ui.CH_Init_Graphical_Mode->setChecked( Settings.value("Info/Init_Graphical_Mode", "no").toString() == "yes" );
	
	ui.CH_ROM_File->setChecked( Settings.value("Info/ROM_File", "no").toString() == "yes" );
	ui.CH_MTDBlock->setChecked( Settings.value("Info/MTDBlock", "no").toString() == "yes" );
	ui.CH_SD_Image->setChecked( Settings.value("Info/SD_Image", "no").toString() == "yes" );
	ui.CH_PFlash->setChecked( Settings.value("Info/PFlash", "no").toString() == "yes" );
	
	ui.CH_Linux_Boot->setChecked( Settings.value("Info/Linux_Boot", "no").toString() == "yes" );
	ui.CH_VNC->setChecked( Settings.value("Info/VNC", "no").toString() == "yes" );
	ui.CH_SPICE->setChecked( Settings.value("Info/SPICE", "no").toString() == "yes" );
	
	// MAC Address Generation Mode
	ui.RB_MAC_Random->setChecked( Settings.value("MAC_Generation_Mode", "Model").toString() == "Random" );
	ui.RB_MAC_QEMU->setChecked( Settings.value("MAC_Generation_Mode", "Model").toString() == "QEMU_Segment" );
	ui.RB_MAC_Valid->setChecked( Settings.value("MAC_Generation_Mode", "Model").toString() == "Model" );
	
	// Save to Log File
	ui.CH_Log_Save_in_File->setChecked( Settings.value("Log/Save_In_File", "yes").toString() == "yes" );
	
	// Print In StdOut
#if defined(AQEMU_ENABLE_CONSOLE) || defined(DEBUG)
	const char *default_stdout_log = "yes";
#else
	const char *default_stdout_log = "no";
#endif
	ui.CH_Log_Print_in_STDIO->setChecked( Settings.value("Log/Print_In_STDOUT", default_stdout_log).toString() == "yes" );
	
	// Log File Path
	ui.Edit_Log_Path->setText( Settings.value("Log/Log_Path", AQEMU_Default_Log_Path()).toString() );
	
	// Save to AQEMU Log
	ui.CH_Log_Debug->setChecked( Settings.value("Log/Save_Debug", "no").toString() == "yes" );
	ui.CH_Log_Warning->setChecked( Settings.value("Log/Save_Warning", "yes").toString() == "yes" );
	ui.CH_Log_Error->setChecked( Settings.value("Log/Save_Error", "yes").toString() == "yes" );
	
	// QEMU-IMG Path
	ui.Edit_QEMU_IMG_Path->setText( Settings.value("QEMU-IMG_Path", "qemu-img").toString() );
	
	// First VNC Port for Embedded Display
	ui.SB_First_VNC_Port->setValue( Settings.value("First_VNC_Port", "5910").toString().toInt() );
	
	// QEMU Monitor Type
	#ifdef Q_OS_WIN32
	ui.RB_Monitor_STDIO->setEnabled( false );
	ui.RB_Monitor_TCP->setChecked( true );
	#else
	ui.RB_Monitor_TCP->setChecked( Settings.value("Emulator_Monitor_Type", "stdio").toString() == "tcp" );
	#endif
	ui.CB_Monitor_Hostname->setEditText( Settings.value("Emulator_Monitor_Hostname", "127.0.0.1").toString() );
	ui.SB_Monitor_Port->setValue( Settings.value("Emulator_Monitor_Port", Settings.value("Emulator_MonGitor_Port", 36000)).toInt() );

	// QEMU_AUDIO
	ui.CH_Audio_Default->setChecked( Settings.value("QEMU_AUDIO/Use_Default_Driver", "yes").toString() == "no" );
	
	// QEMU_AUDIO_DRV. Windows does not default to alsa. Linux still does
	// when Pulse and PipeWire are not there.
	for( int i = ui.CB_Host_Sound_System->count() - 1; i >= 0; --i )
	{
		if( ! AQ_Audio_Host_Can_Use( ui.CB_Host_Sound_System->itemText( i ) ) )
			ui.CB_Host_Sound_System->removeItem( i );
	}
	QString host_drv = Settings.value( "QEMU_AUDIO/QEMU_AUDIO_DRV", QString() ).toString().trimmed();
	if( ! AQ_Audio_Host_Can_Use( host_drv ) )
		host_drv = AQ_Pick_Host_Audio_Backend(
			AQ_Bundled_QEMU_Binary( QStringLiteral( "qemu-system-x86_64" ) ), QString() );
	const int host_drv_ix = ui.CB_Host_Sound_System->findText( host_drv );
	if( host_drv_ix >= 0 )
		ui.CB_Host_Sound_System->setCurrentIndex( host_drv_ix );
	else if( ! host_drv.isEmpty() && AQ_Audio_Host_Can_Use( host_drv ) )
		ui.CB_Host_Sound_System->setEditText( host_drv );
	
	// Tab USB
	ui.RB_USB_Style_device->setChecked( Settings.value("USB_Style", "device").toString() == "device" );
	
	QString usbID = Settings.value( "USB_ID_Style", "BusPath" ).toString();
	
	if( usbID == "BusAdd" )
		ui.RB_USB_ID_BusAddr->setChecked( true );
	else if( usbID == "VendorProduct" )
		ui.RB_USB_ID_VendorProduct->setChecked( true );
	else
		ui.RB_USB_ID_BusPath->setChecked( true );
	
	// Update emulators list
	if( Load_Emulators_Info() ) Update_Emulators_Info();

    ///////////////////////
    // Old Settings Window

	
	// Minimum Size
	resize( width(), minimumSizeHint().height() );
	
	// Emulator Control
	bool emul_show = Settings.value( "Show_Emulator_Control_Window", "yes" ).toString() == "yes";
	bool emul_vnc = Settings.value( "Use_VNC_Display", "no" ).toString() == "yes";
	bool emul_include = Settings.value( "Include_Emulator_Control", "yes" ).toString() == "yes";
	
	if( emul_show == true && emul_vnc == false && emul_include == false )
	{
		ui.RB_Emul_Show_Window->setChecked( true );
	}
	else if( emul_show == true && emul_vnc == true && emul_include == false )
	{
		ui.RB_Emul_Show_VNC->setChecked( true );
	}
	else if( emul_show == true && emul_vnc == false && emul_include == true )
	{
		ui.RB_Emul_Show_In_Main_Window->setChecked( true );
	}
	else if( emul_show == true && emul_vnc == true && emul_include == true )
	{
		ui.RB_Emul_Show_VNC_In_Main_Window->setChecked( true );
	}
	else if( emul_show == false && emul_vnc == false && emul_include == false )
	{
		ui.RB_Emul_No_Show->setChecked( true );
	}
	
#ifndef VNC_DISPLAY
	ui.RB_Emul_Show_VNC->setEnabled( false );
	ui.RB_Emul_Show_VNC_In_Main_Window->setEnabled( false );
	
	if( ui.RB_Emul_Show_VNC->isChecked() ) ui.RB_Emul_Show_Window->setChecked( true );
	else if( ui.RB_Emul_Show_VNC_In_Main_Window->isChecked() ) ui.RB_Emul_Show_In_Main_Window->setChecked( true );
#endif
	
	// Virtual Machines Folder
	#ifdef Q_OS_WIN32
	ui.Edit_VM_Folder->setText( QDir::toNativeSeparators(
		Settings.value( "VM_Directory", AQEMU_Default_VM_Directory() ).toString() ) );
	#else
	ui.Edit_VM_Folder->setText( QDir::toNativeSeparators(Settings.value("VM_Directory", QDir::homePath() + "/.aqemu/").toString()) );
	#endif
	
	// Use New Emulator Control Removable Device Menu
	ui.CH_Use_New_Device_Changer->setChecked( Settings.value("Use_New_Device_Changer", "no").toString() == "yes" );
	
	const QString saved_lang = Settings.value( "Language", "en" ).toString();
	const QStringList catalogs = AQ_List_Translation_Catalogs();
	for( int dd = 0; dd < catalogs.count(); ++dd )
	{
		ui.CB_Language->addItem( AQ_Translation_Display_Name( catalogs.at( dd ) ), catalogs.at( dd ) );
		if( catalogs.at( dd ) == saved_lang )
			ui.CB_Language->setCurrentIndex( dd + 1 ); // First item English
	}
	
	// VM Icons Size
	switch( Settings.value("VM_Icons_Size", "48").toInt() )
	{
		case 16:
			ui.CB_VM_Icons_Size->setCurrentIndex( 0 );
			break;
			
		case 24:
			ui.CB_VM_Icons_Size->setCurrentIndex( 1 );
			break;
		
		case 32:
			ui.CB_VM_Icons_Size->setCurrentIndex( 2 );
			break;
			
		case 48:
			ui.CB_VM_Icons_Size->setCurrentIndex( 3 );
			break;
			
		case 64:
			ui.CB_VM_Icons_Size->setCurrentIndex( 4 );
			break;
			
		default:
			ui.CB_VM_Icons_Size->setCurrentIndex( 3 );
			break;
	}
	
	// Screenshot for OS Logo
	ui.CH_Screenshot_for_OS_Logo->setChecked( Settings.value("Use_Screenshot_for_OS_Logo", "yes").toString() == "yes" );
	ui.CH_Show_Boot_Logo->setChecked( Settings.value( "Show_Boot_Logo", "yes" ).toString() != "no" );
	ui.CH_Confirm_On_Exit->setChecked( Settings.value( "Confirm_On_Exit", "yes" ).toString() != "no" );

	ui.CH_Minimize_To_Tray->setChecked( Settings.value( "Minimize_To_Tray", "yes" ).toString() == "yes" );
	
	Load_Templates();
	
	connect( ui.RB_Emul_Show_VNC, SIGNAL(toggled(bool)),
			 this, SLOT(VNC_Warning(bool)) );
	
	connect( ui.RB_Emul_Show_VNC_In_Main_Window, SIGNAL(toggled(bool)),
			 this, SLOT(VNC_Warning(bool)) );
	
	connect( ui.CB_Language, SIGNAL(currentIndexChanged(int)),
			 this, SLOT(CB_Language_currentIndexChanged(int)) );

	if( settings_widget )
		AQ_Make_Tab_Scrollable( settings_widget );

	const QRect scr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->availableGeometry() : QRect( 0, 0, 1024, 768 );
	const int target_w = qMax( 950, static_cast<int>( scr.width() * 0.70 ) );
	const int target_h = qMin( scr.height() - 100, static_cast<int>( scr.height() * 0.75 ) );
	resize( target_w, target_h );
	setMaximumHeight( target_h );
}

Advanced_Settings_Window::~Advanced_Settings_Window()
{
    delete settings_widget;
}

void Advanced_Settings_Window::Load_Templates()
{
	QList<QString> all_templates = Get_Templates_List();
	
	ui.CB_Default_VM_Template->clear();
	
	for( int ix = 0; ix < all_templates.count(); ++ix )
	{
		QFileInfo tmp_info = QFileInfo( all_templates[ix] );
		ui.CB_Default_VM_Template->addItem( tmp_info.completeBaseName() );
	}
	
	// no items found
	if( ui.CB_Default_VM_Template->count() < 1 )
	{
		AQDebug( "Advanced_Settings_Window::Load_Templates()", "No templates found in template directories" );
	}
	else
	{
		// Find default template
		for( int ix = 0; ix < ui.CB_Default_VM_Template->count(); ++ix )
		{
			if( ui.CB_Default_VM_Template->itemText(ix) == Settings.value("Default_VM_Template", "Linux 2.6").toString() )
			{
				ui.CB_Default_VM_Template->setCurrentIndex( ix );
			}
		}
	}
}


void Advanced_Settings_Window::on_Button_Create_Template_from_VM_clicked()
{
    Create_Template_Window *templ_win = new Create_Template_Window(this);
	
	if( templ_win->exec() == QDialog::Accepted )
	{
		Load_Templates();
		QMessageBox::information( this, tr("Information"), tr("New template was created!") );
	}
	
	delete templ_win;
}

void Advanced_Settings_Window::on_TB_VM_Folder_clicked()
{
	QString folder = QFileDialog::getExistingDirectory( this, tr("Set your VM folder"),
														Get_Last_Dir_Path(ui.Edit_VM_Folder->text()) );
	
	if( ! folder.isEmpty() )
	{
		if( ! (folder.endsWith("/") || folder.endsWith("\\")) )
			folder += "/";
		
		ui.Edit_VM_Folder->setText( QDir::toNativeSeparators(folder) );
	}
}

void Advanced_Settings_Window::CB_Language_currentIndexChanged( int index )
{
	if( Settings.value("Show_Language_Warning", "yes").toString() == "yes" )
	{
		if( QMessageBox::information(this, tr("Information"),
			tr("Language will set after restarting AQEMU\nShow this message in future?"),
			QMessageBox::Yes | QMessageBox::No) == QMessageBox::No )
		{
			Settings.setValue( "Show_Language_Warning", "no" );
		}
	}
}

void Advanced_Settings_Window::CB_Icons_Theme_currentIndexChanged( int index )
{
	if( Settings.value("Show_Icons_Theme_Warning", "yes").toString() == "yes" )
	{
		if( QMessageBox::information(this, tr("Information"),
			tr("Icons theme be set after restart AQEMU\nShow this message in future?"),
			QMessageBox::Yes | QMessageBox::No) == QMessageBox::No )
		{
			Settings.setValue( "Show_Icons_Theme_Warning", "no" );
		}
	}
}


void Advanced_Settings_Window::VNC_Warning( bool state )
{
	if( ! state ) return;
	
	if( Settings.value("Show_VNC_Warning", "yes").toString() == "yes" )
	{
		if( QMessageBox::information(this, tr("Information"),
			tr("Support for this feature is not complete! If there is no picture, open VM → Tools → Show Emulator Control and click \"View → Reinit VNC\".\nShow This Message Again?"),
			QMessageBox::Yes | QMessageBox::No) == QMessageBox::No )
		{
			Settings.setValue( "Show_VNC_Warning", "no" );
		}
	}
}

void Advanced_Settings_Window::done(int r)
{
    if ( r == QDialog::Accepted )
    {
	    // Persist QEMU source preference and apply path if needed
	    if( RB_QEMU_Built_In && RB_QEMU_Built_In->isChecked() && AQ_Has_Bundled_QEMU() )
	    {
		    AQ_Set_QEMU_Source_Mode( QStringLiteral( "bundled" ) );
		    if( ! AQ_Apply_QEMU_Dir_As_Default_Emulator(
				    AQ_Get_Bundled_QEMU_Dir(), tr( "Built-in QEMU" ) ) )
		    {
			    AQGraphic_Warning( tr( "QEMU" ),
				    tr( "Could not configure the built-in QEMU. Check that "
					"qemu-system-*.exe exists next to aqemu.exe." ) );
			    return;
		    }
		    Load_Emulators_Info();
		    Update_Emulators_Info();
		    ui.Edit_QEMU_IMG_Path->setText( Settings.value( "QEMU-IMG_Path", "" ).toString() );
	    }
	    else if( RB_QEMU_System && RB_QEMU_System->isChecked() && AQ_Has_System_QEMU() )
	    {
		    AQ_Set_QEMU_Source_Mode( QStringLiteral( "system" ) );
		    if( ! AQ_Apply_QEMU_Dir_As_Default_Emulator(
				    AQ_Get_System_QEMU_Dir(), tr( "System QEMU" ) ) )
		    {
			    AQGraphic_Warning( tr( "QEMU" ),
				    tr( "Could not configure the system-installed QEMU." ) );
			    return;
		    }
		    Load_Emulators_Info();
		    Update_Emulators_Info();
		    ui.Edit_QEMU_IMG_Path->setText( Settings.value( "QEMU-IMG_Path", "" ).toString() );
	    }
	    else if( RB_QEMU_Custom && RB_QEMU_Custom->isChecked() )
	    {
		    AQ_Set_QEMU_Source_Mode( QStringLiteral( "custom" ) );
		    const QString custom = Edit_QEMU_Custom_Path
			    ? Edit_QEMU_Custom_Path->text().trimmed() : QString();
		    if( ! custom.isEmpty() )
		    {
			    if( ! AQ_Apply_QEMU_Dir_As_Default_Emulator( custom, tr( "Custom QEMU" ) ) )
			    {
				    AQGraphic_Warning( tr( "QEMU" ),
					    tr( "No qemu-system-* binaries found in:\n%1" ).arg( custom ) );
				    return;
			    }
			    Load_Emulators_Info();
			    Update_Emulators_Info();
			    ui.Edit_QEMU_IMG_Path->setText( Settings.value( "QEMU-IMG_Path", "" ).toString() );
		    }
	    }

	    if( ! Save_Emulators_Info() )
		    return;

#ifdef Q_OS_WIN32
	    if( CH_WSL_Launch_Enabled )
	    {
		    const QString wsl_user = Edit_WSL_User ? Edit_WSL_User->text().trimmed() : QString();
		    if( ! wsl_user.isEmpty() && ! WSL_Is_Valid_Username( wsl_user ) )
		    {
			    AQGraphic_Warning( tr( "WSL" ),
				    tr( "WSL username may only contain letters, digits, underscore, and hyphen." ) );
			    return;
		    }
		    Settings.setValue( "WSL_Launch/Enabled", CH_WSL_Launch_Enabled->isChecked() );
		    Settings.setValue( "WSL_Launch/Distro", CB_WSL_Distro ? CB_WSL_Distro->currentText().trimmed() : QString() );
		    Settings.setValue( "WSL_Launch/Username", WSL_Sanitize_Username( wsl_user ) );
		    // Never persist WSL sudo passwords in AQEMU.ini.
		    Settings.remove( "WSL_Launch/Password" );

		    if( CH_WSL_Remember_Password && CH_WSL_Remember_Password->isChecked()
		        && WSL_Secure_Password_Available() )
		    {
			    const QString pass = Edit_WSL_Password ? Edit_WSL_Password->text() : QString();
			    if( ! pass.isEmpty() )
			    {
				    if( ! WSL_Save_Secure_Password( WSL_Sanitize_Username( wsl_user ), pass ) )
				    {
					    AQGraphic_Warning( tr( "WSL" ),
						    tr( "Could not save the password to Windows Credential Manager." ) );
					    return;
				    }
			    }
			    else if( ! WSL_Has_Secure_Password() )
			    {
				    AQGraphic_Warning( tr( "WSL" ),
					    tr( "Enter a password to remember, or uncheck Remember password." ) );
				    return;
			    }
			    Settings.setValue( "WSL_Launch/Remember_Password", true );
		    }
		    else
		    {
			    WSL_Clear_Secure_Password();
			    Settings.setValue( "WSL_Launch/Remember_Password", false );
		    }

		    Settings.setValue( "WSL_Launch/Qemu_Binary",
			    Edit_WSL_Qemu_Binary ? Edit_WSL_Qemu_Binary->text().trimmed() : QStringLiteral( "qemu-system-x86_64" ) );
		    Settings.setValue( "WSL_Launch/AppleSoC_Binary",
			    Edit_WSL_AppleSoC_Binary ? Edit_WSL_AppleSoC_Binary->text().trimmed()
			                           : QStringLiteral( "/usr/local/bin/qemu-system-applesoc" ) );
		    {
			    QString vk = QStringLiteral( "auto" );
			    if( CB_WSL_Vulkan_Device )
			    {
				    const QVariant data = CB_WSL_Vulkan_Device->currentData();
				    if( data.isValid() && ! data.toString().isEmpty() )
					    vk = data.toString();
				    else
					    vk = CB_WSL_Vulkan_Device->currentText().trimmed();
			    }
			    if( vk.isEmpty() )
				    vk = QStringLiteral( "auto" );
			    Settings.setValue( "WSL_Launch/Vulkan_Device", vk );
			    WSL_Set_Preferred_Vulkan_Device( vk == QLatin1String( "auto" ) ? QString() : vk );
		    }
		    Settings.setValue( "WSL_Launch/Reims_Host_Window",
			    CH_WSL_Reims_Host_Window && CH_WSL_Reims_Host_Window->isChecked() );
		    WSL_Clear_Probe_Cache();
	    }
#endif
	    if( Edit_FW_Python )
		    Settings.setValue( "Apple_SoC_Firmware/Python", Edit_FW_Python->text().trimmed() );
	    if( Edit_FW_Pyimg4 )
		    Settings.setValue( "Apple_SoC_Firmware/pyimg4", Edit_FW_Pyimg4->text().trimmed() );
	    if( Edit_FW_Img4 )
		    Settings.setValue( "Apple_SoC_Firmware/img4", Edit_FW_Img4->text().trimmed() );
	    // Execute Before Start QEMU
	    Settings.setValue( "Run_Before_QEMU", ui.Edit_Before_Start_Command->text() );
	
	    // Execute After Stop QEMU
	    Settings.setValue( "Run_After_QEMU", ui.Edit_After_Stop_Command->text() );
	
	    // Use Shared Folder For All Screenshots
	    if( ui.CH_Screenshot_Folder->isChecked() )
	    {
		    Settings.setValue( "Use_Screenshots_Folder", "yes" );
		
		    QDir dir; // For Check on valid
		
		    // Screenshots Shared Folder Path
		    if( dir.exists(ui.Edit_Screenshot_Folder->text()) )
		    {
			    Settings.setValue( "Screenshot_Folder_Path", ui.Edit_Screenshot_Folder->text() );
		    }
		    else
		    {
			    AQGraphic_Warning( tr("Invalid Value!"), tr("Shared screenshot folder doesn't exist!") );
			    return;
		    }
	    }
	    else
	    {
		    Settings.setValue( "Use_Screenshots_Folder", "no" );
		
		    // Screenshots Shared Folder Path
		    Settings.setValue( "Screenshot_Folder_Path", ui.Edit_Screenshot_Folder->text() );
	    }
	
	    // Screenshot save format
	    if( ui.RB_Format_PNG->isChecked() ) Settings.setValue( "Screenshot_Save_Format", "PNG" );
	    else if( ui.RB_Format_Jpeg->isChecked() ) Settings.setValue( "Screenshot_Save_Format", "JPEG" );
	    else Settings.setValue( "Screenshot_Save_Format", "PPM" );
	
	    // Jpeg Quality
	    Settings.setValue( "Jpeg_Quality", QString::number(ui.HS_Jpeg_Quality->value()) );
	
	    // Additional CDROM
	    int old_count = Settings.value( "Additional_CDROM_Devices/Count", "0" ).toString().toInt();
	
	    if( old_count > ui.CDROM_List->count() )
	    {
		    // Delete Old Items
		    for( int dx = ui.CDROM_List->count()-1; dx < old_count; dx++ )
		    {
			    Settings.remove( "Additional_CDROM_Devices/Device" + QString::number(dx) );
		    }
	    }
	
	    Settings.setValue( "Additional_CDROM_Devices/Count", QString::number(ui.CDROM_List->count()) );
	
	    for( int ix = 0; ix < ui.CDROM_List->count(); ix++ )
	    {
		    Settings.setValue( "Additional_CDROM_Devices/Device" + QString::number(ix), ui.CDROM_List->item(ix)->text() );
	    }
	
    //	Settings.setValue( "Info/Show_Tab_Info", ui.CH_Show_Tab_Info->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Show_QEMU_Args", ui.CH_Show_QEMU_Args->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Show_Screenshot_in_Save_Mode", ui.CH_Show_Screenshot_in_Save_Mode->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Machine_Details", ui.CH_Machine_Details->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Machine_Name", ui.CH_Machine_Name->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Machine_Accelerator", ui.CH_Machine_Accelerator->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Computer_Type", ui.CH_Computer_Type->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Machine_Type", ui.CH_Machine_Type->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Boot_Priority", ui.CH_Boot_Priority->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/CPU_Type", ui.CH_CPU_Type->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Number_of_CPU", ui.CH_Number_of_CPU->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Video_Card", ui.CH_Video_Card->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Keyboard_Layout", ui.CH_Keyboard_Layout->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Memory_Size", ui.CH_Memory_Size->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Use_Sound", ui.CH_Use_Sound->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Fullscreen", ui.CH_Fullscreen->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Snapshot", ui.CH_Snapshot->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Localtime", ui.CH_Localtime->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Show_FDD", ui.CH_Show_FDD->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Show_CD", ui.CH_Show_CD->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Show_HDD", ui.CH_Show_HDD->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Network_Cards", ui.CH_Network_Cards->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Redirections", ui.CH_Redirections->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Serial_Port", ui.CH_Serial_Port->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Parallel_Port", ui.CH_Parallel_Port->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/USB_Port", ui.CH_USB_Port->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Win2K_Hack", ui.CH_Win2K_Hack->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/RTC_TD_Hack", ui.CH_RTC_TD_Hack->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/No_Shutdown",  ui.CH_No_Shutdown->isChecked()? "yes" : "no" );
	    Settings.setValue( "Info/No_Reboot", ui.CH_No_Reboot->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Start_CPU", ui.CH_Start_CPU->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Check_Boot_on_FDD", ui.CH_Check_Boot_on_FDD->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/ACPI", ui.CH_ACPI->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Start_Date", ui.CH_Start_Date->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/No_Frame", ui.CH_No_Frame->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Alt_Grab", ui.CH_Alt_Grab->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/No_Quit", ui.CH_No_Quit->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Portrait", ui.CH_Portrait->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Curses", ui.CH_Curses->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Show_Cursor", ui.CH_Show_Cursor->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/Init_Graphical_Mode", ui.CH_Init_Graphical_Mode->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/ROM_File", ui.CH_ROM_File->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/MTDBlock", ui.CH_MTDBlock->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/SD_Image", ui.CH_SD_Image->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/PFlash", ui.CH_PFlash->isChecked() ? "yes" : "no" );
	
	    Settings.setValue( "Info/Linux_Boot", ui.CH_Linux_Boot->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/VNC", ui.CH_VNC->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Info/SPICE", ui.CH_SPICE->isChecked() ? "yes" : "no" );
	
	    // MAC Address Generation Mode
	    if( ui.RB_MAC_Random->isChecked() ) Settings.setValue( "MAC_Generation_Mode", "Random" );
	    else if( ui.RB_MAC_QEMU->isChecked() ) Settings.setValue( "MAC_Generation_Mode", "QEMU_Segment" );
	    else if( ui.RB_MAC_Valid->isChecked() ) Settings.setValue( "MAC_Generation_Mode", "Model" );
	
	    // Save to Log File
	    if( ui.CH_Log_Save_in_File->isChecked() ) Settings.setValue( "Log/Save_In_File", "yes" );
	    else Settings.setValue( "Log/Save_In_File", "no" );
	
	    // Print In StdOut
	    if( ui.CH_Log_Print_in_STDIO->isChecked() ) Settings.setValue( "Log/Print_In_STDOUT", "yes" );
	    else Settings.setValue( "Log/Print_In_STDOUT", "no" );
	
	    // Log File Path
	    Settings.setValue( "Log/Log_Path", ui.Edit_Log_Path->text() );
	
	    // Save to AQEMU Log
	    if( ui.CH_Log_Debug->isChecked() ) Settings.setValue( "Log/Save_Debug", "yes" );
	    else Settings.setValue( "Log/Save_Debug", "no" );
	
	    if( ui.CH_Log_Warning->isChecked() ) Settings.setValue( "Log/Save_Warning", "yes" );
	    else Settings.setValue( "Log/Save_Warning", "no" );
	
	    if( ui.CH_Log_Error->isChecked() ) Settings.setValue( "Log/Save_Error", "yes" );
	    else Settings.setValue( "Log/Save_Error", "no" );
	
	    // QEMU-IMG Path
	    Settings.setValue( "QEMU-IMG_Path", ui.Edit_QEMU_IMG_Path->text() );
	
	    // QEMU_AUDIO
	    if( ui.CH_Audio_Default->isChecked() )
		    Settings.setValue( "QEMU_AUDIO/Use_Default_Driver", "no" );
	    else
		    Settings.setValue( "QEMU_AUDIO/Use_Default_Driver", "yes" );
	
	    // QEMU_AUDIO_DRV. A stored Linux name is not written back on Windows.
	    QString host_drv_save = ui.CB_Host_Sound_System->currentText().trimmed();
	    if( ! AQ_Audio_Host_Can_Use( host_drv_save ) )
		    host_drv_save = AQ_Pick_Host_Audio_Backend(
			    AQ_Bundled_QEMU_Binary( QStringLiteral( "qemu-system-x86_64" ) ), QString() );
	    Settings.setValue( "QEMU_AUDIO/QEMU_AUDIO_DRV", host_drv_save );
	
	// First VNC Port for Embedded Display
	    Settings.setValue( "First_VNC_Port", QString::number(ui.SB_First_VNC_Port->value()) );

	    // Embedded session (headless QEMU inside AQEMU)
	    // Keep prior value if widgets absent; default is set in Main_Window.
	    if( ! Settings.contains( "Embedded_Session" ) )
		    Settings.setValue( "Embedded_Session", "yes" );
	    if( ! Settings.contains( "Embedded_Display_Backend" ) )
		    Settings.setValue( "Embedded_Display_Backend", "spice" );
#if defined(AQEMU_HAVE_SPICE_GLIB) || defined(AQEMU_HAVE_SPICE_GTK)
	    Settings.setValue( "Embedded_Display_Backend", "spice" );
#endif
	
	    // QEMU Monitor Type
	    #ifdef Q_OS_WIN32
	    Settings.setValue( "Emulator_Monitor_Type", "tcp" );
	    #else
	    Settings.setValue( "Emulator_Monitor_Type", ui.RB_Monitor_TCP->isChecked() ? "tcp" : "stdio" );
	    #endif
	    Settings.setValue( "Emulator_Monitor_Hostname", ui.CB_Monitor_Hostname->currentText() );
	    Settings.setValue( "Emulator_Monitor_Port", ui.SB_Monitor_Port->value() );
	
	    // USB	
	    if( ui.RB_USB_Style_device->isChecked() )
		    Settings.setValue( "USB_Style", "device" );
	    else
		    Settings.setValue( "USB_Style", "usbdevice" );
	
	    if( ui.RB_USB_ID_BusAddr->isChecked() )
		    Settings.setValue( "USB_ID_Style", "BusAddr" );
	    else if( ui.RB_USB_ID_BusPath->isChecked() )
		    Settings.setValue( "USB_ID_Style", "BusPath" );
	    else if( ui.RB_USB_ID_VendorProduct->isChecked() )
		    Settings.setValue( "USB_ID_Style", "VendorProduct" );
	
	    // All OK?
	    if( Settings.status() != QSettings::NoError )
		    AQError( "void Advanced_Settings_Window::done(int)", "QSettings Error!" );

	    QDir dir; // For Check on valid
	    Settings.setValue( "Default_VM_Template", ui.CB_Default_VM_Template->currentText() );
	    ui.Edit_VM_Folder->setText( QDir::toNativeSeparators(ui.Edit_VM_Folder->text()) );

	    // VM Folder
	    if( ! (ui.Edit_VM_Folder->text().endsWith("/") || ui.Edit_VM_Folder->text().endsWith("\\")) )
		    ui.Edit_VM_Folder->setText( ui.Edit_VM_Folder->text() + QDir::toNativeSeparators("/") );

	    #ifdef Q_OS_WIN32
	    if( AQEMU_Path_Is_Install_Dir( ui.Edit_VM_Folder->text() ) )
	    {
		    AQGraphic_Warning( tr("Invalid folder"),
			    tr("VM data cannot be stored in the AQEMU install folder "
			       "(including Microsoft Store / WindowsApps).\n\n"
			       "Using the AppData VMs folder instead:\n%1")
				    .arg( AQEMU_Default_VM_Directory() ) );
		    ui.Edit_VM_Folder->setText( AQEMU_Default_VM_Directory() );
	    }
	    if( AQEMU_Path_Is_Install_Dir( ui.Edit_Log_Path->text() ) )
		    ui.Edit_Log_Path->setText( AQEMU_Default_Log_Path() );
	    #endif
	
	    if( dir.exists(ui.Edit_VM_Folder->text()) )
	    {
		    if( ! dir.exists(ui.Edit_VM_Folder->text() + QDir::toNativeSeparators("/os_templates/")) )
			    dir.mkdir( ui.Edit_VM_Folder->text() + QDir::toNativeSeparators("/os_templates/") );
		
		    Settings.setValue( "VM_Directory", ui.Edit_VM_Folder->text() );
	    }
	    else
	    {
		    int mes_res = QMessageBox::question( this, tr("Invalid Value!"),
											     tr("AQEMU VM folder doesn't exist! Do you want to create it?"),
											     QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes );
		
		    if( mes_res == QMessageBox::Yes )
		    {
			    if( ! (dir.mkdir(ui.Edit_VM_Folder->text()) &&
				       dir.mkdir(ui.Edit_VM_Folder->text() + QDir::toNativeSeparators("/os_templates/"))) )
			    {
				    AQGraphic_Warning( tr("Error!"), tr("Cannot Create New Folder!") );
				    return;
			    }
			    else Settings.setValue( "VM_Directory", ui.Edit_VM_Folder->text() );
		    }
		    else return;
	    }
	
	    // Use New Emulator Control Removable Device Menu
	    if( ui.CH_Use_New_Device_Changer->isChecked() ) Settings.setValue( "Use_New_Device_Changer", "yes" );
	    else Settings.setValue( "Use_New_Device_Changer", "no" );
	
	    // Interface Language
	    if( ui.CB_Language->currentIndex() == 0 )
		    Settings.setValue( "Language", "en" );
	    else
	    {
		    const QVariant id = ui.CB_Language->itemData( ui.CB_Language->currentIndex() );
		    Settings.setValue( "Language",
			id.isValid() ? id.toString() : ui.CB_Language->itemText( ui.CB_Language->currentIndex() ) );
	    }
	
	    // VM Icons Size
	    switch( ui.CB_VM_Icons_Size->currentIndex() )
	    {
		    case 0:
			    Settings.setValue( "VM_Icons_Size", 16 );
			    break;
			
		    case 1:
			    Settings.setValue( "VM_Icons_Size", 24 );
			    break;
		
		    case 2:
			    Settings.setValue( "VM_Icons_Size", 32 );
			    break;
			
		    case 3:
			    Settings.setValue( "VM_Icons_Size", 48 );
			    break;
			
		    case 4:
			    Settings.setValue( "VM_Icons_Size", 64 );
			    break;
			
		    default:
			    Settings.setValue( "VM_Icons_Size", 48 );
			    break;
	    }
	    /*
	    // USB Support
	    if( ui.CH_Use_USB->isChecked() ) Settings.setValue( "Use_USB", "yes" );
	    else Settings.setValue( "Use_USB", "no" );
	    */
	    // Screenshot for OS Logo
	    if( ui.CH_Screenshot_for_OS_Logo->isChecked() ) Settings.setValue( "Use_Screenshot_for_OS_Logo", "yes" );
	    else Settings.setValue( "Use_Screenshot_for_OS_Logo", "no" );

	    Settings.setValue( "Show_Boot_Logo", ui.CH_Show_Boot_Logo->isChecked() ? "yes" : "no" );
	    Settings.setValue( "Confirm_On_Exit", ui.CH_Confirm_On_Exit->isChecked() ? "yes" : "no" );

	    Settings.setValue( "Minimize_To_Tray",
	                       ui.CH_Minimize_To_Tray->isChecked() ? "yes" : "no" );
	    /*
	    // 64x64 Icons
	    if( ui.CH_64_Icons->isChecked() ) Settings.setValue( "64x64_Icons", "yes" );
	    else Settings.setValue( "64x64_Icons", "no" );*/
	
	    Settings.sync();
	
	    if( Settings.status() != QSettings::NoError )
	    {
		    AQError( "void Settings_Window::on_Button_Box_clicked( QAbstractButton* button )",
				     "QSettings Error!" );
	    }
	
	    // Emulator Control
	    if( ui.RB_Emul_Show_Window->isChecked() )
	    {
		    Settings.setValue( "Show_Emulator_Control_Window", "yes" );
		    Settings.setValue( "Use_VNC_Display", "no" );
		    Settings.setValue( "Include_Emulator_Control", "no" );
	    }
	    else if( ui.RB_Emul_Show_VNC->isChecked() )
	    {
		    Settings.setValue( "Show_Emulator_Control_Window", "yes" );
		    Settings.setValue( "Use_VNC_Display", "yes" );
		    Settings.setValue( "Include_Emulator_Control", "no" );
	    }
	    else if( ui.RB_Emul_Show_In_Main_Window->isChecked() )
	    {
		    Settings.setValue( "Show_Emulator_Control_Window", "yes" );
		    Settings.setValue( "Use_VNC_Display", "no" );
		    Settings.setValue( "Include_Emulator_Control", "yes" );
	    }
	    else if( ui.RB_Emul_Show_VNC_In_Main_Window->isChecked() )
	    {
		    Settings.setValue( "Show_Emulator_Control_Window", "yes" );
		    Settings.setValue( "Use_VNC_Display", "yes" );
		    Settings.setValue( "Include_Emulator_Control", "yes" );
	    }
	    else if( ui.RB_Emul_No_Show->isChecked() )
	    {
		    Settings.setValue( "Show_Emulator_Control_Window", "no" );
		    Settings.setValue( "Use_VNC_Display", "no" );
		    Settings.setValue( "Include_Emulator_Control", "no" );
	    }
    }
    QDialog::done(r);
}

void Advanced_Settings_Window::on_TB_Browse_Before_clicked()
{
	QString fileName = QFileDialog::getOpenFileName( this, tr("Select executable"),
													 Get_Last_Dir_Path(ui.Edit_Before_Start_Command->text()),
													 tr("All Files (*);;Scripts (*.sh)") );
	
	if( ! fileName.isEmpty() )
		ui.Edit_Before_Start_Command->setText( QDir::toNativeSeparators(fileName) );
}

void Advanced_Settings_Window::on_TB_Browse_After_clicked()
{
	QString fileName = QFileDialog::getOpenFileName( this, tr("Select executable"),
													 Get_Last_Dir_Path(ui.Edit_After_Stop_Command->text()),
													 tr("All Files (*);;Scripts (*.sh)") );
	
	if( ! fileName.isEmpty() )
		ui.Edit_After_Stop_Command->setText( QDir::toNativeSeparators(fileName) );
}

void Advanced_Settings_Window::on_TB_Log_File_clicked()
{
	QString fileName = QFileDialog::getSaveFileName( this, tr("Select or Create Log File"),
													 Get_Last_Dir_Path(ui.Edit_Log_Path->text()),
													 tr("All Files (*)") );
	
	if( ! fileName.isEmpty() )
		ui.Edit_Log_Path->setText( QDir::toNativeSeparators(fileName) );
}

void Advanced_Settings_Window::on_TB_QEMU_IMG_Browse_clicked()
{
	QString fileName = QFileDialog::getOpenFileName( this, tr("Select executable"),
													 Get_Last_Dir_Path(ui.Edit_After_Stop_Command->text()),
													 tr("All Files (*)") );
	
	if( ! fileName.isEmpty() )
		ui.Edit_QEMU_IMG_Path->setText( QDir::toNativeSeparators(fileName) );
}

void Advanced_Settings_Window::on_TB_Add_Emulator_clicked()
{
	Emulator_Options_Window *emulatorOptionsWin = new Emulator_Options_Window( this );
	emulatorOptionsWin->Set_All_Emulators_Names( Get_All_Emulators_Names() );
	emulatorOptionsWin->Set_Emulator( Emulator() );
	
	if( emulatorOptionsWin->exec() == QDialog::Accepted )
	{
		Emulator new_emul = emulatorOptionsWin->Get_Emulator();
		
		// Is there a default emulator already?
		bool found = false;
		for( int ix = 0; ix < Emulators.count(); ix++ )
		{
			if( Emulators[ix].Get_Default() )
			{
				found = true;
                break;
			}
		}
		
		if( found == false ) new_emul.Set_Default( true );
		
		Emulators << new_emul;
		Update_Emulators_Info();
	}
	
	delete emulatorOptionsWin;
}

void Advanced_Settings_Window::on_TB_Delete_Emulator_clicked()
{
	int cur_index = ui.Emulators_Table->currentRow();
	
	if( cur_index >= 0 && cur_index < Emulators.count() )
	{
		Emulators.removeAt( cur_index );
		ui.Emulators_Table->removeRow( cur_index );

		for( int ex = 0; ex < Emulators.count(); ++ex )
		{
			Emulators[ ex ].Set_Default( true );
			ui.Emulators_Table->item( ex, 3 )->setText( tr("Yes") );
			break;
		}
	}
}

void Advanced_Settings_Window::on_TB_Edit_Emulator_clicked()
{
	int cur_index = ui.Emulators_Table->currentRow();
	
	if( cur_index >= 0 && cur_index < Emulators.count() )
	{
		Emulator_Options_Window *emulatorOptionsWin = new Emulator_Options_Window( this );
		emulatorOptionsWin->Set_All_Emulators_Names( Get_All_Emulators_Names() );
		emulatorOptionsWin->Set_Emulator( Emulators[cur_index] );
		
		if( emulatorOptionsWin->exec() == QDialog::Accepted )
		{
			Emulators[ cur_index ] = emulatorOptionsWin->Get_Emulator();
			Update_Emulators_Info();
		}
		
		delete emulatorOptionsWin;
	}
}

void Advanced_Settings_Window::on_TB_Use_Default_clicked()
{
	int cur_index = ui.Emulators_Table->currentRow();
	
	if( cur_index >= 0 && cur_index < Emulators.count() )
	{
		Emulators[ cur_index ].Set_Default( true );
		
		for( int ix = 0; ix < Emulators.count(); ix++ )
		{
            Emulators[ ix ].Set_Default( false );
		}
		
		Update_Emulators_Info();
	}
}

void Advanced_Settings_Window::on_TB_Find_All_Emulators_clicked()
{
	First_Start_Wizard *first_start_win = new First_Start_Wizard( NULL );
	
	if( first_start_win->Find_Emulators() )
	{
		AQDebug( "void Advanced_Settings_Window::on_TB_Find_All_Emulators_clicked()",
				 "Find Emulators and Save Settings Complete" );
		
		// Update Emulators List
		if( Load_Emulators_Info() ) Update_Emulators_Info();
		
		// QEMU-IMG Path
		ui.Edit_QEMU_IMG_Path->setText( Settings.value("QEMU-IMG_Path", "qemu-img").toString() );
	}
	else
	{
		AQGraphic_Error( "void Advanced_Settings_Window::on_TB_Find_All_Emulators_clicked()", tr("Error!"),
						 tr("Cannot find any emulators installed on your OS! Please add them manually!"), false );
	}
	
	delete first_start_win;
}

void Advanced_Settings_Window::on_Emulators_Table_cellDoubleClicked( int row, int column )
{
	on_TB_Edit_Emulator_clicked();
}

void Advanced_Settings_Window::on_Button_CDROM_Add_clicked()
{
	bool ok = false;
	QString text = QInputDialog::getText( this, tr("Add CD/DVD Device"), tr("Enter Device Name. Example: /dev/cdrom"),
										  QLineEdit::Normal, "", &ok );
	
	if( ok && ! text.isEmpty() ) ui.CDROM_List->addItem( text );
}

void Advanced_Settings_Window::on_Button_CDROM_Edit_clicked()
{
	if( ui.CDROM_List->currentRow() >= 0 )
	{
		bool ok = false;
		QString text = QInputDialog::getText( this, tr("Add CD/DVD Device"), tr("Enter Device Name. Sample: /dev/cdrom"),
											  QLineEdit::Normal, ui.CDROM_List->currentItem()->text(), &ok );
	
		if( ok && ! text.isEmpty() ) ui.CDROM_List->currentItem()->setText( text );
	}
}

void Advanced_Settings_Window::on_Button_CDROM_Delete_clicked()
{
	if( ui.CDROM_List->currentRow() >= 0 )
		ui.CDROM_List->takeItem( ui.CDROM_List->currentRow() );
}

void Advanced_Settings_Window::On_QEMU_Source_Toggled( bool )
{
	const bool custom = RB_QEMU_Custom && RB_QEMU_Custom->isChecked();
	if( Edit_QEMU_Custom_Path )
		Edit_QEMU_Custom_Path->setEnabled( custom );
	if( TB_QEMU_Custom_Browse )
		TB_QEMU_Custom_Browse->setEnabled( custom );
	if( TB_QEMU_Use_Built_In )
		TB_QEMU_Use_Built_In->setEnabled( ! custom && AQ_Has_Bundled_QEMU() );
	if( TB_QEMU_Use_System )
		TB_QEMU_Use_System->setEnabled( ! custom && AQ_Has_System_QEMU() );
	Update_QEMU_Source_Banner();
}

void Advanced_Settings_Window::On_QEMU_Custom_Browse_clicked()
{
	const QString start = Edit_QEMU_Custom_Path
		? Edit_QEMU_Custom_Path->text()
		: QString();
	const QString folder = QFileDialog::getExistingDirectory(
		this, tr( "Select QEMU installation folder" ), start );
	if( folder.isEmpty() )
		return;
	Edit_QEMU_Custom_Path->setText( QDir::toNativeSeparators( folder ) );
	if( RB_QEMU_Custom )
		RB_QEMU_Custom->setChecked( true );
}

void Advanced_Settings_Window::On_QEMU_Use_Built_In_clicked()
{
	if( ! AQ_Has_Bundled_QEMU() )
	{
		AQGraphic_Warning( tr( "QEMU" ), tr( "No built-in QEMU found next to aqemu." ) );
		return;
	}
	if( ! AQ_Apply_QEMU_Dir_As_Default_Emulator( AQ_Get_Bundled_QEMU_Dir(), tr( "Built-in QEMU" ) ) )
	{
		AQGraphic_Warning( tr( "QEMU" ), tr( "Failed to configure built-in QEMU." ) );
		return;
	}
	AQ_Set_QEMU_Source_Mode( QStringLiteral( "bundled" ) );
	if( RB_QEMU_Built_In )
		RB_QEMU_Built_In->setChecked( true );
	Load_Emulators_Info();
	Update_Emulators_Info();
	ui.Edit_QEMU_IMG_Path->setText( Settings.value( "QEMU-IMG_Path", "" ).toString() );
	Update_QEMU_Source_Banner();
	const QString bundled_dir = AQ_Get_Bundled_QEMU_Dir();
	QMessageBox::information( this, tr( "QEMU" ),
		AQEMU_Path_Is_Install_Dir( bundled_dir )
			? tr( "Using QEMU bundled with AQEMU." )
			: tr( "Using built-in portable QEMU:\n%1" ).arg( QDir::toNativeSeparators( bundled_dir ) ) );
}

void Advanced_Settings_Window::On_QEMU_Use_System_clicked()
{
	if( ! AQ_Has_System_QEMU() )
	{
		AQGraphic_Warning( tr( "QEMU" ), tr( "No system-installed QEMU found in standard directories." ) );
		return;
	}
	if( ! AQ_Apply_QEMU_Dir_As_Default_Emulator( AQ_Get_System_QEMU_Dir(), tr( "System QEMU" ) ) )
	{
		AQGraphic_Warning( tr( "QEMU" ), tr( "Failed to configure system-installed QEMU." ) );
		return;
	}
	AQ_Set_QEMU_Source_Mode( QStringLiteral( "system" ) );
	if( RB_QEMU_System )
		RB_QEMU_System->setChecked( true );
	Load_Emulators_Info();
	Update_Emulators_Info();
	ui.Edit_QEMU_IMG_Path->setText( Settings.value( "QEMU-IMG_Path", "" ).toString() );
	Update_QEMU_Source_Banner();
	QMessageBox::information( this, tr( "QEMU" ),
		tr( "Using system-installed QEMU:\n%1" ).arg( AQ_Get_System_QEMU_Dir() ) );
}

void Advanced_Settings_Window::Update_QEMU_Source_Banner()
{
	if( ! ui.Label_Installed_Emulators )
		return;
	if( AQ_Has_Bundled_QEMU() && RB_QEMU_Built_In && RB_QEMU_Built_In->isChecked() )
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#2e7d32;\">OK:</span> "
			"<span style=\"font-size:10pt;\">Built-in portable QEMU is active.</span></p>" ) );
	}
	else if( AQ_Has_System_QEMU() && RB_QEMU_System && RB_QEMU_System->isChecked() )
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#2e7d32;\">OK:</span> "
			"<span style=\"font-size:10pt;\">System-installed QEMU is active.</span></p>" ) );
	}
	else if( Emulators.count() > 0 )
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#2e7d32;\">OK:</span> "
			"<span style=\"font-size:10pt;\">%1 QEMU profile(s) configured.</span></p>" )
			.arg( Emulators.count() ) );
	}
	else if( AQ_Has_Bundled_QEMU() )
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#e65100;\">Tip:</span> "
			"<span style=\"font-size:10pt;\">Built-in portable QEMU found — click “Apply built-in QEMU now” "
			"or choose it above.</span></p>" ) );
	}
	else if( AQ_Has_System_QEMU() )
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#e65100;\">Tip:</span> "
			"<span style=\"font-size:10pt;\">System-installed QEMU found — click “Apply system QEMU now” "
			"or choose it above.</span></p>" ) );
	}
	else
	{
		ui.Label_Installed_Emulators->setText( tr(
			"<p><span style=\"font-size:10pt; font-weight:600; color:#ed1f1f;\">Required:</span> "
			"<span style=\"font-size:10pt;\">Select a custom QEMU folder that contains qemu-system-*.</span></p>" ) );
	}
}

bool Advanced_Settings_Window::Load_Emulators_Info()
{
	if( Emulators.count() > 0 ) Emulators.clear();

	Emulators = Get_Emulators_List();
	Update_QEMU_Source_Banner();
	if( Emulators.count() <= 0 ) return false;
	else return true;
}

bool Advanced_Settings_Window::Save_Emulators_Info()
{
	// FIXME save only if emulators changed
	
	// Check defaults emulators
	bool installed_qemu, default_qemu;
	installed_qemu = default_qemu = false;
	
	for( int ix = 0; ix < Emulators.count(); ++ix )
	{
		installed_qemu = true;

		if( Emulators[ix].Get_Default() ) default_qemu = true;
	}
	
	if( installed_qemu && default_qemu == false )
	{
		AQGraphic_Warning( tr("Error!"), tr("Default QEMU Emulator isn't selected!") );
		return false;
	}
	
	// Remove old emulators files
	if( ! Remove_All_Emulators_Files() )
	{
		AQWarning( "bool Advanced_Settings_Window::Save_Emulators_Info()",
				   "Not all old emulators files removed!" );
	}
	
	// Save new files
	for( int ix = 0; ix < Emulators.count(); ++ix )
	{
		if( ! Emulators[ ix ].Save() )
		{
			AQGraphic_Warning( tr("Error!"),
							   tr("Cannot save emulator \"%1\"!").arg(Emulators[ix].Get_Name()) );
		}
	}
	
	return true;
}

void Advanced_Settings_Window::Update_Emulators_Info()
{
	ui.Emulators_Table->clearContents();
	while( ui.Emulators_Table->rowCount() > 0 ) ui.Emulators_Table->removeRow( 0 );
	
	for( int ix = 0; ix < Emulators.count(); ++ix )
	{
		ui.Emulators_Table->insertRow( ui.Emulators_Table->rowCount() );
		
		QTableWidgetItem *newItem = new QTableWidgetItem( Emulators[ix].Get_Name() );
		ui.Emulators_Table->setItem( ui.Emulators_Table->rowCount()-1, 0, newItem );
		
		QString verLabel;
		const QMap<QString, QString> bins = Emulators[ix].Get_Binary_Files();
		if( ! bins.isEmpty() )
			verLabel = System_Info::Get_Emulator_Version_Label( bins.constBegin().value() );
		if( verLabel.isEmpty() )
			verLabel = Emulator_Version_To_String( Emulators[ix].Get_Version() );
		newItem = new QTableWidgetItem( verLabel );
		ui.Emulators_Table->setItem( ui.Emulators_Table->rowCount()-1, 1, newItem );
		
		const QString shown_path = AQEMU_Path_Is_Install_Dir( Emulators[ix].Get_Path() )
			? tr( "QEMU bundled with AQEMU" )
			: Emulators[ix].Get_Path();
		newItem = new QTableWidgetItem( shown_path );
		ui.Emulators_Table->setItem( ui.Emulators_Table->rowCount()-1, 2, newItem );
		
		newItem = new QTableWidgetItem( Emulators[ix].Get_Default() ? tr("Yes") : tr("No") );
		ui.Emulators_Table->setItem( ui.Emulators_Table->rowCount()-1, 3, newItem );
	}
	Update_QEMU_Source_Banner();
}

void Advanced_Settings_Window::on_TB_Screenshot_Folder_clicked()
{
	QString folder = QFileDialog::getExistingDirectory( this, tr("Choose Screenshot Folder"),
														Settings.value("Screenshot_Folder_Path", "~").toString() );
	
	if( ! folder.isEmpty() )
		ui.Edit_Screenshot_Folder->setText( QDir::toNativeSeparators(folder) );
}

QStringList Advanced_Settings_Window::Get_All_Emulators_Names() const
{
	QStringList list;
	for( int ix = 0; ix < Emulators.count(); ix++ ) list << Emulators[ ix ].Get_Name();
	return list;
}

void Advanced_Settings_Window::On_TB_WSL_Probe_clicked()
{
#ifdef Q_OS_WIN32
	if( ! Label_WSL_KVM_Status )
		return;

	AQ_Run_With_Busy_Dialog( this, tr( "Checking WSL/KVM…" ), [ this ]() {
		WSL_Clear_Probe_Cache();
		if( ! WSL_Is_Available( true ) )
		{
			Label_WSL_KVM_Status->setText( tr( "Status: wsl.exe not available" ) );
			return;
		}
		const QString distro = CB_WSL_Distro ? CB_WSL_Distro->currentText().trimmed() : QString();
		if( WSL_Ensure_KVM_Access( distro ) )
			Label_WSL_KVM_Status->setText( tr( "Status: /dev/kvm OK" ) );
		else if( WSL_Has_KVM( distro, true ) )
			Label_WSL_KVM_Status->setText( tr( "Status: /dev/kvm OK" ) );
		else
			Label_WSL_KVM_Status->setText( tr( "Status: /dev/kvm missing or inaccessible" ) );
	} );
#else
	Q_UNUSED( 0 );
#endif
}

void Advanced_Settings_Window::On_CB_WSL_Distro_currentIndexChanged( int index )
{
#ifdef Q_OS_WIN32
	Q_UNUSED( index );
	if( CB_WSL_Distro && Edit_WSL_User )
	{
		const QString distro = CB_WSL_Distro->currentText().trimmed();
		if( ! distro.isEmpty() )
		{
			const QString defUser = WSL_Get_Distro_Default_User( distro );
			Edit_WSL_User->setText( defUser );
		}
	}
#else
	Q_UNUSED( index );
#endif
}
