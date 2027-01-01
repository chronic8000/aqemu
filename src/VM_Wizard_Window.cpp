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

#include <QFrame>
#include <QScrollArea>
#include <QSizePolicy>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QSpacerItem>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QMouseEvent>
#include <QEvent>
#include <QAbstractItemView>
#include <QFile>
#include <QFileDialog>
#include <QGuiApplication>
#include <QScreen>
#include <QShowEvent>
#include <QTextStream>
#include <QDir>
#include <QToolButton>
#include <QFileInfo>
#include <QTreeWidget>
#include <QListWidget>
#include <QTreeWidgetItem>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QScrollArea>
#include <QSizePolicy>
#include <QFrame>
#include <QComboBox>
#include <QSpinBox>
#include <QProcess>
#include <QStandardPaths>
#include <QSet>
#include <QHash>
#include <QCoreApplication>
#include <QApplication>
#include <QMessageBox>
#include <QUrl>
#include <QStandardItemModel>

#include "Utils.h"
#include "Physical_Drive.h"
#include "Guest_Boot.h"
#include "Lab_150.h"
#include "AQ_UI_Style.h"
#include "Apple_SoC_Support.h"
#include "Inferno_Companion_Setup.h"
#include "Appliance_Import_Window.h"
#include "Storage_Recovery_Window.h"
#include "Storage_Recovery.h"
#include "WSL_Launch.h"
#include "WSL_Wizard_Window.h"
#include "VM_Wizard_Window.h"
#include "System_Info.h"
#include "VM_Devices.h"
#include "QEMU_Probe_Catalog.h"
#include "QEMU_Hardware_Browser.h"
#include "Guest_Capabilities.h"
#include "ISO_Guess.h"
#include "URL_Fetch.h"
#include "Storage_Browser_Window.h"

static QString New_VM_Directory( const QString &vm_base );

static QStringList Json_String_Or_Array( const QJsonObject &obj, const QString &key, const QStringList &def = QStringList() )
{
	const QJsonValue val = obj.value( key );
	if( val.isArray() )
	{
		QStringList list;
		const QJsonArray arr = val.toArray();
		for( const QJsonValue &item : arr )
		{
			const QString s = item.toString().trimmed();
			if( ! s.isEmpty() )
				list.append( s );
		}
		return list.isEmpty() ? def : list;
	}
	else if( val.isString() )
	{
		const QString s = val.toString().trimmed();
		return s.isEmpty() ? def : QStringList{ s };
	}
	return def;
}

static bool Wizard_Name_Is_iOS( const QString &name );
static bool Wizard_QEMU_Binary_Present( const QString &qemu_name );
static QString Wizard_QEMU_Name_From_Arch_Label( const QString &label );

VM_Wizard_Window::VM_Wizard_Window( QWidget *parent )
	: QDialog(parent)
{
	ui.setupUi( this );
	
	New_VM = new Virtual_Machine();
	Win11_ARM_Page = nullptr;
	CH_Win11_TPM = nullptr;
	CH_Win11_Secure_Boot = nullptr;
	Intel_MacOS_Page = nullptr;
	Inferno_Companion_Page = nullptr;
	Label_Inferno_Companion_Help = nullptr;
	RB_Companion_Auto_ISO = nullptr;
	RB_Companion_Local_ISO = nullptr;
	Edit_Companion_Local_ISO = nullptr;
	TB_Companion_Local_ISO_Browse = nullptr;
	RB_Typical_New_Disk = nullptr;
	RB_Typical_Existing_Disk = nullptr;
	Edit_Typical_Disk_Path = nullptr;
	TB_Typical_Disk_Browse = nullptr;
	TB_Typical_Physical = nullptr;
	Widget_Typical_Size_Row = nullptr;
	CB_Typical_Sector_Size = nullptr;
	CB_Wizard_Nand = nullptr;
	SB_Wizard_Nand = nullptr;
	Edit_Install_ISO = nullptr;
	TB_Install_ISO_Browse = nullptr;
	TB_Install_ISO_Storage = nullptr;
	Label_Install_ISO_Guess = nullptr;
	RB_Install_Local = nullptr;
	RB_Install_URL_ISO = nullptr;
	RB_Install_Network_Kernel = nullptr;
	Widget_Install_Local_Row = nullptr;
	Widget_Install_URL_Row = nullptr;
	Widget_Install_Kernel_Row = nullptr;
	Edit_Install_ISO_URL = nullptr;
	TB_Download_ISO_URL = nullptr;
	Edit_Kernel_URL = nullptr;
	Edit_Initrd_URL = nullptr;
	Edit_Kernel_Append = nullptr;
	Edit_Kernel_Local = nullptr;
	Edit_Initrd_Local = nullptr;
	TB_Download_Kernel = nullptr;
	TB_Download_Initrd = nullptr;
	Creation_Method_Page = nullptr;
	OS_Tree_Page = nullptr;
	Platform_Tree_Page = nullptr;
	Arch_List_Page = nullptr;
	Arch_Machines_Page = nullptr;
	RB_Method_Guest_OS = nullptr;
	RB_Method_Platform = nullptr;
	RB_Method_Architecture = nullptr;
	RB_Method_Custom = nullptr;
	RB_Method_Import = nullptr;
	RB_Method_Appliance = nullptr;
	Tree_OS = nullptr;
	Tree_Platform = nullptr;
	List_Arch = nullptr;
	Tree_Arch_Machines = nullptr;
	Current_Method = Method_None;
	Three_Path_Active = false;
	Current_Devices = nullptr;
	Use_Accelerator_Page = true;
	Guest_RAM_MB = 2048;
	Guest_HDD_GB = 20.0;
	Guest_NIC_Model = "e1000";
	Guest_CPU_Type.clear();
	Guest_Sound = VM::Sound_Cards();
	Guest_Sound.Audio_HDA = true;
	Guest_Suggest_Win2K_Hack = false;
	Label_Guest_Compat_Tip = nullptr;
	Label_Arch_Summary = nullptr;
	Label_Wizard_Machine = nullptr;
	CB_Wizard_Machine = nullptr;
	Machine_Catalog_Loaded = false;
	Devices_Page = nullptr;
	Boot_Fields_Host = nullptr;
	Label_Devices_Summary = nullptr;
	CB_Dev_Disk = nullptr;
	CB_Dev_Sector_Size = nullptr;
	CB_Dev_NIC = nullptr;
	CB_Dev_Sound = nullptr;
	CB_Dev_Video = nullptr;
	CH_Dev_VirtIO_Extras = nullptr;
	CH_Dev_GPU_Passthrough = nullptr;
	CB_Dev_GPU = nullptr;
	CH_Dev_Show_All = nullptr;
	Label_Dev_GPU = nullptr;
	Guest_Disk_Bus = QStringLiteral( "ide" );
	Guest_Sector_Size = QStringLiteral( "512" );
	Guest_Video_Card = QStringLiteral( "std" );
	Guest_Use_VirtIO_Extras = false;
	Guest_Use_GPU_Passthrough = false;
	List_Wizard_Steps = nullptr;
	
	// Hide release date widgets
	ui.Label_Relese_Date->hide();
	ui.CB_Relese_Date->hide();
	
	Build_Three_Path_Pages();
	Build_Windows11_ARM_Page();
	Build_Intel_MacOS_Page();
	Build_Inferno_Companion_Page();
	Enhance_Typical_HDD_Page();
	Build_Devices_Page();

	// Summary + tip labels on Template / Architecture page
	Label_Arch_Summary = new QLabel( ui.Template_Page );
	Label_Arch_Summary->setWordWrap( true );
	Label_Arch_Summary->setStyleSheet( "QLabel { color: palette(window-text); font-weight: bold; padding: 6px; }" );
	Label_Guest_Compat_Tip = new QLabel( ui.Template_Page );
	Label_Guest_Compat_Tip->setWordWrap( true );
	Label_Guest_Compat_Tip->setStyleSheet( "QLabel { color: palette(window-text); padding: 6px; }" );
	Label_Wizard_Machine = new QLabel( tr( "Mach&ine Type:" ), ui.Template_Page );
	CB_Wizard_Machine = new QComboBox( ui.Template_Page );
	CB_Wizard_Machine->setEditable( true );
	CB_Wizard_Machine->setInsertPolicy( QComboBox::NoInsert );
	CB_Wizard_Machine->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
	CB_Wizard_Machine->setToolTip( tr(
		"QEMU -machine / -M board. Editable — type any machine id your qemu-system-* supports." ) );
	Label_Wizard_Machine->setBuddy( CB_Wizard_Machine );
	Label_Wizard_Machine->setEnabled( false );
	CB_Wizard_Machine->setEnabled( false );
	connect( CB_Wizard_Machine, QOverload<int>::of( &QComboBox::currentIndexChanged ),
		this, [this]( int ) { Sync_Selected_Machine_From_Combo(); } );
	connect( CB_Wizard_Machine->lineEdit(), &QLineEdit::editingFinished,
		this, [this]() { Sync_Selected_Machine_From_Combo(); } );
	if( QGridLayout *gl = qobject_cast<QGridLayout*>( ui.Template_Page->layout() ) )
	{
		gl->addWidget( Label_Wizard_Machine, 7, 0 );
		gl->addWidget( CB_Wizard_Machine, 7, 1 );
		gl->addWidget( Label_Arch_Summary, 19, 0, 1, 2 );
		gl->addWidget( Label_Guest_Compat_Tip, 20, 0, 1, 2 );
	}
	Label_Arch_Summary->hide();
	Label_Guest_Compat_Tip->hide();
	Label_Wizard_Machine->hide();
	CB_Wizard_Machine->hide();

	Polish_Wizard_Chrome();

	// Loading All Templates
	if( Load_OS_Templates() )
	{
		// Find default template
		for( int ix = 0; ix < ui.CB_OS_Type->count(); ++ix )
		{
			if( ui.CB_OS_Type->itemText(ix) == Settings.value("Default_VM_Template", "Linux 2.6").toString() )
				ui.CB_OS_Type->setCurrentIndex( ix );
		}
	}
	else
	{
		AQDebug( "VM_Wizard_Window::Load_OS_Templates()",
				 "No legacy .aqvmt VM Templates Found (using new guided wizard profiles)" );
	}

	Ensure_Emulator_Ready();

	ui.Wizard_Pages->setCurrentWidget( Creation_Method_Page );
	ui.Label_Page->setText( tr("Creation Method") );
	ui.Button_Back->setEnabled( false );
	Sync_Wizard_Side_Steps();

    connect(ui.RB_Emulator_KVM, SIGNAL(toggled(bool)),this, SLOT(KVM_toggled(bool)));
}

void VM_Wizard_Window::showEvent( QShowEvent *event )
{
	QDialog::showEvent( event );
	if( property( "aq_wizard_fitted" ).toBool() )
		return;
	setProperty( "aq_wizard_fitted", true );

	QScreen *scr = screen();
	if( ! scr )
		scr = QGuiApplication::primaryScreen();
	if( scr )
	{
		const QRect avail = scr->availableGeometry();
		setMinimumSize(
			qMin( 640, qMax( 420, avail.width() - 48 ) ),
			qMin( 420, qMax( 320, avail.height() - 80 ) ) );
	}
	AQ_Intelligently_Size_Dialog( this, 920, 700 );
}

void VM_Wizard_Window::Polish_Wizard_Chrome()
{
	// The page body scrolls. Back and Next stay on screen when the
	// desktop is shorter than the creation-method cards.
	setMinimumSize( 420, 320 );
	setSizeGripEnabled( true );

	setStyleSheet( QStringLiteral( R"(
QDialog#VM_Wizard_Window {
	background: palette(window);
}
QFrame#WizardSideRail {
	background: palette(base);
	border: none;
	border-right: 1px solid palette(mid);
}
QLabel#WizardSideTitle {
	font-size: 15px;
	font-weight: 700;
	color: palette(window-text);
	padding: 4px 2px 10px 2px;
}
QLabel#WizardSideHint {
	color: palette(mid);
	font-size: 11px;
	padding: 0 2px 8px 2px;
}
QListWidget#WizardStepList {
	background: transparent;
	border: none;
	outline: 0;
	font-size: 12px;
}
QListWidget#WizardStepList::item {
	padding: 8px 10px;
	margin: 2px 0;
	border-radius: 6px;
	color: palette(window-text);
}
QListWidget#WizardStepList::item:selected {
	background: palette(highlight);
	color: palette(highlighted-text);
	font-weight: 600;
}
QLabel#Label_Page {
	font-size: 18px;
	font-weight: 700;
	padding: 4px 2px 2px 2px;
	background: transparent;
	border: none;
	min-height: 36px;
}
QFrame#WizardMethodCard {
	background: palette(base);
	border: 1px solid palette(mid);
	border-radius: 8px;
}
QFrame#WizardMethodCard[selected="true"] {
	border: 2px solid palette(highlight);
	background: palette(alternate-base);
}
QPushButton#Button_Back, QPushButton#Button_Next, QPushButton#Button_Cancel {
	min-width: 96px;
	min-height: 28px;
	padding: 6px 18px;
}
QPushButton#Button_Next {
	font-weight: 600;
}
)" ) );

	QGridLayout *root = qobject_cast<QGridLayout*>( layout() );
	if( ! root )
		return;

	// Pull known pieces out of the designer grid (order in .ui is not row order).
	root->removeWidget( ui.Label_Page );
	root->removeWidget( ui.Wizard_Pages );
	root->removeWidget( ui.line_2 );

	QHBoxLayout *buttonRow = nullptr;
	for( int i = root->count() - 1; i >= 0; --i )
	{
		QLayoutItem *it = root->itemAt( i );
		if( it && it->layout() )
		{
			buttonRow = qobject_cast<QHBoxLayout*>( it->layout() );
			root->takeAt( i );
			break;
		}
	}

	// Clear any leftover placeholders
	while( root->count() > 0 )
	{
		QLayoutItem *it = root->takeAt( 0 );
		if( it && it->widget() )
			it->widget()->setParent( nullptr );
		delete it;
	}

	root->setContentsMargins( 0, 0, 0, 0 );
	root->setHorizontalSpacing( 0 );
	root->setVerticalSpacing( 0 );

	QFrame *rail = new QFrame( this );
	rail->setObjectName( QStringLiteral( "WizardSideRail" ) );
	rail->setFixedWidth( 210 );
	QVBoxLayout *railLay = new QVBoxLayout( rail );
	railLay->setContentsMargins( 16, 18, 12, 16 );
	railLay->setSpacing( 4 );

	QLabel *sideTitle = new QLabel( tr( "New Virtual Machine" ), rail );
	sideTitle->setObjectName( QStringLiteral( "WizardSideTitle" ) );
	sideTitle->setWordWrap( true );
	railLay->addWidget( sideTitle );

	QLabel *sideHint = new QLabel(
		tr( "Pick a path, then fine-tune hardware. You can change architecture and machine later." ),
		rail );
	sideHint->setObjectName( QStringLiteral( "WizardSideHint" ) );
	sideHint->setWordWrap( true );
	railLay->addWidget( sideHint );

	List_Wizard_Steps = new QListWidget( rail );
	List_Wizard_Steps->setObjectName( QStringLiteral( "WizardStepList" ) );
	List_Wizard_Steps->setFocusPolicy( Qt::NoFocus );
	List_Wizard_Steps->setSelectionMode( QAbstractItemView::SingleSelection );
	List_Wizard_Steps->setEditTriggers( QAbstractItemView::NoEditTriggers );
	List_Wizard_Steps->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	List_Wizard_Steps->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	const QStringList steps = {
		tr( "1. Creation method" ),
		tr( "2. Guest / platform" ),
		tr( "3. Hardware" ),
		tr( "4. Storage & memory" ),
		tr( "5. Network" ),
		tr( "6. Finish" )
	};
	for( const QString &s : steps )
		List_Wizard_Steps->addItem( s );
	List_Wizard_Steps->setCurrentRow( 0 );
	List_Wizard_Steps->setEnabled( false ); // navigation stays Back/Next
	railLay->addWidget( List_Wizard_Steps, 1 );

	QWidget *content = new QWidget( this );
	content->setObjectName( QStringLiteral( "WizardContent" ) );
	QVBoxLayout *contentLay = new QVBoxLayout( content );
	contentLay->setContentsMargins( 22, 16, 22, 14 );
	contentLay->setSpacing( 10 );

	ui.Label_Page->setObjectName( QStringLiteral( "Label_Page" ) );
	ui.Label_Page->setAutoFillBackground( false );
	ui.Label_Page->setMinimumHeight( 36 );
	ui.Wizard_Pages->setMinimumSize( 0, 0 );
	ui.Wizard_Pages->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Ignored );

	QScrollArea *pageScroll = new QScrollArea( content );
	pageScroll->setObjectName( QStringLiteral( "WizardPageScroll" ) );
	pageScroll->setWidgetResizable( true );
	pageScroll->setFrameShape( QFrame::NoFrame );
	pageScroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	pageScroll->setVerticalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	pageScroll->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Expanding );
	pageScroll->setMinimumHeight( 120 );
	pageScroll->setWidget( ui.Wizard_Pages );

	contentLay->addWidget( ui.Label_Page );
	contentLay->addWidget( pageScroll, 1 );
	contentLay->addWidget( ui.line_2 );

	if( buttonRow )
	{
		QWidget *footer = new QWidget( content );
		QHBoxLayout *fl = new QHBoxLayout( footer );
		fl->setContentsMargins( 0, 8, 0, 0 );
		fl->setSpacing( 10 );
		while( buttonRow->count() > 0 )
		{
			QLayoutItem *bi = buttonRow->takeAt( 0 );
			if( bi )
			{
				if( bi->widget() )
					bi->widget()->setParent( footer );
				fl->addItem( bi );
			}
		}
		delete buttonRow;
		contentLay->addWidget( footer );
	}

	root->addWidget( rail, 0, 0 );
	root->addWidget( content, 0, 1 );
	root->setColumnStretch( 1, 1 );

	ui.Button_Back->setMinimumWidth( 96 );
	ui.Button_Next->setMinimumWidth( 104 );
	ui.Button_Cancel->setMinimumWidth( 96 );
	ui.Button_Next->setAutoDefault( true );
	ui.Button_Next->setDefault( true );

	connect( ui.Wizard_Pages, &QStackedWidget::currentChanged, this, [this]( int ) {
		Sync_Wizard_Side_Steps();
	} );
}

void VM_Wizard_Window::Sync_Wizard_Side_Steps()
{
	if( ! List_Wizard_Steps )
		return;

	QWidget *w = ui.Wizard_Pages ? ui.Wizard_Pages->currentWidget() : nullptr;
	int step = 0;
	if( w == Creation_Method_Page )
		step = 0;
	else if( w == OS_Tree_Page || w == Platform_Tree_Page || w == Arch_List_Page ||
	         w == Arch_Machines_Page || w == ui.Wizard_Mode_Page )
		step = 1;
	else if( w == ui.Template_Page || w == ui.Accelerator_Page || w == ui.General_Settings_Page ||
	         w == Devices_Page || w == Intel_MacOS_Page )
		step = 2;
	else if( w == ui.Typical_HDD_Page || w == ui.Custom_HDD_Page || w == ui.Memory_Page ||
	         w == Win11_ARM_Page )
		step = 3;
	else if( w == ui.Network_Page )
		step = 4;
	else if( w == ui.Finish_Page )
		step = 5;

	List_Wizard_Steps->blockSignals( true );
	List_Wizard_Steps->setCurrentRow( step );
	List_Wizard_Steps->blockSignals( false );
}

bool VM_Wizard_Window::eventFilter( QObject *watched, QEvent *event )
{
	if( event->type() == QEvent::MouseButtonPress )
	{
		if( QFrame *card = qobject_cast<QFrame*>( watched ) )
		{
			if( card->objectName() == QLatin1String( "WizardMethodCard" ) )
			{
				if( QRadioButton *rb = card->findChild<QRadioButton*>() )
					rb->setChecked( true );
				return true;
			}
		}
	}

	if( event->type() == QEvent::FocusIn || event->type() == QEvent::MouseButtonPress )
	{
		if( watched == Edit_Typical_Disk_Path )
		{
			if( RB_Typical_Existing_Disk && ! RB_Typical_Existing_Disk->isChecked() )
				RB_Typical_Existing_Disk->setChecked( true );
		}
		else if( watched == Edit_Install_ISO )
		{
			if( RB_Install_Local && ! RB_Install_Local->isChecked() )
				RB_Install_Local->setChecked( true );
		}
		else if( watched == Edit_Install_ISO_URL )
		{
			if( RB_Install_URL_ISO && ! RB_Install_URL_ISO->isChecked() )
				RB_Install_URL_ISO->setChecked( true );
		}
		else if( watched == Edit_Kernel_URL || watched == Edit_Initrd_URL ||
		         watched == Edit_Kernel_Append || watched == Edit_Kernel_Local ||
		         watched == Edit_Initrd_Local )
		{
			if( RB_Install_Network_Kernel && ! RB_Install_Network_Kernel->isChecked() )
				RB_Install_Network_Kernel->setChecked( true );
		}
	}

	return QDialog::eventFilter( watched, event );
}

QFrame *VM_Wizard_Window::Add_Method_Card( QVBoxLayout *parent_lay, QRadioButton *rb, const QString &hint )
{
	QFrame *card = new QFrame();
	card->setObjectName( QStringLiteral( "WizardMethodCard" ) );
	card->setProperty( "selected", rb->isChecked() );
	card->setCursor( Qt::PointingHandCursor );
	card->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Minimum );

	QVBoxLayout *cardLay = new QVBoxLayout( card );
	cardLay->setContentsMargins( 14, 10, 14, 10 );
	cardLay->setSpacing( 4 );

	rb->setStyleSheet( QStringLiteral( "QRadioButton { font-weight: 600; font-size: 13px; spacing: 8px; }" ) );
	cardLay->addWidget( rb );

	QLabel *h = new QLabel( hint );
	h->setWordWrap( true );
	h->setStyleSheet( QStringLiteral(
		"QLabel { color: palette(mid); margin-left: 24px; font-size: 12px; }" ) );
	cardLay->addWidget( h );

	auto refresh = [card, rb]() {
		card->setProperty( "selected", rb->isChecked() );
		card->style()->unpolish( card );
		card->style()->polish( card );
		card->update();
	};
	connect( rb, &QRadioButton::toggled, card, [refresh]( bool ) { refresh(); } );

	// Clicking empty card area selects the option.
	card->installEventFilter( this );

	parent_lay->addWidget( card );
	return card;
}

void VM_Wizard_Window::Build_Three_Path_Pages()
{
	Load_Wizard_Trees();

	// --- Creation method (card list) ---
	Creation_Method_Page = new QWidget();
	QVBoxLayout *methodOuter = new QVBoxLayout( Creation_Method_Page );
	methodOuter->setContentsMargins( 0, 0, 0, 0 );
	methodOuter->setSpacing( 0 );

	QScrollArea *scroll = new QScrollArea( Creation_Method_Page );
	scroll->setWidgetResizable( true );
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );

	QWidget *inner = new QWidget();
	QVBoxLayout *methodLay = new QVBoxLayout( inner );
	methodLay->setContentsMargins( 4, 4, 12, 8 );
	methodLay->setSpacing( 10 );

	QLabel *intro = new QLabel( tr(
		"<span style='font-size:13px;'>How do you want to create this virtual machine?</span><br/>"
		"<span style='color:gray; font-size:12px;'>"
		"Any path can reach any QEMU architecture — you can always override Computer Type "
		"and machine later.</span>" ) );
	intro->setWordWrap( true );
	intro->setTextFormat( Qt::RichText );
	methodLay->addWidget( intro );

	Group_Creation_Method = new QButtonGroup( this );
	RB_Method_Guest_OS = new QRadioButton( tr( "Guest Operating System" ) );
	RB_Method_Platform = new QRadioButton( tr( "System / Machine Platform" ) );
	RB_Method_Architecture = new QRadioButton( tr( "CPU Architecture" ) );
	RB_Method_Custom = new QRadioButton( tr( "Custom / Advanced" ) );
	RB_Method_Import = new QRadioButton( tr( "Import Existing Disk" ) );
	RB_Method_Appliance = new QRadioButton( tr( "Import Virtual Appliance (OVA / OVF)" ) );
	RB_Method_Recovery = new QRadioButton( tr( "Recover storage" ) );

	Group_Creation_Method->addButton( RB_Method_Guest_OS, 0 );
	Group_Creation_Method->addButton( RB_Method_Platform, 1 );
	Group_Creation_Method->addButton( RB_Method_Architecture, 2 );
	Group_Creation_Method->addButton( RB_Method_Custom, 3 );
	Group_Creation_Method->addButton( RB_Method_Import, 4 );
	Group_Creation_Method->addButton( RB_Method_Appliance, 5 );
	Group_Creation_Method->addButton( RB_Method_Recovery, 6 );

	RB_Method_Guest_OS->setChecked( true );

	Add_Method_Card( methodLay, RB_Method_Guest_OS,
		tr( "1. Guest Operating System: Pick Windows, Linux, macOS, DOS, BSD… — AQEMU selects the optimal QEMU target and machine." ) );
	Add_Method_Card( methodLay, RB_Method_Platform,
		tr( "2. System / Machine Platform: Pick board category (ARM Virt, Apple PowerMac, Sun SPARCstation, SBC, Retro…) — locks in target & machine." ) );
	Add_Method_Card( methodLay, RB_Method_Architecture,
		tr( "3. CPU Architecture: Pick any of the 29 QEMU targets (x86_64, aarch64, ppc64, riscv64, s390x, sparc…) — then pick machine." ) );
	Add_Method_Card( methodLay, RB_Method_Custom,
		tr( "4. Custom / Advanced: Full manual control over QEMU binary, machine type, RAM, and hardware controller configurations." ) );
	Add_Method_Card( methodLay, RB_Method_Import,
		tr( "5. Import Existing Disk: Select an existing qcow2, raw, vmdk, or vhdx disk image — AQEMU resolves format & default controller." ) );
	Add_Method_Card( methodLay, RB_Method_Appliance,
		tr( "6. Import Virtual Appliance: Import a multi-disk virtual appliance (.ova or .ovf) from VirtualBox, VMware, or cloud." ) );
	Add_Method_Card( methodLay, RB_Method_Recovery,
		tr( "7. Recover storage: Read labels from a disk set or physical disks, show a recovery report, then build a read-only TrueNAS VM. The guest decides whether a pool imports." ) );

	methodLay->addStretch( 1 );
	scroll->setWidget( inner );
	methodOuter->addWidget( scroll );

	ui.Wizard_Pages->insertWidget( 0, Creation_Method_Page );

	// --- Guest OS / Select OS tree ---
	OS_Tree_Page = new QWidget();
	QVBoxLayout *osLay = new QVBoxLayout( OS_Tree_Page );
	osLay->setContentsMargins( 4, 4, 8, 4 );
	osLay->setSpacing( 10 );
	QLabel *osIntro = new QLabel( tr( "Select a guest operating system:" ) );
	osIntro->setStyleSheet( QStringLiteral( "font-weight: 600;" ) );
	osLay->addWidget( osIntro );
	Tree_OS = new QTreeWidget();
	Tree_OS->setHeaderHidden( true );
	Tree_OS->setRootIsDecorated( true );
	Tree_OS->setAlternatingRowColors( true );
	osLay->addWidget( Tree_OS );
	Populate_OS_Tree();
	connect( Tree_OS, &QTreeWidget::itemDoubleClicked, this, [this]( QTreeWidgetItem *item, int ) {
		if( item && item->childCount() == 0 )
			on_Button_Next_clicked();
	} );
	ui.Wizard_Pages->addWidget( OS_Tree_Page );

	// --- Platform tree ---
	Platform_Tree_Page = new QWidget();
	QVBoxLayout *platLay = new QVBoxLayout( Platform_Tree_Page );
	platLay->setContentsMargins( 4, 4, 8, 4 );
	platLay->setSpacing( 10 );
	QLabel *platIntro = new QLabel( tr(
		"Select a system / machine platform:\n"
		"(This sets the QEMU binary and -machine; you can change both on the next page.)" ) );
	platIntro->setWordWrap( true );
	platLay->addWidget( platIntro );
	Tree_Platform = new QTreeWidget();
	Tree_Platform->setHeaderHidden( true );
	Tree_Platform->setAlternatingRowColors( true );
	platLay->addWidget( Tree_Platform );
	Populate_Platform_Tree();
	connect( Tree_Platform, &QTreeWidget::itemExpanded, this, [this]( QTreeWidgetItem *item ) {
		if( item && item->data( 0, Qt::UserRole ).toString() == QLatin1String( "lazy:all_machines" ) )
		{
			item->setData( 0, Qt::UserRole, QString() );
			Ensure_Machine_Catalog();
			QJsonArray binaries = Machine_Catalog.value( "binaries" ).toArray();
			for( int bi = 0; bi < binaries.size(); ++bi )
			{
				QJsonObject bo = binaries.at( bi ).toObject();
				const QString target = bo.value( "target" ).toString();
				if( target.isEmpty() )
					continue;
				QTreeWidgetItem *arch = new QTreeWidgetItem( item );
				arch->setText( 0, tr( "qemu-system-%1" ).arg( target ) );
				arch->setFlags( arch->flags() & ~Qt::ItemIsSelectable );
				Append_Catalog_Machines( arch, target );
			}
		}
	} );
	connect( Tree_Platform, &QTreeWidget::itemDoubleClicked, this, [this]( QTreeWidgetItem *item, int ) {
		if( item && item->childCount() == 0 )
			on_Button_Next_clicked();
	} );
	ui.Wizard_Pages->addWidget( Platform_Tree_Page );

	// --- Architecture list ---
	Arch_List_Page = new QWidget();
	QVBoxLayout *archLay = new QVBoxLayout( Arch_List_Page );
	archLay->setContentsMargins( 4, 4, 8, 4 );
	archLay->setSpacing( 10 );
	archLay->addWidget( new QLabel( tr( "Select a CPU architecture (qemu-system-* target):" ) ) );
	List_Arch = new QListWidget();
	List_Arch->setAlternatingRowColors( true );
	List_Arch->setSpacing( 2 );
	archLay->addWidget( List_Arch );
	Populate_Arch_List();
	connect( List_Arch, &QListWidget::itemDoubleClicked, this, [this]( QListWidgetItem * ) {
		on_Button_Next_clicked();
	} );
	ui.Wizard_Pages->addWidget( Arch_List_Page );

	// --- Machines filtered by arch ---
	Arch_Machines_Page = new QWidget();
	QVBoxLayout *machLay = new QVBoxLayout( Arch_Machines_Page );
	machLay->setContentsMargins( 4, 4, 8, 4 );
	machLay->setSpacing( 10 );
	QLabel *machIntro = new QLabel( tr(
		"Select a machine for this architecture:\n"
		"(Recommended boards first; expand “All available machines…” for the full QEMU list when catalog is present.)" ) );
	machIntro->setWordWrap( true );
	machLay->addWidget( machIntro );
	Tree_Arch_Machines = new QTreeWidget();
	Tree_Arch_Machines->setHeaderHidden( true );
	Tree_Arch_Machines->setAlternatingRowColors( true );
	machLay->addWidget( Tree_Arch_Machines );
	connect( Tree_Arch_Machines, &QTreeWidget::itemDoubleClicked, this, [this]( QTreeWidgetItem *item, int ) {
		if( item && item->childCount() == 0 )
			on_Button_Next_clicked();
	} );
	ui.Wizard_Pages->addWidget( Arch_Machines_Page );
}

bool VM_Wizard_Window::Load_Wizard_Trees()
{
	QFile f( ":/wizard_trees.json" );
	if( ! f.open( QIODevice::ReadOnly ) )
	{
		AQWarning( "VM_Wizard_Window::Load_Wizard_Trees()",
				   "Cannot open :/wizard_trees.json" );
		return false;
	}
	QJsonParseError err;
	QJsonDocument doc = QJsonDocument::fromJson( f.readAll(), &err );
	f.close();
	if( err.error != QJsonParseError::NoError || ! doc.isObject() )
	{
		AQWarning( "VM_Wizard_Window::Load_Wizard_Trees()",
				   "Invalid wizard_trees.json: " + err.errorString() );
		return false;
	}
	Wizard_Trees = doc.object();
	return true;
}

void VM_Wizard_Window::Populate_OS_Tree()
{
	if( ! Tree_OS ) return;
	Tree_OS->clear();

	const QString host = AQ_Get_Host_CPU_Architecture();
	const bool host_is_arm = ( host == QLatin1String( "aarch64" ) || host == QLatin1String( "arm" ) );

	QJsonObject os = Wizard_Trees.value( "operating_systems" ).toObject();
	QStringList families = os.keys();
	families.sort( Qt::CaseInsensitive );

	QTreeWidgetItem *arm_sub_to_expand = nullptr;
	QTreeWidgetItem *x86_sub_to_expand = nullptr;
	QTreeWidgetItem *linux_family_item = nullptr;

	for( const QString &fam : families )
	{
		QTreeWidgetItem *family = new QTreeWidgetItem( Tree_OS );
		family->setText( 0, fam );
		family->setFlags( family->flags() & ~Qt::ItemIsSelectable );

		const QJsonValue fam_val = os.value( fam );
		if( fam_val.isObject() )
		{
			if( fam == QLatin1String( "Linux" ) )
				linux_family_item = family;

			QJsonObject subcategories = fam_val.toObject();
			// Subcategory ordering: host-native architecture subfolder first
			QStringList sub_keys;
			if( host_is_arm )
			{
				for( const QString &k : subcategories.keys() )
				{
					if( k.contains( "ARM", Qt::CaseInsensitive ) )
						sub_keys.prepend( k );
					else
						sub_keys.append( k );
				}
			}
			else
			{
				QStringList x86_keys, arm_keys, other_keys;
				for( const QString &k : subcategories.keys() )
				{
					if( k.contains( "x86_64", Qt::CaseInsensitive ) || k.contains( "64-bit PC", Qt::CaseInsensitive ) )
						x86_keys.append( k );
					else if( k.contains( "ARM", Qt::CaseInsensitive ) )
						arm_keys.append( k );
					else
						other_keys.append( k );
				}
				sub_keys = x86_keys + arm_keys + other_keys;
			}

			for( const QString &sub_name : sub_keys )
			{
				QTreeWidgetItem *subItem = new QTreeWidgetItem( family );
				subItem->setText( 0, sub_name );
				subItem->setFlags( subItem->flags() & ~Qt::ItemIsSelectable );

				if( sub_name.contains( "ARM", Qt::CaseInsensitive ) )
					arm_sub_to_expand = subItem;
				else if( sub_name.contains( "x86_64", Qt::CaseInsensitive ) || sub_name.contains( "64-bit PC", Qt::CaseInsensitive ) )
					x86_sub_to_expand = subItem;

				QJsonArray leaves = subcategories.value( sub_name ).toArray();
				for( int i = 0; i < leaves.size(); ++i )
				{
					QTreeWidgetItem *leaf = new QTreeWidgetItem( subItem );
					leaf->setText( 0, leaves.at(i).toString() );
				}
			}
		}
		else
		{
			QJsonArray children = fam_val.toArray();
			// Keep JSON order (Microsoft is chronological; others are A–Z in the file)
			for( int i = 0; i < children.size(); ++i )
			{
				const QString leaf_name = children.at(i).toString();
#ifdef Q_OS_WIN
				if( AQ_Is_Store_Build() &&
				    ( leaf_name == QLatin1String( "Nitro Enclave" ) ||
				      leaf_name == QLatin1String( "SEV-SNP Guest" ) ||
				      leaf_name == QLatin1String( "TDX Guest" ) ) )
					continue;
#endif
				QTreeWidgetItem *leaf = new QTreeWidgetItem( family );
				leaf->setText( 0, leaf_name );
			}
		}
	}

	// Families start collapsed. The list is long, and the expand control is
	// only useful when the tree is not already open.
	Tree_OS->collapseAll();
	Q_UNUSED( linux_family_item );
	Q_UNUSED( arm_sub_to_expand );
	Q_UNUSED( x86_sub_to_expand );
}

void VM_Wizard_Window::Populate_Platform_Tree()
{
	if( ! Tree_Platform ) return;
	Tree_Platform->clear();
	QJsonObject plats = Wizard_Trees.value( "platforms" ).toObject();
	for( QJsonObject::const_iterator it = plats.constBegin(); it != plats.constEnd(); ++it )
	{
		QTreeWidgetItem *group = new QTreeWidgetItem( Tree_Platform );
		group->setText( 0, it.key() );
		group->setFlags( group->flags() & ~Qt::ItemIsSelectable );
		QJsonArray children = it.value().toArray();
		for( int i = 0; i < children.size(); ++i )
		{
			const QString name = children.at(i).toString();
			// Dead-end placeholders — replaced by catalog / Custom shortcut below
			if( name == QLatin1String( "Hundreds More..." ) ||
			    name == QLatin1String( "Import Existing QEMU Command Line" ) )
				continue;
			QTreeWidgetItem *leaf = new QTreeWidgetItem( group );
			leaf->setText( 0, name );
		}
		if( group->childCount() == 0 )
			delete group;
	}

	// Shortcut into Custom / Advanced (CLI paste later)
	{
		QTreeWidgetItem *group = new QTreeWidgetItem( Tree_Platform );
		group->setText( 0, tr( "Advanced" ) );
		group->setFlags( group->flags() & ~Qt::ItemIsSelectable );
		QTreeWidgetItem *custom = new QTreeWidgetItem( group );
		custom->setText( 0, tr( "Custom / Advanced setup…" ) );
		custom->setData( 0, Qt::UserRole, QStringLiteral( "action:custom" ) );
	}

	// Full QEMU machine catalog under Platform (lazy populated on demand)
	QTreeWidgetItem *all = new QTreeWidgetItem( Tree_Platform );
	all->setText( 0, tr( "All QEMU machines…" ) );
	all->setData( 0, Qt::UserRole, QStringLiteral( "lazy:all_machines" ) );

	Tree_Platform->expandToDepth( 0 );
}

void VM_Wizard_Window::Populate_Arch_List()
{
	if( ! List_Arch ) return;
	List_Arch->clear();
	QJsonArray arches = Wizard_Trees.value( "architectures" ).toArray();
	QSet<QString> seen;
	for( int i = 0; i < arches.size(); ++i )
	{
		const QString name = arches.at( i ).toString();
		const QString bin = Wizard_QEMU_Name_From_Arch_Label( name );
		if( ! bin.isEmpty() && ! Wizard_QEMU_Binary_Present( bin ) )
			continue;
		List_Arch->addItem( name );
		seen.insert( name );
	}

	// Ensure all 29 QEMU target executables are explicitly listed
	const QStringList all_29_targets = {
		"x86-64 (qemu-system-x86_64)", "x86 32-bit (qemu-system-i386)", "ARM64 / AArch64 (qemu-system-aarch64)",
		"ARM 32-bit (qemu-system-arm)", "PowerPC 32-bit (qemu-system-ppc)", "PowerPC 64-bit (qemu-system-ppc64)",
		"RISC-V 64-bit (qemu-system-riscv64)", "RISC-V 32-bit (qemu-system-riscv32)", "MIPS Big Endian (qemu-system-mips)",
		"MIPS Little Endian (qemu-system-mipsel)", "MIPS64 Big Endian (qemu-system-mips64)", "MIPS64 Little Endian (qemu-system-mips64el)",
		"SPARC 32-bit (qemu-system-sparc)", "SPARC 64-bit (qemu-system-sparc64)", "IBM S/390x (qemu-system-s390x)",
		"HPPA (qemu-system-hppa)", "DEC Alpha (qemu-system-alpha)", "LoongArch 64-bit (qemu-system-loongarch64)",
		"Motorola 68k (qemu-system-m68k)", "SuperH 4 (qemu-system-sh4)", "SuperH 4 Big Endian (qemu-system-sh4eb)",
		"MicroBlaze (qemu-system-microblaze)", "MicroBlaze Little Endian (qemu-system-microblazeel)", "OpenRISC 1000 (qemu-system-or1k)",
		"Xtensa (qemu-system-xtensa)", "Xtensa Big Endian (qemu-system-xtensaeb)", "AVR Microcontroller (qemu-system-avr)",
		"Renesas RX (qemu-system-rx)", "Infineon TriCore (qemu-system-tricore)"
	};
	QJsonObject targets = Wizard_Trees.value( "architecture_targets" ).toObject();
	for( const QString &t : all_29_targets )
	{
		if( ! seen.contains( t ) )
		{
			const QString bin = Wizard_QEMU_Name_From_Arch_Label( t );
			if( ! bin.isEmpty() && ! Wizard_QEMU_Binary_Present( bin ) )
				continue;
			List_Arch->addItem( t );
			seen.insert( t );
			int p1 = t.indexOf( '(' );
			int p2 = t.indexOf( ')' );
			if( p1 > 0 && p2 > p1 )
			{
				QString bin = t.mid( p1 + 1, p2 - p1 - 1 );
				if( bin.startsWith( "qemu-system-" ) )
				{
					QString tgt = bin.mid( 12 );
					targets.insert( t, tgt );
				}
			}
		}
	}
	Wizard_Trees.insert( QStringLiteral( "architecture_targets" ), targets );

	// Append any configured emulator binaries not already listed
	{
		Emulator em = Get_Default_Emulator();
		const QMap<QString, Available_Devices> systems = em.Get_Devices();
		QJsonObject targets = Wizard_Trees.value( "architecture_targets" ).toObject();
		QMap<QString, QString> target_to_display;
		for( QJsonObject::const_iterator it = targets.constBegin(); it != targets.constEnd(); ++it )
			target_to_display.insert( it.value().toString(), it.key() );

		for( QMap<QString, Available_Devices>::const_iterator it = systems.constBegin();
		     it != systems.constEnd(); ++it )
		{
			QString qn = it.value().System.QEMU_Name;
			if( ! qn.startsWith( QLatin1String( "qemu-system-" ) ) )
				continue;
			const QString target = qn.mid( QStringLiteral( "qemu-system-" ).size() );
			if( ! Wizard_QEMU_Binary_Present( qn ) )
				continue;
			QString display = target_to_display.value( target );
			if( display.isEmpty() )
				display = target;
			if( seen.contains( display ) )
				continue;
			List_Arch->addItem( display );
			seen.insert( display );
			if( ! targets.contains( display ) )
			{
				targets.insert( display, target );
				Wizard_Trees.insert( QStringLiteral( "architecture_targets" ), targets );
			}
		}
	}

	// Prefer host architecture when present
	const QString host = AQ_Get_Host_CPU_Architecture();
	int prefer = 1; // x86-64 is usually index 1 in curated list
	for( int i = 0; i < List_Arch->count(); ++i )
	{
		const QString t = List_Arch->item( i )->text();
		if( ( host == QLatin1String( "aarch64" ) && t.contains( QLatin1String( "ARM64" ) ) ) ||
		    ( host == QLatin1String( "x86_64" ) && t == QLatin1String( "x86-64" ) ) ||
		    t.toLower().contains( host ) )
		{
			prefer = i;
			break;
		}
	}
	if( List_Arch->count() > 0 )
		List_Arch->setCurrentRow( prefer );
}

void VM_Wizard_Window::Ensure_Machine_Catalog()
{
	if( Machine_Catalog_Loaded )
		return;
	Machine_Catalog_Loaded = true;

	static QJsonObject s_machine_catalog;
	static QString s_machine_catalog_dir;
	const QString cache_dir = QCoreApplication::applicationDirPath();
	if( ! s_machine_catalog.isEmpty() && s_machine_catalog_dir == cache_dir )
	{
		Machine_Catalog = s_machine_catalog;
		return;
	}

	QStringList catalogPaths;
	const QString probe_dir = QEMU_Probe_Catalog::Probe_Directory();
	if( ! probe_dir.isEmpty() )
		catalogPaths << probe_dir;
	catalogPaths << QCoreApplication::applicationDirPath() + "/qemu_probe_full_v3"
	             << QCoreApplication::applicationDirPath() + "/qemu_machine_catalog.json"
	             << QCoreApplication::applicationDirPath() + "/../docs/qemu_machine_catalog.json"
	             << QDir::currentPath() + "/build_win/qemu_probe_full_v3"
	             << QDir::currentPath() + "/docs/qemu_machine_catalog.json"
	             << QDir( QCoreApplication::applicationDirPath() ).absoluteFilePath( "../docs/qemu_machine_catalog.json" );
	for( int p = 0; p < catalogPaths.size(); ++p )
	{
		QFileInfo fi( catalogPaths[p] );
		if( fi.isDir() )
		{
			// Load from qemu_probe_full_v3 folder containing individual target JSONs
			QDir pdir( catalogPaths[p] );
			QStringList jsonFiles = pdir.entryList( QStringList() << "*.json", QDir::Files );
			if( ! jsonFiles.isEmpty() )
			{
				QJsonArray binaries;
				for( const QString &jf : jsonFiles )
				{
					QFile f( pdir.absoluteFilePath( jf ) );
					if( f.open( QIODevice::ReadOnly ) )
					{
						QJsonDocument doc = QJsonDocument::fromJson( f.readAll() );
						f.close();
						if( doc.isObject() )
						{
							QJsonObject obj = doc.object();
							QString arch = obj.value( "architecture" ).toString();
							if( arch.isEmpty() )
								arch = jf.section( '.', 0, 0 );
							QJsonObject bobj;
							bobj.insert( QStringLiteral( "target" ), arch );
							QJsonArray machs;
							QJsonArray mlist = obj.value( "machines" ).toArray();
							for( int mi = 0; mi < mlist.size(); ++mi )
							{
								QString line = mlist.at( mi ).toString().trimmed();
								if( line.startsWith( "Supported machines" ) || line.isEmpty() )
									continue;
								int sp = line.indexOf( ' ' );
								QString mname = ( sp > 0 ) ? line.left( sp ).trimmed() : line;
								QString mdesc = ( sp > 0 ) ? line.mid( sp ).trimmed() : line;
								if( mname.isEmpty() || mname == "none" )
									continue;
								QJsonObject mentry;
								mentry.insert( QStringLiteral( "name" ), mname );
								mentry.insert( QStringLiteral( "display_name" ), QString( "%1 (%2)" ).arg( mname, mdesc ) );
								machs.append( mentry );
							}
							bobj.insert( QStringLiteral( "machines" ), machs );
							binaries.append( bobj );
						}
					}
				}
				QJsonObject cat;
				cat.insert( QStringLiteral( "binaries" ), binaries );
				Machine_Catalog = cat;
				s_machine_catalog = Machine_Catalog;
				s_machine_catalog_dir = cache_dir;
				return;
			}
		}
		else if( fi.isFile() )
		{
			QFile cf( catalogPaths[p] );
			if( ! cf.open( QIODevice::ReadOnly ) )
				continue;
			QJsonDocument cdoc = QJsonDocument::fromJson( cf.readAll() );
			cf.close();
			if( cdoc.isObject() )
			{
				Machine_Catalog = cdoc.object();
				s_machine_catalog = Machine_Catalog;
				s_machine_catalog_dir = cache_dir;
				return;
			}
		}
	}
}

void VM_Wizard_Window::Append_Catalog_Machines( QTreeWidgetItem *parent, const QString &target )
{
	if( ! parent || target.isEmpty() )
		return;

	Ensure_Machine_Catalog();
	QJsonArray binaries = Machine_Catalog.value( "binaries" ).toArray();
	bool from_catalog = false;
	for( int bi = 0; bi < binaries.size(); ++bi )
	{
		QJsonObject bo = binaries.at( bi ).toObject();
		if( bo.value( "target" ).toString() != target )
			continue;
		QJsonArray machines = bo.value( "machines" ).toArray();
		for( int mi = 0; mi < machines.size(); ++mi )
		{
			QJsonObject m = machines.at( mi ).toObject();
			if( m.value( "hidden" ).toBool() )
				continue;
			QString display = m.value( "display_name" ).toString();
			if( display.isEmpty() )
				display = m.value( "name" ).toString();
			QTreeWidgetItem *leaf = new QTreeWidgetItem( parent );
			leaf->setText( 0, display );
			leaf->setData( 0, Qt::UserRole, m.value( "name" ).toString() );
			leaf->setData( 0, Qt::UserRole + 1, target );
			from_catalog = true;
		}
		break;
	}

	if( from_catalog )
		return;

	// Live probe when catalog is missing / incomplete for this target
	const QStringList live = Probe_Live_Machines( target );
	for( const QString &mid : live )
	{
		QTreeWidgetItem *leaf = new QTreeWidgetItem( parent );
		leaf->setText( 0, mid );
		leaf->setData( 0, Qt::UserRole, mid );
		leaf->setData( 0, Qt::UserRole + 1, target );
	}
}

QString VM_Wizard_Window::Find_Emulator_Binary_For_Target( const QString &target ) const
{
	if( target.isEmpty() )
		return QString();

	const QString key = QStringLiteral( "qemu-system-" ) + target;
	Emulator em = Current_Emulator.Get_Name().isEmpty() ? Get_Default_Emulator() : Current_Emulator;
	const QMap<QString, QString> bins = em.Get_Binary_Files();
	if( bins.contains( key ) && ! bins.value( key ).isEmpty() && QFile::exists( bins.value( key ) ) )
		return bins.value( key );

	for( QMap<QString, QString>::const_iterator it = bins.constBegin(); it != bins.constEnd(); ++it )
	{
		if( ( it.key().compare( key, Qt::CaseInsensitive ) == 0 ||
		      it.key().compare( target, Qt::CaseInsensitive ) == 0 ) &&
		    ! it.value().isEmpty() && QFile::exists( it.value() ) )
			return it.value();
	}

	const QString beside = QCoreApplication::applicationDirPath() + QDir::separator() + key
#ifdef Q_OS_WIN
		+ QStringLiteral( ".exe" )
#endif
		;
	if( QFile::exists( beside ) )
		return beside;

	return QString();
}

QStringList VM_Wizard_Window::Probe_Live_Machines( const QString &target )
{
	QStringList out;
	const QString bin = Find_Emulator_Binary_For_Target( target );
	if( bin.isEmpty() )
		return out;

	QProcess proc;
	proc.setProcessChannelMode( QProcess::MergedChannels );
	proc.start( bin, QStringList() << QStringLiteral( "-machine" ) << QStringLiteral( "help" ) );
	if( ! proc.waitForFinished( 500 ) )
	{
		proc.kill();
		return out;
	}
	const QString text = QString::fromLocal8Bit( proc.readAllStandardOutput() );
	const QStringList lines = text.split( QLatin1Char( '\n' ), QString::SkipEmptyParts );
	for( QString line : lines )
	{
		line = line.trimmed();
		if( line.isEmpty() || line.startsWith( QLatin1String( "Supported" ) ) ||
		    line.startsWith( QLatin1String( "Use" ) ) )
			continue;
		const int sp = line.indexOf( QRegExp( "\\s" ) );
		QString mid = ( sp > 0 ) ? line.left( sp ) : line;
		mid = mid.trimmed();
		if( mid.isEmpty() || mid.contains( QLatin1Char( '/' ) ) )
			continue;
		if( ! out.contains( mid ) )
			out << mid;
	}
	return out;
}

void VM_Wizard_Window::Populate_Arch_Machines( const QString &arch_display )
{
	if( ! Tree_Arch_Machines ) return;
	Tree_Arch_Machines->clear();

	QJsonObject targets = Wizard_Trees.value( "architecture_targets" ).toObject();
	QString target = targets.value( arch_display ).toString();
	if( target.isEmpty() )
	{
		// Allow raw target names added from configured binaries
		if( arch_display.startsWith( QLatin1String( "qemu-system-" ) ) )
			target = arch_display.mid( QStringLiteral( "qemu-system-" ).size() );
		else
			target = arch_display;
	}
	if( target.isEmpty() )
		return;
	Selected_Target = target;
	Selected_Arch_Name = arch_display;

	QTreeWidgetItem *root = new QTreeWidgetItem( Tree_Arch_Machines );
	root->setText( 0, arch_display );
	root->setFlags( root->flags() & ~Qt::ItemIsSelectable );

	QJsonObject bindings = Wizard_Trees.value( "platform_bindings" ).toObject();
	int recommended = 0;
	for( QJsonObject::const_iterator it = bindings.constBegin(); it != bindings.constEnd(); ++it )
	{
		QJsonObject b = it.value().toObject();
		if( b.value( "target" ).toString() != target )
			continue;
		QTreeWidgetItem *leaf = new QTreeWidgetItem( root );
		leaf->setText( 0, it.key() );
		const QStringList mach_cands = Json_String_Or_Array( b, "machine" );
		leaf->setData( 0, Qt::UserRole, mach_cands.isEmpty() ? QString() : mach_cands.first() );
		leaf->setData( 0, Qt::UserRole + 1, target );
		++recommended;
	}

	// Always offer a sane default board when bindings are sparse
	if( recommended == 0 )
	{
		QString def_machine = QStringLiteral( "virt" );
		if( target == QLatin1String( "x86_64" ) || target == QLatin1String( "i386" ) )
			def_machine = QStringLiteral( "q35" );
		else if( target == QLatin1String( "ppc" ) || target == QLatin1String( "ppc64" ) )
			def_machine = QStringLiteral( "mac99" );
		else if( target.startsWith( QLatin1String( "sparc" ) ) )
			def_machine = QStringLiteral( "sun4u" );
		else if( target.startsWith( QLatin1String( "mips" ) ) )
			def_machine = QStringLiteral( "malta" );
		else if( target == QLatin1String( "riscv64" ) || target == QLatin1String( "riscv32" ) )
			def_machine = QStringLiteral( "virt" );
		QTreeWidgetItem *leaf = new QTreeWidgetItem( root );
		leaf->setText( 0, tr( "Recommended default (%1)" ).arg( def_machine ) );
		leaf->setData( 0, Qt::UserRole, def_machine );
		leaf->setData( 0, Qt::UserRole + 1, target );
		Tree_Arch_Machines->setCurrentItem( leaf );
	}

	QTreeWidgetItem *more = new QTreeWidgetItem( root );
	more->setText( 0, tr( "All available machines…" ) );
	more->setFlags( more->flags() & ~Qt::ItemIsSelectable );
	Append_Catalog_Machines( more, target );
	if( more->childCount() == 0 )
		delete more;

	Tree_Arch_Machines->expandToDepth( 0 );
}

QString VM_Wizard_Window::Selected_Tree_Leaf( QTreeWidget *tree ) const
{
	if( ! tree || ! tree->currentItem() )
		return QString();
	QTreeWidgetItem *item = tree->currentItem();
	if( item->childCount() > 0 )
		return QString(); // group, not leaf
	return item->text( 0 );
}

void VM_Wizard_Window::Select_Host_Default_Computer()
{
	if( ui.CB_Computer_Type->count() <= 0 )
		return;

	const QString host = AQ_Get_Host_CPU_Architecture();
	const QString want = ( host == QLatin1String( "aarch64" ) )
		? QStringLiteral( "qemu-system-aarch64" )
		: QStringLiteral( "qemu-system-x86_64" );

	int pick = -1;
	for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
	{
		const QString key = ui.CB_Computer_Type->itemData( ix, Qt::UserRole ).toString();
		const QString text = ui.CB_Computer_Type->itemText( ix );
		if( key.compare( want, Qt::CaseInsensitive ) == 0 ||
		    text.contains( QLatin1Char( '(' ) + want + QLatin1Char( ')' ), Qt::CaseInsensitive ) )
		{
			pick = ix;
			break;
		}
	}
	if( pick < 0 )
		pick = 0;

	ui.CB_Computer_Type->blockSignals( true );
	ui.CB_Computer_Type->setCurrentIndex( pick );
	ui.CB_Computer_Type->blockSignals( false );

	const QString key = ui.CB_Computer_Type->itemData( pick, Qt::UserRole ).toString();
	if( ! key.isEmpty() )
	{
		Selected_Target = key;
		Selected_Target.remove( QStringLiteral( "qemu-system-" ) );
		if( New_VM )
			New_VM->Set_Computer_Type( key );
		if( All_Systems.contains( key ) )
		{
			QEMU_Probe_Catalog::Merge_Into( All_Systems[ key ] );
			Current_Devices = &All_Systems[ key ];
		}
	}
}

bool VM_Wizard_Window::Ensure_Emulator_Ready()
{
	if( ! All_Systems.isEmpty() )
		return true;

	Current_Emulator = Get_Default_Emulator();
	All_Systems = Current_Emulator.Get_Devices();

	// Do not Merge_Into every architecture on the UI thread. Catalogs load
	// when a target is selected; Load_Architecture is cached after first read.

	if( ! All_Systems.isEmpty() )
	{
		const QMap<QString, QString> bins = Current_Emulator.Get_Binary_Files();
		for( QMap<QString, Available_Devices>::iterator it = All_Systems.begin(); it != All_Systems.end(); )
		{
			const QString path = bins.value( it.key() );
			const bool present = ( ! path.isEmpty() && QFile::exists( path ) )
				|| Wizard_QEMU_Binary_Present( it.key() );
			if( ! present )
				it = All_Systems.erase( it );
			else
				++it;
		}
		ui.CB_Computer_Type->blockSignals( true );
		ui.CB_Computer_Type->clear();
		for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); ++it )
			ui.CB_Computer_Type->addItem( it.value().System.Caption, it.key() );
		ui.CB_Computer_Type->blockSignals( false );
		Select_Host_Default_Computer();
		return true;
	}

	// Only trigger disk/binary scan if devices list is uninitialized in settings
	const QString srcMode = AQ_Get_QEMU_Source_Mode();
	if( srcMode == QLatin1String( "system" ) && AQ_Has_System_QEMU() )
	{
		const QString sys_dir = AQ_Get_System_QEMU_Dir();
		if( AQ_Apply_QEMU_Dir_As_Default_Emulator( sys_dir, tr( "System QEMU" ) ) )
		{
			Current_Emulator = Get_Default_Emulator();
			All_Systems = Current_Emulator.Get_Devices();
		}
	}
	else if( AQ_Has_Bundled_QEMU() )
	{
		const QString bundled = AQ_Get_Bundled_QEMU_Dir();
		if( AQ_Apply_QEMU_Dir_As_Default_Emulator( bundled, tr( "Built-in QEMU" ) ) )
		{
			Current_Emulator = Get_Default_Emulator();
			All_Systems = Current_Emulator.Get_Devices();
		}
	}

	// If still empty, check the application directory directly
	if( All_Systems.isEmpty() )
	{
		const QString app_dir = QCoreApplication::applicationDirPath();
		if( AQ_Apply_QEMU_Dir_As_Default_Emulator( app_dir, tr( "Portable QEMU" ) ) )
		{
			Current_Emulator = Get_Default_Emulator();
			All_Systems = Current_Emulator.Get_Devices();
		}
	}

	// Catalog & binary auto-discovery fallback
	if( All_Systems.isEmpty() )
	{
		const QString appDir = QCoreApplication::applicationDirPath();
		QString qemuDir = AQ_Get_Bundled_QEMU_Dir();
		if( qemuDir.isEmpty() ) qemuDir = appDir;

		QMap<QString, QString> bins = System_Info::Find_QEMU_Binary_Files( qemuDir );
		for( auto it = bins.constBegin(); it != bins.constEnd(); ++it )
		{
			if( it.value().isEmpty() || ! QFile::exists( it.value() ) )
				continue;
			Available_Devices ad;
			QEMU_Probe_Catalog::Use_Binary_Path( it.value() );
			if( QEMU_Probe_Catalog::Load_Architecture( it.key(), ad ) )
			{
				All_Systems[ it.key() ] = ad;
			}
			else
			{
				ad.System.QEMU_Name = it.key();
				ad.System.Caption = it.key();
				if( it.key().contains( "aarch64" ) )
				{
					ad.System.Caption = tr( "ARM64 / AArch64 (qemu-system-aarch64)" );
					ad.Machine_List.append( Device_Map( tr( "Generic Virtual Machine (virt)" ), "virt" ) );
					ad.CPU_List.append( Device_Map( tr( "max" ), "max" ) );
					ad.CPU_List.append( Device_Map( tr( "cortex-a57" ), "cortex-a57" ) );
					ad.CPU_List.append( Device_Map( tr( "cortex-a72" ), "cortex-a72" ) );
					ad.CPU_List.append( Device_Map( tr( "host" ), "host" ) );
					ad.Video_Card_List.append( Device_Map( tr( "virtio-gpu-pci" ), "virtio-gpu-pci" ) );
					ad.Video_Card_List.append( Device_Map( tr( "ramfb" ), "ramfb" ) );
					ad.Video_Card_List.append( Device_Map( tr( "VMware SVGA" ), "vmware-svga" ) );
					ad.Network_Card_List.append( Device_Map( tr( "virtio-net-pci" ), "virtio-net-pci" ) );
					ad.Network_Card_List.append( Device_Map( tr( "e1000" ), "e1000" ) );
				}
				else
				{
					ad.System.Caption = tr( "%1 (%2)" ).arg( it.key(), it.key() );
					ad.Machine_List.append( Device_Map( tr( "Standard PC (q35 + ICH9)" ), "q35" ) );
					ad.Machine_List.append( Device_Map( tr( "Standard PC (i440FX + PIIX)" ), "pc" ) );
					ad.CPU_List.append( Device_Map( tr( "max" ), "max" ) );
					ad.CPU_List.append( Device_Map( tr( "host" ), "host" ) );
					ad.Video_Card_List.append( Device_Map( tr( "virtio-vga" ), "virtio-vga" ) );
					ad.Video_Card_List.append( Device_Map( tr( "qxl-vga" ), "qxl-vga" ) );
					ad.Video_Card_List.append( Device_Map( tr( "VMware SVGA" ), "vmware-svga" ) );
					ad.Network_Card_List.append( Device_Map( tr( "virtio-net-pci" ), "virtio-net-pci" ) );
					ad.Network_Card_List.append( Device_Map( tr( "e1000" ), "e1000" ) );
				}
				ad.Audio_Card_List.Audio_VirtIO = true;
				ad.Audio_Card_List.Audio_HDA = true;
				ad.Audio_Card_List.Audio_USB = true;
				QEMU_Probe_Catalog::Merge_Into( ad );
				All_Systems[ it.key() ] = ad;
			}
		}

		if( ! All_Systems.isEmpty() )
		{
			Emulator emul;
			emul.Set_Name( tr( "Default QEMU" ) );
			emul.Set_Path( qemuDir );
			emul.Set_Binary_Files( bins );
			emul.Set_Devices( All_Systems );
			emul.Set_Default( true );
			emul.Save();
			Update_Emulators_List();
		}
	}

	if( All_Systems.isEmpty() )
	{
		AQGraphic_Warning( tr("Emulator"), tr("Cannot get emulator devices. Check QEMU installation.") );
		return false;
	}

	ui.CB_Computer_Type->blockSignals( true );
	ui.CB_Computer_Type->clear();
	for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); ++it )
		ui.CB_Computer_Type->addItem( it.value().System.Caption, it.key() );
	ui.CB_Computer_Type->blockSignals( false );
	Select_Host_Default_Computer();

	return true;
}

bool VM_Wizard_Window::Apply_Selected_Computer_Type( const QString &target )
{
	QString qemu_name = "qemu-system-" + target;
	if( ! All_Systems.contains( qemu_name ) )
	{
		// Prefer exact qemu-system-<target>; only then fall back to suffix match
		bool found = false;
		const QString suffix = QStringLiteral( "qemu-system-" ) + target;
		for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); ++it )
		{
			if( it.key().compare( suffix, Qt::CaseInsensitive ) == 0 ||
			    it.value().System.QEMU_Name.compare( suffix, Qt::CaseInsensitive ) == 0 )
			{
				qemu_name = it.key();
				found = true;
				break;
			}
		}
		if( ! found )
		{
			const QString exact = QStringLiteral( "qemu-system-" ) + target;
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); ++it )
			{
				if( it.key().compare( exact, Qt::CaseInsensitive ) == 0 ||
				    it.value().System.QEMU_Name.compare( exact, Qt::CaseInsensitive ) == 0 ||
				    it.key().compare( target, Qt::CaseInsensitive ) == 0 )
				{
					qemu_name = it.key();
					found = true;
					break;
				}
			}
		}
		if( ! found )
		{
			// Try auto-refreshing built-in bundled QEMU binaries
			const QString bundled = AQ_Get_Bundled_QEMU_Dir();
			if( AQ_Apply_QEMU_Dir_As_Default_Emulator( bundled, tr( "Built-in QEMU" ) ) )
			{
				Current_Emulator = Get_Default_Emulator();
				All_Systems = Current_Emulator.Get_Devices();
				if( All_Systems.contains( qemu_name ) )
				{
					found = true;
				}
				else
				{
					for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); ++it )
					{
						if( it.key().compare( suffix, Qt::CaseInsensitive ) == 0 ||
						    it.value().System.QEMU_Name.compare( suffix, Qt::CaseInsensitive ) == 0 ||
						    it.key().compare( target, Qt::CaseInsensitive ) == 0 )
						{
							qemu_name = it.key();
							found = true;
							break;
						}
					}
				}
			}
		}
		if( ! found )
		{
			// Create a synthetic fallback device entry for this target so wizard never blocks navigation
			Available_Devices fallbackDev;
			fallbackDev.System.QEMU_Name = qemu_name;
			fallbackDev.System.Caption = tr( "QEMU %1 System" ).arg( target );
			All_Systems[ qemu_name ] = fallbackDev;
			found = true;
		}
	}

	QEMU_Probe_Catalog::Merge_Into( All_Systems[ qemu_name ] );
	Current_Devices = &All_Systems[ qemu_name ];
	New_VM->Set_Computer_Type( Current_Devices->System.QEMU_Name );
	if( ! Current_Devices->System.QEMU_Name.contains( QLatin1String( "applesoc" ), Qt::CaseInsensitive ) )
		New_VM->Use_Apple_SoC_Profile( false );
	// Keep Selected_Target aligned with the resolved binary (not a fuzzy partial)
	Selected_Target = Current_Devices->System.QEMU_Name;
	Selected_Target.remove( QStringLiteral( "qemu-system-" ) );

	// Sync Architecture list label when known
	{
		QJsonObject targets = Wizard_Trees.value( "architecture_targets" ).toObject();
		for( QJsonObject::const_iterator it = targets.constBegin(); it != targets.constEnd(); ++it )
		{
			if( it.value().toString() == Selected_Target )
			{
				Selected_Arch_Name = it.key();
				break;
			}
		}
	}

	// Sync combo for Generate path — set Computer Type BEFORE checking Generate,
	// so on_RB_Generate_VM_toggled cannot stomp a 32-bit OS default with 64-bit.
	bool matched = false;
	for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
	{
		const QString key = ui.CB_Computer_Type->itemData( ix, Qt::UserRole ).toString();
		if( ui.CB_Computer_Type->itemText(ix) == Current_Devices->System.Caption ||
		    ( ! key.isEmpty() && key.compare( Current_Devices->System.QEMU_Name, Qt::CaseInsensitive ) == 0 ) ||
		    ( ! key.isEmpty() && key.compare( qemu_name, Qt::CaseInsensitive ) == 0 ) )
		{
			ui.CB_Computer_Type->setCurrentIndex( ix );
			matched = true;
			break;
		}
	}
	ui.RB_Generate_VM->setChecked( true );
	if( ! matched )
	{
		// Caption may differ after emulator probe; try QEMU name substring
		for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
		{
			const QString text = ui.CB_Computer_Type->itemText( ix );
			if( text.contains( Selected_Target, Qt::CaseInsensitive ) ||
			    ( Selected_Target == QLatin1String( "i386" ) &&
			      ( text.contains( QLatin1String( "32Bit" ), Qt::CaseInsensitive ) ||
			        text.contains( QLatin1String( "i386" ), Qt::CaseInsensitive ) ) ) ||
			    ( Selected_Target == QLatin1String( "x86_64" ) &&
			      ( text.contains( QLatin1String( "64Bit" ), Qt::CaseInsensitive ) ||
			        text.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) ) ) )
			{
				// Avoid matching x86_64 when looking for i386 via "x86"
				if( Selected_Target == QLatin1String( "i386" ) &&
				    ( text.contains( QLatin1String( "64Bit" ), Qt::CaseInsensitive ) ||
				      text.contains( QLatin1String( "x86_64" ), Qt::CaseInsensitive ) ) )
					continue;
				ui.CB_Computer_Type->setCurrentIndex( ix );
				matched = true;
				break;
			}
		}
	}
	return true;
}

void VM_Wizard_Window::Apply_Platform_Binding( const QString &platform_display )
{
	Selected_Platform_Name = platform_display;
	QJsonObject bindings = Wizard_Trees.value( "platform_bindings" ).toObject();
	QJsonObject b = bindings.value( platform_display ).toObject();
	if( b.isEmpty() )
	{
		// Catalog-picked leaf may already store machine/target on tree item
		QTreeWidgetItem *item = Tree_Platform ? Tree_Platform->currentItem() : nullptr;
		if( ! item && Tree_Arch_Machines )
			item = Tree_Arch_Machines->currentItem();
		if( item )
		{
			Selected_Machine_Id = item->data( 0, Qt::UserRole ).toString();
			QString t = item->data( 0, Qt::UserRole + 1 ).toString();
			if( ! t.isEmpty() )
				Selected_Target = t;
		}
		if( Selected_Machine_Id.isEmpty() )
			Selected_Machine_Id = "virt";
		if( Selected_Target.isEmpty() )
			Selected_Target = "x86_64";
		Guest_Machine_Candidates = QStringList{ Selected_Machine_Id };
	}
	else
	{
		Selected_Target = b.value( "target" ).toString( "x86_64" );
		Guest_Machine_Candidates = Json_String_Or_Array( b, "machine", QStringList{ b.value( "machine" ).toString( "virt" ) } );
		Selected_Machine_Id = Guest_Machine_Candidates.isEmpty() ? "virt" : Guest_Machine_Candidates.first();
	}
	New_VM->Set_Machine_Type( Selected_Machine_Id );

	// Pre-fill hardware capabilities for the selected platform/target/machine
	const Guest_Capabilities caps = AQ_Compute_Guest_Capabilities(
		QString(), Selected_Target, Selected_Machine_Id );
	Guest_Disk_Bus = caps.default_disk;
	Guest_Video_Card = caps.default_video;
	Guest_NIC_Model = caps.default_nic.isEmpty() ? QStringLiteral( "e1000" ) : caps.default_nic;
	Apply_Sound_Preset( caps.default_sound );
	Guest_Use_VirtIO_Extras = caps.prefer_virtio && caps.allow_virtio_extras;
	Reset_Wizard_Firmware();
	Clamp_Guest_Devices_To_Probe();
}

void VM_Wizard_Window::Apply_Sound_Preset( const QString &preset )
{
	Guest_Sound = VM::Sound_Cards();
	if( preset == "none" )
		return;
	if( preset == "sb16" )
		Guest_Sound.Audio_sb16 = true;
	else if( preset == "sb16_adlib_pcspk" )
	{
		Guest_Sound.Audio_sb16 = true;
		Guest_Sound.Audio_Adlib = true;
		Guest_Sound.Audio_PC_Speaker = true;
	}
	else if( preset == "sb16_es1370_pcspk" )
	{
		Guest_Sound.Audio_sb16 = true;
		Guest_Sound.Audio_es1370 = true;
		Guest_Sound.Audio_PC_Speaker = true;
	}
	else if( preset == "es1370" )
		Guest_Sound.Audio_es1370 = true;
	else if( preset == "es1370_ac97" )
	{
		Guest_Sound.Audio_es1370 = true;
		Guest_Sound.Audio_AC97 = true;
	}
	else if( preset == "ac97" )
		Guest_Sound.Audio_AC97 = true;
	else if( preset == "pcspk" )
		Guest_Sound.Audio_PC_Speaker = true;
	else if( preset == "virtio" )
		Guest_Sound.Audio_VirtIO = true;
	else if( preset == "hda_virtio" )
	{
		Guest_Sound.Audio_HDA = true;
		Guest_Sound.Audio_VirtIO = true;
	}
	else // hda (default modern)
		Guest_Sound.Audio_HDA = true;
}

void VM_Wizard_Window::Reset_Wizard_Firmware()
{
	if( ! New_VM )
		return;
	New_VM->Use_UEFI( false );
	New_VM->Set_UEFI_CODE_File( QString() );
	New_VM->Set_UEFI_VARS_File( QString() );
}

static bool Device_List_Has( const QList<Device_Map> &list, const QString &name )
{
	if( name.trimmed().isEmpty() )
		return false;
	for( int i = 0; i < list.count(); ++i )
	{
		if( list[i].QEMU_Name.compare( name, Qt::CaseInsensitive ) == 0 )
			return true;
	}
	return false;
}

// Probe machine help lists versioned ids such as pc-i440fx-9.2 and q35-9.2.
// AQEMU stores the short names pc and q35, which still launch on those binaries.
static bool Machine_List_Has( const QList<Device_Map> &list, const QString &name )
{
	if( Device_List_Has( list, name ) )
		return true;
	const QString want = name.trimmed().toLower();
	if( want.isEmpty() )
		return false;
	const bool want_pc = want == QLatin1String( "pc" ) || want == QLatin1String( "pc-i440fx" )
		|| want.startsWith( QLatin1String( "pc-i440fx-" ) );
	const bool want_q35 = want == QLatin1String( "q35" ) || want.startsWith( QLatin1String( "q35-" ) );
	if( ! want_pc && ! want_q35 )
		return false;
	for( int i = 0; i < list.count(); ++i )
	{
		const QString id = list[i].QEMU_Name.trimmed().toLower();
		if( want_pc && ( id == QLatin1String( "pc" ) || id == QLatin1String( "pc-i440fx" )
		                 || id.startsWith( QLatin1String( "pc-i440fx-" ) ) ) )
			return true;
		if( want_q35 && ( id == QLatin1String( "q35" ) || id.startsWith( QLatin1String( "q35-" ) ) ) )
			return true;
	}
	return false;
}

static bool Wizard_Name_Is_iOS( const QString &name )
{
	const QString n = name.trimmed();
	return n.compare( QLatin1String( "iOS" ), Qt::CaseInsensitive ) == 0
		|| n.startsWith( QLatin1String( "iOS " ), Qt::CaseInsensitive )
		|| n.startsWith( QLatin1String( "iOS(" ), Qt::CaseInsensitive );
}

static bool Wizard_QEMU_Binary_Present( const QString &qemu_name )
{
	QString exe = qemu_name.trimmed();
	if( exe.isEmpty() )
		return false;
	if( ! exe.endsWith( QLatin1String( ".exe" ), Qt::CaseInsensitive ) )
		exe += QLatin1String( ".exe" );
	const QString app_dir = QCoreApplication::applicationDirPath();
	if( QFile::exists( QDir( app_dir ).filePath( exe ) ) )
		return true;
	const QString bundled = AQ_Get_Bundled_QEMU_Dir();
	return ! bundled.isEmpty() && QFile::exists( QDir( bundled ).filePath( exe ) );
}

static QString Wizard_QEMU_Name_From_Arch_Label( const QString &label )
{
	const int p1 = label.indexOf( QLatin1Char( '(' ) );
	const int p2 = label.indexOf( QLatin1Char( ')' ) );
	if( p1 > 0 && p2 > p1 )
	{
		const QString bin = label.mid( p1 + 1, p2 - p1 - 1 ).trimmed();
		if( bin.startsWith( QLatin1String( "qemu-system-" ) ) )
			return bin;
	}
	return QString();
}

static QString Reims_Video_For_Probe( const QMap<QString, Available_Devices> &systems )
{
	Q_UNUSED( systems );
	const QString computer = QStringLiteral( "qemu-system-reimsvgpu" );
	Available_Devices probe;
	QList<Device_Map> video;
	if( QEMU_Probe_Catalog::Load_Architecture( computer, probe ) )
		video = probe.Video_Card_List;
#ifdef Q_OS_WIN
	// Native Windows Reims launch uses apple-gfx-pci when that binary lists it.
	if( Device_List_Has( video, QStringLiteral( "apple-gfx-pci" ) ) )
		return QStringLiteral( "apple-gfx-pci" );
#endif
	if( Device_List_Has( video, QStringLiteral( "reims-vgpu-pci" ) ) )
		return QStringLiteral( "reims-vgpu-pci" );
	if( Device_List_Has( video, QStringLiteral( "apple-gfx-pci" ) ) )
		return QStringLiteral( "apple-gfx-pci" );
	return QStringLiteral( "reims-vgpu-pci" );
}

static QString First_Listed_Device( const QList<Device_Map> &list, const QStringList &prefer )
{
	for( int i = 0; i < prefer.count(); ++i )
	{
		if( Device_List_Has( list, prefer.at( i ) ) )
			return prefer.at( i );
	}
	if( ! list.isEmpty() )
		return list.first().QEMU_Name;
	return QString();
}

void VM_Wizard_Window::Clamp_Guest_Devices_To_Probe()
{
	if( ! New_VM )
		return;

	QString qemu_name = New_VM->Get_Computer_Type();
	if( qemu_name.isEmpty() && ! Selected_Target.isEmpty() )
		qemu_name = QStringLiteral( "qemu-system-" ) + Selected_Target;
	if( qemu_name.isEmpty() )
		return;
	if( ! All_Systems.contains( qemu_name ) )
	{
		Available_Devices created;
		created.System.QEMU_Name = qemu_name;
		All_Systems.insert( qemu_name, created );
	}
	if( All_Systems[ qemu_name ].System.QEMU_Name.isEmpty() )
		All_Systems[ qemu_name ].System.QEMU_Name = qemu_name;
	QEMU_Probe_Catalog::Merge_Into( All_Systems[ qemu_name ] );
	const Available_Devices &ad = All_Systems[ qemu_name ];
	const bool apple_soc = qemu_name.contains( QLatin1String( "applesoc" ), Qt::CaseInsensitive );
	if( ! apple_soc && New_VM->Use_Apple_SoC_Profile() )
		New_VM->Use_Apple_SoC_Profile( false );

	QString machine = New_VM->Get_Machine_Type();
	if( machine.isEmpty() )
		machine = Selected_Machine_Id;
	const QString machine_base = machine.section( QLatin1Char( ',' ), 0, 0 );
	if( ! machine_base.isEmpty() && ! ad.Machine_List.isEmpty()
	    && ! Machine_List_Has( ad.Machine_List, machine_base ) )
	{
		const QString repl = First_Listed_Device( ad.Machine_List,
			QStringList() << Selected_Machine_Id << QStringLiteral( "virt" )
			              << QStringLiteral( "q35" ) << QStringLiteral( "pc" ) );
		if( ! repl.isEmpty() )
		{
			Selected_Machine_Id = repl;
			New_VM->Set_Machine_Type( repl );
		}
	}

	QString cpu = New_VM->Get_CPU_Type().trimmed();
	const bool cpu_host = cpu.compare( QLatin1String( "host" ), Qt::CaseInsensitive ) == 0;
#ifdef Q_OS_WIN
	const bool host_cpu_ok = false;
#else
	const bool host_cpu_ok = true;
#endif
	if( cpu_host && ( ! host_cpu_ok || ! Device_List_Has( ad.CPU_List, QStringLiteral( "host" ) ) ) )
		cpu.clear();
	if( ! cpu.isEmpty() && ! ad.CPU_List.isEmpty() )
	{
		QString listed;
		for( int i = 0; i < ad.CPU_List.count(); ++i )
		{
			if( ad.CPU_List[i].QEMU_Name.compare( cpu, Qt::CaseInsensitive ) == 0 )
			{
				listed = ad.CPU_List[i].QEMU_Name;
				break;
			}
		}
		cpu = listed;
	}
	if( cpu.isEmpty() )
	{
		cpu = Recommended_CPU_Type();
		if( cpu.compare( QLatin1String( "host" ), Qt::CaseInsensitive ) == 0
		    && ( ! host_cpu_ok || ! Device_List_Has( ad.CPU_List, QStringLiteral( "host" ) ) ) )
			cpu.clear();
		if( cpu.isEmpty() || ( ! ad.CPU_List.isEmpty() && ! Device_List_Has( ad.CPU_List, cpu ) ) )
			cpu = First_Listed_Device( ad.CPU_List,
				QStringList() << QStringLiteral( "max" ) << QStringLiteral( "qemu64" )
				              << QStringLiteral( "pentium2" ) << QStringLiteral( "any" ) );
		if( ! cpu.isEmpty() )
			New_VM->Set_CPU_Type( cpu );
	}
	else if( cpu != New_VM->Get_CPU_Type() )
		New_VM->Set_CPU_Type( cpu );

	if( apple_soc )
	{
		// Inferno Apple SoC has an onboard display. Do not copy a PC video card onto it.
		New_VM->Set_Video_Card( QString() );
		Guest_Video_Card = QStringLiteral( "none" );
	}

	// Prefer the probe file for this binary. The in-memory device list can still
	// hold a previous guest's std/cg3 card when the catalog merge did not replace it.
	Available_Devices probe_video;
	const bool have_probe_video = QEMU_Probe_Catalog::Load_Architecture( qemu_name, probe_video );
	const QList<Device_Map> &video_list = have_probe_video
		? probe_video.Video_Card_List
		: ad.Video_Card_List;

	QString video = New_VM->Get_Video_Card().trimmed();
	if( video.isEmpty() )
		video = Guest_Video_Card.trimmed();
	if( ! apple_soc )
	{
		auto video_listed = [ & ]( const QString &name ) -> bool {
			if( name.trimmed().isEmpty() )
				return false;
			if( Device_List_Has( video_list, name ) )
				return true;
			QString canon = name;
			if( name.compare( QLatin1String( "std" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "VGA" );
			else if( name.compare( QLatin1String( "VGA" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "std" );
			else if( name.compare( QLatin1String( "qxl" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "qxl-vga" );
			else if( name.compare( QLatin1String( "qxl-vga" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "qxl" );
			else if( name.compare( QLatin1String( "virtio" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "virtio-vga" );
			else if( name.compare( QLatin1String( "virtio-vga" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "virtio" );
			else if( name.compare( QLatin1String( "cirrus" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "cirrus-vga" );
			else if( name.compare( QLatin1String( "cirrus-vga" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "cirrus" );
			else if( name.compare( QLatin1String( "virtio-gpu-pci" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "virtio-gpu" );
			else if( name.compare( QLatin1String( "virtio-gpu" ), Qt::CaseInsensitive ) == 0 )
				canon = QStringLiteral( "virtio-gpu-pci" );
			return Device_List_Has( video_list, canon );
		};

		bool only_none = ! video_list.isEmpty();
		for( int i = 0; i < video_list.count() && only_none; ++i )
		{
			if( video_list[i].QEMU_Name.compare( QLatin1String( "none" ), Qt::CaseInsensitive ) != 0 )
				only_none = false;
		}
		if( video_list.isEmpty() )
			only_none = have_probe_video;

		const Guest_Capabilities caps = Current_Guest_Capabilities();
		const bool onboard_video = caps.default_video.trimmed().isEmpty()
			&& ( caps.guest_class == Guest_Capabilities::Classic_Mac
			     || New_VM->Get_Machine_Type().contains( QLatin1String( "mac99" ), Qt::CaseInsensitive )
			     || New_VM->Get_Machine_Type().contains( QLatin1String( "g3beige" ), Qt::CaseInsensitive )
			     || New_VM->Get_Machine_Type().contains( QLatin1String( "q800" ), Qt::CaseInsensitive ) );
		const QString guest_video = Guest_Video_Card.trimmed();

		if( only_none )
		{
			video = QStringLiteral( "none" );
		}
		else if( onboard_video
		         && ( video.isEmpty()
		              || video.compare( QLatin1String( "none" ), Qt::CaseInsensitive ) == 0
		              || video.compare( QLatin1String( "std" ), Qt::CaseInsensitive ) == 0
		              || ! video_listed( video ) ) )
		{
			// Classic Mac boards already have a framebuffer. A PC virtio/std card
			// is the wrong launch default even when the binary lists that device.
			video.clear();
		}
		else if( video.isEmpty()
		         || video.compare( QLatin1String( "none" ), Qt::CaseInsensitive ) == 0
		         || ! video_listed( video ) )
		{
			if( video_listed( guest_video )
			    && guest_video.compare( QLatin1String( "none" ), Qt::CaseInsensitive ) != 0 )
			{
				video = guest_video;
			}
			else
			{
				QStringList prefer;
				if( qemu_name.contains( QLatin1String( "reims" ), Qt::CaseInsensitive ) )
					prefer << QStringLiteral( "apple-gfx-pci" ) << QStringLiteral( "reims-vgpu-pci" );
				prefer << QStringLiteral( "virtio-gpu-pci" ) << QStringLiteral( "virtio-gpu-device" )
				       << QStringLiteral( "virtio-vga" ) << QStringLiteral( "VGA" )
				       << QStringLiteral( "std" ) << QStringLiteral( "cirrus-vga" )
				       << QStringLiteral( "cirrus" ) << QStringLiteral( "none" );
				video = First_Listed_Device( video_list, prefer );
				if( video.isEmpty() )
					video = QStringLiteral( "none" );
			}
		}
		else if( qemu_name.contains( QLatin1String( "reims" ), Qt::CaseInsensitive )
		         && video_listed( QStringLiteral( "apple-gfx-pci" ) )
		         && video.compare( QLatin1String( "reims-vgpu-pci" ), Qt::CaseInsensitive ) == 0
		         && ! video_listed( QStringLiteral( "reims-vgpu-pci" ) ) )
		{
			video = QStringLiteral( "apple-gfx-pci" );
		}

		if( onboard_video && video.isEmpty() )
		{
			Guest_Video_Card.clear();
			New_VM->Set_Video_Card( QString() );
		}
		else if( ! video.isEmpty() )
		{
			Guest_Video_Card = video;
			New_VM->Set_Video_Card( video );
		}
	}

	QString nic = Guest_NIC_Model.trimmed();
	if( nic.isEmpty() && New_VM->Get_Network_Cards_Count() > 0 )
		nic = New_VM->Get_Network_Card( 0 ).Get_Card_Model().trimmed();
	if( ! nic.isEmpty() && nic.compare( QLatin1String( "none" ), Qt::CaseInsensitive ) != 0
	    && ! Device_List_Has( ad.Network_Card_List, nic ) )
	{
		nic = First_Listed_Device( ad.Network_Card_List,
			QStringList() << QStringLiteral( "virtio-net-pci" ) << QStringLiteral( "virtio-net-device" )
			              << QStringLiteral( "virtio-net" ) << QStringLiteral( "e1000" )
			              << QStringLiteral( "rtl8139" ) << QStringLiteral( "ne2k_pci" )
			              << QStringLiteral( "lance" ) << QStringLiteral( "xgmac" ) );
		if( nic.isEmpty() )
			nic = QStringLiteral( "none" );
		Guest_NIC_Model = nic;
	}
	if( ! Guest_NIC_Model.isEmpty() && New_VM->Get_Network_Cards_Count() > 0 )
	{
		QList<VM_Net_Card> cards = New_VM->Get_Network_Cards();
		cards[0].Set_Card_Model( Guest_NIC_Model );
		New_VM->Set_Network_Cards( cards );
	}
}

void VM_Wizard_Window::Apply_OS_Defaults( const QString &os_name )
{
	Selected_OS_Name = os_name;
	ui.Edit_VM_Name->setText( os_name );
	Reset_Wizard_Firmware();
	if( New_VM )
	{
		New_VM->Set_CPU_Type( QString() );
		// Drop the previous guest's video so a later clamp cannot keep std/cg3
		// on a binary that does not list that card.
		New_VM->Set_Video_Card( QStringLiteral( "none" ) );
		const bool apple_os = Wizard_Name_Is_iOS( os_name )
			|| os_name.contains( QLatin1String( "Apple Silicon" ), Qt::CaseInsensitive )
			|| os_name.contains( QLatin1String( "applesoc" ), Qt::CaseInsensitive );
		if( ! apple_os )
			New_VM->Use_Apple_SoC_Profile( false );
	}

	Guest_Suggest_Win2K_Hack = false;
	Guest_Sound = VM::Sound_Cards();
	Guest_RAM_MB = 2048;
	Guest_HDD_GB = 20.0;
	Guest_NIC_Model = "e1000";
	Guest_TrueNAS_Lab = false;
	Guest_Folder_Backed = false;
	Guest_Storage_Network = false;
	Guest_CPU_Type.clear();
	Guest_Compat_Tip.clear();
	Guest_Machine_Candidates.clear();
	Guest_Disk_Bus_Candidates.clear();
	Guest_NIC_Candidates.clear();
	Guest_Sound_Candidates.clear();
	Guest_VGA_Candidates.clear();

	const QString host = AQ_Get_Host_CPU_Architecture();
	const bool host_arm = ( host == "aarch64" );


	// Only invent target/machine for Guest-OS path (Platform/Arch already chose hardware)
	if( Current_Method != Method_Guest_OS )
	{
		Guest_Compat_Tip = tr( "Select or confirm a guest OS. Architecture stays fully editable." );
		Update_Guest_Compat_Tip();
		return;
	}

	QJsonObject profiles = Wizard_Trees.value( "os_profiles" ).toObject();
	QJsonObject profile = profiles.value( os_name ).toObject();

	if( profile.isEmpty() )
	{
		Selected_Target = host_arm ? "aarch64" : "x86_64";
		Selected_Machine_Id = host_arm ? "virt" : "q35";
		Guest_Machine_Candidates = QStringList{ Selected_Machine_Id };
		Guest_RAM_MB = 2048;
		Guest_Compat_Tip = tr( "No profile for \"%1\" — using host architecture default. "
		                       "Computer Type remains fully editable." ).arg( os_name );
	}
	else
	{
		const QJsonArray flags = profile.value( "flags" ).toArray();
		auto has_flag = [ &flags ]( const char *name ) -> bool {
			for( const QJsonValue &v : flags )
			{
				if( v.toString() == QLatin1String( name ) )
					return true;
			}
			return false;
		};

		Selected_Target = profile.value( "target" ).toString( "x86_64" );
		Guest_Machine_Candidates = Json_String_Or_Array( profile, "machine", QStringList{ "q35" } );
		Selected_Machine_Id = Guest_Machine_Candidates.isEmpty() ? "q35" : Guest_Machine_Candidates.first();
		Guest_Disk_Bus_Candidates = Json_String_Or_Array( profile, "disk_bus" );
		Guest_NIC_Candidates = Json_String_Or_Array( profile, "nic" );
		Guest_Sound_Candidates = Json_String_Or_Array( profile, "sound" );
		Guest_VGA_Candidates = Json_String_Or_Array( profile, "vga" );

		Guest_RAM_MB = profile.value( "ram_mb" ).toInt( 2048 );
		Guest_HDD_GB = profile.value( "hdd_gb" ).toDouble( 20.0 );
		Guest_NIC_Model = Guest_NIC_Candidates.isEmpty() ? "e1000" : Guest_NIC_Candidates.first();
		Guest_CPU_Type = profile.value( "cpu" ).toString();
		Apply_Sound_Preset( Guest_Sound_Candidates.isEmpty() ? "hda" : Guest_Sound_Candidates.first() );
		Guest_Compat_Tip = profile.value( "tip" ).toString();

		if( has_flag( "win2k_hack" ) )
			Guest_Suggest_Win2K_Hack = true;

		Guest_TrueNAS_Lab = has_flag( "truenas_lab" );
		Guest_Folder_Backed = has_flag( "folder_backed" );
		Guest_Storage_Network = has_flag( "storage_network" );
		if( Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network )
		{
			Guest_RAM_MB = 8192;
			Guest_NIC_Model = QStringLiteral( "virtio-net-pci" );
			Guest_NIC_Candidates = QStringList{ QStringLiteral( "virtio-net-pci" ) };
			Apply_X86_OVMF();
		}

		if( has_flag( "4kn_default" ) || os_name.contains( "TrueNAS", Qt::CaseInsensitive ) )
		{
			Guest_Sector_Size = QStringLiteral( "4096" );
			if( CB_Typical_Sector_Size )
				CB_Typical_Sector_Size->setCurrentIndex( 2 );
			if( CB_Dev_Sector_Size )
				CB_Dev_Sector_Size->setCurrentIndex( 2 );
		}
		else
		{
			Guest_Sector_Size = QStringLiteral( "512" );
			if( CB_Typical_Sector_Size )
				CB_Typical_Sector_Size->setCurrentIndex( 0 );
			if( CB_Dev_Sector_Size )
				CB_Dev_Sector_Size->setCurrentIndex( 0 );
		}

		if( has_flag( "host_default" ) || Selected_Target == "host" )
		{
			Selected_Target = host_arm ? "aarch64" : "x86_64";
			Selected_Machine_Id = host_arm ? "virt" : "q35";
			Guest_Machine_Candidates = QStringList{ Selected_Machine_Id };
		}

		// Windows 11 on ARM host → AArch64 + virt guided path
		if( has_flag( "win11_host_arm" ) && host_arm )
		{
			Selected_Target = "aarch64";
			Selected_Machine_Id = "virt";
			Guest_Machine_Candidates = QStringList{ "virt" };
			Guest_RAM_MB = 8192;
			Guest_HDD_GB = 64.0;
			Guest_NIC_Model = "virtio-net-pci";
			Guest_NIC_Candidates = QStringList{ "virtio-net-pci" };
			Guest_Sound = VM::Sound_Cards();
			Guest_Sound.Audio_USB = true;
			Guest_Sound.Audio_VirtIO = true;
			Guest_Compat_Tip = tr( "Windows 11 on ARM host → AArch64 + virt (VirtIO). Architecture remains editable." );
		}

		// ARM64 Linux: ensure UEFI dual pflash, xHCI input, and host (KVM) vs max (TCG) CPU pairing
		if( has_flag( "arm64_linux" ) || ( Selected_Target == "aarch64" && os_name.contains( "ARM64" ) ) )
		{
			Selected_Target = QStringLiteral( "aarch64" );
			Selected_Machine_Id = QStringLiteral( "virt" );
			Guest_Machine_Candidates = QStringList{ QStringLiteral( "virt" ) };
			New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-aarch64" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "virt" ) );
			New_VM->Use_USB_Hub( true );
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Set_Mouse_USB_Controller( QStringLiteral( "xhci" ) );

			// CPU Pairing: host (KVM) on a Linux ARM64 host, max on Windows and x86_64.
			// Windows aarch64 QEMU rejects -cpu host unless the accelerator accepts it,
			// and TCG on this host does not.
#ifdef Q_OS_WIN
			const bool use_host_cpu = false;
#else
			const bool use_host_cpu = host_arm;
#endif
			if( use_host_cpu )
			{
				Guest_CPU_Type = QStringLiteral( "host" );
				New_VM->Set_CPU_Type( QStringLiteral( "host" ) );
				New_VM->Set_Machine_Accelerator( VM::KVM );
			}
			else
			{
				Guest_CPU_Type = QStringLiteral( "max" );
				New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
				if( ! host_arm )
					New_VM->Set_Machine_Accelerator( VM::TCG );
			}

			// Dual pflash UEFI Pairing (Code vs. Vars)
			New_VM->Use_UEFI( true );
			Emulator emul = Get_Default_Emulator();
			QMap<QString, QString> bins = emul.Get_Binary_Files();
			QString qemu_bin = bins.value( QStringLiteral( "qemu-system-aarch64" ) );
			QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "aarch64" ) );
			if( ! code.isEmpty() )
				New_VM->Set_UEFI_CODE_File( code );
			QString vm_base = Get_FS_Compatible_VM_Name( os_name );
			QString vm_dir = New_VM_Directory( vm_base );
			New_VM->Set_UEFI_VARS_File( vm_dir + vm_base + QStringLiteral( "_VARS.fd" ) );
		}
	}

	New_VM->Set_Machine_Type( Selected_Machine_Id );
	{
		const Guest_Capabilities caps = Current_Guest_Capabilities();
		Guest_Disk_Bus = caps.default_disk;
		if( ! Guest_Disk_Bus_Candidates.isEmpty() )
		{
			QStringList valid_disks;
			for( const auto &opt : caps.disk_options )
				valid_disks << opt.id;
			QString resolved_disk = Guest_Capabilities::Resolve_Optimal_Device(
				Guest_Disk_Bus_Candidates, valid_disks, caps.default_disk );
			if( ! resolved_disk.isEmpty() )
				Guest_Disk_Bus = resolved_disk;
		}

		Guest_Video_Card = caps.default_video;
		if( ! Guest_VGA_Candidates.isEmpty() )
		{
			QStringList valid_vgas;
			for( const auto &opt : caps.video_options )
				valid_vgas << opt.id;
			QString resolved_vga = Guest_Capabilities::Resolve_Optimal_Device(
				Guest_VGA_Candidates, valid_vgas, caps.default_video );
			if( ! resolved_vga.isEmpty() )
				Guest_Video_Card = resolved_vga;
		}

		Guest_Use_VirtIO_Extras = caps.prefer_virtio && caps.allow_virtio_extras;
		Guest_Use_GPU_Passthrough = false;
		Guest_GPU_PCI.clear();
		if( ! caps.allow_virtio_net &&
		    Guest_NIC_Model.contains( QLatin1String( "virtio" ), Qt::CaseInsensitive ) )
		{
			Guest_NIC_Model = caps.default_nic.isEmpty()
				? QStringLiteral( "e1000" )
				: caps.default_nic;
		}
		if( ! caps.allow_virtio_sound )
			Apply_Sound_Preset( caps.default_sound );
		if( Guest_Compat_Tip.isEmpty() )
			Guest_Compat_Tip = caps.summary;
	}
	if( Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network )
		Guest_NIC_Model = QStringLiteral( "virtio-net-pci" );
	Clamp_Guest_Devices_To_Probe();
	Update_Guest_Compat_Tip();
	Update_Lab_Disk_Page();
}

void VM_Wizard_Window::Update_Architecture_Page_Chrome()
{
	const bool three_path_generate = Three_Path_Active && ui.RB_Generate_VM->isChecked();
	const bool show_machine = ui.RB_Generate_VM->isChecked();

	// Hide unused legacy template row when Guest OS / Platform / Arch already chose the guest
	ui.RB_VM_Template->setVisible( ! three_path_generate );
	ui.Label_OS_Type->setVisible( ! three_path_generate );
	ui.CB_OS_Type->setVisible( ! three_path_generate );
	if( QWidget *line = ui.Template_Page->findChild<QWidget*>( "line" ) )
		line->setVisible( ! three_path_generate );

	if( three_path_generate )
	{
		ui.RB_Generate_VM->setText( tr( "&QEMU system (editable)" ) );
		ui.Label_Computer_Type->setText( tr( "Comp&uter Type:" ) );
	}
	else
	{
		ui.RB_Generate_VM->setText( tr( "&Generate VM (any QEMU arch)" ) );
	}

	if( Label_Wizard_Machine && CB_Wizard_Machine )
	{
		Label_Wizard_Machine->setVisible( show_machine );
		CB_Wizard_Machine->setVisible( show_machine );
		Label_Wizard_Machine->setEnabled( show_machine );
		CB_Wizard_Machine->setEnabled( show_machine );
		if( show_machine )
			Refresh_Wizard_Machine_Combo();
	}

	if( ! Label_Arch_Summary )
		return;

	if( ! three_path_generate || Selected_Target.isEmpty() )
	{
		Label_Arch_Summary->hide();
		return;
	}

	QString guest = Selected_OS_Name;
	if( guest.isEmpty() )
		guest = Selected_Platform_Name;
	if( guest.isEmpty() )
		guest = Selected_Arch_Name;
	if( guest.isEmpty() )
		guest = tr( "Custom" );

	const QString machine = Selected_Machine_Id.isEmpty()
		? tr( "(default)" )
		: Selected_Machine_Id;

	Label_Arch_Summary->setText( tr( "Guest: %1 → qemu-system-%2 + machine %3" )
		.arg( guest )
		.arg( Selected_Target )
		.arg( machine ) );
	Label_Arch_Summary->show();
}

void VM_Wizard_Window::Refresh_Wizard_Machine_Combo()
{
	if( ! CB_Wizard_Machine )
		return;

	const QString keep = Selected_Machine_Id.isEmpty()
		? CB_Wizard_Machine->currentText().trimmed()
		: Selected_Machine_Id;

	CB_Wizard_Machine->blockSignals( true );
	CB_Wizard_Machine->clear();

	QSet<QString> seen;
	auto add_machine = [&]( const QString &caption, const QString &id ) {
		if( id.isEmpty() || seen.contains( id ) )
			return;
		seen.insert( id );
		CB_Wizard_Machine->addItem( caption.isEmpty() ? id : caption, id );
	};

	if( Current_Devices )
	{
		for( int i = 0; i < Current_Devices->Machine_List.count(); ++i )
		{
			const Device_Map &m = Current_Devices->Machine_List[i];
			add_machine( m.Caption.isEmpty() ? m.QEMU_Name : m.Caption, m.QEMU_Name );
		}
	}

	Ensure_Machine_Catalog();
	QJsonArray binaries = Machine_Catalog.value( "binaries" ).toArray();
	for( int bi = 0; bi < binaries.size(); ++bi )
	{
		QJsonObject bo = binaries.at( bi ).toObject();
		if( bo.value( "target" ).toString() != Selected_Target )
			continue;
		QJsonArray machines = bo.value( "machines" ).toArray();
		for( int mi = 0; mi < machines.size(); ++mi )
		{
			QJsonObject m = machines.at( mi ).toObject();
			if( m.value( "hidden" ).toBool() )
				continue;
			const QString id = m.value( "name" ).toString();
			QString display = m.value( "display_name" ).toString();
			if( display.isEmpty() )
				display = id;
			add_machine( display, id );
		}
		break;
	}

	if( CB_Wizard_Machine->count() == 0 )
	{
		const QStringList live = Probe_Live_Machines( Selected_Target );
		for( const QString &mid : live )
			add_machine( mid, mid );
	}

	// Collect all available machine IDs
	QStringList available_machines;
	for( int i = 0; i < CB_Wizard_Machine->count(); ++i )
	{
		QString mid = CB_Wizard_Machine->itemData( i ).toString();
		if( mid.isEmpty() )
			mid = CB_Wizard_Machine->itemText( i ).trimmed();
		if( ! mid.isEmpty() )
			available_machines.append( mid );
	}

	// Priority candidates: from OS/platform profile, then keep
	QStringList candidates = Guest_Machine_Candidates;
	if( candidates.isEmpty() && ! keep.isEmpty() )
		candidates << keep;

	QString default_fallback = keep;
	if( default_fallback.isEmpty() )
	{
		if( Selected_Target == QLatin1String( "x86_64" ) || Selected_Target == QLatin1String( "i386" ) )
			default_fallback = QStringLiteral( "q35" );
		else if( Selected_Target == QLatin1String( "ppc" ) || Selected_Target == QLatin1String( "ppc64" ) )
			default_fallback = QStringLiteral( "mac99" );
		else if( Selected_Target.startsWith( QLatin1String( "sparc" ) ) )
			default_fallback = QStringLiteral( "sun4u" );
		else if( Selected_Target.startsWith( QLatin1String( "mips" ) ) )
			default_fallback = QStringLiteral( "malta" );
		else
			default_fallback = QStringLiteral( "virt" );
	}

	QString resolved = Guest_Capabilities::Resolve_Optimal_Device(
		candidates, available_machines, default_fallback );

	if( resolved.isEmpty() && ! available_machines.isEmpty() )
		resolved = available_machines.first();

	if( ! resolved.isEmpty() && ! seen.contains( resolved ) )
		add_machine( resolved, resolved );

	int idx = CB_Wizard_Machine->findData( resolved );
	if( idx < 0 && ! resolved.isEmpty() )
		idx = CB_Wizard_Machine->findText( resolved );

	if( idx >= 0 )
		CB_Wizard_Machine->setCurrentIndex( idx );
	else if( ! resolved.isEmpty() )
		CB_Wizard_Machine->setEditText( resolved );

	CB_Wizard_Machine->blockSignals( false );
	Sync_Selected_Machine_From_Combo();
}

void VM_Wizard_Window::Sync_Selected_Machine_From_Combo()
{
	if( ! CB_Wizard_Machine )
		return;
	QString mid = CB_Wizard_Machine->currentData().toString();
	if( mid.isEmpty() )
		mid = CB_Wizard_Machine->currentText().trimmed();
	// Prefer UserRole id when combo item has "Caption (id)" style text
	if( CB_Wizard_Machine->currentIndex() >= 0 )
	{
		const QVariant d = CB_Wizard_Machine->itemData( CB_Wizard_Machine->currentIndex() );
		if( d.isValid() && ! d.toString().isEmpty() )
			mid = d.toString();
	}
	if( mid.isEmpty() )
		return;
	Selected_Machine_Id = mid;
	if( New_VM )
		New_VM->Set_Machine_Type( mid );
	if( Label_Arch_Summary && Label_Arch_Summary->isVisible() && Three_Path_Active )
	{
		QString guest = Selected_OS_Name;
		if( guest.isEmpty() ) guest = Selected_Platform_Name;
		if( guest.isEmpty() ) guest = Selected_Arch_Name;
		if( guest.isEmpty() ) guest = tr( "Custom" );
		Label_Arch_Summary->setText( tr( "Guest: %1 → qemu-system-%2 + machine %3" )
			.arg( guest ).arg( Selected_Target ).arg( Selected_Machine_Id ) );
	}
}

void VM_Wizard_Window::Update_Guest_Compat_Tip()
{
	if( ! Label_Guest_Compat_Tip )
		return;

	QString tip = Guest_Compat_Tip;
	const QString archCaption = ui.CB_Computer_Type->currentText();
	const QString os = Selected_OS_Name;

	const bool legacy_x86_32 =
		os == "Windows 95" || os == "Windows 98" || os == "Windows ME" ||
		os == "Windows 1.x" || os == "Windows 2.x" || os == "Windows 3.x" ||
		os == "Windows NT 3.x" || os == "Windows NT 4.0" ||
		os == "MS-DOS" || os == "PC DOS" || os == "DR-DOS" ||
		os == "Windows 2000" ||
		os == "Windows Server 2000" || os == "Windows Server 2003" ||
		os == "Solaris x86 (32-bit)" || os == "OS/2" || os == "eComStation" ||
		os == "ArcaOS" || os == "BeOS" ||
		os == "KolibriOS" || os == "TempleOS" ||
		os.contains( QLatin1String( "(32-bit)" ) ) ||
		( os.startsWith( QLatin1String( "Windows XP" ) ) && ! os.contains( QLatin1String( "64-bit" ) ) ) ||
		( os.startsWith( QLatin1String( "ReactOS" ) ) && ! os.contains( QLatin1String( "64-bit" ) ) );

	if( legacy_x86_32 &&
	    ( archCaption.contains( "x86_64", Qt::CaseInsensitive ) ||
	      archCaption.contains( "64Bit", Qt::CaseInsensitive ) ) )
	{
		tip += tr( "\n\nWarning: %1 is a 32-bit guest. "
		           "Prefer IBM PC 32Bit / x86 (i386 PC), not 64-bit." )
			.arg( os.isEmpty() ? tr("This OS") : os );
	}

	if( tip.isEmpty() )
	{
		Label_Guest_Compat_Tip->hide();
	}
	else
	{
		Label_Guest_Compat_Tip->setText( tip );
		Label_Guest_Compat_Tip->show();
	}

	Update_Architecture_Page_Chrome();
}

QString VM_Wizard_Window::Recommended_CPU_Type() const
{
	QString target = Selected_Target;
	if( target.isEmpty() && Current_Devices )
	{
		target = Current_Devices->System.QEMU_Name;
		target.remove( QStringLiteral( "qemu-system-" ) );
	}
	if( target.isEmpty() )
		target = QStringLiteral( "x86_64" );

	const QString binary = QStringLiteral( "qemu-system-" ) + target;
	const QString os = Selected_OS_Name;

	const QString host_arch = AQ_Get_Host_CPU_Architecture();
	const bool host_is_arm64 = ( host_arch == QLatin1String( "aarch64" ) );

	// 1) Explicit cpu from wizard_trees.json os_profiles (probe-validated offline)
	if( ! Guest_CPU_Type.isEmpty() )
	{
		// host CPU needs KVM. Windows aarch64 QEMU rejects -cpu host under TCG,
		// and WHPX on this host is started with max.
#ifndef Q_OS_WIN
		if( target == QLatin1String( "aarch64" ) && host_is_arm64 )
		{
			const QString host_cpu = QEMU_Probe_Catalog::First_Available_CPU(
				binary, QStringList() << "host" );
			if( ! host_cpu.isEmpty() )
				return host_cpu;
		}
#endif

		const QString from_profile = QEMU_Probe_Catalog::First_Available_CPU(
			binary, QStringList() << Guest_CPU_Type );
		if( ! from_profile.isEmpty() )
			return from_profile;
	}

	// 2) Era / OS class heuristics, always filtered through qemu_probe_full_v3
	QStringList candidates;

	const bool dos_or_win16 =
		os.contains( QLatin1String( "MS-DOS" ) ) ||
		os.contains( QLatin1String( "PC DOS" ) ) ||
		os.contains( QLatin1String( "DR-DOS" ) ) ||
		os.startsWith( QLatin1String( "Windows 1" ) ) ||
		os.startsWith( QLatin1String( "Windows 2" ) ) ||
		os.startsWith( QLatin1String( "Windows 3" ) );
	const bool win9x =
		os == QLatin1String( "Windows 95" ) ||
		os == QLatin1String( "Windows 98" ) ||
		os == QLatin1String( "Windows ME" ) ||
		os.startsWith( QLatin1String( "Windows NT 3" ) ) ||
		os == QLatin1String( "Windows NT 4.0" );
	const bool xp_family =
		os == QLatin1String( "Windows 2000" ) ||
		os.startsWith( QLatin1String( "Windows XP" ) ) ||
		os == QLatin1String( "Windows Server 2000" ) ||
		os == QLatin1String( "Windows Server 2003" );
	const bool classic_mac =
		os.contains( QLatin1String( "Mac OS 7" ) ) ||
		os.contains( QLatin1String( "Mac OS 8" ) ) ||
		os.contains( QLatin1String( "Mac OS 9" ) ) ||
		os.contains( QLatin1String( "Mac OS X PPC" ) );

	if( dos_or_win16 )
		candidates << "486" << "pentium" << "pentium2";
	else if( win9x )
		candidates << "pentium2" << "pentium" << "qemu32";
	else if( xp_family || os.contains( QLatin1String( "OS/2" ) ) ||
	         os.contains( QLatin1String( "ReactOS" ) ) )
	{
		if( os.contains( QLatin1String( "64-bit" ) ) || target == QLatin1String( "x86_64" ) )
			candidates << "qemu64" << "max";
		else
			candidates << "pentium3" << "qemu32";
	}
	else if( classic_mac || target == QLatin1String( "ppc" ) )
		candidates << "g4" << "750" << "ppc";
	else if( target == QLatin1String( "ppc64" ) || os == QLatin1String( "AIX" ) )
		candidates << "power8_v2.0" << "power8" << "power9_v2.0";
	else if( target == QLatin1String( "aarch64" ) )
	{
		if( host_is_arm64 )
		{
#ifndef Q_OS_WIN
			candidates << "host";
#endif
			candidates << "max" << "cortex-a76" << "cortex-a72";
		}
		else
			candidates << "max" << "cortex-a72" << "cortex-a57";
	}
	else if( target == QLatin1String( "arm" ) )
		candidates << "max" << "cortex-a15" << "cortex-a9";
	else if( target.startsWith( QLatin1String( "riscv" ) ) )
		candidates << "max" << "rv64" << "rv32";
	else if( target == QLatin1String( "s390x" ) )
		candidates << "max" << "qemu";
	else if( target.startsWith( QLatin1String( "sparc" ) ) )
		candidates << "TI-UltraSparc-II" << "Fujitsu-Sparc64";
	else if( target == QLatin1String( "hppa" ) )
		candidates << "pa-8700" << "pa-8500";
	else if( target == QLatin1String( "i386" ) )
		candidates << "qemu32" << "pentium3" << "max";
	else // x86_64 and everything else modern
	{
		candidates << "max" << "qemu64";
#ifndef Q_OS_WIN
		candidates << "host";
#endif
	}

	return QEMU_Probe_Catalog::First_Available_CPU( binary, candidates );
}

void VM_Wizard_Window::Select_Recommended_CPU_In_Combo()
{
	if( ! Current_Devices || ui.CB_CPU_Type->count() <= 0 )
		return;

	const QString want = Recommended_CPU_Type();
	if( want.isEmpty() )
		return;

	for( int i = 0; i < Current_Devices->CPU_List.count() && i < ui.CB_CPU_Type->count(); ++i )
	{
		if( Current_Devices->CPU_List[i].QEMU_Name.compare( want, Qt::CaseInsensitive ) == 0 )
		{
			ui.CB_CPU_Type->setCurrentIndex( i );
			return;
		}
	}
}

void VM_Wizard_Window::Apply_Guest_Hardware_To_New_VM()
{
	if( New_VM && ! Is_Apple_Silicon_Or_iOS_Template() )
		New_VM->Use_Apple_SoC_Profile( false );

	// Always apply a probe-validated CPU before special-case overrides.
	// Typical mode hides the CPU combo, which previously left index 0 (= 486 from
	// qemu_probe_full_v3) as the saved CPU for Ubuntu and other modern guests.
	{
		const QString cpu = Recommended_CPU_Type();
		if( ! cpu.isEmpty() )
			New_VM->Set_CPU_Type( cpu );
	}
	const Guest_Capabilities caps = Current_Guest_Capabilities();
	if( caps.default_sound == QLatin1String( "none" ) || caps.sound_options.isEmpty() )
	{
		VM::Sound_Cards no_sound;
		New_VM->Set_Audio_Cards( no_sound );
	}
	else if( Three_Path_Active )
	{
		if( ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );

		if( Guest_Sound.isEnabled() )
			New_VM->Set_Audio_Cards( Guest_Sound );

		if( Guest_Suggest_Win2K_Hack )
			New_VM->Use_Win2K_Hack( true );
	}
	else if( Guest_Sound.isEnabled() )
	{
		New_VM->Set_Audio_Cards( Guest_Sound );
	}

	// Pointer device defaults by guest class
	if( Three_Path_Active )
	{
		const QString os = Selected_OS_Name;
		const bool legacy_win =
			os == "Windows 95" || os == "Windows 98" || os == "Windows ME" ||
			os == "Windows 1.x" || os == "Windows 2.x" || os == "Windows 3.x" ||
			os == "Windows NT 3.x" || os == "Windows NT 4.0" ||
			os == "MS-DOS" || os == "PC DOS" || os == "DR-DOS" ||
			os == "Windows 2000" || os.startsWith( QLatin1String( "Windows XP" ) ) ||
			os == "Windows Server 2000" || os == "Windows Server 2003";
		// Prior to ME: force pure TCG (WHPX hangs Win98 at splash).
		const bool force_tcg_legacy =
			os == "Windows 95" || os == "Windows 98" ||
			os == "Windows 1.x" || os == "Windows 2.x" || os == "Windows 3.x" ||
			os == "MS-DOS" || os == "PC DOS" || os == "DR-DOS";
		const bool classic_mac =
			os == "Mac OS X PPC" || os == "Mac OS 7" || os == "Mac OS 8" || os == "Mac OS 9";
		const bool modern_need_tablet =
			os.contains( "Windows" ) || os.contains( "Linux" ) || os.contains( "BSD" ) ||
			os.contains( "Haiku" ) || os.contains( "Ubuntu" ) || os.contains( "ChromeOS" ) ||
			os.contains( "Chrome OS Flex" ) || os.contains( "SteamOS" ) ||
			os.contains( "SerenityOS" ) || Selected_Target.contains( "aarch64" );

		const bool xp_family =
			os == "Windows 2000" || os.startsWith( QLatin1String( "Windows XP" ) ) ||
			os == "Windows Server 2000" || os == "Windows Server 2003";
		const bool xp_x64 = os.startsWith( QLatin1String( "Windows XP" ) ) &&
		                    os.contains( QLatin1String( "64-bit" ) );

		if( legacy_win )
		{
			// PS/2 is reliable for Win9x splash/GUI. USB tablet often hangs PnP
			// until the guest USB stack is happy — switch to tablet later if needed.
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
			New_VM->Set_Mouse_USB_Controller( QStringLiteral( "uhci" ) );
			New_VM->Set_Mouse_USB_Version( 1 );
			// XP text-mode setup: cirrus + SPICE = black after "inspecting hardware".
			// std VGA + QEMU SDL window (auto display mode) works; Win9x keeps cirrus.
			New_VM->Set_Video_Card( xp_family ? QStringLiteral( "std" )
			                                 : QStringLiteral( "cirrus" ) );
			New_VM->Use_ACPI( false );
			// Win9x: keep FDD boot check (matches proven Win98 .aqemu); XP/2k: off.
			New_VM->Use_Check_FDD_Boot_Sector( ! xp_family );
			New_VM->Set_Display_Window_Mode( xp_family
				? QStringLiteral( "embedded" )
				: QStringLiteral( "auto" ) );

			// No inbox VirtIO drivers — IDE or setup reports "no hard disks".
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				native.Use_Interface( true );
				native.Set_Interface( VM::DI_IDE );
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
				New_VM->Set_HDA( hda );
			}
		}
		if( xp_family )
		{
			// Dual CPU during XP CD setup commonly hangs after hardware inspection.
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Set_CPU_Type( xp_x64 ? QStringLiteral( "qemu64" )
			                            : QStringLiteral( "pentium3" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "pc" ) );
			// WHPX disables SMM → QEMU hides VGA text RAM → black XP setup screen.
			New_VM->Use_Force_TCG( true );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			New_VM->Set_Display_Window_Mode( QStringLiteral( "embedded" ) );
			// QEMU 11+ vapic can BSOD XP; harmless on older QEMU.
			if( ! New_VM->Get_Additional_Args().contains(
				QLatin1String( "apic.vapic=off" ), Qt::CaseInsensitive ) )
			{
				const QString cur = New_VM->Get_Additional_Args().trimmed();
				New_VM->Set_Additional_Args( cur.isEmpty()
					? QStringLiteral( "-global apic.vapic=off" )
					: ( cur + QLatin1String( " -global apic.vapic=off" ) ) );
			}
		}

		const bool os2_family =
			os == "OS/2" || os == "eComStation" || os == "ArcaOS";
		if( os2_family )
		{
			// OS/2 LVM has no VirtIO; VirtIO + ACPI → "Error 9 returned from LVM.DLL".
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
			New_VM->Set_Video_Card( QStringLiteral( "cirrus" ) );
			New_VM->Use_ACPI( false );
			New_VM->Use_Check_FDD_Boot_Sector( false );
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Set_CPU_Type( QStringLiteral( "pentium3" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "pc" ) );
			New_VM->Use_Force_TCG( true );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			// Match proven OS/2 .aqemu (embedded session works with cirrus).
			New_VM->Set_Display_Window_Mode( QStringLiteral( "embedded" ) );
			Guest_NIC_Model = QStringLiteral( "rtl8139" );
			{
				VM::Sound_Cards audio;
				audio.Audio_es1370 = true;
				New_VM->Set_Audio_Cards( audio );
			}
			if( New_VM->Get_Memory_Size() < 512 )
				New_VM->Set_Memory_Size( 512 );
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				native.Use_Interface( true );
				native.Set_Interface( VM::DI_IDE );
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
				New_VM->Set_HDA( hda );
			}
		}

		// reactos.org/wiki/QEMU — known-working QEMU profile for current releases.
		if( os.startsWith( QLatin1String( "ReactOS" ) ) )
		{
			New_VM->Set_Machine_Type( QStringLiteral( "pc" ) );
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Set_CPU_Type( os.contains( QLatin1String( "64-bit" ) )
				? QStringLiteral( "qemu64" )
				: QStringLiteral( "pentium3" ) );
			New_VM->Use_Force_TCG( true );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			New_VM->Use_Local_Time( true );
			New_VM->Use_Check_FDD_Boot_Sector( false );
			// Bochs VESA (std) works OOB; Cirrus needs a special NT driver.
			New_VM->Set_Video_Card( QStringLiteral( "std" ) );
			New_VM->Set_Display_Window_Mode( QStringLiteral( "native" ) );
			// Forum/wiki: -usbdevice tablet
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Set_Mouse_USB_Controller( QStringLiteral( "uhci" ) );
			New_VM->Set_Mouse_USB_Version( 1 );
			New_VM->Use_USB_Hub( true );
			// AC97 works OOB on 0.4.15+; HDA / multi-audio can break boot.
			VM::Sound_Cards audio;
			audio.Audio_AC97 = true;
			New_VM->Set_Audio_Cards( audio );
			Guest_NIC_Model = QStringLiteral( "e1000" );
			if( New_VM->Get_Memory_Size() < 1024 )
				New_VM->Set_Memory_Size( 1024 );
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				// Classic -hda (no native -drive). Format must persist for setup.
				hda.Set_Native_Device( VM_Native_Storage_Device() );
				New_VM->Set_HDA( hda );
			}
		}
		if( force_tcg_legacy )
		{
			New_VM->Use_Force_TCG( true );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			New_VM->Set_CPU_Type( QStringLiteral( "pentium2" ) );
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Use_ACPI( false );
			if( New_VM->Get_Video_Card().isEmpty() )
				New_VM->Set_Video_Card( QStringLiteral( "cirrus" ) );
		}
		else if( classic_mac )
		{
			// Always classic Mac hardware — never leave Machine_Type empty on ppc64
			// (QEMU defaults to pseries/SLOF, which is AIX/Linux, not Mac OS X).
			New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-ppc" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "mac99" ) );
			New_VM->Set_CPU_Type( QStringLiteral( "g4" ) );
			New_VM->Set_Memory_Size( qMin( New_VM->Get_Memory_Size(), 2048 ) );
			if( New_VM->Get_Memory_Size() < 512 )
				New_VM->Set_Memory_Size( 512 );
			// mac99 uses onboard video/USB; do not force x86 cirrus / virtio-gpu.
			New_VM->Set_Video_Card( QString() );
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Set_Mouse_USB_Controller( QStringLiteral( "auto" ) );
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Use_ACPI( false );
			New_VM->Use_Force_TCG( true );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			New_VM->Use_Intel_MacOS_Profile( false );
			New_VM->Use_Launch_Via_WSL( false );
			New_VM->Set_OpenCore_Boot_Path( QString() );
			New_VM->Set_Mac_Recovery_Image_Path( QString() );
			{
				VM::Sound_Cards audio; // board Screamer via -device, not PC HDA
				New_VM->Set_Audio_Cards( audio );
			}
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				native.Use_Interface( true );
				native.Set_Interface( VM::DI_IDE );
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
				New_VM->Set_HDA( hda );
			}
			// Prefer sungem / macio-nic when the probed PPC device list has them
			if( Current_Devices )
			{
				QString nic;
				for( int i = 0; i < Current_Devices->Network_Card_List.count(); ++i )
				{
					const QString n = Current_Devices->Network_Card_List[i].QEMU_Name;
					if( n.contains( QLatin1String( "sungem" ), Qt::CaseInsensitive ) )
					{
						nic = n;
						break;
					}
					if( nic.isEmpty() && n.contains( QLatin1String( "macio" ), Qt::CaseInsensitive ) )
						nic = n;
				}
				Guest_NIC_Model = nic; // empty = leave unset rather than e1000
			}
			if( Guest_NIC_Model.isEmpty() )
				Guest_NIC_Model = QStringLiteral( "sungem" );
			// Screamer is not a modern -device checkbox; hint via additional args if empty.
			if( New_VM->Get_Additional_Args().trimmed().isEmpty() )
				New_VM->Set_Additional_Args( QStringLiteral( "-device screamer" ) );
		}
		else if( modern_need_tablet && ! legacy_win )
		{
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Set_Mouse_USB_Controller( QStringLiteral( "auto" ) );
			New_VM->Set_Mouse_USB_Version( 0 );
		}

		if( Selected_Target == QLatin1String( "reimsvgpu" ) || os.contains( QLatin1String( "Reims" ), Qt::CaseInsensitive ) )
		{
			New_VM->Use_Intel_MacOS_Profile( true );
			New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-reimsvgpu" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "q35" ) );
			New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
			if( New_VM->Get_Memory_Size() < 4096 )
				New_VM->Set_Memory_Size( 8192 );
			New_VM->Set_SMP_CPU_Count( 4 );
			New_VM->Set_Video_Card( Reims_Video_For_Probe( All_Systems ) );
#ifdef Q_OS_WIN32
			if( ! System_Info::Host_GPU_Was_Scanned() )
				System_Info::Update_Host_GPU();
			// Native Windows Reims (WHPX + Vulkan) when the Windows binary is preferred.
			New_VM->Use_Launch_Via_WSL( ! System_Info::Host_Reims_Prefers_Windows_Binary() );
#else
			New_VM->Use_Launch_Via_WSL( true );
#endif
			New_VM->Set_Display_Window_Mode( QStringLiteral( "embedded" ) );
		}

		const bool chromeos_flex = ( os == QLatin1String( "Chrome OS Flex" ) );
		const bool steamos = ( os == QLatin1String( "SteamOS" ) );
		const bool nixos = ( os == QLatin1String( "NixOS" ) );
		const bool pop_os = ( os == QLatin1String( "Pop!_OS" ) );
		const bool qnx = ( os == QLatin1String( "QNX" ) );
		const bool hpux = ( os == QLatin1String( "HP-UX" ) );
		const bool plan9_family =
			os == QLatin1String( "Plan 9" ) || os == QLatin1String( "9front" );
		const bool sco_unix =
			os == QLatin1String( "OpenServer" ) || os == QLatin1String( "UnixWare" );

		if( chromeos_flex )
		{
			// Flex expects a capable GPU; VirtIO VGA works broadly.
			// virtio-vga-gl needs QEMU GTK/SDL OpenGL (best on Linux/KVM).
#ifdef Q_OS_WIN32
			New_VM->Set_Video_Card( QStringLiteral( "virtio" ) );
#else
			New_VM->Set_Video_Card( QStringLiteral( "virtio-vga-gl" ) );
#endif
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Use_USB_Hub( true );
			if( New_VM->Get_Memory_Size() < 4096 )
				New_VM->Set_Memory_Size( 8192 );
		}

		if( pop_os )
		{
#ifdef Q_OS_WIN32
			New_VM->Set_Video_Card( QStringLiteral( "virtio" ) );
#else
			New_VM->Set_Video_Card( QStringLiteral( "virtio-vga-gl" ) );
#endif
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
		}

		if( plan9_family )
		{
			New_VM->Set_Video_Card( QStringLiteral( "std" ) );
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
		}

		if( sco_unix )
		{
			New_VM->Set_Video_Card( QStringLiteral( "cirrus" ) );
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
		}

		const bool aix_ppc = ( os == QLatin1String( "AIX" ) );
		if( aix_ppc )
		{
			// AIX is POWER-only: qemu-system-ppc64 -M pseries, TCG on x86 hosts
			// (WHPX cannot accelerate ppc). Common recipes: -cpu POWER8, virtio-scsi,
			// serial console / SLOF prom-env. Extremely slow under TCG.
			New_VM->Set_Machine_Type( QStringLiteral( "pseries" ) );
			New_VM->Set_CPU_Type( QStringLiteral( "power8" ) );
			New_VM->Set_SMP_CPU_Count( 1 );
			New_VM->Use_Force_TCG( false );
			New_VM->Set_Machine_Accelerator( VM::TCG );
			New_VM->Set_Video_Card( QStringLiteral( "std" ) );
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Set_Display_Window_Mode( QStringLiteral( "native" ) );
			New_VM->Use_Local_Time( true );
			New_VM->Use_USB_Hub( true );
			{
				VM::Sound_Cards audio; // keep all off — AIX guides omit audio
				New_VM->Set_Audio_Cards( audio );
			}
			Guest_NIC_Model = QStringLiteral( "virtio-net-pci" );
			if( New_VM->Get_Memory_Size() < 2048 )
				New_VM->Set_Memory_Size( 2048 );
			// Do NOT force input/output to /vdevice/vty — that is for -nographic
			// -serial mon:stdio. With a VGA window, VTY steals the console and the
			// graphical keyboard appears dead.
			const QString prom = QStringLiteral( "-prom-env \"boot-command=boot disk:\"" );
			const QString cur = New_VM->Get_Additional_Args().trimmed();
			if( ! cur.contains( QLatin1String( "boot-command=" ), Qt::CaseInsensitive ) )
				New_VM->Set_Additional_Args( cur.isEmpty() ? prom : ( cur + QLatin1Char( ' ' ) + prom ) );
			New_VM->Set_Machine_Extra_Props( QStringLiteral(
				"cap-cfpc=broken,cap-ibs=broken,cap-ccf-assist=off" ) );
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				native.Use_Interface( true );
				native.Set_Interface( VM::DI_Virtio_SCSI );
				native.Use_Cache( true );
				native.Set_Cache( QStringLiteral( "writeback" ) );
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
				New_VM->Set_HDA( hda );
			}
		}

		const bool solaris_x86 =
			os == QLatin1String( "Solaris x86" ) ||
			os == QLatin1String( "Solaris x86 (32-bit)" ) ||
			os == QLatin1String( "OpenSolaris" );
		if( solaris_x86 )
		{
			// Match known-working QEMU recipe (r/qemu_kvm / itayemi):
			// -machine pc,usb=off -device VGA -e1000 -global PIIX4_PM.disable_s3/s4
			// Install can sit at 99% for 1–2 hours while the disk image keeps growing.
			New_VM->Set_Video_Card( QStringLiteral( "std" ) );
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
			New_VM->Set_SMP_CPU_Count( 2 );
			New_VM->Set_CPU_Type( os.contains( QLatin1String( "32-bit" ) )
				? QStringLiteral( "qemu32" )
				: QStringLiteral( "qemu64" ) );
			New_VM->Set_Machine_Type( QStringLiteral( "pc" ) );
			New_VM->Set_Machine_Extra_Props( QStringLiteral( "usb=off" ) );
			New_VM->Use_Force_TCG( false );
			New_VM->Set_Machine_Accelerator( VM::KVM );
			New_VM->Set_Display_Window_Mode( QStringLiteral( "native" ) );
			New_VM->Use_Local_Time( true );
			New_VM->Use_ACPI( true );
			New_VM->Use_USB_Hub( false );
			Guest_NIC_Model = QStringLiteral( "e1000" );
			{
				VM::Sound_Cards audio;
				audio.Audio_sb16 = true; // install recipe; switch to AC97/HDA after pkg update if desired
				New_VM->Set_Audio_Cards( audio );
			}
			const QString piix = QStringLiteral(
				"-global PIIX4_PM.disable_s3=1 -global PIIX4_PM.disable_s4=1" );
			const QString cur = New_VM->Get_Additional_Args().trimmed();
			if( ! cur.contains( QLatin1String( "PIIX4_PM.disable_s3" ), Qt::CaseInsensitive ) )
				New_VM->Set_Additional_Args( cur.isEmpty() ? piix : ( cur + QLatin1Char( ' ' ) + piix ) );
			if( os == QLatin1String( "Solaris x86" ) && New_VM->Get_Memory_Size() < 8192 )
				New_VM->Set_Memory_Size( 8192 );
			else if( New_VM->Get_Memory_Size() < 4096 )
				New_VM->Set_Memory_Size( 4096 );
			VM_HDD hda = New_VM->Get_HDA();
			if( hda.Get_Enabled() )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				native.Use_Interface( true );
				native.Set_Interface( VM::DI_IDE );
				native.Use_Cache( true );
				native.Set_Cache( QStringLiteral( "writeback" ) );
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
				New_VM->Set_HDA( hda );
			}
		}

		if( Wizard_Name_Is_iOS( os ) ||
		    os.contains( QLatin1String( "Apple Silicon" ), Qt::CaseInsensitive ) ||
		    Selected_Target == QLatin1String( "applesoc" ) )
		{
			New_VM->Use_Apple_SoC_Profile( true );
			New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-applesoc" ) );
			if( ! New_VM->Get_Machine_Type().startsWith( QLatin1String( "t8030" ), Qt::CaseInsensitive ) )
				New_VM->Set_Machine_Type( QStringLiteral( "t8030" ) );
			New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
			if( New_VM->Get_Memory_Size() < 4096 )
				New_VM->Set_Memory_Size( 4096 );
			New_VM->Set_SMP_CPU_Count( 4 );
			New_VM->Set_Video_Card( QString() ); // Inferno onboard display — never PC std VGA
			New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
			New_VM->Use_USB_Hub( true );
			New_VM->Use_Launch_Via_WSL( true );
			New_VM->Set_Kernel_ComLine( AQ_Apple_SoC_Suggested_Append() );
			New_VM->Use_Apple_KASLR_Off( true );
			New_VM->Use_UEFI( false );
			New_VM->Set_UEFI_CODE_File( QString() );
			New_VM->Set_UEFI_VARS_File( QString() );
#ifdef Q_OS_WIN32
			// Inferno tip: localhost IPv4 often works better than UNIX; both VMs must match.
			New_VM->Set_Apple_USB_Conn_Type( QStringLiteral( "ipv4" ) );
			New_VM->Set_Apple_USB_Conn_Addr( QStringLiteral( "127.0.0.1" ) );
#else
			New_VM->Set_Apple_USB_Conn_Type( QStringLiteral( "unix" ) );
			New_VM->Set_Apple_USB_Conn_Addr( QStringLiteral( "/tmp/InfernoUSBRemote" ) );
#endif
			New_VM->Set_Apple_USB_Conn_Port( 8030 );
		}

		if( qnx )
		{
			// QNX timers run wild without a VM-locked RTC.
			const QString rtc = QStringLiteral( "-rtc base=localtime,clock=vm" );
			const QString cur = New_VM->Get_Additional_Args().trimmed();
			if( ! cur.contains( QLatin1String( "clock=vm" ), Qt::CaseInsensitive ) )
				New_VM->Set_Additional_Args( cur.isEmpty() ? rtc : ( cur + QLatin1Char( ' ' ) + rtc ) );
		}

		if( hpux )
		{
			New_VM->Set_Mouse_Type( QStringLiteral( "ps2" ) );
			const QString scsi = QStringLiteral( "-device lsi53c895a" );
			const QString cur = New_VM->Get_Additional_Args().trimmed();
			if( ! cur.contains( QLatin1String( "lsi53c895a" ), Qt::CaseInsensitive ) )
				New_VM->Set_Additional_Args( cur.isEmpty() ? scsi : ( cur + QLatin1Char( ' ' ) + scsi ) );
		}

		if( steamos || nixos )
		{
			if( steamos )
			{
				New_VM->Set_Machine_Type( QStringLiteral( "q35" ) );
				New_VM->Set_Video_Card( QStringLiteral( "virtio" ) );
				New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
				New_VM->Use_USB_Hub( true );
				New_VM->Use_Pass_Through_Gamepads( true );
				if( New_VM->Get_Memory_Size() < 4096 )
					New_VM->Set_Memory_Size( 8192 );
			}
			New_VM->Use_UEFI( true );

			// Wire OVMF paths now; VARS file is prepared at Create_VM time.
			Emulator emul = Get_Default_Emulator();
			QMap<QString, QString> bins = emul.Get_Binary_Files();
			QString qemu_bin;
			if( bins.contains( QStringLiteral( "qemu-system-x86_64" ) ) )
				qemu_bin = bins[ QStringLiteral( "qemu-system-x86_64" ) ];
			QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "x86_64" ) );
			QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
			QString vm_dir = New_VM_Directory( vm_base );
			QString vars_dest = vm_dir + vm_base + QStringLiteral( "_VARS.fd" );
			if( ! code.isEmpty() )
				New_VM->Set_UEFI_CODE_File( code );
			New_VM->Set_UEFI_VARS_File( vars_dest );
		}

		AQ_Lab_Apply_Guest_Profile( New_VM, os );

		// Always set an explicit HDA bus. If left unset, Main_Window's post-wizard
		// Apply used to default the combo to VirtIO and rewrite the .aqemu file —
		// XP/OS/2/ReactOS setup then report "no hard disk".
		const bool want_nvme_disk = ( Guest_Disk_Bus == QLatin1String( "nvme" ) || steamos || os == QLatin1String( "Windows 11" ) || os.contains( QLatin1String( "2025" ) ) );
		const bool want_scsi_disk = ( Guest_Disk_Bus == QLatin1String( "scsi" ) || hpux );
		const bool want_virtio_scsi_disk = ( Guest_Disk_Bus == QLatin1String( "virtio-scsi" ) || aix_ppc );
		const bool want_sata_disk = ( Guest_Disk_Bus == QLatin1String( "sata" ) || Guest_Disk_Bus == QLatin1String( "ahci" ) ||
		                              ( ! want_nvme_disk && ! want_scsi_disk && ! want_virtio_scsi_disk &&
		                                ( os.contains( QLatin1String( "Vista" ) ) || os.startsWith( QLatin1String( "Windows 7" ) ) ||
		                                  os.startsWith( QLatin1String( "Windows 8" ) ) || os.startsWith( QLatin1String( "Windows 10" ) ) ||
		                                  os.contains( QLatin1String( "Server" ) ) ) ) );
		const bool want_virtio_disk = ( Guest_Disk_Bus == QLatin1String( "virtio" ) || Guest_Use_VirtIO_Extras ||
			( ! want_nvme_disk && ! want_scsi_disk && ! want_virtio_scsi_disk && ! want_sata_disk && ! legacy_win && ! os2_family && (
			Selected_Target.contains( QLatin1String( "aarch64" ) ) ||
			Selected_Target == QLatin1String( "arm" ) ||
			Selected_Target == QLatin1String( "s390x" ) ||
			os.contains( QLatin1String( "Linux" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "BSD" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Haiku" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "SerenityOS" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "ChromeOS" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Chrome OS Flex" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Android" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Fuchsia" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Redox" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "NixOS" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "Pop!_OS" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "CentOS" ), Qt::CaseInsensitive ) ||
			os.contains( QLatin1String( "elementary" ), Qt::CaseInsensitive ) ) ) );
		VM_HDD hda_bus = New_VM->Get_HDA();
		if( hda_bus.Get_Enabled() )
		{
			VM_Native_Storage_Device native = hda_bus.Get_Native_Device();
			// Preserve IDE if a legacy/OS2 block already forced it.
			// AIX already set VirtIO-SCSI above — keep that too.
			const bool already_ide =
				native.Use_Interface() && native.Get_Interface() == VM::DI_IDE;
			const bool already_vscsi =
				native.Use_Interface() && native.Get_Interface() == VM::DI_Virtio_SCSI;
			if( ! already_ide && ! already_vscsi )
			{
				native.Use_Interface( true );
				if( want_nvme_disk )
					native.Set_Interface( VM::DI_NVMe );
				else if( want_scsi_disk )
					native.Set_Interface( VM::DI_SCSI );
				else if( want_virtio_scsi_disk )
					native.Set_Interface( VM::DI_Virtio_SCSI );
				else if( want_sata_disk )
					native.Set_Interface( VM::DI_AHCI );
				else if( want_virtio_disk )
					native.Set_Interface( VM::DI_Virtio );
				else
					native.Set_Interface( VM::DI_IDE );
			}
			native.Set_Interface( System_Info::Sanitize_Disk_Bus(
				New_VM->Get_Computer_Type(),
				New_VM->Get_Machine_Type(),
				native.Get_Interface(), false ) );
			if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
			{
				native.Use_File_Path( true );
				native.Set_File_Path( hda_bus.Get_File_Name() );
			}
			hda_bus.Set_Native_Device( native );
			New_VM->Set_HDA( hda_bus );
		}
	}

	if( ! Guest_NIC_Model.isEmpty() && New_VM->Get_Network_Cards_Count() > 0 )
	{
		QList<VM_Net_Card> cards = New_VM->Get_Network_Cards();
		cards[0].Set_Card_Model( Guest_NIC_Model );
		New_VM->Set_Network_Cards( cards );
	}
	else if( ! Guest_NIC_Model.isEmpty() && ui.RB_User_Mode_Network->isChecked() )
	{
		VM_Net_Card card;
		card.Set_Net_Mode( VM::Net_Mode_Usermode );
		card.Set_Card_Model( Guest_NIC_Model );
		New_VM->Set_Use_Network( true );
		if( New_VM->Get_Network_Cards_Count() == 0 )
			New_VM->Add_Network_Card( card );
		else
		{
			QList<VM_Net_Card> cards = New_VM->Get_Network_Cards();
			cards[0].Set_Card_Model( Guest_NIC_Model );
			New_VM->Set_Network_Cards( cards );
		}
	}

	// Devices page / capability overrides (always win over class heuristics when set)
	if( caps.default_sound == QLatin1String( "none" ) || caps.sound_options.isEmpty() )
	{
		VM::Sound_Cards no_sound;
		New_VM->Set_Audio_Cards( no_sound );
	}
	if( ! Guest_Video_Card.isEmpty() )
		New_VM->Set_Video_Card( Guest_Video_Card );
	else if( caps.guest_class == Guest_Capabilities::Classic_Mac )
		New_VM->Set_Video_Card( QString() );

	if( ! Guest_Disk_Bus.isEmpty() )
	{
		VM_HDD hda = New_VM->Get_HDA();
		if( hda.Get_Enabled() )
		{
			VM_Native_Storage_Device native = hda.Get_Native_Device();
			native.Use_Interface( true );
			if( Guest_Disk_Bus == QLatin1String( "virtio" ) )
				native.Set_Interface( VM::DI_Virtio );
			else if( Guest_Disk_Bus == QLatin1String( "virtio-scsi" ) )
				native.Set_Interface( VM::DI_Virtio_SCSI );
			else if( Guest_Disk_Bus == QLatin1String( "nvme" ) )
				native.Set_Interface( VM::DI_NVMe );
			else if( Guest_Disk_Bus == QLatin1String( "scsi" ) )
				native.Set_Interface( VM::DI_SCSI );
			else if( Guest_Disk_Bus == QLatin1String( "sata" ) || Guest_Disk_Bus == QLatin1String( "ahci" ) )
				native.Set_Interface( VM::DI_AHCI );
			else
				native.Set_Interface( VM::DI_IDE );
			if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
			{
				native.Use_File_Path( true );
				native.Set_File_Path( hda.Get_File_Name() );
			}
			if( Guest_Sector_Size == QLatin1String( "4096" ) )
			{
				native.Use_Block_Size( true );
				native.Set_Logical_Block_Size( 4096 );
				native.Set_Physical_Block_Size( 4096 );
			}
			else if( Guest_Sector_Size == QLatin1String( "512e" ) )
			{
				native.Use_Block_Size( true );
				native.Set_Logical_Block_Size( 512 );
				native.Set_Physical_Block_Size( 4096 );
			}
			else if( Guest_Sector_Size == QLatin1String( "512" ) )
			{
				native.Use_Block_Size( false );
				native.Set_Logical_Block_Size( 512 );
				native.Set_Physical_Block_Size( 512 );
			}
			hda.Set_Native_Device( native );
			New_VM->Set_HDA( hda );
		}
	}

	New_VM->Use_VirtIO_RNG( Guest_Use_VirtIO_Extras );
	New_VM->Use_VirtIO_Balloon( Guest_Use_VirtIO_Extras );
	New_VM->Use_VirtIO_Keyboard( Guest_Use_VirtIO_Extras );

	if( Guest_Use_GPU_Passthrough )
	{
		New_VM->Use_GPU_Passthrough( true );
		if( ! Guest_GPU_PCI.isEmpty() )
			New_VM->Set_GPU_PCI_Address( Guest_GPU_PCI );
		New_VM->Use_GPU_Passthrough_Multifunction( true );
	}
	else
	{
		New_VM->Use_GPU_Passthrough( false );
	}

	if( Selected_Target == QLatin1String( "reimsvgpu" ) ||
	    Selected_OS_Name.contains( QLatin1String( "Reims" ), Qt::CaseInsensitive ) )
	{
		New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-reimsvgpu" ) );
	}

	QJsonObject profile;
	if( ! Selected_OS_Name.isEmpty() )
		profile = Wizard_Trees.value( QStringLiteral( "os_profiles" ) ).toObject().value( Selected_OS_Name ).toObject();
	const Guest_Boot_Set boot = AQ_Resolve_Guest_Boot(
		Selected_OS_Name, Selected_Target, Selected_Machine_Id, profile );
	if( boot.probe_loaded )
	{
		const QString cpu_now = New_VM->Get_CPU_Type();
		const bool stuck_486 = cpu_now.compare( QLatin1String( "486" ), Qt::CaseInsensitive ) == 0
			|| cpu_now.startsWith( QLatin1String( "486-" ), Qt::CaseInsensitive );
		const bool profile_wants_486 = boot.cpu.startsWith( QLatin1String( "486" ), Qt::CaseInsensitive );
		if( ( cpu_now.isEmpty() || ( stuck_486 && ! profile_wants_486 ) ) && ! boot.cpu.isEmpty() )
			New_VM->Set_CPU_Type( boot.cpu );
		if( New_VM->Get_Machine_Type().trimmed().isEmpty() && ! boot.machine.isEmpty() )
			New_VM->Set_Machine_Type( boot.machine );
		if( New_VM->Get_Video_Card().trimmed().isEmpty() && ! boot.video.isEmpty()
			&& caps.guest_class != Guest_Capabilities::Classic_Mac )
			New_VM->Set_Video_Card( boot.video );
		if( New_VM->Get_Audiodev_Backend().trimmed().isEmpty() && ! boot.audiodev.isEmpty() )
			New_VM->Set_Audiodev_Backend( boot.audiodev );
		if( New_VM->Get_Display_Backend().trimmed().isEmpty() && ! boot.display.isEmpty() )
			New_VM->Set_Display_Backend( boot.display );
		const QString usb_now = New_VM->Get_Mouse_USB_Controller();
		if( ( usb_now.isEmpty() || usb_now == QLatin1String( "auto" ) ) && ! boot.usb.isEmpty() )
			New_VM->Set_Mouse_USB_Controller( boot.usb );
		if( ! boot.native_accel )
			New_VM->Use_Force_TCG( true );

		VM_HDD hda = New_VM->Get_HDA();
		if( hda.Get_Enabled() && hda.Get_Image_Format().trimmed().isEmpty() && ! boot.disk_format.isEmpty() )
		{
			hda.Set_Image_Format( boot.disk_format );
			New_VM->Set_HDA( hda );
		}
		if( ! boot.nic.isEmpty() && New_VM->Get_Network_Cards_Count() > 0 )
		{
			QList<VM_Net_Card> cards = New_VM->Get_Network_Cards();
			if( cards[0].Get_Card_Model().trimmed().isEmpty() )
			{
				cards[0].Set_Card_Model( boot.nic );
				New_VM->Set_Network_Cards( cards );
			}
		}
	}
	Apply_Boot_Fields_To_VM();
	Clamp_Guest_Devices_To_Probe();
}

void VM_Wizard_Window::Prefer_Accelerator_For_Target( const QString &target )
{
	const QString host = AQ_Get_Host_CPU_Architecture();
	const QString guest = AQ_Normalize_CPU_Architecture( target );
	QString qemu_name = target;
	if( ! qemu_name.startsWith( QLatin1String( "qemu-system-" ) ) && ! qemu_name.isEmpty() )
		qemu_name = QStringLiteral( "qemu-system-" ) + target;
	QString qemu_bin;
	{
		Emulator emul = Get_Default_Emulator();
		qemu_bin = emul.Get_Binary_Files().value( qemu_name );
	}
	const AQ_Accel_Flags native = AQ_Accelerator_Availability( target, qemu_bin, false );
	const AQ_Accel_Flags wsl = AQ_Accelerator_Availability( target, qemu_bin, true );
	const bool whpx = native.whpx;
	const bool kvm = native.kvm || wsl.kvm;

	ui.RB_Emulator_QEMU->setText( tr( "&TCG (software emulation)" ) );
#ifdef Q_OS_WIN
	if( whpx )
		ui.RB_Emulator_KVM->setText( tr( "&WHPX (native acceleration)" ) );
	else
		ui.RB_Emulator_KVM->setText( tr( "&KVM (native acceleration)" ) );
#else
	ui.RB_Emulator_KVM->setText( tr( "&KVM (native acceleration)" ) );
#endif

	const Guest_Capabilities caps = Current_Guest_Capabilities();
	const bool suggest_native = ( whpx || kvm ) && ! caps.force_tcg;
	if( suggest_native )
		ui.RB_Emulator_KVM->setChecked( true );
	else
		ui.RB_Emulator_QEMU->setChecked( true );

	QString tip;
	if( whpx )
	{
		const AQ_WHPX_Host_Status whpx_st = AQ_Host_WHPX_Status();
		tip = tr( "This PC is %1 and this guest is %2. WHPX and TCG can both be selected.\n%3" )
			.arg( host )
			.arg( guest.isEmpty() ? target : guest )
			.arg( whpx_st.summary );
	}
	else if( kvm )
		tip = tr( "This PC is %1 and this guest is %2. KVM and TCG can both be selected." )
			.arg( host ).arg( guest.isEmpty() ? target : guest );
	else
	{
#ifdef Q_OS_WIN
		tip = AQ_WHPX_Unavailable_Message( target );
#else
		tip = tr( "This PC is %1 and this guest is %2. Only TCG can run this guest." )
			.arg( host ).arg( guest.isEmpty() ? target : guest );
#endif
	}
	if( caps.force_tcg && ! caps.summary.isEmpty() )
		tip = caps.summary;

	ui.RB_Emulator_KVM->setToolTip( tip );
	ui.RB_Emulator_QEMU->setToolTip( tip );
	ui.RB_Emulator_QEMU->setEnabled( native.tcg || wsl.tcg );
	ui.RB_Emulator_KVM->setEnabled( whpx || kvm );
}

Guest_Capabilities VM_Wizard_Window::Current_Guest_Capabilities() const
{
	QStringList flags;
	if( ! Selected_OS_Name.isEmpty() )
	{
		const QJsonObject profiles = Wizard_Trees.value( "os_profiles" ).toObject();
		const QJsonObject profile = profiles.value( Selected_OS_Name ).toObject();
		const QJsonArray fa = profile.value( "flags" ).toArray();
		for( int i = 0; i < fa.size(); ++i )
			flags << fa.at( i ).toString();
	}
	return AQ_Compute_Guest_Capabilities(
		Selected_OS_Name, Selected_Target, Selected_Machine_Id, flags );
}

void VM_Wizard_Window::Build_Devices_Page()
{
	Devices_Page = new QWidget();
	QVBoxLayout *lay = new QVBoxLayout( Devices_Page );

	Label_Devices_Summary = new QLabel();
	Label_Devices_Summary->setWordWrap( true );
	Label_Devices_Summary->setStyleSheet( QStringLiteral( "color: palette(window-text); padding: 4px;" ) );
	lay->addWidget( Label_Devices_Summary );

	CH_Dev_Show_All = new QCheckBox( tr(
		"Show all QEMU options (power user — may offer devices this guest cannot use)" ) );
	lay->addWidget( CH_Dev_Show_All );
	connect( CH_Dev_Show_All, &QCheckBox::toggled, this, [this]( bool ) {
		Refresh_Devices_Page();
	} );

	QPushButton *hw = new QPushButton( tr( "All QEMU hardware..." ), Devices_Page );
	hw->setToolTip( tr( "Every device, object, and backend this qemu-system binary probed." ) );
	lay->addWidget( hw );
	connect( hw, &QPushButton::clicked, this, [this]() {
		if( ! New_VM )
			return;
		QEMU_Hardware_Browser::Edit( this, New_VM, Selected_Target );
	} );

	auto add_row = [&]( const QString &label, QComboBox **combo ) {
		QHBoxLayout *row = new QHBoxLayout();
		QLabel *l = new QLabel( label );
		l->setMinimumWidth( 110 );
		*combo = new QComboBox();
		( *combo )->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
		row->addWidget( l );
		row->addWidget( *combo, 1 );
		lay->addLayout( row );
	};

	add_row( tr( "Disk bus:" ), &CB_Dev_Disk );
	add_row( tr( "Sector size:" ), &CB_Dev_Sector_Size );
	add_row( tr( "Network card:" ), &CB_Dev_NIC );
	add_row( tr( "Sound:" ), &CB_Dev_Sound );
	add_row( tr( "Display:" ), &CB_Dev_Video );

	QHBoxLayout *biosRow = new QHBoxLayout();
	QLabel *lblBios = new QLabel( tr( "Machine BIOS / ROM:" ) );
	lblBios->setMinimumWidth( 110 );
	Edit_Dev_BIOS_File = new QLineEdit();
	Edit_Dev_BIOS_File->setPlaceholderText( tr( "Optional custom firmware file (e.g. Rev_2.5_v66.bin for NeXT Cube)" ) );
	QPushButton *btnBrowseBios = new QPushButton( tr( "Browse…" ) );
	biosRow->addWidget( lblBios );
	biosRow->addWidget( Edit_Dev_BIOS_File, 1 );
	biosRow->addWidget( btnBrowseBios );
	lay->addLayout( biosRow );

	connect( btnBrowseBios, &QPushButton::clicked, this, [this]() {
		const QString f = QFileDialog::getOpenFileName( this, tr( "Select BIOS / Firmware File" ),
			QString(), tr( "ROM / Firmware Files (*.bin *.rom *.fd *.elf);;All Files (*)" ) );
		if( ! f.isEmpty() && Edit_Dev_BIOS_File )
			Edit_Dev_BIOS_File->setText( QDir::toNativeSeparators( f ) );
	} );

	CH_Dev_VirtIO_Extras = new QCheckBox( tr(
		"VirtIO extras (RNG, balloon, keyboard) — only when the guest has VirtIO drivers" ) );
	lay->addWidget( CH_Dev_VirtIO_Extras );

	CH_Dev_GPU_Passthrough = new QCheckBox( tr(
		"GPU passthrough (NVIDIA / AMD) — advanced; requires KVM/IOMMU or host GPU assign" ) );
	lay->addWidget( CH_Dev_GPU_Passthrough );

	QHBoxLayout *gpuRow = new QHBoxLayout();
	Label_Dev_GPU = new QLabel( tr( "Host GPU:" ) );
	CB_Dev_GPU = new QComboBox();
	CB_Dev_GPU->setEnabled( false );
	gpuRow->addWidget( Label_Dev_GPU );
	gpuRow->addWidget( CB_Dev_GPU, 1 );
	lay->addLayout( gpuRow );

	connect( CH_Dev_GPU_Passthrough, &QCheckBox::toggled, this, [this]( bool on ) {
		if( CB_Dev_GPU ) CB_Dev_GPU->setEnabled( on );
		if( Label_Dev_GPU ) Label_Dev_GPU->setEnabled( on );
	} );

	Boot_Fields_Host = new QWidget( Devices_Page );
	new QVBoxLayout( Boot_Fields_Host );
	Boot_Fields_Host->hide();
	lay->addWidget( Boot_Fields_Host );

	lay->addStretch( 1 );
	ui.Wizard_Pages->addWidget( Devices_Page );
}

void VM_Wizard_Window::Refresh_Devices_Page()
{
	if( ! Devices_Page || ! CB_Dev_Disk )
		return;

	const QString keep_disk = CB_Dev_Disk->count() > 0 ? CB_Dev_Disk->currentData().toString() : QString();
	const QString keep_nic = ( CB_Dev_NIC && CB_Dev_NIC->count() > 0 ) ? CB_Dev_NIC->currentData().toString() : QString();
	const QString keep_sound = ( CB_Dev_Sound && CB_Dev_Sound->count() > 0 ) ? CB_Dev_Sound->currentData().toString() : QString();
	const QString keep_video = ( CB_Dev_Video && CB_Dev_Video->count() > 0 ) ? CB_Dev_Video->currentData().toString() : QString();

	const Guest_Capabilities caps = Current_Guest_Capabilities();
	const bool show_all = CH_Dev_Show_All && CH_Dev_Show_All->isChecked();

	if( Label_Devices_Summary )
	{
		QString text = caps.summary;
		if( text.isEmpty() )
			text = tr( "Pick devices that match this guest. Incompatible options are hidden unless you enable “Show all”." );
		Label_Devices_Summary->setText( text );
	}

	if( Edit_Dev_BIOS_File )
	{
		const bool next =
			Selected_OS_Name.contains( QLatin1String( "NeXT" ), Qt::CaseInsensitive ) ||
			Selected_Machine_Id.contains( QLatin1String( "next-cube" ), Qt::CaseInsensitive );
		Edit_Dev_BIOS_File->setPlaceholderText( next
			? tr( "Your NeXT ROM, for example Rev_2.5_v66.bin" )
			: tr( "Optional custom firmware file" ) );
	}

	auto fill_named = []( QComboBox *cb, const QList<Guest_Named_Option> &opts, const QString &prefer ) {
		if( ! cb ) return;
		cb->blockSignals( true );
		cb->clear();
		int prefer_ix = 0;
		for( int i = 0; i < opts.size(); ++i )
		{
			cb->addItem( opts[i].caption, opts[i].id );
			if( ! opts[i].tip.isEmpty() )
				cb->setItemData( i, opts[i].tip, Qt::ToolTipRole );
			if( opts[i].id == prefer )
				prefer_ix = i;
		}
		if( cb->count() > 0 )
			cb->setCurrentIndex( prefer_ix );
		cb->blockSignals( false );
	};

	auto fill_disk = []( QComboBox *cb, const QList<Guest_Disk_Option> &opts, const QString &prefer ) {
		if( ! cb ) return;
		cb->blockSignals( true );
		cb->clear();
		int prefer_ix = 0;
		for( int i = 0; i < opts.size(); ++i )
		{
			cb->addItem( opts[i].caption, opts[i].id );
			if( opts[i].id == prefer )
				prefer_ix = i;
		}
		if( cb->count() > 0 )
			cb->setCurrentIndex( prefer_ix );
		cb->blockSignals( false );
	};

	QString prefer_disk = Guest_Disk_Bus.isEmpty() ? caps.default_disk : Guest_Disk_Bus;
	QString prefer_nic = Guest_NIC_Model.isEmpty() ? caps.default_nic : Guest_NIC_Model;
	QString prefer_sound = caps.default_sound;
	QString prefer_video = Guest_Video_Card.isEmpty() ? caps.default_video : Guest_Video_Card;

	// Compatible lists (always)
	QList<Guest_Disk_Option> disks = caps.disk_options;
	QList<Guest_Named_Option> nics = caps.nic_options;
	QList<Guest_Named_Option> sounds = caps.sound_options;
	QList<Guest_Named_Option> videos = caps.video_options;

	if( show_all )
	{
		const QString tgt = Selected_Target.toLower();
		const bool is_pcish = ( tgt == QLatin1String( "x86_64" ) || tgt == QLatin1String( "i386" ) ||
		                        tgt == QLatin1String( "aarch64" ) || tgt == QLatin1String( "arm" ) );
		// Append common QEMU PC devices without removing safe defaults
		auto append_disk = [&]( const char *id, const char *cap ) {
			for( int i = 0; i < disks.size(); ++i )
				if( disks[i].id == QLatin1String( id ) ) return;
			Guest_Disk_Option d; d.id = QString::fromUtf8( id ); d.caption = tr( cap ); disks << d;
		};
		auto append_named = [&]( QList<Guest_Named_Option> &list, const char *id, const char *cap ) {
			for( int i = 0; i < list.size(); ++i )
				if( list[i].id == QLatin1String( id ) ) return;
			Guest_Named_Option o; o.id = QString::fromUtf8( id ); o.caption = tr( cap ); list << o;
		};
		auto probe_has = [&]( const QList<Device_Map> &list, const char *fragment ) {
			const QString frag = QString::fromLatin1( fragment );
			for( int i = 0; i < list.count(); ++i )
				if( list[i].QEMU_Name.contains( frag, Qt::CaseInsensitive ) )
					return true;
			return false;
		};
		if( Current_Devices )
		{
			if( probe_has( Current_Devices->Storage_Device_List, "ide-hd" ) )
				append_disk( "ide", "IDE" );
			if( probe_has( Current_Devices->Storage_Device_List, "virtio-blk" ) )
				append_disk( "virtio", "VirtIO disk" );
			if( probe_has( Current_Devices->Storage_Device_List, "virtio-scsi" ) )
				append_disk( "virtio-scsi", "VirtIO-SCSI" );
			if( probe_has( Current_Devices->Storage_Device_List, "ahci" ) )
				append_disk( "sata", "AHCI / SATA" );
			if( probe_has( Current_Devices->Storage_Device_List, "nvme" ) )
				append_disk( "nvme", "NVMe" );
			if( probe_has( Current_Devices->Storage_Device_List, "scsi-hd" )
			    || probe_has( Current_Devices->Storage_Device_List, "lsi53c895a" ) )
				append_disk( "scsi", "SCSI" );
			for( int i = 0; i < Current_Devices->Sound_Device_List.count(); ++i )
			{
				const Device_Map &m = Current_Devices->Sound_Device_List[i];
				append_named( sounds, m.QEMU_Name.toUtf8().constData(),
				              m.Caption.toUtf8().constData() );
			}
		}
		append_named( sounds, "none", "No sound" );
		Q_UNUSED( is_pcish );
		if( Current_Devices )
		{
			for( int i = 0; i < Current_Devices->Network_Card_List.count(); ++i )
			{
				const Device_Map &m = Current_Devices->Network_Card_List[i];
				bool exists = false;
				for( int j = 0; j < nics.size(); ++j )
					if( nics[j].id == m.QEMU_Name ) { exists = true; break; }
				if( ! exists )
				{
					Guest_Named_Option o;
					o.id = m.QEMU_Name;
					o.caption = m.Caption.isEmpty() ? m.QEMU_Name : m.Caption;
					nics << o;
				}
			}
			for( int i = 0; i < Current_Devices->Video_Card_List.count(); ++i )
			{
				const Device_Map &m = Current_Devices->Video_Card_List[i];
				bool exists = false;
				for( int j = 0; j < videos.size(); ++j )
					if( videos[j].id == m.QEMU_Name ) { exists = true; break; }
				if( ! exists )
				{
					Guest_Named_Option o;
					o.id = m.QEMU_Name;
					o.caption = m.Caption.isEmpty() ? m.QEMU_Name : m.Caption;
					videos << o;
				}
			}
		}
	}

	QStringList disk_ids;
	for( const auto &d : disks ) disk_ids << d.id;
	if( ! Guest_Disk_Bus_Candidates.isEmpty() )
		prefer_disk = Guest_Capabilities::Resolve_Optimal_Device(
			Guest_Disk_Bus_Candidates, disk_ids, prefer_disk );
	else if( ! prefer_disk.isEmpty() )
		prefer_disk = Guest_Capabilities::Resolve_Optimal_Device(
			QStringList{ prefer_disk }, disk_ids, prefer_disk );

	QStringList nic_ids;
	for( const auto &n : nics ) nic_ids << n.id;
	if( ! Guest_NIC_Candidates.isEmpty() )
		prefer_nic = Guest_Capabilities::Resolve_Optimal_Device(
			Guest_NIC_Candidates, nic_ids, prefer_nic );
	else if( ! prefer_nic.isEmpty() )
		prefer_nic = Guest_Capabilities::Resolve_Optimal_Device(
			QStringList{ prefer_nic }, nic_ids, prefer_nic );

	QStringList sound_ids;
	for( const auto &s : sounds ) sound_ids << s.id;
	if( ! Guest_Sound_Candidates.isEmpty() )
		prefer_sound = Guest_Capabilities::Resolve_Optimal_Device(
			Guest_Sound_Candidates, sound_ids, prefer_sound );
	else if( ! prefer_sound.isEmpty() )
		prefer_sound = Guest_Capabilities::Resolve_Optimal_Device(
			QStringList{ prefer_sound }, sound_ids, prefer_sound );

	QStringList video_ids;
	for( const auto &v : videos ) video_ids << v.id;
	if( ! Guest_VGA_Candidates.isEmpty() )
		prefer_video = Guest_Capabilities::Resolve_Optimal_Device(
			Guest_VGA_Candidates, video_ids, prefer_video );
	else if( ! prefer_video.isEmpty() )
		prefer_video = Guest_Capabilities::Resolve_Optimal_Device(
			QStringList{ prefer_video }, video_ids, prefer_video );

	if( ! show_all )
	{
		const Architecture_Hardware_Capabilities hw =
			QEMU_Probe_Catalog::Get_Hardware_Capabilities( Selected_Target );
		if( hw.valid )
		{
			QList<Guest_Disk_Option> kept_disks;
			for( int i = 0; i < disks.size(); ++i )
			{
				if( hw.Is_Disk_Bus_Supported( disks.at( i ).id ) )
					kept_disks << disks.at( i );
			}
			if( ! kept_disks.isEmpty() )
				disks = kept_disks;

			QList<Guest_Named_Option> kept_nics;
			for( int i = 0; i < nics.size(); ++i )
			{
				if( hw.Is_NIC_Supported( nics.at( i ).id ) )
					kept_nics << nics.at( i );
			}
			if( ! kept_nics.isEmpty() )
				nics = kept_nics;

			QList<Guest_Named_Option> kept_sounds;
			for( int i = 0; i < sounds.size(); ++i )
			{
				if( hw.Is_Sound_Supported( sounds.at( i ).id ) )
					kept_sounds << sounds.at( i );
			}
			if( ! kept_sounds.isEmpty() )
				sounds = kept_sounds;

			QList<Guest_Named_Option> kept_videos;
			for( int i = 0; i < videos.size(); ++i )
			{
				if( hw.Is_Video_Supported( videos.at( i ).id ) )
					kept_videos << videos.at( i );
			}
			if( ! kept_videos.isEmpty() )
				videos = kept_videos;
		}
	}

	if( ! keep_disk.isEmpty() && disk_ids.contains( keep_disk ) )
		prefer_disk = keep_disk;
	if( ! keep_nic.isEmpty() && nic_ids.contains( keep_nic ) )
		prefer_nic = keep_nic;
	if( ! keep_sound.isEmpty() && sound_ids.contains( keep_sound ) )
		prefer_sound = keep_sound;
	if( ! keep_video.isEmpty() && video_ids.contains( keep_video ) )
		prefer_video = keep_video;

	fill_disk( CB_Dev_Disk, disks, prefer_disk );
	Guest_Disk_Bus = prefer_disk;
	Guest_NIC_Model = prefer_nic;
	Guest_Video_Card = prefer_video;
	if( CB_Dev_Sector_Size && CB_Dev_Sector_Size->count() == 0 )
	{
		CB_Dev_Sector_Size->addItem( tr( "512n (512 Logical / 512 Physical) (Default)" ), QStringLiteral( "512" ) );
		CB_Dev_Sector_Size->addItem( tr( "512e (512 Logical / 4096 Physical)" ), QStringLiteral( "512e" ) );
		CB_Dev_Sector_Size->addItem( tr( "4Kn (4096 Logical / 4096 Physical)" ), QStringLiteral( "4096" ) );
		CB_Dev_Sector_Size->setToolTip( tr( "512e keeps 512-byte logical sectors on 4096-byte physical sectors. 4Kn uses 4096 for both. VirtIO, NVMe, and SCSI accept 4Kn." ) );
	}
	if( CB_Dev_Sector_Size )
	{
		if( Guest_Sector_Size == "4096" )
			CB_Dev_Sector_Size->setCurrentIndex( 2 );
		else if( Guest_Sector_Size == "512e" )
			CB_Dev_Sector_Size->setCurrentIndex( 1 );
		else
			CB_Dev_Sector_Size->setCurrentIndex( 0 );
	}
	fill_named( CB_Dev_NIC, nics, prefer_nic );
	fill_named( CB_Dev_Sound, sounds, prefer_sound );
	fill_named( CB_Dev_Video, videos, prefer_video );

	// Enforce architecture ground truth from QEMU probe catalog (grey out unsupported hardware)
	const Architecture_Hardware_Capabilities arch_caps =
		QEMU_Probe_Catalog::Get_Hardware_Capabilities( Selected_Target );

	if( arch_caps.valid )
	{
		// 1) Disk Bus — grey out unsupported buses
		if( QStandardItemModel *disk_model = qobject_cast<QStandardItemModel*>( CB_Dev_Disk->model() ) )
		{
			for( int i = 0; i < CB_Dev_Disk->count(); ++i )
			{
				const QString bid = CB_Dev_Disk->itemData( i ).toString();
				const bool supported = arch_caps.Is_Disk_Bus_Supported( bid );
				if( QStandardItem *item = disk_model->item( i ) )
				{
					item->setEnabled( supported );
					if( ! supported )
						item->setFlags( item->flags() & ~( Qt::ItemIsEnabled | Qt::ItemIsSelectable ) );
					else
						item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsSelectable );
				}
			}
			if( QStandardItem *cur = disk_model->item( CB_Dev_Disk->currentIndex() ) )
			{
				if( ! cur->isEnabled() )
				{
					for( int i = 0; i < CB_Dev_Disk->count(); ++i )
					{
						if( disk_model->item( i ) && disk_model->item( i )->isEnabled() )
						{
							CB_Dev_Disk->setCurrentIndex( i );
							Guest_Disk_Bus = CB_Dev_Disk->itemData( i ).toString();
							break;
						}
					}
				}
			}
		}

		// 2) Network Card — grey out unsupported NICs
		if( QStandardItemModel *nic_model = qobject_cast<QStandardItemModel*>( CB_Dev_NIC->model() ) )
		{
			bool any_nic_enabled = false;
			for( int i = 0; i < CB_Dev_NIC->count(); ++i )
			{
				const QString nid = CB_Dev_NIC->itemData( i ).toString();
				const bool supported = arch_caps.Is_NIC_Supported( nid );
				if( QStandardItem *item = nic_model->item( i ) )
				{
					item->setEnabled( supported );
					if( ! supported )
						item->setFlags( item->flags() & ~( Qt::ItemIsEnabled | Qt::ItemIsSelectable ) );
					else
						item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsSelectable );
					if( supported )
						any_nic_enabled = true;
				}
			}
			CB_Dev_NIC->setEnabled( any_nic_enabled );
			if( QStandardItem *cur = nic_model->item( CB_Dev_NIC->currentIndex() ) )
			{
				if( ! cur->isEnabled() )
				{
					for( int i = 0; i < CB_Dev_NIC->count(); ++i )
					{
						if( nic_model->item( i ) && nic_model->item( i )->isEnabled() )
						{
							CB_Dev_NIC->setCurrentIndex( i );
							Guest_NIC_Model = CB_Dev_NIC->itemData( i ).toString();
							break;
						}
					}
				}
			}
		}

		// 3) Sound Card — grey out unsupported sound cards or disable if arch has no sound
		if( ! arch_caps.has_sound )
		{
			CB_Dev_Sound->setEnabled( false );
			int none_ix = CB_Dev_Sound->findData( QStringLiteral( "none" ) );
			if( none_ix >= 0 )
				CB_Dev_Sound->setCurrentIndex( none_ix );
		}
		else if( QStandardItemModel *snd_model = qobject_cast<QStandardItemModel*>( CB_Dev_Sound->model() ) )
		{
			CB_Dev_Sound->setEnabled( true );
			for( int i = 0; i < CB_Dev_Sound->count(); ++i )
			{
				const QString sid = CB_Dev_Sound->itemData( i ).toString();
				const bool supported = arch_caps.Is_Sound_Supported( sid );
				if( QStandardItem *item = snd_model->item( i ) )
				{
					item->setEnabled( supported );
					if( ! supported )
						item->setFlags( item->flags() & ~( Qt::ItemIsEnabled | Qt::ItemIsSelectable ) );
					else
						item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsSelectable );
				}
			}
			if( QStandardItem *cur = snd_model->item( CB_Dev_Sound->currentIndex() ) )
			{
				if( ! cur->isEnabled() )
				{
					for( int i = 0; i < CB_Dev_Sound->count(); ++i )
					{
						if( snd_model->item( i ) && snd_model->item( i )->isEnabled() )
						{
							CB_Dev_Sound->setCurrentIndex( i );
							break;
						}
					}
				}
			}
		}

		// 4) Display / Video — grey out unsupported video devices
		if( QStandardItemModel *vid_model = qobject_cast<QStandardItemModel*>( CB_Dev_Video->model() ) )
		{
			for( int i = 0; i < CB_Dev_Video->count(); ++i )
			{
				const QString vid = CB_Dev_Video->itemData( i ).toString();
				const bool supported = arch_caps.Is_Video_Supported( vid );
				if( QStandardItem *item = vid_model->item( i ) )
				{
					item->setEnabled( supported );
					if( ! supported )
						item->setFlags( item->flags() & ~( Qt::ItemIsEnabled | Qt::ItemIsSelectable ) );
					else
						item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsSelectable );
				}
			}
			if( QStandardItem *cur = vid_model->item( CB_Dev_Video->currentIndex() ) )
			{
				if( ! cur->isEnabled() )
				{
					for( int i = 0; i < CB_Dev_Video->count(); ++i )
					{
						if( vid_model->item( i ) && vid_model->item( i )->isEnabled() )
						{
							CB_Dev_Video->setCurrentIndex( i );
							Guest_Video_Card = CB_Dev_Video->itemData( i ).toString();
							break;
						}
					}
				}
			}
		}
	}

	if( CH_Dev_VirtIO_Extras )
	{
		const bool virtio_ok = ( caps.allow_virtio_extras || show_all ) &&
		                       ( ! arch_caps.valid || arch_caps.has_virtio_disk || arch_caps.has_virtio_net );
		CH_Dev_VirtIO_Extras->setEnabled( virtio_ok );
		CH_Dev_VirtIO_Extras->setChecked( virtio_ok && ( Guest_Use_VirtIO_Extras ||
			( caps.prefer_virtio && caps.allow_virtio_extras ) ) );
		if( ! virtio_ok )
			CH_Dev_VirtIO_Extras->setChecked( false );
	}

	if( CH_Dev_GPU_Passthrough )
	{
		const bool gpu_ok = ( caps.allow_gpu_passthrough || show_all ) &&
		                    ( ! arch_caps.valid || arch_caps.has_pci );
		CH_Dev_GPU_Passthrough->setEnabled( gpu_ok );
		if( ! gpu_ok )
			CH_Dev_GPU_Passthrough->setChecked( false );
		else
			CH_Dev_GPU_Passthrough->setChecked( Guest_Use_GPU_Passthrough );
	}

	if( CB_Dev_GPU )
	{
		CB_Dev_GPU->clear();
		CB_Dev_GPU->addItem( tr( "(scan host GPUs…)" ), QString() );
		const QList<Host_GPU> &gpus = System_Info::Get_Cached_Host_GPU_List();
		for( int i = 0; i < gpus.size(); ++i )
		{
			const Host_GPU &g = gpus[i];
			if( ! g.Is_Display )
				continue;
			const QString label = QString( "%1 — %2 (%3)" )
				.arg( g.Vendor, g.Name, g.PCI_Address.isEmpty() ? tr( "addr n/a" ) : g.PCI_Address );
			CB_Dev_GPU->addItem( label, g.PCI_Address );
			if( ! Guest_GPU_PCI.isEmpty() && Guest_GPU_PCI == g.PCI_Address )
				CB_Dev_GPU->setCurrentIndex( CB_Dev_GPU->count() - 1 );
		}
		if( gpus.isEmpty() )
		{
			CB_Dev_GPU->addItem( tr( "No GPUs listed yet — enable passthrough and finish; set BDF in VM settings" ),
				QString() );
		}
		CB_Dev_GPU->setEnabled( CH_Dev_GPU_Passthrough && CH_Dev_GPU_Passthrough->isChecked() );
	}

	Refresh_Boot_Fields();
}

void VM_Wizard_Window::Refresh_Boot_Fields()
{
	if( ! Boot_Fields_Host || ! Boot_Fields_Host->layout() )
		return;
	QLayout *lay = Boot_Fields_Host->layout();
	while( QLayoutItem *it = lay->takeAt( 0 ) )
	{
		if( QWidget *w = it->widget() )
			w->deleteLater();
		delete it;
	}
	QHash<QString, QString> kept;
	for( int i = 0; i < Boot_Field_Edits.size() && i < Boot_Field_Ids.size(); ++i )
	{
		if( Boot_Field_Edits.at( i ) )
			kept.insert( Boot_Field_Ids.at( i ), Boot_Field_Edits.at( i )->text() );
	}
	Boot_Field_Edits.clear();
	Boot_Field_Ids.clear();
	Boot_Field_Required.clear();
	Boot_Field_Is_File.clear();

	QJsonObject profile;
	if( ! Selected_OS_Name.isEmpty() )
		profile = Wizard_Trees.value( QStringLiteral( "os_profiles" ) ).toObject().value( Selected_OS_Name ).toObject();
	const Guest_Boot_Set boot = AQ_Resolve_Guest_Boot(
		Selected_OS_Name, Selected_Target, Selected_Machine_Id, profile );
	if( boot.fields.isEmpty() )
	{
		Boot_Fields_Host->hide();
		return;
	}

	lay->addWidget( new QLabel( tr( "This guest needs these files before it can boot." ), Boot_Fields_Host ) );
	for( int i = 0; i < boot.fields.size(); ++i )
	{
		const Guest_Boot_Field &field = boot.fields.at( i );
		QWidget *row = new QWidget( Boot_Fields_Host );
		QHBoxLayout *row_lay = new QHBoxLayout( row );
		row_lay->setContentsMargins( 0, 0, 0, 0 );
		QString caption = field.label;
		if( field.required )
			caption += QLatin1String( " *" );
		row_lay->addWidget( new QLabel( caption, row ) );
		QLineEdit *edit = new QLineEdit( row );
		edit->setText( kept.value( field.id ) );
		if( ! field.is_file )
			edit->setPlaceholderText( tr( "Optional text" ) );
		row_lay->addWidget( edit, 1 );
		if( field.is_file )
		{
			QToolButton *browse = new QToolButton( row );
			browse->setText( QStringLiteral( "..." ) );
			row_lay->addWidget( browse );
			const bool directory = field.id == QLatin1String( "firmware" )
				&& Selected_OS_Name == QLatin1String( "Darwin research shell" );
			connect( browse, &QToolButton::clicked, this, [this, edit, directory]() {
				const QString path = directory
					? QFileDialog::getExistingDirectory( this, tr( "Select firmware directory" ) )
					: QFileDialog::getOpenFileName( this, tr( "Select file" ) );
				if( ! path.isEmpty() )
					edit->setText( path );
			} );
		}
		lay->addWidget( row );
		Boot_Field_Edits << edit;
		Boot_Field_Ids << field.id;
		Boot_Field_Required << field.required;
		Boot_Field_Is_File << field.is_file;
	}
	Boot_Fields_Host->show();
}

bool VM_Wizard_Window::Boot_Fields_Ready() const
{
	for( int i = 0; i < Boot_Field_Edits.size(); ++i )
	{
		if( i >= Boot_Field_Required.size() || ! Boot_Field_Required.at( i ) )
			continue;
		if( ! Boot_Field_Edits.at( i ) || Boot_Field_Edits.at( i )->text().trimmed().isEmpty() )
			return false;
	}
	return true;
}

void VM_Wizard_Window::Apply_Boot_Fields_To_VM()
{
	if( ! New_VM )
		return;
	for( int i = 0; i < Boot_Field_Edits.size() && i < Boot_Field_Ids.size(); ++i )
	{
		if( ! Boot_Field_Edits.at( i ) )
			continue;
		const QString value = Boot_Field_Edits.at( i )->text().trimmed();
		if( value.isEmpty() )
			continue;
		const QString id = Boot_Field_Ids.at( i );
		const bool xbox = Selected_OS_Name == QLatin1String( "Original Xbox" );
		const bool darwin = Selected_OS_Name == QLatin1String( "Darwin research shell" );
		if( id == QLatin1String( "kernel" ) )
			New_VM->Set_App_Kernel_Path( value );
		else if( id == QLatin1String( "initrd" ) )
			New_VM->Set_Initrd_Path( value );
		else if( id == QLatin1String( "append" ) )
			New_VM->Set_Kernel_ComLine( value );
		else if( id == QLatin1String( "bios" ) )
		{
			if( xbox )
				AQ_Lab_Set( New_VM, QStringLiteral( "xemu_bios" ), value );
			else
				New_VM->Set_BIOS_File( value );
		}
		else if( id == QLatin1String( "firmware" ) )
		{
			if( xbox )
				AQ_Lab_Set( New_VM, QStringLiteral( "xemu_mcpx" ), value );
			else if( darwin )
				AQ_Lab_Set( New_VM, QStringLiteral( "darwin_dir" ), value );
			else if( New_VM->Get_BIOS_File().trimmed().isEmpty() )
				New_VM->Set_BIOS_File( value );
		}
	}
	if( Selected_OS_Name == QLatin1String( "Original Xbox" ) )
	{
		const QString mcpx = AQ_Lab_Get( New_VM, QStringLiteral( "xemu_mcpx" ) );
		const QString bios = AQ_Lab_Get( New_VM, QStringLiteral( "xemu_bios" ) );
		if( ! mcpx.isEmpty() || ! bios.isEmpty() )
		{
			const QString toml = AQ_Lab_Write_Xemu_Config( New_VM, mcpx, bios );
			if( ! toml.isEmpty() )
				AQ_Lab_Set( New_VM, QStringLiteral( "xemu_toml" ), toml );
		}
	}
}

void VM_Wizard_Window::Apply_Devices_Page_To_State()
{
	if( ! CB_Dev_Disk )
		return;

	Guest_Disk_Bus = CB_Dev_Disk->currentData().toString();
	if( CB_Dev_Sector_Size )
		Guest_Sector_Size = CB_Dev_Sector_Size->currentData().toString();
	Guest_NIC_Model = CB_Dev_NIC ? CB_Dev_NIC->currentData().toString() : Guest_NIC_Model;
	Guest_Video_Card = CB_Dev_Video ? CB_Dev_Video->currentData().toString() : Guest_Video_Card;
	if( CB_Dev_Sound )
		Apply_Sound_Preset( CB_Dev_Sound->currentData().toString() );
	if( Edit_Dev_BIOS_File && ! Edit_Dev_BIOS_File->text().trimmed().isEmpty() )
		New_VM->Set_BIOS_File( Edit_Dev_BIOS_File->text().trimmed() );
	Guest_Use_VirtIO_Extras = CH_Dev_VirtIO_Extras && CH_Dev_VirtIO_Extras->isChecked();
	Guest_Use_GPU_Passthrough = CH_Dev_GPU_Passthrough && CH_Dev_GPU_Passthrough->isChecked();
	Guest_GPU_PCI = ( CB_Dev_GPU && Guest_Use_GPU_Passthrough )
		? CB_Dev_GPU->currentData().toString()
		: QString();
}

void VM_Wizard_Window::Goto_Hardware_Flow()
{
	Three_Path_Active = true;
	// Re-apply OS/platform target so Generate-VM defaults cannot force 64-bit over i386
	if( ! Selected_Target.isEmpty() )
		Apply_Selected_Computer_Type( Selected_Target );
	else
	{
		ui.RB_Generate_VM->setChecked( true );
		on_RB_Generate_VM_toggled( true );
	}
	ui.RB_Generate_VM->setChecked( true );
	ui.RB_Typical->setChecked( true );
	Use_Accelerator_Page = true;
	Prefer_Accelerator_For_Target( Selected_Target );
	Update_Guest_Compat_Tip();
	Update_Architecture_Page_Chrome();

	QString caption = tr( "Architecture" );
	QString blurb = tr(
		"Confirm QEMU system and machine. Computer Type is fully editable — any qemu-system-* you have configured:" );
	if( Current_Method == Method_Platform )
	{
		caption = tr( "Confirm QEMU system" );
		blurb = tr( "Platform “%1” mapped to this QEMU binary and machine. Change either if you need to:" )
			.arg( Selected_Platform_Name.isEmpty() ? tr( "(selected)" ) : Selected_Platform_Name );
	}
	else if( Current_Method == Method_Architecture )
	{
		caption = tr( "Confirm QEMU system" );
		blurb = tr( "Architecture “%1” with machine “%2”. You can switch to any other configured binary:" )
			.arg( Selected_Arch_Name.isEmpty() ? Selected_Target : Selected_Arch_Name,
			      Selected_Machine_Id.isEmpty() ? tr( "(default)" ) : Selected_Machine_Id );
	}
	else if( Current_Method == Method_Guest_OS )
	{
		blurb = tr(
			"Confirm QEMU system and machine from the guest OS. Computer Type is fully editable:" );
	}

	ui.Label_Template->setText( blurb );
	ui.Wizard_Pages->setCurrentWidget( ui.Template_Page );
	ui.Label_Page->setText( caption );
	ui.Button_Back->setEnabled( true );
	ui.Button_Next->setEnabled( true );
	Refresh_Wizard_Machine_Combo();
}

void VM_Wizard_Window::Enhance_Typical_HDD_Page()
{
	// Keep size widgets; rebuild the page so users can create or attach an image.
	// Reparent keepers first so clearing the old layout does not destroy them.
	ui.Label_Typical_HDD->setParent( nullptr );
	ui.Label_HDD_Size->setParent( nullptr );
	ui.SB_HDD_Size->setParent( nullptr );

	if( QLayout *old = ui.Typical_HDD_Page->layout() )
	{
		QLayoutItem *it;
		while( ( it = old->takeAt( 0 ) ) != nullptr )
		{
			// QLayout inherits QLayoutItem — deleting `it` frees nested layouts.
			// Do NOT also delete it->layout() (double-free / crash on wizard open).
			if( QWidget *w = it->widget() )
				delete w;
			delete it;
		}
		delete old;
	}

	QVBoxLayout *pageLay = new QVBoxLayout( ui.Typical_HDD_Page );
	pageLay->setContentsMargins( 0, 0, 0, 0 );

	QScrollArea *scroll = new QScrollArea( ui.Typical_HDD_Page );
	scroll->setWidgetResizable( true );
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	pageLay->addWidget( scroll );

	QWidget *content = new QWidget();
	scroll->setWidget( content );

	QVBoxLayout *lay = new QVBoxLayout( content );
	lay->setContentsMargins( 12, 10, 12, 10 );
	lay->setSpacing( 8 );

	auto ensure_min_height = []( QWidget *w, int min_h = 28 ) {
		if( w )
		{
			w->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
			w->setMinimumHeight( qMax( min_h, w->fontMetrics().height() + 8 ) );
		}
	};
	auto ensure_btn_size = []( QToolButton *btn, int min_w = 38, int min_h = 28 ) {
		if( btn )
		{
			btn->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Fixed );
			btn->setMinimumHeight( qMax( min_h, btn->fontMetrics().height() + 8 ) );
			btn->setMinimumWidth( qMax( min_w, btn->fontMetrics().horizontalAdvance( btn->text() ) + 18 ) );
		}
	};

	ui.Label_Typical_HDD->setParent( content );
	ui.Label_Typical_HDD->setText( tr(
		"Create a new hard disk image, or connect an existing one. "
		"Size is used only when creating a new image." ) );
	ui.Label_Typical_HDD->setWordWrap( true );
	lay->addWidget( ui.Label_Typical_HDD );

	Group_Typical_Disk_Mode = new QButtonGroup( content );
	RB_Typical_New_Disk = new QRadioButton( tr( "Create a new disk image" ), content );
	RB_Typical_Existing_Disk = new QRadioButton( tr( "Use an existing disk image" ), content );
	Group_Typical_Disk_Mode->addButton( RB_Typical_New_Disk );
	Group_Typical_Disk_Mode->addButton( RB_Typical_Existing_Disk );
	RB_Typical_New_Disk->setChecked( true );
	lay->addWidget( RB_Typical_New_Disk );

	Widget_Typical_Size_Row = new QWidget( content );
	QHBoxLayout *sizeLay = new QHBoxLayout( Widget_Typical_Size_Row );
	sizeLay->setContentsMargins( 22, 0, 0, 0 );
	ui.Label_HDD_Size->setParent( Widget_Typical_Size_Row );
	sizeLay->addWidget( ui.Label_HDD_Size );
	CB_Wizard_Nand = new QComboBox( Widget_Typical_Size_Row );
	SB_Wizard_Nand = new QSpinBox( Widget_Typical_Size_Row );
	AQ_Apply_Apple_SoC_Nand_Controls( CB_Wizard_Nand, SB_Wizard_Nand, AQ_Default_Apple_SoC_Nand_GiB() );
	CB_Wizard_Nand->setVisible( false );
	SB_Wizard_Nand->setVisible( false );
	ensure_min_height( CB_Wizard_Nand );
	ensure_min_height( SB_Wizard_Nand );
	sizeLay->addWidget( CB_Wizard_Nand );
	sizeLay->addWidget( SB_Wizard_Nand );
	ui.SB_HDD_Size->setParent( Widget_Typical_Size_Row );
	ensure_min_height( ui.SB_HDD_Size );
	sizeLay->addWidget( ui.SB_HDD_Size );
	connect( CB_Wizard_Nand, QOverload<int>::of( &QComboBox::currentIndexChanged ),
	         this, [this]( int ) {
		AQ_On_Apple_SoC_Nand_Combo_Changed( CB_Wizard_Nand, SB_Wizard_Nand );
	} );
	connect( SB_Wizard_Nand, QOverload<int>::of( &QSpinBox::valueChanged ),
	         this, [this]( int ) {
		AQ_On_Apple_SoC_Nand_Spin_Changed( CB_Wizard_Nand, SB_Wizard_Nand );
	} );
	sizeLay->addStretch( 1 );
	lay->addWidget( Widget_Typical_Size_Row );

	lay->addWidget( RB_Typical_Existing_Disk );

	QWidget *Widget_Typical_Path_Row = new QWidget( content );
	QHBoxLayout *pathLay = new QHBoxLayout( Widget_Typical_Path_Row );
	pathLay->setContentsMargins( 22, 0, 0, 0 );
	pathLay->setSpacing( 6 );
	QLabel *lblDisk = new QLabel( tr( "Disk image:" ), Widget_Typical_Path_Row );
	Edit_Typical_Disk_Path = new QLineEdit( Widget_Typical_Path_Row );
	ensure_min_height( Edit_Typical_Disk_Path );
	TB_Typical_Disk_Browse = new QToolButton( Widget_Typical_Path_Row );
	TB_Typical_Disk_Browse->setText( QStringLiteral( "..." ) );
	TB_Typical_Disk_Browse->setToolTip( tr( "Browse for disk image" ) );
	ensure_btn_size( TB_Typical_Disk_Browse, 36 );
	QToolButton *tb_disk_pool = new QToolButton( Widget_Typical_Path_Row );
	tb_disk_pool->setText( tr( "Pool" ) );
	tb_disk_pool->setToolTip( tr( "Browse VM storage folder" ) );
	ensure_btn_size( tb_disk_pool, 52 );
	pathLay->addWidget( lblDisk );
	pathLay->addWidget( Edit_Typical_Disk_Path, 1 );
	TB_Typical_Physical = new QToolButton( Widget_Typical_Path_Row );
	TB_Typical_Physical->setText( tr( "Drive..." ) );
	TB_Typical_Physical->setToolTip( tr( "Use a whole physical drive or one partition" ) );
	ensure_btn_size( TB_Typical_Physical, 72 );
	pathLay->addWidget( TB_Typical_Disk_Browse );
	pathLay->addWidget( TB_Typical_Physical );
	pathLay->addWidget( tb_disk_pool );
	lay->addWidget( Widget_Typical_Path_Row );

	QWidget *Widget_Typical_Sector_Row = new QWidget( content );
	QHBoxLayout *secLay = new QHBoxLayout( Widget_Typical_Sector_Row );
	secLay->setContentsMargins( 22, 0, 0, 0 );
	secLay->setSpacing( 6 );
	QLabel *lblSec = new QLabel( tr( "Sector size:" ), Widget_Typical_Sector_Row );
	CB_Typical_Sector_Size = new QComboBox( Widget_Typical_Sector_Row );
	CB_Typical_Sector_Size->addItem( tr( "512n (512 Logical / 512 Physical) (Default)" ), QStringLiteral( "512" ) );
	CB_Typical_Sector_Size->addItem( tr( "512e (512 Logical / 4096 Physical)" ), QStringLiteral( "512e" ) );
	CB_Typical_Sector_Size->addItem( tr( "4Kn (4096 Logical / 4096 Physical)" ), QStringLiteral( "4096" ) );
	CB_Typical_Sector_Size->setToolTip( tr( "512e keeps 512-byte logical sectors on 4096-byte physical sectors. 4Kn uses 4096 for both." ) );
	ensure_min_height( CB_Typical_Sector_Size );
	secLay->addWidget( lblSec );
	secLay->addWidget( CB_Typical_Sector_Size, 1 );
	lay->addWidget( Widget_Typical_Sector_Row );
	connect( CB_Typical_Sector_Size, QOverload<int>::of( &QComboBox::currentIndexChanged ),
	         this, [this]( int ) {
		if( CB_Typical_Sector_Size )
			Guest_Sector_Size = CB_Typical_Sector_Size->currentData().toString();
	} );

	Widget_Lab_Disks = new QWidget( content );
	QVBoxLayout *labLay = new QVBoxLayout( Widget_Lab_Disks );
	labLay->setContentsMargins( 0, 4, 0, 0 );
	Label_Lab_Note = new QLabel( Widget_Lab_Disks );
	Label_Lab_Note->setWordWrap( true );
	labLay->addWidget( Label_Lab_Note );

	QWidget *countRow = new QWidget( Widget_Lab_Disks );
	QHBoxLayout *countLay = new QHBoxLayout( countRow );
	countLay->setContentsMargins( 22, 0, 0, 0 );
	SB_Lab_Disk_Count = new QSpinBox( countRow );
	SB_Lab_Disk_Count->setRange( 1, 8 );
	SB_Lab_Disk_Count->setValue( 4 );
	ensure_min_height( SB_Lab_Disk_Count );
	countLay->addWidget( new QLabel( tr( "Disk count:" ), countRow ) );
	countLay->addWidget( SB_Lab_Disk_Count );
	countLay->addStretch( 1 );
	labLay->addWidget( countRow );

	QWidget *fmtRow = new QWidget( Widget_Lab_Disks );
	QHBoxLayout *fmtLay = new QHBoxLayout( fmtRow );
	fmtLay->setContentsMargins( 22, 0, 0, 0 );
	CB_Lab_Disk_Format = new QComboBox( fmtRow );
	CB_Lab_Disk_Format->addItem( tr( "qcow2, 4K clusters" ), QStringLiteral( "qcow2" ) );
	CB_Lab_Disk_Format->addItem( tr( "raw" ), QStringLiteral( "raw" ) );
	ensure_min_height( CB_Lab_Disk_Format );
	fmtLay->addWidget( new QLabel( tr( "Image format:" ), fmtRow ) );
	fmtLay->addWidget( CB_Lab_Disk_Format, 1 );
	labLay->addWidget( fmtRow );

	QWidget *busRow = new QWidget( Widget_Lab_Disks );
	QHBoxLayout *busLay = new QHBoxLayout( busRow );
	busLay->setContentsMargins( 22, 0, 0, 0 );
	CB_Lab_Disk_Bus = new QComboBox( busRow );
	CB_Lab_Disk_Bus->addItem( tr( "VirtIO-SCSI" ), QStringLiteral( "virtio-scsi" ) );
	CB_Lab_Disk_Bus->addItem( tr( "NVMe" ), QStringLiteral( "nvme" ) );
	ensure_min_height( CB_Lab_Disk_Bus );
	busLay->addWidget( new QLabel( tr( "Controller:" ), busRow ) );
	busLay->addWidget( CB_Lab_Disk_Bus, 1 );
	labLay->addWidget( busRow );

	Widget_Lab_Folder_Row = new QWidget( Widget_Lab_Disks );
	QHBoxLayout *folderLay = new QHBoxLayout( Widget_Lab_Folder_Row );
	folderLay->setContentsMargins( 22, 0, 0, 0 );
	Edit_Lab_Folder = new QLineEdit( Widget_Lab_Folder_Row );
	Edit_Lab_Folder->setPlaceholderText( tr( "Folder for the empty disk files" ) );
	ensure_min_height( Edit_Lab_Folder );
	QToolButton *tb_lab_folder = new QToolButton( Widget_Lab_Folder_Row );
	tb_lab_folder->setText( QStringLiteral( "..." ) );
	ensure_btn_size( tb_lab_folder, 36 );
	folderLay->addWidget( new QLabel( tr( "Folder:" ), Widget_Lab_Folder_Row ) );
	folderLay->addWidget( Edit_Lab_Folder, 1 );
	folderLay->addWidget( tb_lab_folder );
	labLay->addWidget( Widget_Lab_Folder_Row );
	connect( tb_lab_folder, &QToolButton::clicked, this, [this]() {
		const QString dir = QFileDialog::getExistingDirectory( this, tr( "Folder for lab disks" ),
			Edit_Lab_Folder && ! Edit_Lab_Folder->text().isEmpty()
				? Edit_Lab_Folder->text()
				: Settings.value( "VM_Directory", QDir::homePath() ).toString() );
		if( ! dir.isEmpty() && Edit_Lab_Folder )
			Edit_Lab_Folder->setText( QDir::toNativeSeparators( dir ) );
	} );
	Widget_Lab_Disks->setVisible( false );
	lay->addWidget( Widget_Lab_Disks );

	QLabel *lblInstallMedia = new QLabel( tr( "Install media:" ), content );
	lblInstallMedia->setStyleSheet( QStringLiteral( "font-weight: 600; margin-top: 4px;" ) );
	lay->addWidget( lblInstallMedia );

	Group_Typical_Install_Media = new QButtonGroup( content );
	RB_Install_Local = new QRadioButton( tr( "Local ISO / image file" ), content );
	RB_Install_URL_ISO = new QRadioButton( tr( "Download ISO from URL" ), content );
	RB_Install_Network_Kernel = new QRadioButton( tr( "Network install (kernel + initrd URLs)" ), content );
	Group_Typical_Install_Media->addButton( RB_Install_Local );
	Group_Typical_Install_Media->addButton( RB_Install_URL_ISO );
	Group_Typical_Install_Media->addButton( RB_Install_Network_Kernel );
	RB_Install_Local->setChecked( true );
	lay->addWidget( RB_Install_Local );

	Widget_Install_Local_Row = new QWidget( content );
	QHBoxLayout *isoLay = new QHBoxLayout( Widget_Install_Local_Row );
	isoLay->setContentsMargins( 22, 0, 0, 0 );
	isoLay->setSpacing( 6 );
	Edit_Install_ISO = new QLineEdit( Widget_Install_Local_Row );
	Edit_Install_ISO->setPlaceholderText( tr( "Path to installer ISO — OS is guessed from volume ID / filename" ) );
	ensure_min_height( Edit_Install_ISO );
	TB_Install_ISO_Browse = new QToolButton( Widget_Install_Local_Row );
	TB_Install_ISO_Browse->setText( QStringLiteral( "..." ) );
	ensure_btn_size( TB_Install_ISO_Browse, 36 );
	TB_Install_ISO_Storage = new QToolButton( Widget_Install_Local_Row );
	TB_Install_ISO_Storage->setText( tr( "Pool" ) );
	TB_Install_ISO_Storage->setToolTip( tr( "Browse VM storage folder for ISOs" ) );
	ensure_btn_size( TB_Install_ISO_Storage, 52 );
	isoLay->addWidget( Edit_Install_ISO, 1 );
	isoLay->addWidget( TB_Install_ISO_Browse );
	isoLay->addWidget( TB_Install_ISO_Storage );
	lay->addWidget( Widget_Install_Local_Row );

	lay->addWidget( RB_Install_URL_ISO );
	Widget_Install_URL_Row = new QWidget( content );
	QHBoxLayout *urlLay = new QHBoxLayout( Widget_Install_URL_Row );
	urlLay->setContentsMargins( 22, 0, 0, 0 );
	urlLay->setSpacing( 6 );
	Edit_Install_ISO_URL = new QLineEdit( Widget_Install_URL_Row );
	Edit_Install_ISO_URL->setPlaceholderText( tr( "https://…/install.iso" ) );
	ensure_min_height( Edit_Install_ISO_URL );
	TB_Download_ISO_URL = new QToolButton( Widget_Install_URL_Row );
	TB_Download_ISO_URL->setText( tr( "Download" ) );
	TB_Download_ISO_URL->setToolTip( tr( "Download into your VM folder and use as CD-ROM" ) );
	ensure_btn_size( TB_Download_ISO_URL, 84 );
	urlLay->addWidget( Edit_Install_ISO_URL, 1 );
	urlLay->addWidget( TB_Download_ISO_URL );
	lay->addWidget( Widget_Install_URL_Row );

	lay->addWidget( RB_Install_Network_Kernel );
	Widget_Install_Kernel_Row = new QWidget( content );
	QVBoxLayout *kernLay = new QVBoxLayout( Widget_Install_Kernel_Row );
	kernLay->setContentsMargins( 22, 0, 0, 0 );
	kernLay->setSpacing( 6 );
	QHBoxLayout *kurl = new QHBoxLayout();
	kurl->setSpacing( 6 );
	Edit_Kernel_URL = new QLineEdit( Widget_Install_Kernel_Row );
	Edit_Kernel_URL->setPlaceholderText( tr( "Kernel URL (vmlinuz / bzImage)" ) );
	ensure_min_height( Edit_Kernel_URL );
	TB_Download_Kernel = new QToolButton( Widget_Install_Kernel_Row );
	TB_Download_Kernel->setText( tr( "Get" ) );
	ensure_btn_size( TB_Download_Kernel, 48 );
	kurl->addWidget( Edit_Kernel_URL, 1 );
	kurl->addWidget( TB_Download_Kernel );
	kernLay->addLayout( kurl );

	QHBoxLayout *iurl = new QHBoxLayout();
	iurl->setSpacing( 6 );
	Edit_Initrd_URL = new QLineEdit( Widget_Install_Kernel_Row );
	Edit_Initrd_URL->setPlaceholderText( tr( "Initrd URL (optional)" ) );
	ensure_min_height( Edit_Initrd_URL );
	TB_Download_Initrd = new QToolButton( Widget_Install_Kernel_Row );
	TB_Download_Initrd->setText( tr( "Get" ) );
	ensure_btn_size( TB_Download_Initrd, 48 );
	iurl->addWidget( Edit_Initrd_URL, 1 );
	iurl->addWidget( TB_Download_Initrd );
	kernLay->addLayout( iurl );

	Edit_Kernel_Append = new QLineEdit( Widget_Install_Kernel_Row );
	Edit_Kernel_Append->setPlaceholderText( tr( "Kernel cmdline (-append), e.g. inst.repo=http://…" ) );
	ensure_min_height( Edit_Kernel_Append );
	kernLay->addWidget( Edit_Kernel_Append );

	QHBoxLayout *kloc = new QHBoxLayout();
	kloc->setSpacing( 6 );
	Edit_Kernel_Local = new QLineEdit( Widget_Install_Kernel_Row );
	Edit_Kernel_Local->setPlaceholderText( tr( "Local kernel path (after download or browse)" ) );
	ensure_min_height( Edit_Kernel_Local );
	Edit_Initrd_Local = new QLineEdit( Widget_Install_Kernel_Row );
	Edit_Initrd_Local->setPlaceholderText( tr( "Local initrd path" ) );
	ensure_min_height( Edit_Initrd_Local );
	kloc->addWidget( Edit_Kernel_Local, 1 );
	kloc->addWidget( Edit_Initrd_Local, 1 );
	kernLay->addLayout( kloc );
	lay->addWidget( Widget_Install_Kernel_Row );

	Label_Install_ISO_Guess = new QLabel( content );
	Label_Install_ISO_Guess->setWordWrap( true );
	Label_Install_ISO_Guess->setStyleSheet( QStringLiteral( "color: palette(window-text); font-weight: 500; padding: 4px 0;" ) );
	lay->addWidget( Label_Install_ISO_Guess );

	QLabel *hint = new QLabel( tr(
		"New images default to your VM folder. Change the path to store the disk elsewhere. "
		"Attach an ISO, download one from a URL, or use kernel+initrd network install "
		"(like virt-manager URL install)." ),
		content );
	hint->setWordWrap( true );
	hint->setStyleSheet( QStringLiteral( "color: palette(mid); padding-top: 4px;" ) );
	lay->addWidget( hint );
	lay->addStretch( 1 );

	connect( RB_Typical_New_Disk, &QRadioButton::toggled, this, &VM_Wizard_Window::Typical_New_Disk_Toggled );
	connect( RB_Typical_Existing_Disk, &QRadioButton::toggled, this, [this]( bool on ){ Typical_New_Disk_Toggled( ! on ); } );
	connect( TB_Typical_Disk_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Typical_Disk_Browse_Clicked );
	connect( TB_Typical_Physical, &QToolButton::clicked, this, &VM_Wizard_Window::Typical_Physical_Drive_Clicked );
	connect( tb_disk_pool, &QToolButton::clicked, this, &VM_Wizard_Window::Storage_Browser_For_Disk_Clicked );
	connect( TB_Install_ISO_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Install_ISO_Browse_Clicked );
	connect( TB_Install_ISO_Storage, &QToolButton::clicked, this, &VM_Wizard_Window::Storage_Browser_For_ISO_Clicked );
	connect( Edit_Install_ISO, &QLineEdit::editingFinished, this, &VM_Wizard_Window::Apply_Install_ISO_Guess );
	connect( RB_Install_Local, &QRadioButton::toggled, this, &VM_Wizard_Window::Install_Source_Mode_Changed );
	connect( RB_Install_URL_ISO, &QRadioButton::toggled, this, &VM_Wizard_Window::Install_Source_Mode_Changed );
	connect( RB_Install_Network_Kernel, &QRadioButton::toggled, this, &VM_Wizard_Window::Install_Source_Mode_Changed );
	connect( TB_Download_ISO_URL, &QToolButton::clicked, this, &VM_Wizard_Window::Download_Install_ISO_URL_Clicked );
	connect( TB_Download_Kernel, &QToolButton::clicked, this, &VM_Wizard_Window::Download_Network_Kernel_Clicked );
	connect( TB_Download_Initrd, &QToolButton::clicked, this, &VM_Wizard_Window::Download_Network_Initrd_Clicked );

	// Auto-highlight corresponding radio button when user clicks or focuses any text input box
	const QList<QLineEdit*> input_filters = {
		Edit_Typical_Disk_Path,
		Edit_Install_ISO,
		Edit_Install_ISO_URL,
		Edit_Kernel_URL,
		Edit_Initrd_URL,
		Edit_Kernel_Append,
		Edit_Kernel_Local,
		Edit_Initrd_Local
	};
	for( QLineEdit *ed : input_filters )
	{
		if( ed )
			ed->installEventFilter( this );
	}

	Typical_New_Disk_Toggled( RB_Typical_New_Disk->isChecked() );
	Install_Source_Mode_Changed();
}

QString VM_Wizard_Window::Default_Typical_HDA_Path() const
{
	const QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	QString dir = Settings.value( "VM_Directory", "~" ).toString();
	if( ! dir.isEmpty() && ! dir.endsWith( QLatin1Char( '/' ) ) && ! dir.endsWith( QLatin1Char( '\\' ) ) )
		dir += QDir::separator();

	QString fmt = Settings.value( "Default_HDD_Image_Format", "qcow2" ).toString().toLower();
	QString ext = QStringLiteral( "img" );
	if( fmt == QLatin1String( "qcow2" ) || fmt == QLatin1String( "qcow" ) )
		ext = QStringLiteral( "qcow2" );
	else if( fmt == QLatin1String( "vmdk" ) )
		ext = QStringLiteral( "vmdk" );
	else if( fmt == QLatin1String( "vhdx" ) || fmt == QLatin1String( "vpc" ) )
		ext = QStringLiteral( "vhdx" );
	else if( fmt == QLatin1String( "raw" ) )
		ext = QStringLiteral( "img" );

	return QDir::toNativeSeparators( dir + vm_base + QStringLiteral( "_HDA." ) + ext );
}

void VM_Wizard_Window::Refresh_Typical_HDD_Defaults()
{
	if( ! Edit_Typical_Disk_Path )
		return;
	if( RB_Typical_New_Disk && RB_Typical_New_Disk->isChecked() )
		Edit_Typical_Disk_Path->setText( Default_Typical_HDA_Path() );
}

void VM_Wizard_Window::Typical_New_Disk_Toggled( bool on )
{
	if( Widget_Typical_Size_Row )
		Widget_Typical_Size_Row->setEnabled( on );
	if( ui.SB_HDD_Size )
		ui.SB_HDD_Size->setEnabled( on );
	if( ui.Label_HDD_Size )
		ui.Label_HDD_Size->setEnabled( on );
	if( Edit_Typical_Disk_Path )
	{
		Edit_Typical_Disk_Path->setPlaceholderText( on
			? tr( "Path where new virtual disk image will be created" )
			: tr( "Path to existing virtual disk image file (.qcow2, .vmdk, .raw, .vhdx, etc.)" ) );
	}
	if( TB_Typical_Physical )
		TB_Typical_Physical->setVisible( ! on );
	if( on )
		Refresh_Typical_HDD_Defaults();
}

void VM_Wizard_Window::Apply_Apple_Nand_HDD_Page_Mode()
{
	const bool apple = Is_Apple_Silicon_Or_iOS_Template();
	if( ui.Label_HDD_Size )
	{
		ui.Label_HDD_Size->setText( apple
			? tr( "NAND (root) size:" )
			: tr( "Disk Size in GB (Gigabytes):" ) );
	}
	if( CB_Wizard_Nand )
		CB_Wizard_Nand->setVisible( apple );
	if( SB_Wizard_Nand )
		SB_Wizard_Nand->setVisible( apple );
	if( ui.SB_HDD_Size )
	{
		ui.SB_HDD_Size->setVisible( ! apple );
		if( apple )
		{
			int want = AQ_Default_Apple_SoC_Nand_GiB();
			if( Guest_HDD_GB >= 16.0 )
				want = AQ_Clamp_Apple_SoC_Nand_GiB( qRound( Guest_HDD_GB ) );
			AQ_Apply_Apple_SoC_Nand_Controls( CB_Wizard_Nand, SB_Wizard_Nand, want );
		}
		else
		{
			ui.SB_HDD_Size->setDecimals( 1 );
			ui.SB_HDD_Size->setMinimum( 0.1 );
			ui.SB_HDD_Size->setMaximum( 500.0 );
			ui.SB_HDD_Size->setSingleStep( 1.0 );
			ui.SB_HDD_Size->setToolTip( QString() );
		}
	}
	if( RB_Typical_New_Disk )
		RB_Typical_New_Disk->setVisible( ! apple );
	if( RB_Typical_Existing_Disk )
		RB_Typical_Existing_Disk->setVisible( ! apple );
	if( Edit_Typical_Disk_Path )
		Edit_Typical_Disk_Path->setVisible( ! apple );
	if( TB_Typical_Disk_Browse )
		TB_Typical_Disk_Browse->setVisible( ! apple );
	if( Widget_Typical_Size_Row )
		Widget_Typical_Size_Row->setVisible( true );
	if( RB_Install_Local )
		RB_Install_Local->setVisible( ! apple );
	if( RB_Install_URL_ISO )
		RB_Install_URL_ISO->setVisible( ! apple );
	if( RB_Install_Network_Kernel )
		RB_Install_Network_Kernel->setVisible( ! apple );
	if( Widget_Install_Local_Row )
		Widget_Install_Local_Row->setVisible( ! apple );
	if( Widget_Install_URL_Row )
		Widget_Install_URL_Row->setVisible( ! apple );
	if( Widget_Install_Kernel_Row )
		Widget_Install_Kernel_Row->setVisible( ! apple );
}

void VM_Wizard_Window::Apply_X86_OVMF()
{
	New_VM->Use_UEFI( true );
	Emulator emul = Get_Default_Emulator();
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	QString qemu_bin;
	if( bins.contains( QStringLiteral( "qemu-system-x86_64" ) ) )
		qemu_bin = bins[ QStringLiteral( "qemu-system-x86_64" ) ];
	const QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "x86_64" ) );
	const QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	const QString vm_dir = New_VM_Directory( vm_base );
	if( ! code.isEmpty() )
		New_VM->Set_UEFI_CODE_File( code );
	New_VM->Set_UEFI_VARS_File( vm_dir + vm_base + QStringLiteral( "_VARS.fd" ) );
}

void VM_Wizard_Window::Update_Lab_Disk_Page()
{
	const bool lab = Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network;
	if( Widget_Lab_Disks )
		Widget_Lab_Disks->setVisible( lab );
	if( Label_Lab_Note )
	{
		if( Guest_TrueNAS_Lab )
			Label_Lab_Note->setText( tr(
				"Four empty 4Kn VirtIO-SCSI disks, each using the size above, with unique serials. "
				"8 GB RAM, UEFI, and a VirtIO NIC. No pool is created. Boot your own TrueNAS ISO." ) );
		else if( Guest_Folder_Backed )
			Label_Lab_Note->setText( tr(
				"Empty 4Kn disks are created in the folder below and attached to this VM. "
				"No pool is created." ) );
		else if( Guest_Storage_Network )
			Label_Lab_Note->setText( tr(
				"Finish creates four empty VMs on one loopback network (230.0.0.1, local to this computer). "
				"The name above is the TrueNAS primary, with four 4Kn VirtIO-SCSI disks at the size below. "
				"The secondary gets two 4Kn disks. The Linux client gets one 32 GB VirtIO disk. "
				"The Windows client gets one 64 GB AHCI disk and an e1000 NIC. "
				"No operating system and no pool is created. Attach your own ISOs after the VMs exist." ) );
		else
			Label_Lab_Note->clear();
	}
	const bool folder = Guest_Folder_Backed && ! Guest_TrueNAS_Lab;
	if( SB_Lab_Disk_Count && SB_Lab_Disk_Count->parentWidget() )
		SB_Lab_Disk_Count->parentWidget()->setVisible( folder );
	if( CB_Lab_Disk_Format && CB_Lab_Disk_Format->parentWidget() )
		CB_Lab_Disk_Format->parentWidget()->setVisible( folder );
	if( CB_Lab_Disk_Bus && CB_Lab_Disk_Bus->parentWidget() )
		CB_Lab_Disk_Bus->parentWidget()->setVisible( folder );
	if( Widget_Lab_Folder_Row )
		Widget_Lab_Folder_Row->setVisible( folder );
	if( RB_Typical_New_Disk )
		RB_Typical_New_Disk->setVisible( ! lab );
	if( RB_Typical_Existing_Disk )
		RB_Typical_Existing_Disk->setVisible( ! lab );
	if( Edit_Typical_Disk_Path && Edit_Typical_Disk_Path->parentWidget() )
		Edit_Typical_Disk_Path->parentWidget()->setVisible( ! lab );
	if( CB_Typical_Sector_Size && CB_Typical_Sector_Size->parentWidget() )
		CB_Typical_Sector_Size->parentWidget()->setVisible( ! lab );
	if( lab )
	{
		Guest_Sector_Size = QStringLiteral( "4096" );
		if( CB_Typical_Sector_Size )
			CB_Typical_Sector_Size->setCurrentIndex( 2 );
		ui.Label_Typical_HDD->setText( Guest_Storage_Network
			? tr( "The size below is the size of each TrueNAS data disk." )
			: ( Guest_TrueNAS_Lab
				? tr( "Each disk uses the size below. AQEMU creates four empty 4Kn images." )
				: tr( "Each disk uses the size below. AQEMU creates the empty 4Kn images in the folder you choose." ) ) );
	}
}

bool VM_Wizard_Window::Create_Lab_Disks( bool simulate )
{
	const bool folder = Guest_Folder_Backed && ! Guest_TrueNAS_Lab;
	const int count = Guest_TrueNAS_Lab ? 4 : ( SB_Lab_Disk_Count ? SB_Lab_Disk_Count->value() : 4 );
	const bool qcow2 = ! folder || ! CB_Lab_Disk_Format || CB_Lab_Disk_Format->currentData().toString() != QLatin1String( "raw" );
	const bool nvme = folder && CB_Lab_Disk_Bus && CB_Lab_Disk_Bus->currentData().toString() == QLatin1String( "nvme" );
	Guest_Disk_Bus = nvme ? QStringLiteral( "nvme" ) : QStringLiteral( "virtio-scsi" );
	Guest_Sector_Size = QStringLiteral( "4096" );
	const QString name_key = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	const QList<Lab_Disk_Spec> plan = Plan_Lab_Disks( name_key, count, qcow2, nvme );

	QString dir = Settings.value( "VM_Directory", QDir::homePath() + "/.aqemu/" ).toString();
	if( folder && Edit_Lab_Folder && ! Edit_Lab_Folder->text().trimmed().isEmpty() )
		dir = Edit_Lab_Folder->text().trimmed();
	if( ! simulate )
		QDir().mkpath( dir );

	VM::Device_Size size;
	size.Size = ui.SB_HDD_Size->value() > 0 ? ui.SB_HDD_Size->value() : 16;
	size.Suffix = VM::Size_Suf_Gb;

	QStringList created;
	QList<VM_Native_Storage_Device> extra;
	for( int i = 0; i < plan.size(); ++i )
	{
		const QString file = QDir( dir ).filePath( name_key + QLatin1Char( '-' ) + plan[i].filename );
		if( ! simulate )
		{
			const bool made = Create_New_HDD_Image( false, QString(), file,
				qcow2 ? QStringLiteral( "qcow2" ) : QStringLiteral( "raw" ),
				size, false, qcow2 ? 4096 : 0 );
			if( ! made )
			{
				for( int c = 0; c < created.size(); ++c )
					QFile::remove( created[c] );
				return false;
			}
			created << file;
		}

		VM_Native_Storage_Device native;
		native.Use_File_Path( true );
		native.Set_File_Path( file );
		native.Use_Interface( true );
		native.Set_Interface( plan[i].nvme ? VM::DI_NVMe : VM::DI_Virtio_SCSI );
		native.Use_Media( true );
		native.Set_Media( VM::DM_Disk );
		native.Use_Block_Size( true );
		native.Set_Logical_Block_Size( plan[i].logical_sector );
		native.Set_Physical_Block_Size( plan[i].logical_sector );
		native.Set_Disk_Serial( plan[i].serial );
		if( i == 0 )
		{
			VM_HDD hda( true, file );
			hda.Set_Native_Device( native );
			New_VM->Set_HDA( hda );
		}
		else
		{
			extra << native;
		}
	}
	if( ! extra.isEmpty() )
		New_VM->Set_Storage_Devices_List( extra );
	return true;
}

bool VM_Wizard_Window::Finish_Storage_Network( bool simulate )
{
	const QString base_name = ui.Edit_VM_Name->text().trimmed();
	const QString name_key = Get_FS_Compatible_VM_Name( base_name );
	const Storage_Network_Plan plan = Plan_Storage_Network( name_key );
	const QString dir = Settings.value( "VM_Directory", QDir::homePath() + "/.aqemu/" ).toString();
	if( ! simulate )
		QDir().mkpath( dir );

	QStringList created;
	const int nas_gb = ui.SB_HDD_Size->value() > 0 ? static_cast<int>( ui.SB_HDD_Size->value() ) : 16;

	auto cleanup = [this, &created]() {
		for( int i = 0; i < created.size(); ++i )
			QFile::remove( created[i] );
		for( int i = 0; i < Extra_Created_VMs.size(); ++i )
			delete Extra_Created_VMs[i];
		Extra_Created_VMs.clear();
	};

	Emulator emul = Get_Default_Emulator();
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	QString qemu_bin;
	if( bins.contains( QStringLiteral( "qemu-system-x86_64" ) ) )
		qemu_bin = bins[ QStringLiteral( "qemu-system-x86_64" ) ];
	const QString ovmf_code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "x86_64" ) );

	for( int i = 0; i < plan.nodes.size(); ++i )
	{
		const Storage_Node_Spec &node = plan.nodes[i];
		const bool primary = ( i == 0 );
		if( ! primary && simulate )
			continue;

		Virtual_Machine *vm = primary ? New_VM : new Virtual_Machine();
		if( ! primary )
			Extra_Created_VMs << vm;

		const QString node_name = base_name + node.title_suffix;
		const QString node_key = Get_FS_Compatible_VM_Name( node_name );
		if( ! primary )
		{
			vm->Set_Machine_Name( node_name );
			const QString icon = Find_OS_Icon( node.role == QLatin1String( "windows" )
				? QStringLiteral( "Windows" )
				: ( node.role == QLatin1String( "linux" ) ? QStringLiteral( "Linux" ) : QStringLiteral( "TrueNAS" ) ) );
			vm->Set_Icon_Path( icon.isEmpty() ? QStringLiteral( ":/other.png" ) : icon );
		}
		vm->Set_Computer_Type( QStringLiteral( "qemu-system-x86_64" ) );
		vm->Set_Machine_Type( QStringLiteral( "q35" ) );
		vm->Update_Current_Emulator_Devices();
		vm->Set_CPU_Type( QStringLiteral( "max" ) );
		vm->Set_SMP_CPU_Count( 2 );
		vm->Set_Memory_Size( node.four_kn
			? ( ui.Memory_Size->value() > 0 ? ui.Memory_Size->value() : node.ram_mb )
			: node.ram_mb );
		if( node.uefi )
		{
			vm->Use_UEFI( true );
			if( ! ovmf_code.isEmpty() )
				vm->Set_UEFI_CODE_File( ovmf_code );
			vm->Set_UEFI_VARS_File( dir + node_key + QStringLiteral( "_VARS.fd" ) );
		}

		const int gb = node.four_kn ? nas_gb : node.disk_gb;
		const QList<Lab_Disk_Spec> disks = Plan_Lab_Disks( node_key, node.disk_count, true, false );
		VM::Device_Size size;
		size.Size = gb;
		size.Suffix = VM::Size_Suf_Gb;
		QList<VM_Native_Storage_Device> extra_disks;
		for( int d = 0; d < disks.size(); ++d )
		{
			const QString file = QDir( dir ).filePath( node_key + QLatin1Char( '-' ) + disks[d].filename );
			if( ! simulate )
			{
				const bool made = Create_New_HDD_Image( false, QString(), file,
					QStringLiteral( "qcow2" ), size, false, node.four_kn ? 4096 : 0 );
				if( ! made )
				{
					cleanup();
					return false;
				}
				created << file;
			}
			VM_Native_Storage_Device native;
			native.Use_File_Path( true );
			native.Set_File_Path( file );
			native.Use_Interface( true );
			native.Set_Interface( node.virtio_scsi ? VM::DI_Virtio_SCSI : VM::DI_AHCI );
			native.Use_Media( true );
			native.Set_Media( VM::DM_Disk );
			if( node.four_kn )
			{
				native.Use_Block_Size( true );
				native.Set_Logical_Block_Size( 4096 );
				native.Set_Physical_Block_Size( 4096 );
			}
			else
			{
				native.Use_Block_Size( false );
				native.Set_Logical_Block_Size( 512 );
				native.Set_Physical_Block_Size( 512 );
			}
			native.Set_Disk_Serial( disks[d].serial );
			if( d == 0 )
			{
				VM_HDD hda( true, file );
				hda.Set_Native_Device( native );
				vm->Set_HDA( hda );
			}
			else
			{
				extra_disks << native;
			}
		}
		if( ! extra_disks.isEmpty() )
			vm->Set_Storage_Devices_List( extra_disks );

		while( vm->Get_Network_Cards_Count() > 0 )
			vm->Delete_Network_Card( 0 );
		vm->Set_Use_Network( true );
		vm->Use_Native_Network( true );
		vm->Use_Modern_Netdev( true );
		VM_Net_Card_Native card;
		card.Set_Network_Type( VM::Net_Mode_Native_MulticastSocket );
		card.Set_Card_Model( node.nic_model );
		card.Use_MCast( true );
		card.Set_MCast( plan.mcast );
		card.Use_MAC_Address( true );
		card.Set_MAC_Address( node.mac );
		QList<VM_Net_Card_Native> cards;
		cards << card;
		vm->Set_Network_Cards_Nativ( cards );

		if( ! primary && ! simulate )
		{
			if( node.uefi && ! qemu_bin.isEmpty() )
				Prepare_UEFI_VARS_File( vm->Get_UEFI_VARS_File(), qemu_bin, QStringLiteral( "x86_64" ) );
			QString xml = QDir( dir ).filePath( node_key + QStringLiteral( ".aqemu" ) );
			int suffix = 2;
			while( QFileInfo::exists( xml ) )
			{
				xml = QDir( dir ).filePath( QStringLiteral( "%1-%2.aqemu" ).arg( node_key ).arg( suffix ) );
				++suffix;
			}
			if( ! vm->Create_VM_File( xml, false ) )
			{
				cleanup();
				return false;
			}
			created << xml;
		}
	}
	return true;
}

void VM_Wizard_Window::Show_Typical_HDD_Page()
{
	Apply_Apple_Nand_HDD_Page_Mode();
	if( CB_Typical_Sector_Size )
	{
		if( Guest_Sector_Size == "4096" )
			CB_Typical_Sector_Size->setCurrentIndex( 2 );
		else if( Guest_Sector_Size == "512e" )
			CB_Typical_Sector_Size->setCurrentIndex( 1 );
		else
			CB_Typical_Sector_Size->setCurrentIndex( 0 );
	}
	ui.Wizard_Pages->setCurrentWidget( ui.Typical_HDD_Page );
	ui.Label_Page->setText( ( Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network )
		? tr( "TrueNAS lab disks" )
		: ( Is_Apple_Silicon_Or_iOS_Template()
			? tr( "NAND (root) size" )
			: tr( "Virtual Hard Disk" ) ) );
	Update_Lab_Disk_Page();
}

void VM_Wizard_Window::Typical_Physical_Drive_Clicked()
{
	if( ! Edit_Typical_Disk_Path )
		return;
	const QStringList paths = AQ_Pick_Physical_Drives( this, false );
	if( paths.isEmpty() )
		return;
	if( RB_Typical_Existing_Disk )
		RB_Typical_Existing_Disk->setChecked( true );
	Edit_Typical_Disk_Path->setText( paths.first() );
}

void VM_Wizard_Window::Typical_Disk_Browse_Clicked()
{
	if( ! Edit_Typical_Disk_Path )
		return;
	const bool create_new = RB_Typical_New_Disk && RB_Typical_New_Disk->isChecked();
	const QString start = Get_Last_Dir_Path( Edit_Typical_Disk_Path->text().isEmpty()
		? Default_Typical_HDA_Path()
		: Edit_Typical_Disk_Path->text() );
	const QString filter = Disk_Image_File_Filter( false, false );

	QString file;
	if( create_new )
	{
		file = QFileDialog::getSaveFileName( this, tr( "Save new disk image as" ),
			start.isEmpty() ? Default_Typical_HDA_Path() : Edit_Typical_Disk_Path->text(),
			filter );
	}
	else
	{
		file = QFileDialog::getOpenFileName( this, tr( "Select existing disk image" ),
			start, filter );
	}
	if( ! file.isEmpty() )
		Edit_Typical_Disk_Path->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Install_ISO_Browse_Clicked()
{
	if( ! Edit_Install_ISO )
		return;
	const QString file = QFileDialog::getOpenFileName( this, tr( "Select install ISO" ),
		Get_Last_Dir_Path( Edit_Install_ISO->text() ),
		tr( "ISO Images (*.iso);;All Files (*)" ) );
	if( ! file.isEmpty() )
	{
		Edit_Install_ISO->setText( QDir::toNativeSeparators( file ) );
		Apply_Install_ISO_Guess();
	}
}

void VM_Wizard_Window::Storage_Browser_For_ISO_Clicked()
{
	Storage_Browser_Window dlg( this );
	dlg.Set_Filter_Mode( QStringLiteral( "iso" ) );
	if( dlg.exec() == QDialog::Accepted && ! dlg.Selected_Path().isEmpty() && Edit_Install_ISO )
	{
		Edit_Install_ISO->setText( QDir::toNativeSeparators( dlg.Selected_Path() ) );
		Apply_Install_ISO_Guess();
	}
}

void VM_Wizard_Window::Storage_Browser_For_Disk_Clicked()
{
	Storage_Browser_Window dlg( this );
	dlg.Set_Filter_Mode( QStringLiteral( "disk" ) );
	if( dlg.exec() == QDialog::Accepted && ! dlg.Selected_Path().isEmpty() && Edit_Typical_Disk_Path )
	{
		if( RB_Typical_Existing_Disk )
			RB_Typical_Existing_Disk->setChecked( true );
		Edit_Typical_Disk_Path->setText( QDir::toNativeSeparators( dlg.Selected_Path() ) );
	}
}

void VM_Wizard_Window::Apply_Install_ISO_Guess()
{
	if( ! Edit_Install_ISO )
		return;
	Guest_Install_ISO = Edit_Install_ISO->text().trimmed();
	if( Guest_Install_ISO.isEmpty() )
	{
		if( Label_Install_ISO_Guess )
			Label_Install_ISO_Guess->clear();
		return;
	}
	const ISO_Guess_Result g = AQ_Guess_OS_From_Media( Guest_Install_ISO );
	if( Label_Install_ISO_Guess )
	{
		if( g.os_name.isEmpty() )
			Label_Install_ISO_Guess->setText( g.tip );
		else
		{
			QString msg = tr( "Guessed OS: %1 (%2) — %3" )
				.arg( g.os_name, g.confidence, g.tip );
			if( ! g.volume_id.isEmpty() && ! g.tip.contains( g.volume_id, Qt::CaseInsensitive ) )
				msg += tr( " Volume ID: %1." ).arg( g.volume_id );
			Label_Install_ISO_Guess->setText( msg );
		}
	}
	if( ! g.os_name.isEmpty() &&
	    ( Selected_OS_Name.isEmpty() || Selected_OS_Name == g.os_name ) )
	{
		Selected_OS_Name = g.os_name;
		const Creation_Method prev = Current_Method;
		Current_Method = Method_Guest_OS;
		Apply_OS_Defaults( g.os_name );
		Current_Method = prev;
		if( ui.Edit_VM_Name->text().isEmpty() || ui.Edit_VM_Name->text().startsWith( "Virtual Machine" ) )
			ui.Edit_VM_Name->setText( g.os_name );
	}
}

void VM_Wizard_Window::Install_Source_Mode_Changed()
{
	const bool local = RB_Install_Local && RB_Install_Local->isChecked();
	const bool url = RB_Install_URL_ISO && RB_Install_URL_ISO->isChecked();
	const bool kern = RB_Install_Network_Kernel && RB_Install_Network_Kernel->isChecked();
	if( Widget_Install_Local_Row )
	{
		Widget_Install_Local_Row->setVisible( local );
		Widget_Install_Local_Row->setEnabled( local );
	}
	if( Widget_Install_URL_Row )
	{
		Widget_Install_URL_Row->setVisible( url );
		Widget_Install_URL_Row->setEnabled( url );
	}
	if( Widget_Install_Kernel_Row )
	{
		Widget_Install_Kernel_Row->setVisible( kern );
		Widget_Install_Kernel_Row->setEnabled( kern );
	}
	if( ! local && Label_Install_ISO_Guess && ! kern )
		Label_Install_ISO_Guess->clear();
}

static QString Wizard_Download_Dest( const QString &vm_name, const QString &url, const QString &fallback_name )
{
	QSettings s;
	QString dir = s.value( "VM_Directory", "~" ).toString();
	if( ! dir.isEmpty() && ! dir.endsWith( QLatin1Char( '/' ) ) && ! dir.endsWith( QLatin1Char( '\\' ) ) )
		dir += QDir::separator();
	QString leaf = QUrl( url.trimmed() ).fileName();
	if( leaf.isEmpty() )
		leaf = fallback_name;
	leaf.replace( QRegExp( QStringLiteral( "[\\\\/:*?\"<>|]" ) ), QStringLiteral( "_" ) );
	const QString prefix = Get_FS_Compatible_VM_Name( vm_name );
	return QDir::toNativeSeparators( dir + prefix + QLatin1Char( '_' ) + leaf );
}

void VM_Wizard_Window::Download_Install_ISO_URL_Clicked()
{
	if( ! Edit_Install_ISO_URL )
		return;
	const QString url = Edit_Install_ISO_URL->text().trimmed();
	if( url.isEmpty() )
	{
		QMessageBox::information( this, tr( "Download ISO" ),
			tr( "Enter an HTTP(S) or FTP URL to an installer ISO." ) );
		return;
	}
	const QString dest = Wizard_Download_Dest( ui.Edit_VM_Name->text(), url, QStringLiteral( "install.iso" ) );
	const QString got = AQ_Download_URL_To_File( this, url, dest, tr( "Downloading install ISO…" ) );
	if( got.isEmpty() )
		return;
	if( Edit_Install_ISO )
		Edit_Install_ISO->setText( got );
	Guest_Install_ISO = got;
	if( RB_Install_Local )
		RB_Install_Local->setChecked( true );
	Apply_Install_ISO_Guess();
}

void VM_Wizard_Window::Download_Network_Kernel_Clicked()
{
	if( ! Edit_Kernel_URL )
		return;
	const QString url = Edit_Kernel_URL->text().trimmed();
	if( url.isEmpty() )
	{
		QMessageBox::information( this, tr( "Download kernel" ),
			tr( "Enter a URL to a kernel (vmlinuz / bzImage)." ) );
		return;
	}
	const QString dest = Wizard_Download_Dest( ui.Edit_VM_Name->text(), url, QStringLiteral( "vmlinuz" ) );
	const QString got = AQ_Download_URL_To_File( this, url, dest, tr( "Downloading kernel…" ) );
	if( got.isEmpty() )
		return;
	if( Edit_Kernel_Local )
		Edit_Kernel_Local->setText( got );
	Guest_Kernel_Path = got;
}

void VM_Wizard_Window::Download_Network_Initrd_Clicked()
{
	if( ! Edit_Initrd_URL )
		return;
	const QString url = Edit_Initrd_URL->text().trimmed();
	if( url.isEmpty() )
	{
		QMessageBox::information( this, tr( "Download initrd" ),
			tr( "Enter a URL to an initrd/initramfs (optional)." ) );
		return;
	}
	const QString dest = Wizard_Download_Dest( ui.Edit_VM_Name->text(), url, QStringLiteral( "initrd.img" ) );
	const QString got = AQ_Download_URL_To_File( this, url, dest, tr( "Downloading initrd…" ) );
	if( got.isEmpty() )
		return;
	if( Edit_Initrd_Local )
		Edit_Initrd_Local->setText( got );
	Guest_Initrd_Path = got;
}

bool VM_Wizard_Window::Validate_Typical_HDD_Page()
{
	if( Is_Apple_Silicon_Or_iOS_Template() )
	{
		if( AQ_Read_Apple_SoC_Nand_Controls( CB_Wizard_Nand, SB_Wizard_Nand )
		    < AQ_Min_Apple_SoC_Nand_GiB() )
		{
			AQGraphic_Warning( tr( "NAND (root)" ),
				tr( "Pick at least 16 GiB. ChefKiss recommends 32 GiB. Custom allows up to 2048 GiB." ) );
			return false;
		}
		return true;
	}
	if( Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network )
	{
		if( Guest_Folder_Backed && ! Guest_TrueNAS_Lab )
		{
			const QString folder = Edit_Lab_Folder ? Edit_Lab_Folder->text().trimmed() : QString();
			if( folder.isEmpty() || ! QFileInfo( folder ).isDir() )
			{
				AQGraphic_Warning( tr( "Lab disks" ),
					tr( "Choose an existing folder. AQEMU creates the empty disk files there." ) );
				return false;
			}
		}
	}
	else if( ! Edit_Typical_Disk_Path )
		return true;
	else
	{
	const QString path = QDir::toNativeSeparators( Edit_Typical_Disk_Path->text().trimmed() );
	Edit_Typical_Disk_Path->setText( path );

	if( RB_Typical_Existing_Disk && RB_Typical_Existing_Disk->isChecked() )
	{
		if( path.isEmpty() )
		{
			AQGraphic_Warning( tr( "Hard Disk" ),
				tr( "Please select an existing disk image, or choose \"Create a new disk image\"." ) );
			return false;
		}
		if( AQ_Is_Physical_Disk_Path( path ) )
		{
			if( ! AQ_Require_Physical_Disk_Privilege( this, QStringList() << path ) )
				return false;
		}
		else if( ! QFileInfo( path ).exists() )
		{
			AQGraphic_Warning( tr( "Hard Disk" ),
				tr( "The selected disk image does not exist:\n%1" ).arg( path ) );
			return false;
		}
	}
	else
	{
		if( path.isEmpty() )
		{
			AQGraphic_Warning( tr( "Hard Disk" ),
				tr( "Please choose a location for the new disk image." ) );
			return false;
		}
		const QFileInfo fi( path );
		if( fi.exists() )
		{
			AQGraphic_Warning( tr( "Hard Disk" ),
				tr( "A file already exists at that path. Choose a different location, "
				    "or select \"Use an existing disk image\"." ) );
			return false;
		}
		QDir parent = fi.dir();
		if( ! parent.exists() )
		{
			AQGraphic_Warning( tr( "Hard Disk" ),
				tr( "The folder for the new disk image does not exist:\n%1" ).arg( parent.path() ) );
			return false;
		}
	}
	}

	if( RB_Install_URL_ISO && RB_Install_URL_ISO->isChecked() )
	{
		const QString local = Edit_Install_ISO ? Edit_Install_ISO->text().trimmed() : QString();
		if( local.isEmpty() || ! QFile::exists( local ) )
		{
			AQGraphic_Warning( tr( "Install media" ),
				tr( "Download the ISO from the URL first (Download button), or switch to a local file." ) );
			return false;
		}
	}
	if( RB_Install_Network_Kernel && RB_Install_Network_Kernel->isChecked() )
	{
		const QString kern = Edit_Kernel_Local ? Edit_Kernel_Local->text().trimmed() : QString();
		if( kern.isEmpty() || ! QFile::exists( kern ) )
		{
			AQGraphic_Warning( tr( "Network install" ),
				tr( "Download a kernel (Get), or enter an existing local kernel path." ) );
			return false;
		}
	}
	return true;
}

void VM_Wizard_Window::Build_Windows11_ARM_Page()
{
	Win11_ARM_Page = new QWidget();
	QVBoxLayout *pageLay = new QVBoxLayout( Win11_ARM_Page );
	pageLay->setContentsMargins( 0, 0, 0, 0 );

	QScrollArea *scroll = new QScrollArea( Win11_ARM_Page );
	scroll->setWidgetResizable( true );
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	pageLay->addWidget( scroll );

	QWidget *content = new QWidget();
	scroll->setWidget( content );
	QVBoxLayout *mainLay = new QVBoxLayout( content );
	mainLay->setContentsMargins( 12, 10, 12, 10 );
	mainLay->setSpacing( 8 );

	auto lock_h = []( QWidget *w, int min_h = 28 ) {
		if( w )
		{
			w->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
			w->setMinimumHeight( qMax( min_h, w->fontMetrics().height() + 8 ) );
		}
	};
	auto lock_btn = []( QToolButton *btn, int min_w = 38, int min_h = 28 ) {
		if( btn )
		{
			btn->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Fixed );
			btn->setMinimumHeight( qMax( min_h, btn->fontMetrics().height() + 8 ) );
			btn->setMinimumWidth( qMax( min_w, btn->fontMetrics().horizontalAdvance( btn->text() ) + 18 ) );
		}
	};
	
	QLabel *intro = new QLabel( tr(
		"<b>Windows 11 ARM setup</b><br>"
		"Uses VirtIO for disk, network, GPU, keyboard, RNG, balloon, and sound by default. "
		"Provide a slipstreamed Windows 11 ARM ISO (VirtIO drivers already included)." ) );
	intro->setWordWrap( true );
	mainLay->addWidget( intro );
	
	QGroupBox *diskBox = new QGroupBox( tr("Virtual disk") );
	QVBoxLayout *diskLay = new QVBoxLayout( diskBox );
	RB_Win11_New_Disk = new QRadioButton( tr("Create a new disk image") );
	RB_Win11_Existing_Disk = new QRadioButton( tr("Use an existing disk image") );
	RB_Win11_New_Disk->setChecked( true );
	diskLay->addWidget( RB_Win11_New_Disk );
	diskLay->addWidget( RB_Win11_Existing_Disk );
	
	QHBoxLayout *existLay = new QHBoxLayout();
	existLay->setSpacing( 6 );
	Edit_Win11_Existing_Disk = new QLineEdit();
	lock_h( Edit_Win11_Existing_Disk );
	Edit_Win11_Existing_Disk->setEnabled( false );
	TB_Win11_Existing_Disk_Browse = new QToolButton();
	TB_Win11_Existing_Disk_Browse->setText( "..." );
	lock_btn( TB_Win11_Existing_Disk_Browse, 36 );
	TB_Win11_Existing_Disk_Browse->setEnabled( false );
	existLay->addWidget( Edit_Win11_Existing_Disk );
	existLay->addWidget( TB_Win11_Existing_Disk_Browse );
	diskLay->addLayout( existLay );
	mainLay->addWidget( diskBox );
	
	CH_Win11_Already_Installed = new QCheckBox( tr("Windows is already installed on this disk") );
	mainLay->addWidget( CH_Win11_Already_Installed );
	
	QGroupBox *isoBox = new QGroupBox( tr("Install media") );
	QVBoxLayout *isoLay = new QVBoxLayout( isoBox );
	QHBoxLayout *isoPathLay = new QHBoxLayout();
	isoPathLay->setSpacing( 6 );
	Edit_Win11_ISO = new QLineEdit();
	lock_h( Edit_Win11_ISO );
	TB_Win11_ISO_Browse = new QToolButton();
	TB_Win11_ISO_Browse->setText( "..." );
	lock_btn( TB_Win11_ISO_Browse, 36 );
	isoPathLay->addWidget( new QLabel( tr("Windows 11 ARM ISO:") ) );
	isoPathLay->addWidget( Edit_Win11_ISO );
	isoPathLay->addWidget( TB_Win11_ISO_Browse );
	isoLay->addLayout( isoPathLay );
	
	CH_Win11_VirtIO_ISO = new QCheckBox( tr("Also attach virtio-win.iso (only if drivers were not slipstreamed)") );
	isoLay->addWidget( CH_Win11_VirtIO_ISO );
	QLabel *virtio_link = new QLabel( isoBox );
	virtio_link->setTextFormat( Qt::RichText );
	virtio_link->setOpenExternalLinks( true );
	virtio_link->setText( tr( "<a href=\"https://github.com/virtio-win/virtio-win-pkg-scripts\">Windows VirtIO drivers</a>" ) );
	isoLay->addWidget( virtio_link );
	QHBoxLayout *virtioLay = new QHBoxLayout();
	virtioLay->setSpacing( 6 );
	Edit_Win11_VirtIO_ISO = new QLineEdit();
	lock_h( Edit_Win11_VirtIO_ISO );
	Edit_Win11_VirtIO_ISO->setEnabled( false );
	TB_Win11_VirtIO_ISO_Browse = new QToolButton();
	TB_Win11_VirtIO_ISO_Browse->setText( "..." );
	lock_btn( TB_Win11_VirtIO_ISO_Browse, 36 );
	TB_Win11_VirtIO_ISO_Browse->setEnabled( false );
	virtioLay->addWidget( Edit_Win11_VirtIO_ISO );
	virtioLay->addWidget( TB_Win11_VirtIO_ISO_Browse );
	isoLay->addLayout( virtioLay );
	CH_Win11_TPM = new QCheckBox( tr( "TPM 2.0 (start swtpm with this VM)" ) );
	{
		const bool have_swtpm = ! QStandardPaths::findExecutable( QStringLiteral( "swtpm" ) ).isEmpty();
		CH_Win11_TPM->setChecked( have_swtpm );
		CH_Win11_TPM->setEnabled( have_swtpm );
		if( ! have_swtpm )
			CH_Win11_TPM->setToolTip( tr( "Install swtpm to enable TPM. The VM still boots without it." ) );
	}
	CH_Win11_Secure_Boot = new QCheckBox( tr( "Secure Boot firmware, when a secboot image is installed" ) );
	CH_Win11_Secure_Boot->setChecked( true );
	isoLay->addWidget( CH_Win11_TPM );
	isoLay->addWidget( CH_Win11_Secure_Boot );
	mainLay->addWidget( isoBox );
	
	Label_Win11_UEFI_Status = new QLabel();
	Label_Win11_UEFI_Status->setWordWrap( true );
	mainLay->addWidget( Label_Win11_UEFI_Status );
	
	Label_Win11_Finish_Help = new QLabel( tr(
		"<b>After Finish:</b> Start the VM, install Windows from the ISO, then set boot order to the hard disk "
		"(or uncheck the CD-ROM) and start again for daily use." ) );
	Label_Win11_Finish_Help->setWordWrap( true );
	mainLay->addWidget( Label_Win11_Finish_Help );
	mainLay->addStretch();
	
	ui.Wizard_Pages->addWidget( Win11_ARM_Page );
	
	connect( RB_Win11_New_Disk, &QRadioButton::toggled, this, &VM_Wizard_Window::Win11_New_Disk_Toggled );
	connect( CH_Win11_Already_Installed, &QCheckBox::toggled, this, &VM_Wizard_Window::Win11_Already_Installed_Toggled );
	connect( TB_Win11_ISO_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Win11_ISO_Browse_Clicked );
	connect( TB_Win11_Existing_Disk_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Win11_Existing_Disk_Browse_Clicked );
	connect( TB_Win11_VirtIO_ISO_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Win11_VirtIO_ISO_Browse_Clicked );
	connect( CH_Win11_VirtIO_ISO, &QCheckBox::toggled, this, &VM_Wizard_Window::Win11_VirtIO_ISO_Toggled );
}

void VM_Wizard_Window::Build_Intel_MacOS_Page()
{
	Intel_MacOS_Page = new QWidget();
	QVBoxLayout *pageLay = new QVBoxLayout( Intel_MacOS_Page );
	pageLay->setContentsMargins( 0, 0, 0, 0 );

	QScrollArea *scroll = new QScrollArea( Intel_MacOS_Page );
	scroll->setWidgetResizable( true );
	scroll->setFrameShape( QFrame::NoFrame );
	scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	pageLay->addWidget( scroll );

	QWidget *content = new QWidget();
	scroll->setWidget( content );
	QVBoxLayout *mainLay = new QVBoxLayout( content );
	mainLay->setContentsMargins( 8, 8, 8, 8 );
	mainLay->setSpacing( 8 );

	auto lock_height = []( QWidget *w ) {
		w->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Fixed );
		w->setMinimumHeight( w->sizeHint().height() );
	};

	QLabel *intro = new QLabel( tr(
		"<b>Intel macOS (experimental)</b> — AQEMU does not ship OpenCore, OVMF, OSK, or Apple OS images. "
		"Uses <code>qemu-system-x86_64</code> + <code>q35</code> + OVMF. "
		"OpenCore <b>.iso</b> files attach as CD/DVD.<br/>"
		"Default display is VMware SVGA (software). "
		"<b>AMD Metal</b> passthrough appears only when an AMD GPU is detected, and only works on "
		"bare-metal Linux with VFIO — not Windows/WSL. Install macOS first, then enable passthrough." ) );
	intro->setWordWrap( true );
	intro->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Minimum );
	mainLay->addWidget( intro );

	CH_Intel_Mac_Supply_Files = new QCheckBox( tr(
		"I will supply all Apple / OpenCore / OVMF files myself" ) );
	CH_Intel_Mac_Supply_Files->setChecked( true );
	lock_height( CH_Intel_Mac_Supply_Files );
	mainLay->addWidget( CH_Intel_Mac_Supply_Files );

	QGroupBox *ocBox = new QGroupBox( tr("OpenCore (ISO or disk image)") );
	QVBoxLayout *ocOuter = new QVBoxLayout( ocBox );
	ocOuter->setSpacing( 6 );
	QLabel *ocHint = new QLabel( tr(
		"e.g. LongQT-OpenCore-v0.x.iso (CD/DVD) or OpenCore .qcow2/.img" ) );
	ocHint->setWordWrap( true );
	ocOuter->addWidget( ocHint );
	QHBoxLayout *ocLay = new QHBoxLayout();
	Edit_Intel_Mac_OpenCore = new QLineEdit();
	lock_height( Edit_Intel_Mac_OpenCore );
	TB_Intel_Mac_OpenCore_Browse = new QToolButton();
	TB_Intel_Mac_OpenCore_Browse->setText( "..." );
	TB_Intel_Mac_OpenCore_Browse->setFixedWidth( 32 );
	lock_height( TB_Intel_Mac_OpenCore_Browse );
	ocLay->addWidget( Edit_Intel_Mac_OpenCore );
	ocLay->addWidget( TB_Intel_Mac_OpenCore_Browse );
	ocOuter->addLayout( ocLay );
	ocBox->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Maximum );
	mainLay->addWidget( ocBox );

	QGroupBox *diskBox = new QGroupBox( tr("System disk") );
	QVBoxLayout *diskLay = new QVBoxLayout( diskBox );
	diskLay->setSpacing( 6 );
	RB_Intel_Mac_New_Disk = new QRadioButton( tr("Create a new disk image") );
	RB_Intel_Mac_Existing_Disk = new QRadioButton( tr("Use an existing disk image") );
	RB_Intel_Mac_New_Disk->setChecked( true );
	lock_height( RB_Intel_Mac_New_Disk );
	lock_height( RB_Intel_Mac_Existing_Disk );
	diskLay->addWidget( RB_Intel_Mac_New_Disk );
	diskLay->addWidget( RB_Intel_Mac_Existing_Disk );
	QHBoxLayout *existLay = new QHBoxLayout();
	Edit_Intel_Mac_Existing_Disk = new QLineEdit();
	Edit_Intel_Mac_Existing_Disk->setEnabled( false );
	lock_height( Edit_Intel_Mac_Existing_Disk );
	TB_Intel_Mac_Disk_Browse = new QToolButton();
	TB_Intel_Mac_Disk_Browse->setText( "..." );
	TB_Intel_Mac_Disk_Browse->setFixedWidth( 32 );
	TB_Intel_Mac_Disk_Browse->setEnabled( false );
	lock_height( TB_Intel_Mac_Disk_Browse );
	existLay->addWidget( Edit_Intel_Mac_Existing_Disk );
	existLay->addWidget( TB_Intel_Mac_Disk_Browse );
	diskLay->addLayout( existLay );
	diskBox->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Maximum );
	mainLay->addWidget( diskBox );

	QGroupBox *recBox = new QGroupBox( tr("Installer disk image (MIST APM/HFS .iso)") );
	QHBoxLayout *recLay = new QHBoxLayout( recBox );
	Edit_Intel_Mac_Recovery = new QLineEdit();
	lock_height( Edit_Intel_Mac_Recovery );
	TB_Intel_Mac_Recovery_Browse = new QToolButton();
	TB_Intel_Mac_Recovery_Browse->setText( "..." );
	TB_Intel_Mac_Recovery_Browse->setFixedWidth( 32 );
	lock_height( TB_Intel_Mac_Recovery_Browse );
	recLay->addWidget( Edit_Intel_Mac_Recovery );
	recLay->addWidget( TB_Intel_Mac_Recovery_Browse );
	recBox->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Maximum );
	mainLay->addWidget( recBox );

	QGroupBox *oskBox = new QGroupBox( tr("Apple SMC OSK (required to start)") );
	QVBoxLayout *oskLay = new QVBoxLayout( oskBox );
	Edit_Intel_Mac_OSK = new QLineEdit();
	Edit_Intel_Mac_OSK->setEchoMode( QLineEdit::Password );
	Edit_Intel_Mac_OSK->setPlaceholderText( tr( "Paste your own OSK — AQEMU never pre-fills this" ) );
	lock_height( Edit_Intel_Mac_OSK );
	oskLay->addWidget( Edit_Intel_Mac_OSK );
	oskBox->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Maximum );
	mainLay->addWidget( oskBox );

	Label_Intel_Mac_UEFI_Status = new QLabel();
	Label_Intel_Mac_UEFI_Status->setWordWrap( true );
	Label_Intel_Mac_UEFI_Status->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Minimum );
	mainLay->addWidget( Label_Intel_Mac_UEFI_Status );

	CH_Intel_Mac_Prefer_WSL = new QCheckBox( tr(
		"Prefer WSL/KVM when /dev/kvm is available (Windows)" ) );
#ifdef Q_OS_WIN32
	CH_Intel_Mac_Prefer_WSL->setChecked(
		Settings.value( QStringLiteral( "WSL_Launch/Enabled" ), false ).toBool() );
	CH_Intel_Mac_Prefer_WSL->setEnabled( true );
	CH_Intel_Mac_Prefer_WSL->setToolTip( tr(
		"Uses Linux QEMU inside WSL with KVM. Probing /dev/kvm is deferred so the New VM wizard opens instantly." ) );
#else
	CH_Intel_Mac_Prefer_WSL->setChecked( false );
	CH_Intel_Mac_Prefer_WSL->setEnabled( false );
	CH_Intel_Mac_Prefer_WSL->setVisible( false );
#endif
	lock_height( CH_Intel_Mac_Prefer_WSL );
	mainLay->addWidget( CH_Intel_Mac_Prefer_WSL );

	QLabel *finishHelp = new QLabel( tr(
		"<b>After Finish:</b> Start should reach the OpenCore picker if your OpenCore image is valid. "
		"Install success depends on your OpenCore config — not AQEMU." ) );
	finishHelp->setWordWrap( true );
	finishHelp->setSizePolicy( QSizePolicy::Preferred, QSizePolicy::Minimum );
	mainLay->addWidget( finishHelp );
	mainLay->addStretch( 1 );

	ui.Wizard_Pages->addWidget( Intel_MacOS_Page );

	connect( RB_Intel_Mac_New_Disk, &QRadioButton::toggled, this, &VM_Wizard_Window::Intel_Mac_New_Disk_Toggled );
	connect( TB_Intel_Mac_OpenCore_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Intel_Mac_OpenCore_Browse_Clicked );
	connect( TB_Intel_Mac_Disk_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Intel_Mac_Disk_Browse_Clicked );
	connect( TB_Intel_Mac_Recovery_Browse, &QToolButton::clicked, this, &VM_Wizard_Window::Intel_Mac_Recovery_Browse_Clicked );
}

void VM_Wizard_Window::Show_Intel_MacOS_Page()
{
	ui.Wizard_Pages->setCurrentWidget( Intel_MacOS_Page );
	ui.Label_Page->setText( tr( "Intel macOS Setup" ) );
	Probe_WSL_For_Intel_Mac_Page();
}

void VM_Wizard_Window::Build_Inferno_Companion_Page()
{
	Inferno_Companion_Page = new QWidget();
	QVBoxLayout *lay = new QVBoxLayout( Inferno_Companion_Page );
	lay->setContentsMargins( 8, 8, 8, 8 );
	lay->setSpacing( 10 );

	Label_Inferno_Companion_Help = new QLabel( Inferno_Companion_Page );
	Label_Inferno_Companion_Help->setWordWrap( true );
	Label_Inferno_Companion_Help->setTextFormat( Qt::RichText );
	Label_Inferno_Companion_Help->setText( tr(
		"<p><b>IPSW Restore Companion — Ubuntu Server (x86_64)</b></p>"
		"<p>This is a normal Linux VM (not an iPhone). ChefKiss Inferno cannot expose the "
		"emulated iPhone USB to Windows, so <code>idevicerestore</code> runs "
		"<b>inside this Ubuntu guest</b>.</p>"
		"<p>When you click <b>Finish</b>, AQEMU will:</p>"
		"<ol>"
		"<li><b>Download</b> the official Ubuntu Server 24.04 live ISO (~2–3 GB), unless you "
		"already have one below.</li>"
		"<li>Create a 20 GB disk <code>companion.qcow2</code>.</li>"
		"<li><b>Mount the ISO as CD-ROM</b> and boot the installer on first Power On.</li>"
		"<li>Forward SSH as <code>127.0.0.1:32222</code> → guest port 22.</li>"
		"</ol>"
		"<p>You do <b>not</b> need to pick install media on a generic disk page — that step is "
		"skipped for this template.</p>" ) );
	lay->addWidget( Label_Inferno_Companion_Help );

	RB_Companion_Auto_ISO = new QRadioButton(
		tr( "Download Ubuntu Server ISO automatically (recommended)" ),
		Inferno_Companion_Page );
	RB_Companion_Local_ISO = new QRadioButton(
		tr( "I already have an Ubuntu Server amd64 ISO" ),
		Inferno_Companion_Page );
	RB_Companion_Auto_ISO->setChecked( true );
	lay->addWidget( RB_Companion_Auto_ISO );
	lay->addWidget( RB_Companion_Local_ISO );

	QHBoxLayout *isoLay = new QHBoxLayout();
	Edit_Companion_Local_ISO = new QLineEdit( Inferno_Companion_Page );
	Edit_Companion_Local_ISO->setPlaceholderText(
		tr( "Path to ubuntu-*-live-server-amd64.iso" ) );
	Edit_Companion_Local_ISO->setEnabled( false );
	TB_Companion_Local_ISO_Browse = new QToolButton( Inferno_Companion_Page );
	TB_Companion_Local_ISO_Browse->setText( QStringLiteral( "..." ) );
	TB_Companion_Local_ISO_Browse->setEnabled( false );
	isoLay->addWidget( Edit_Companion_Local_ISO, 1 );
	isoLay->addWidget( TB_Companion_Local_ISO_Browse );
	lay->addLayout( isoLay );

	QLabel *tip = new QLabel( tr(
		"<i>After Finish:</i> Power On this VM, install Ubuntu (enable OpenSSH), then use "
		"<b>VM → Apple → Apple SoC Restore… → Start companion</b> before the iOS guest." ),
		Inferno_Companion_Page );
	tip->setWordWrap( true );
	lay->addWidget( tip );
	lay->addStretch();

	ui.Wizard_Pages->addWidget( Inferno_Companion_Page );

	connect( RB_Companion_Local_ISO, &QRadioButton::toggled, this, [this]( bool on ) {
		if( Edit_Companion_Local_ISO )
			Edit_Companion_Local_ISO->setEnabled( on );
		if( TB_Companion_Local_ISO_Browse )
			TB_Companion_Local_ISO_Browse->setEnabled( on );
	} );
	connect( TB_Companion_Local_ISO_Browse, &QToolButton::clicked, this, [this]() {
		const QString file = QFileDialog::getOpenFileName( this,
			tr( "Select Ubuntu Server ISO" ),
			Get_Last_Dir_Path( Edit_Companion_Local_ISO
				? Edit_Companion_Local_ISO->text() : QString() ),
			tr( "ISO Images (*.iso);;All Files (*)" ) );
		if( ! file.isEmpty() && Edit_Companion_Local_ISO )
			Edit_Companion_Local_ISO->setText( QDir::toNativeSeparators( file ) );
	} );
}

void VM_Wizard_Window::Show_Inferno_Companion_Page()
{
	if( ! Inferno_Companion_Page )
		Build_Inferno_Companion_Page();
	ui.Wizard_Pages->setCurrentWidget( Inferno_Companion_Page );
	ui.Label_Page->setText( tr( "IPSW Companion (Ubuntu)" ) );
}

void VM_Wizard_Window::Probe_WSL_For_Intel_Mac_Page()
{
#ifdef Q_OS_WIN32
	if( ! CH_Intel_Mac_Prefer_WSL )
		return;

	AQ_Run_With_Busy_Dialog( this, tr( "Checking WSL/KVM…" ), [ this ]() {
		const QString distro =
			Settings.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
		const bool kvm = WSL_Is_Available( false ) && WSL_Ensure_KVM_Access( distro );
		if( kvm )
			CH_Intel_Mac_Prefer_WSL->setChecked( true );
		else if( ! Settings.value( QStringLiteral( "WSL_Launch/Enabled" ), false ).toBool() )
			CH_Intel_Mac_Prefer_WSL->setChecked( false );

		CH_Intel_Mac_Prefer_WSL->setToolTip( kvm
			? tr( "WSL/KVM available. Prefer launching Linux QEMU inside WSL." )
			: tr( "WSL/KVM not detected. Native Windows QEMU (WHPX/TCG) will be used unless you enable WSL in Settings after fixing KVM." ) );
	} );
#else
	Q_UNUSED( 0 );
#endif
}

bool VM_Wizard_Window::Is_Apple_Silicon_Or_iOS_Template() const
{
	if( Is_Inferno_Companion_Template() )
		return false;
	if( Selected_Target == QLatin1String( "applesoc" ) )
		return true;
	const QString n = Three_Path_Active ? Selected_OS_Name
		: ( ui.RB_VM_Template->isChecked() ? ui.CB_OS_Type->currentText() : QString() );
	return n.contains( QLatin1String( "Apple Silicon" ), Qt::CaseInsensitive ) ||
	       Wizard_Name_Is_iOS( n ) ||
	       n.contains( QLatin1String( "applesoc" ), Qt::CaseInsensitive );
}

bool VM_Wizard_Window::Is_Inferno_Companion_Template() const
{
	const QString n = Three_Path_Active ? Selected_OS_Name
		: ( ui.RB_VM_Template->isChecked() ? ui.CB_OS_Type->currentText() : QString() );
	return AQ_Is_Inferno_Companion_OS( n );
}

bool VM_Wizard_Window::Is_Intel_MacOS_Template() const
{
	// Never treat Apple Silicon / iOS as Intel macOS (OpenCore / x86_64 rewrite).
	if( Is_Apple_Silicon_Or_iOS_Template() || Is_Inferno_Companion_Template() )
		return false;

	if( Three_Path_Active )
	{
		return Selected_Target == QLatin1String( "reimsvgpu" ) ||
		       Selected_OS_Name.contains( "macOS x86_64", Qt::CaseInsensitive ) ||
		       Selected_OS_Name.contains( "Reims", Qt::CaseInsensitive ) ||
		       Selected_OS_Name.contains( "Mac OS X Intel" ) ||
		       ( Selected_OS_Name.compare( QLatin1String( "macOS" ), Qt::CaseInsensitive ) == 0 ) ||
		       ( Selected_OS_Name.compare( QLatin1String( "Darwin" ), Qt::CaseInsensitive ) == 0 );
	}
	if( ! ui.RB_VM_Template->isChecked() )
		return false;
	if( ui.CB_OS_Type->currentIndex() <= 0 )
		return false;
	const QString t = ui.CB_OS_Type->currentText();
	if( t.contains( QLatin1String( "Apple Silicon" ), Qt::CaseInsensitive ) ||
	    Wizard_Name_Is_iOS( t ) )
		return false;
	return t.contains( "MacOS X x86", Qt::CaseInsensitive ) ||
	       t.contains( "Reims", Qt::CaseInsensitive ) ||
	       t.contains( "macOS x86_64", Qt::CaseInsensitive ) ||
	       ( t.compare( QLatin1String( "macOS" ), Qt::CaseInsensitive ) == 0 );
}

void VM_Wizard_Window::Intel_Mac_New_Disk_Toggled( bool on )
{
	Edit_Intel_Mac_Existing_Disk->setEnabled( ! on );
	TB_Intel_Mac_Disk_Browse->setEnabled( ! on );
}

void VM_Wizard_Window::Intel_Mac_OpenCore_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select OpenCore ISO or disk image"),
		Get_Last_Dir_Path( Edit_Intel_Mac_OpenCore->text() ),
		tr("OpenCore (*.iso *.qcow2 *.qcow *.img *.raw);;ISO CD/DVD (*.iso);;Disk Images (*.qcow2 *.qcow *.img *.raw);;All Files (*)") );
	if( ! file.isEmpty() )
		Edit_Intel_Mac_OpenCore->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Intel_Mac_Disk_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select system disk image"),
		Get_Last_Dir_Path( Edit_Intel_Mac_Existing_Disk->text() ),
		Disk_Image_File_Filter( false, false ) );
	if( ! file.isEmpty() )
		Edit_Intel_Mac_Existing_Disk->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Intel_Mac_Recovery_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select Recovery / BaseSystem image"),
		Get_Last_Dir_Path( Edit_Intel_Mac_Recovery->text() ),
		tr("Disk / ISO (*.qcow2 *.qcow *.img *.raw *.iso *.dmg);;All Files (*)") );
	if( ! file.isEmpty() )
		Edit_Intel_Mac_Recovery->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Win11_VirtIO_ISO_Toggled( bool on )
{
	Edit_Win11_VirtIO_ISO->setEnabled( on );
	TB_Win11_VirtIO_ISO_Browse->setEnabled( on );
}

bool VM_Wizard_Window::Is_Windows11_ARM_Template() const
{
	if( Three_Path_Active )
	{
		return Selected_OS_Name.contains( "Windows 11", Qt::CaseInsensitive ) &&
		       Selected_Target == "aarch64";
	}
	if( ! ui.RB_VM_Template->isChecked() )
		return false;
	if( ui.CB_OS_Type->currentIndex() <= 0 )
		return false;
	return ui.CB_OS_Type->currentText().contains( "Windows 11 ARM", Qt::CaseInsensitive );
}

void VM_Wizard_Window::Win11_New_Disk_Toggled( bool on )
{
	Edit_Win11_Existing_Disk->setEnabled( ! on );
	TB_Win11_Existing_Disk_Browse->setEnabled( ! on );
}

void VM_Wizard_Window::Win11_Already_Installed_Toggled( bool on )
{
	Edit_Win11_ISO->setEnabled( ! on );
	TB_Win11_ISO_Browse->setEnabled( ! on );
	CH_Win11_VirtIO_ISO->setEnabled( ! on );
	if( on )
	{
		CH_Win11_VirtIO_ISO->setChecked( false );
		Edit_Win11_VirtIO_ISO->setEnabled( false );
		TB_Win11_VirtIO_ISO_Browse->setEnabled( false );
	}
}

void VM_Wizard_Window::Win11_ISO_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select Windows 11 ARM ISO"),
		Get_Last_Dir_Path( Edit_Win11_ISO->text() ),
		tr("ISO Images (*.iso);;All Files (*)") );
	if( ! file.isEmpty() )
		Edit_Win11_ISO->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Win11_Existing_Disk_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select existing disk image"),
		Get_Last_Dir_Path( Edit_Win11_Existing_Disk->text() ),
		Disk_Image_File_Filter( false, false ) );
	if( ! file.isEmpty() )
		Edit_Win11_Existing_Disk->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::Win11_VirtIO_ISO_Browse_Clicked()
{
	QString file = QFileDialog::getOpenFileName( this, tr("Select virtio-win ISO"),
		Get_Last_Dir_Path( Edit_Win11_VirtIO_ISO->text() ),
		tr("ISO Images (*.iso);;All Files (*)") );
	if( ! file.isEmpty() )
		Edit_Win11_VirtIO_ISO->setText( QDir::toNativeSeparators( file ) );
}

void VM_Wizard_Window::KVM_toggled(bool toggled)
{
    if ( toggled )
        ui.toolBox_accelInfo->setCurrentIndex(1);
    else
        ui.toolBox_accelInfo->setCurrentIndex(0);
}

void VM_Wizard_Window::Set_VM_List( QList<Virtual_Machine*> *list )
{
	VM_List = list;
}

void VM_Wizard_Window::Select_Storage_Recovery()
{
	if( RB_Method_Recovery )
		RB_Method_Recovery->setChecked( true );
}

void VM_Wizard_Window::Select_Appliance()
{
	if( RB_Method_Appliance )
		RB_Method_Appliance->setChecked( true );
}

static QTreeWidgetItem *Find_Tree_Leaf( QTreeWidget *tree, const QString &name )
{
	if( ! tree )
		return nullptr;
	const QList<QTreeWidgetItem*> hits = tree->findItems( name, Qt::MatchExactly | Qt::MatchRecursive );
	for( int i = 0; i < hits.count(); ++i )
	{
		if( hits.at( i ) && hits.at( i )->childCount() == 0 )
			return hits.at( i );
	}
	return nullptr;
}

void VM_Wizard_Window::Select_Guest_OS( const QString &name )
{
	if( RB_Method_Guest_OS )
		RB_Method_Guest_OS->setChecked( true );
	QTreeWidgetItem *leaf = Find_Tree_Leaf( Tree_OS, name );
	if( ! leaf )
		return;
	Tree_OS->setCurrentItem( leaf );
	leaf->setSelected( true );
}

void VM_Wizard_Window::on_Button_Back_clicked()
{
	ui.Button_Next->setEnabled( true );
	ui.Button_Next->setText( tr("&Next") );
	
	if( Creation_Method_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Button_Back->setEnabled( false );
	}
	else if( OS_Tree_Page == ui.Wizard_Pages->currentWidget() )
	{
		// Only Guest OS path uses this page as a primary step
		ui.Wizard_Pages->setCurrentWidget( Creation_Method_Page );
		ui.Label_Page->setText( tr("Creation Method") );
		ui.Button_Back->setEnabled( false );
		Three_Path_Active = false;
		Current_Method = Method_None;
	}
	else if( Platform_Tree_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( Creation_Method_Page );
		ui.Label_Page->setText( tr("Creation Method") );
		ui.Button_Back->setEnabled( false );
		Three_Path_Active = false;
		Current_Method = Method_None;
	}
	else if( Arch_List_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( Creation_Method_Page );
		ui.Label_Page->setText( tr("Creation Method") );
		ui.Button_Back->setEnabled( false );
		Three_Path_Active = false;
		Current_Method = Method_None;
	}
	else if( Arch_Machines_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( Arch_List_Page );
		ui.Label_Page->setText( tr("CPU Architecture") );
	}
	else if( ui.Wizard_Mode_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( Creation_Method_Page );
		ui.Label_Page->setText( tr("Creation Method") );
		ui.Button_Back->setEnabled( false );
		Current_Method = Method_None;
		Three_Path_Active = false;
	}
	else if( ui.Template_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Three_Path_Active )
		{
			if( Current_Method == Method_Architecture )
			{
				ui.Wizard_Pages->setCurrentWidget( Arch_Machines_Page );
				ui.Label_Page->setText( tr("Select Machine") );
			}
			else if( Current_Method == Method_Platform )
			{
				ui.Wizard_Pages->setCurrentWidget( Platform_Tree_Page );
				ui.Label_Page->setText( tr("System / Machine Platform") );
			}
			else // Method_Guest_OS
			{
				ui.Wizard_Pages->setCurrentWidget( OS_Tree_Page );
				ui.Label_Page->setText( tr("Guest Operating System") );
			}
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Wizard_Mode_Page );
			ui.Label_Page->setText( tr("Wizard Mode") );
		}
	}
	else if( ui.Accelerator_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Three_Path_Active )
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Template_Page );
			ui.Label_Page->setText( tr("Architecture") );
			Update_Guest_Compat_Tip();
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Template_Page );
			ui.Label_Page->setText( tr("VM Hardware Template") );
		}
	}
	else if( ui.General_Settings_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.Accelerator_Page );
		ui.Label_Page->setText( tr("Accelerator") );
	}
	else if( ui.Memory_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.General_Settings_Page );
		ui.Label_Page->setText( tr("VM Name and CPU Type") );
		ui.Label_Caption_CPU_Type->setVisible( true );
		ui.Line_CPU_Type->setVisible( true );
		ui.Label_CPU_Type->setVisible( true );
		ui.CB_CPU_Type->setVisible( true );
	}
	else if( ui.Typical_HDD_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.General_Settings_Page );
		ui.Label_Page->setText( tr("Virtual Machine Name") );
		ui.Label_Caption_CPU_Type->setVisible( false );
		ui.Line_CPU_Type->setVisible( false );
		ui.Label_CPU_Type->setVisible( false );
		ui.CB_CPU_Type->setVisible( false );
	}
	else if( Inferno_Companion_Page &&
	         Inferno_Companion_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.General_Settings_Page );
		ui.Label_Page->setText( tr( "Virtual Machine Name" ) );
		ui.Label_Caption_CPU_Type->setVisible( false );
		ui.Line_CPU_Type->setVisible( false );
		ui.Label_CPU_Type->setVisible( false );
		ui.CB_CPU_Type->setVisible( false );
	}
	else if( Win11_ARM_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ui.RB_Typical->isChecked() )
		{
			Refresh_Typical_HDD_Defaults();
			Show_Typical_HDD_Page();
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Custom_HDD_Page );
			ui.Label_Page->setText( tr("Virtual Hard Disk") );
		}
	}
	else if( Intel_MacOS_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ui.RB_Typical->isChecked() )
		{
			Refresh_Typical_HDD_Defaults();
			Show_Typical_HDD_Page();
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Custom_HDD_Page );
			ui.Label_Page->setText( tr("Virtual Hard Disk") );
		}
	}
	else if( ui.Custom_HDD_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.Memory_Page );
		ui.Label_Page->setText( tr("Memory") );
	}
	else if( ui.Network_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Is_Inferno_Companion_Template() )
		{
			Show_Inferno_Companion_Page();
		}
		else if( Devices_Page )
		{
			ui.Wizard_Pages->setCurrentWidget( Devices_Page );
			ui.Label_Page->setText( tr( "Devices" ) );
		}
		else if( Is_Intel_MacOS_Template() )
		{
			Show_Intel_MacOS_Page();
		}
		else if( Is_Windows11_ARM_Template() )
		{
			ui.Wizard_Pages->setCurrentWidget( Win11_ARM_Page );
			ui.Label_Page->setText( tr("Windows 11 ARM Install") );
		}
		else if( ui.RB_Typical->isChecked() ) // typical or custom mode
		{
			Refresh_Typical_HDD_Defaults();
			Show_Typical_HDD_Page();
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Custom_HDD_Page );
			ui.Label_Page->setText( tr("Virtual Hard Disk") );
		}
	}
	else if( Devices_Page && Devices_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Is_Intel_MacOS_Template() )
		{
			Show_Intel_MacOS_Page();
		}
		else if( Is_Windows11_ARM_Template() )
		{
			ui.Wizard_Pages->setCurrentWidget( Win11_ARM_Page );
			ui.Label_Page->setText( tr("Windows 11 ARM Install") );
		}
		else if( ui.RB_Typical->isChecked() )
		{
			Refresh_Typical_HDD_Defaults();
			Show_Typical_HDD_Page();
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Custom_HDD_Page );
			ui.Label_Page->setText( tr("Virtual Hard Disk") );
		}
	}
	else if( ui.Finish_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.Network_Page );
		ui.Label_Page->setText( tr("Network") );
		ui.Button_Next->setText( tr("&Next") );
	}
	else
	{
		AQError( "void VM_Wizard_Window::on_Button_Back_clicked()",
				 "Default Section!" );
	}
}

void VM_Wizard_Window::on_Button_Next_clicked()
{
	if( Creation_Method_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( RB_Method_Guest_OS->isChecked() )
		{
			Current_Method = Method_Guest_OS;
			Three_Path_Active = true;
			ui.Wizard_Pages->setCurrentWidget( OS_Tree_Page );
			ui.Label_Page->setText( tr("Guest Operating System") );
		}
		else if( RB_Method_Platform->isChecked() )
		{
			Current_Method = Method_Platform;
			Three_Path_Active = true;
			ui.Wizard_Pages->setCurrentWidget( Platform_Tree_Page );
			ui.Label_Page->setText( tr("System / Machine Platform") );
		}
		else if( RB_Method_Architecture->isChecked() )
		{
			Current_Method = Method_Architecture;
			Three_Path_Active = true;
			ui.Wizard_Pages->setCurrentWidget( Arch_List_Page );
			ui.Label_Page->setText( tr("CPU Architecture") );
		}
		else if( RB_Method_Import && RB_Method_Import->isChecked() )
		{
			Current_Method = Method_Custom;
			Three_Path_Active = false;
			ui.RB_Generate_VM->setChecked( true );
			ui.RB_Typical->setChecked( true );
			ui.Wizard_Pages->setCurrentWidget( ui.Wizard_Mode_Page );
			ui.Label_Page->setText( tr( "Wizard Mode" ) );
			ui.Label_Confiration_Mode->setText( tr(
				"Import existing disk: use Typical mode, then choose “Use an existing disk image” "
				"(and optional install ISO)." ) );
			if( RB_Typical_Existing_Disk )
				RB_Typical_Existing_Disk->setChecked( true );
		}
		else if( RB_Method_Appliance && RB_Method_Appliance->isChecked() )
		{
			Appliance_Import_Window import_win( this );
			if( import_win.exec() == QDialog::Accepted && import_win.Get_Imported_VM() != nullptr )
			{
				delete New_VM;
				New_VM = import_win.Get_Imported_VM();
				accept();
			}
			return;
		}
		else if( RB_Method_Recovery && RB_Method_Recovery->isChecked() )
		{
			Storage_Recovery_Window recovery_win( this );
			if( recovery_win.exec() == QDialog::Accepted && recovery_win.Get_VM() != nullptr )
			{
				delete New_VM;
				New_VM = recovery_win.Get_VM();
				accept();
			}
			return;
		}
		else
		{
			Current_Method = Method_Custom;
			Three_Path_Active = false;
			ui.RB_Generate_VM->setChecked( true );
			ui.Wizard_Pages->setCurrentWidget( ui.Wizard_Mode_Page );
			ui.Label_Page->setText( tr("Wizard Mode") );
			ui.Label_Confiration_Mode->setText( tr(
				"Custom / Advanced: Typical uses a guided disk page; Custom opens full memory and HDD pages. "
				"Next you pick any qemu-system-* binary and Machine Type." ) );
		}
		ui.Button_Back->setEnabled( true );
		return;
	}
	else if( OS_Tree_Page == ui.Wizard_Pages->currentWidget() )
	{
		QString os = Selected_Tree_Leaf( Tree_OS );
		if( os.isEmpty() )
		{
			AQGraphic_Warning( tr("Select OS"), tr("Please select a guest operating system (leaf item).") );
			return;
		}
		if( ! Ensure_Emulator_Ready() )
			return;
		Apply_OS_Defaults( os );
		if( ! Apply_Selected_Computer_Type( Selected_Target ) )
			return;
		if( ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );
		Goto_Hardware_Flow();
		return;
	}
	else if( Platform_Tree_Page == ui.Wizard_Pages->currentWidget() )
	{
		QTreeWidgetItem *plat_item = Tree_Platform ? Tree_Platform->currentItem() : nullptr;
		QString plat = Selected_Tree_Leaf( Tree_Platform );
		if( plat.isEmpty() )
		{
			AQGraphic_Warning( tr("Select Platform"), tr("Please select a machine platform (leaf item).") );
			return;
		}
		if( plat_item && plat_item->data( 0, Qt::UserRole ).toString() == QLatin1String( "action:custom" ) )
		{
			Current_Method = Method_Custom;
			Three_Path_Active = false;
			ui.RB_Generate_VM->setChecked( true );
			ui.Wizard_Pages->setCurrentWidget( ui.Wizard_Mode_Page );
			ui.Label_Page->setText( tr("Wizard Mode") );
			return;
		}
		if( ! Ensure_Emulator_Ready() )
			return;
		Apply_Platform_Binding( plat );
		if( ! Apply_Selected_Computer_Type( Selected_Target ) )
			return;
		if( ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );
		Guest_Compat_Tip = tr( "Platform “%1” → %2 / machine %3. Architecture stays fully editable." )
			.arg( plat, Selected_Target, Selected_Machine_Id );
		Update_Guest_Compat_Tip();
		// Do NOT force Guest OS — platform path goes straight to hardware confirm
		Goto_Hardware_Flow();
		return;
	}
	else if( Arch_List_Page == ui.Wizard_Pages->currentWidget() )
	{
		QListWidgetItem *item = List_Arch->currentItem();
		if( ! item )
		{
			AQGraphic_Warning( tr("Select Architecture"), tr("Please select a CPU architecture.") );
			return;
		}
		Populate_Arch_Machines( item->text() );
		ui.Wizard_Pages->setCurrentWidget( Arch_Machines_Page );
		ui.Label_Page->setText( tr("Select Machine") );
		return;
	}
	else if( Arch_Machines_Page == ui.Wizard_Pages->currentWidget() )
	{
		QTreeWidgetItem *item = Tree_Arch_Machines->currentItem();
		QString name = Selected_Tree_Leaf( Tree_Arch_Machines );
		if( name.isEmpty() || ! item )
		{
			AQGraphic_Warning( tr("Select Machine"), tr("Please select a machine (leaf item).") );
			return;
		}
		if( ! Ensure_Emulator_Ready() )
			return;
		Selected_Platform_Name = name;
		QString mid = item->data( 0, Qt::UserRole ).toString();
		QString tgt = item->data( 0, Qt::UserRole + 1 ).toString();
		if( ! tgt.isEmpty() )
			Selected_Target = tgt;
		if( ! mid.isEmpty() )
			Selected_Machine_Id = mid;
		else
			Apply_Platform_Binding( name );
		Reset_Wizard_Firmware();
		if( ! Apply_Selected_Computer_Type( Selected_Target ) )
			return;
		if( ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );
		Guest_Compat_Tip = tr( "Architecture “%1” → machine %2. You can switch binary/machine next." )
			.arg( Selected_Arch_Name.isEmpty() ? Selected_Target : Selected_Arch_Name,
			      Selected_Machine_Id );
		Update_Guest_Compat_Tip();
		// Do NOT force Guest OS — arch path goes straight to hardware confirm
		Goto_Hardware_Flow();
		return;
	}
	else if( ui.Wizard_Mode_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.Template_Page );
		ui.Label_Page->setText( Current_Method == Method_Custom
			? tr( "QEMU system & machine" )
			: tr( "Template For VM" ) );
		if( Current_Method == Method_Custom )
		{
			ui.Label_Template->setText( tr(
				"Pick a hardware template, or Generate VM and choose any configured qemu-system-* "
				"plus Machine Type. You can change both later in VM settings." ) );
		}
		on_RB_VM_Template_toggled( ui.RB_VM_Template->isChecked() );

        if( ! Ensure_Emulator_Ready() )
            return;

        // Prefer host CPU architecture when available in the emulator list
        int defaultIndex = 0;
        const QString host_arch = AQ_Get_Host_CPU_Architecture();
        for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
        {
            QString text = ui.CB_Computer_Type->itemText( ix );
            QString lower = text.toLower();
            if( host_arch == QLatin1String( "aarch64" ) )
            {
                if( lower.contains( "aarch64" ) || lower.contains( "arm 64" ) )
                {
                    defaultIndex = ix;
                    break;
                }
            }
            else if( host_arch == QLatin1String( "x86_64" ) )
            {
                if( lower.contains( "x86_64" ) || text.contains( "64Bit" ) )
                {
                    defaultIndex = ix;
                    break;
                }
            }
            else if( lower.contains( host_arch ) )
            {
                defaultIndex = ix;
                break;
            }
        }
        if( ui.CB_Computer_Type->count() > 0 )
        {
            ui.CB_Computer_Type->setCurrentIndex( defaultIndex );
        }

        // Auto-select first template if none is selected
        if( ui.CB_OS_Type->currentIndex() == 0 && ui.CB_OS_Type->count() > 1 )
        {
            ui.CB_OS_Type->setCurrentIndex( 1 );
        }

		Update_Architecture_Page_Chrome();
		Refresh_Wizard_Machine_Combo();
        ui.Button_Next->setEnabled( true );
		ui.Button_Back->setEnabled( true );
	}
	else if( ui.Accelerator_Page == ui.Wizard_Pages->currentWidget() )
	{
        applyTemplate();
        ui.Wizard_Pages->setCurrentWidget( ui.General_Settings_Page );

	}
	else if( ui.Template_Page == ui.Wizard_Pages->currentWidget() )
	{
        Use_Accelerator_Page = true;
		Sync_Selected_Machine_From_Combo();

		// Sync Selected_Target from Architecture combo (user may have overridden OS default)
		if( ui.RB_Generate_VM->isChecked() )
		{
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin();
			     it != All_Systems.constEnd(); ++it )
			{
				if( it.value().System.Caption == ui.CB_Computer_Type->currentText() )
				{
					QString qn = it.value().System.QEMU_Name;
					Selected_Target = qn;
					Selected_Target.remove( "qemu-system-" );
					New_VM->Set_Computer_Type( qn );
					QEMU_Probe_Catalog::Merge_Into( All_Systems[ it.key() ] );
					Current_Devices = &All_Systems[ it.key() ];
					break;
				}
			}
			Sync_Selected_Machine_From_Combo();
		}

        // Prefer KVM/WHPX when guest matches host arch; otherwise TCG
        if( ! Selected_Target.isEmpty() )
			Prefer_Accelerator_For_Target( Selected_Target );
		else
		{
			// Fall back: derive target from Computer Type caption / binary
			QString tgt;
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin();
			     it != All_Systems.constEnd(); ++it )
			{
				if( it.value().System.Caption == ui.CB_Computer_Type->currentText() )
				{
					tgt = it.value().System.QEMU_Name;
					tgt.remove( "qemu-system-" );
					break;
				}
			}
			Prefer_Accelerator_For_Target( tgt.isEmpty() ? QStringLiteral( "x86_64" ) : tgt );
		}

		Update_Guest_Compat_Tip();
		ui.Wizard_Pages->setCurrentWidget( ui.Accelerator_Page );
		ui.Label_Page->setText( tr("Accelerator") );
	}
	else if( ui.General_Settings_Page == ui.Wizard_Pages->currentWidget() )
	{
		for( int vx = 0; vx < VM_List->count(); ++vx )
		{
			if( VM_List->at(vx)->Get_Machine_Name() == ui.Edit_VM_Name->text() )
			{
				AQGraphic_Warning( tr("Warning"), tr("This VM Name Does Already Exist!") );
				return;
			}
		}

		if( ui.RB_Typical->isChecked() )
		{
			if( Is_Inferno_Companion_Template() )
			{
				Show_Inferno_Companion_Page();
			}
			else
			{
				Refresh_Typical_HDD_Defaults();
				Show_Typical_HDD_Page();
			}
		}
		else
		{
			ui.Wizard_Pages->setCurrentWidget( ui.Memory_Page );
			ui.Label_Page->setText( tr("Memory") );
		}
	}
	else if( ui.Memory_Page == ui.Wizard_Pages->currentWidget() )
	{
		on_CH_Remove_RAM_Size_Limitation_stateChanged( Qt::Unchecked ); // update max available RAM size
		ui.Wizard_Pages->setCurrentWidget( ui.Custom_HDD_Page );
		ui.Label_Page->setText( tr("Virtual Hard Disk") );
	}
	else if( Inferno_Companion_Page &&
	         Inferno_Companion_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( RB_Companion_Local_ISO && RB_Companion_Local_ISO->isChecked() )
		{
			const QString iso = Edit_Companion_Local_ISO
				? Edit_Companion_Local_ISO->text().trimmed() : QString();
			if( iso.isEmpty() || ! QFile::exists( iso ) )
			{
				AQGraphic_Warning( tr( "IPSW Companion" ),
					tr( "Select an existing Ubuntu Server amd64 ISO, or choose "
					    "automatic download." ) );
				return;
			}
		}
		ui.Wizard_Pages->setCurrentWidget( ui.Network_Page );
		ui.Label_Page->setText( tr( "Network" ) );
	}
	else if( ui.Typical_HDD_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ! Validate_Typical_HDD_Page() )
			return;

		if( Is_Windows11_ARM_Template() )
		{
			// Refresh UEFI status label
			QString qemu_bin;
			Emulator emul = Get_Default_Emulator();
			QMap<QString, QString> bins = emul.Get_Binary_Files();
			if( bins.contains( "qemu-system-aarch64" ) )
				qemu_bin = bins[ "qemu-system-aarch64" ];
			QString code = Find_UEFI_Firmware_CODE( qemu_bin );
			if( code.isEmpty() )
				Label_Win11_UEFI_Status->setText( tr("<font color='orange'>UEFI firmware (AAVMF/EDK2 aarch64) not found automatically. "
					"Install QEMU EDK2/AAVMF or set UEFI paths after creating the VM.</font>") );
			else
				Label_Win11_UEFI_Status->setText( tr("UEFI CODE found: %1").arg( code ) );
			
			ui.Wizard_Pages->setCurrentWidget( Win11_ARM_Page );
			ui.Label_Page->setText( tr("Windows 11 ARM Install") );
		}
		else if( Is_Intel_MacOS_Template() )
		{
			QString qemu_bin;
			Emulator emul = Get_Default_Emulator();
			QMap<QString, QString> bins = emul.Get_Binary_Files();
			if( bins.contains( "qemu-system-x86_64" ) )
				qemu_bin = bins[ "qemu-system-x86_64" ];
			else if( bins.contains( "qemu-system-x86" ) )
				qemu_bin = bins[ "qemu-system-x86" ];
			QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "x86_64" ) );
			if( code.isEmpty() )
				Label_Intel_Mac_UEFI_Status->setText( tr(
					"<font color='orange'>OVMF CODE not found automatically. "
					"Install OVMF / edk2-x86_64 firmware or set UEFI paths after creating the VM.</font>" ) );
			else
				Label_Intel_Mac_UEFI_Status->setText( tr( "OVMF CODE found: %1" ).arg( code ) );
			Show_Intel_MacOS_Page();
		}
		else
		{
			Refresh_Devices_Page();
			ui.Wizard_Pages->setCurrentWidget( Devices_Page );
			ui.Label_Page->setText( tr( "Devices" ) );
		}
	}
	else if( Win11_ARM_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ! CH_Win11_Already_Installed->isChecked() && Edit_Win11_ISO->text().isEmpty() )
		{
			AQGraphic_Warning( tr("Windows 11 ARM"),
				tr("Please select a Windows 11 ARM ISO, or check \"Windows is already installed on this disk\".") );
			return;
		}
		if( RB_Win11_Existing_Disk->isChecked() && Edit_Win11_Existing_Disk->text().isEmpty() )
		{
			AQGraphic_Warning( tr("Windows 11 ARM"),
				tr("Please select an existing disk image, or choose \"Create a new disk image\".") );
			return;
		}
		Refresh_Devices_Page();
		ui.Wizard_Pages->setCurrentWidget( Devices_Page );
		ui.Label_Page->setText( tr( "Devices" ) );
	}
	else if( Intel_MacOS_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ! CH_Intel_Mac_Supply_Files->isChecked() )
		{
			AQGraphic_Warning( tr("Intel macOS"),
				tr("Please confirm that you will supply all Apple/OpenCore/OVMF files yourself.") );
			return;
		}
		const QString oc = QDir::toNativeSeparators( Edit_Intel_Mac_OpenCore->text().trimmed() );
		Edit_Intel_Mac_OpenCore->setText( oc );
		if( oc.isEmpty() )
		{
			AQGraphic_Warning( tr("Intel macOS"),
				tr("Please select your OpenCore ISO or disk image.") );
			return;
		}
		if( ! QFile::exists( oc ) )
		{
			AQGraphic_Warning( tr("Intel macOS"),
				tr( "OpenCore file does not exist:\n%1" ).arg( oc ) );
			return;
		}
		if( Edit_Intel_Mac_OSK->text().trimmed().isEmpty() )
		{
			AQGraphic_Warning( tr("Intel macOS"),
				tr("Please paste your Apple SMC OSK. AQEMU does not provide one.") );
			return;
		}
		if( RB_Intel_Mac_Existing_Disk->isChecked() )
		{
			const QString disk = QDir::toNativeSeparators( Edit_Intel_Mac_Existing_Disk->text().trimmed() );
			Edit_Intel_Mac_Existing_Disk->setText( disk );
			if( disk.isEmpty() )
			{
				AQGraphic_Warning( tr("Intel macOS"),
					tr("Please select an existing system disk, or choose \"Create a new disk image\".") );
				return;
			}
			if( ! QFile::exists( disk ) )
			{
				AQGraphic_Warning( tr("Intel macOS"),
					tr( "System disk file does not exist:\n%1" ).arg( disk ) );
				return;
			}
		}
		const QString recovery = QDir::toNativeSeparators( Edit_Intel_Mac_Recovery->text().trimmed() );
		Edit_Intel_Mac_Recovery->setText( recovery );
		if( ! recovery.isEmpty() && ! QFile::exists( recovery ) )
		{
			AQGraphic_Warning( tr("Intel macOS"),
				tr( "Recovery / installer file does not exist:\n%1" ).arg( recovery ) );
			return;
		}
		Refresh_Devices_Page();
		ui.Wizard_Pages->setCurrentWidget( Devices_Page );
		ui.Label_Page->setText( tr( "Devices" ) );
	}
	else if( ui.Custom_HDD_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Is_Windows11_ARM_Template() )
		{
			ui.Wizard_Pages->setCurrentWidget( Win11_ARM_Page );
			ui.Label_Page->setText( tr("Windows 11 ARM Install") );
		}
		else if( Is_Intel_MacOS_Template() )
		{
			Show_Intel_MacOS_Page();
		}
		else
		{
			Refresh_Devices_Page();
			ui.Wizard_Pages->setCurrentWidget( Devices_Page );
			ui.Label_Page->setText( tr( "Devices" ) );
		}
	}
	else if( Devices_Page && Devices_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( ! Boot_Fields_Ready() )
		{
			AQGraphic_Warning( tr( "Files needed to boot" ),
				tr( "Fill in every required file for this operating system before continuing." ) );
			return;
		}
		Apply_Devices_Page_To_State();
		ui.Wizard_Pages->setCurrentWidget( ui.Network_Page );
		ui.Label_Page->setText( tr( "Network" ) );
	}
	else if( ui.Network_Page == ui.Wizard_Pages->currentWidget() )
	{
		ui.Wizard_Pages->setCurrentWidget( ui.Finish_Page );
		ui.Button_Next->setText( tr("&Finish") );
		ui.Label_Page->setText( tr("Finish!") );
        Create_New_VM(true);
        ui.VM_Information_Text->setHtml(New_VM->GenerateHTMLInfoText(3));
		Update_Finish_Page_Guidance();
	}
	else if( ui.Finish_Page == ui.Wizard_Pages->currentWidget() )
	{
		if( Create_New_VM() ) accept();
	}
	else
	{
		AQError( "void VM_Wizard_Window::on_Button_Next_clicked()",
				 "Default Section!" );
	}
}

void VM_Wizard_Window::applyTemplate()
{
	// Use Selected Template
	if( ui.RB_VM_Template->isChecked() )
	{
		if( ! New_VM->Load_VM(OS_Templates_List[ui.CB_OS_Type->currentIndex()-1].filePath()) )
		{
			AQGraphic_Error( "void VM_Wizard_Window::Create_New_VM()", tr("Error!"),
							 tr("Cannot Create New VM from Template!") );
			return;
		}
	}
	
	// Emulator
	New_VM->Set_Emulator( Current_Emulator );
	
	// Find CPU List For This Template
	bool devices_found = false;
	
	if( ui.RB_VM_Template->isChecked() )
	{
		if( ui.RB_Emulator_KVM->isChecked() )
		{
			New_VM->Set_Machine_Accelerator(VM::KVM);
#ifdef Q_OS_WIN
			const bool whpx_label = ui.RB_Emulator_KVM->text().contains( QLatin1String( "WHPX" ), Qt::CaseInsensitive );
			New_VM->Use_Launch_Via_WSL( ! whpx_label );
#endif
		}
		else
			New_VM->Set_Machine_Accelerator(VM::TCG);
			
		Current_Devices = &All_Systems[ New_VM->Get_Computer_Type() ];
		devices_found = true;
	}
	else
	{
		if( ui.RB_Emulator_KVM->isChecked() )
		{
			New_VM->Set_Machine_Accelerator(VM::KVM);
#ifdef Q_OS_WIN
			const bool whpx_label = ui.RB_Emulator_KVM->text().contains( QLatin1String( "WHPX" ), Qt::CaseInsensitive );
			New_VM->Use_Launch_Via_WSL( ! whpx_label );
#endif
		}
		else
			New_VM->Set_Machine_Accelerator(VM::TCG);

		if( Three_Path_Active && ! Selected_Target.isEmpty() )
		{
			QString qemu_name = "qemu-system-" + Selected_Target;
			if( All_Systems.contains( qemu_name ) )
			{
				Current_Devices = &All_Systems[ qemu_name ];
				New_VM->Set_Computer_Type( Current_Devices->System.QEMU_Name );
				devices_found = true;
			}
		}

		if( ! devices_found )
		{
			// Find from combo caption (Generate VM)
			QString compCaption = ui.CB_Computer_Type->currentText();
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); it++ )
			{
				if( it.value().System.Caption == compCaption )
				{
					Current_Devices = &it.value();
					devices_found = true;
					New_VM->Set_Computer_Type( Current_Devices->System.QEMU_Name );
					break;
				}
			}
		}

		if( ! devices_found )
		{
			New_VM->Set_Computer_Type( "qemu-system-x86_64" );
			Current_Devices = &All_Systems[ New_VM->Get_Computer_Type() ];
			devices_found = ! Current_Devices->System.QEMU_Name.isEmpty();
		}

		if( Three_Path_Active && ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );
	}
	
	// Use Selected Template
	if( ui.RB_VM_Template->isChecked() )
	{
		// Name
		ui.Edit_VM_Name->setText( New_VM->Get_Machine_Name() );
		
		// Memory
		ui.Memory_Size->setValue( New_VM->Get_Memory_Size() );

		// CPU Cores
		ui.SB_CPU_Cores->setValue( New_VM->Get_SMP_CPU_Count() );
		
		// HDA
		double hda_size = New_VM->Get_HDA().Get_Virtual_Size_in_GB();
		
		if( hda_size != 0.0 )
			ui.SB_HDD_Size->setValue( hda_size );
		else
			ui.SB_HDD_Size->setValue( 10.0 );
		
		// Network
		ui.RB_User_Mode_Network->setChecked( New_VM->Get_Use_Network() );

		// Find CPU List For This Template
		Current_Devices = &All_Systems[ New_VM->Get_Computer_Type() ];
		if( ! Current_Devices->System.QEMU_Name.isEmpty() ) devices_found = true;
	}
	else // Create New VM in Date Mode
	{
		if( Three_Path_Active && Guest_RAM_MB > 0 )
			ui.Memory_Size->setValue( Guest_RAM_MB );
		else
			ui.Memory_Size->setValue( 2048 );
		if( Three_Path_Active && Guest_HDD_GB > 0 )
			ui.SB_HDD_Size->setValue( Guest_HDD_GB );
		else
			ui.SB_HDD_Size->setValue( 20.0 );
		ui.SB_CPU_Cores->setValue( ( Guest_TrueNAS_Lab || Guest_Folder_Backed || Guest_Storage_Network ) ? 2 : 1 );

		// Find CPU List For This Template
		QString compCaption = ui.CB_Computer_Type->currentText();
		for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); it++ )
		{
			if( it.value().System.Caption == compCaption )
			{
				Current_Devices = &it.value();
				/*if( ! Current_Devices->System.QEMU_Name.isEmpty() )*/ devices_found = true;
				New_VM->Set_Computer_Type( Current_Devices->System.QEMU_Name );
			}
		}
	}

	if( ! devices_found )
	{
		AQGraphic_Error( "void VM_Wizard_Window::applyTemplate()", tr("Error!"),
						tr("Cannot Find Emulator System ID!") );
	}
	else
	{
		// Add CPUs from emulator/probe list, then select the OS-recommended model
		// (never leave the combo on list[0] — that is often 486 on x86_64).
		ui.CB_CPU_Type->clear();
		for( int cx = 0; cx < Current_Devices->CPU_List.count(); ++cx )
			ui.CB_CPU_Type->addItem( Current_Devices->CPU_List[cx].Caption );
		Select_Recommended_CPU_In_Combo();
	}

	// Typical or custom mode
    Typical_Or_Custom();
}


void VM_Wizard_Window::Typical_Or_Custom()
{
	if( ui.Edit_VM_Name->text().trimmed().isEmpty() )
	{
		QString def_name = ! Selected_OS_Name.isEmpty() ? Selected_OS_Name :
			(! Selected_Platform_Name.isEmpty() ? Selected_Platform_Name :
			(! Selected_Arch_Name.isEmpty() ? Selected_Arch_Name : QStringLiteral( "My_Virtual_Machine" )));
		ui.Edit_VM_Name->setText( def_name );
	}

	if( ui.RB_Typical->isChecked() )
	{
		ui.Label_Page->setText( tr("Virtual Machine Name") );
		on_Edit_VM_Name_textEdited( ui.Edit_VM_Name->text() );

		ui.Label_Caption_CPU_Type->setVisible( false );
		ui.Line_CPU_Type->setVisible( false );
		ui.Label_CPU_Type->setVisible( false );
		ui.CB_CPU_Type->setVisible( false );

		ui.Label_Caption_CPU_Cores->setVisible( false );
		ui.Line_CPU_Cores->setVisible( false );
		ui.Label_CPU_Cores->setVisible( false );
		ui.SB_CPU_Cores->setVisible( false );
	}
	else
	{
		ui.Label_Page->setText( tr("VM Name and CPU Type") );
		on_Edit_VM_Name_textEdited( ui.Edit_VM_Name->text() );

		ui.Label_Caption_CPU_Type->setVisible( true );
		ui.Line_CPU_Type->setVisible( true );
		ui.Label_CPU_Type->setVisible( true );
		ui.CB_CPU_Type->setVisible( true );

		ui.Label_Caption_CPU_Cores->setVisible( true );
		ui.Line_CPU_Cores->setVisible( true );
		ui.Label_CPU_Cores->setVisible( true );
		ui.SB_CPU_Cores->setVisible( true );
	}

	ui.Edit_VM_Name->setFocus();
}

bool VM_Wizard_Window::Load_OS_Templates()
{
	QList<QString> tmp_list = Get_Templates_List();

	for( int ax = 0; ax < tmp_list.count(); ++ax )
	{
		OS_Templates_List.append( QFileInfo(tmp_list[ax]) );
	}

	for( int ix = 0; ix < OS_Templates_List.count(); ++ix )
	{
		ui.CB_OS_Type->addItem( OS_Templates_List[ix].completeBaseName() );
	}

	 // no items found
	if( ui.CB_OS_Type->count() < 2 ) return false;
	else return true;
}

static QString New_VM_Directory( const QString &vm_base )
{
	QSettings settings;
	const QString root = settings.value( QStringLiteral( "VM_Directory" ), QStringLiteral( "~" ) ).toString();
	QString base = vm_base.trimmed();
	if( base.isEmpty() )
		base = QStringLiteral( "vm" );
	QString folder = QDir( root ).filePath( base );
	if( ! folder.endsWith( QLatin1Char( '/' ) ) && ! folder.endsWith( QLatin1Char( '\\' ) ) )
		folder += QLatin1Char( '/' );
	return folder;
}

bool VM_Wizard_Window::Create_New_VM(bool simulate)
{
	// Icon
	QString icon_path = Find_OS_Icon( ui.Edit_VM_Name->text() );
	if( icon_path.isEmpty() && Is_Intel_MacOS_Template() )
		icon_path = QStringLiteral( ":/default_macos.png" );
	if( icon_path.isEmpty() && Three_Path_Active && ! Selected_OS_Name.isEmpty() )
		icon_path = Find_OS_Icon( Selected_OS_Name );
	if( icon_path.isEmpty() )
	{
		AQWarning( "void VM_Wizard_Window::Create_New_VM()", "Icon for new VM not Found!" );
		New_VM->Set_Icon_Path( ":/other.png" );
	}
	else
	{
		New_VM->Set_Icon_Path( icon_path );
	}

	// Name
	New_VM->Set_Machine_Name( ui.Edit_VM_Name->text() );

	// Create path valid string
	QString VM_File_Name = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	if( VM_File_Name.trimmed().isEmpty() && Is_Inferno_Companion_Template() )
		VM_File_Name = Get_FS_Compatible_VM_Name( AQ_Inferno_Companion_OS_Name() );

	// Set Computer Type?
	if( ui.RB_Generate_VM->isChecked() )
	{
		New_VM->Set_Computer_Type( Current_Devices->System.QEMU_Name );
	}

	if( Three_Path_Active && ! Selected_Machine_Id.isEmpty() )
		New_VM->Set_Machine_Type( Selected_Machine_Id );
	else if( ui.RB_Generate_VM->isChecked() )
	{
		Sync_Selected_Machine_From_Combo();
		if( ! Selected_Machine_Id.isEmpty() )
			New_VM->Set_Machine_Type( Selected_Machine_Id );
	}

	// RAM
	New_VM->Set_Memory_Size( ui.Memory_Size->value() );

	// CPU Cores
	New_VM->Set_SMP_CPU_Count( ui.SB_CPU_Cores->value() );

	// Wizard Mode
	if( ui.RB_Typical->isChecked() )
	{
		QString hd_path = New_VM_Directory( VM_File_Name ) + VM_File_Name;

		// Companion profile creates companion.qcow2 + Ubuntu ISO itself.
		if( ! Is_Inferno_Companion_Template() )
		{
		if( Guest_Storage_Network )
		{
			// Disks and the shared NIC are applied in Finish_Storage_Network.
		}
		else if( Guest_TrueNAS_Lab || Guest_Folder_Backed )
		{
			Apply_X86_OVMF();
			if( ! Create_Lab_Disks( simulate ) && ! simulate )
				return false;
		}
		else if( Is_Windows11_ARM_Template() && RB_Win11_Existing_Disk->isChecked() )
		{
			New_VM->Set_HDA( VM_HDD(true, Edit_Win11_Existing_Disk->text()) );
		}
		else if( Is_Intel_MacOS_Template() && RB_Intel_Mac_Existing_Disk->isChecked() )
		{
			New_VM->Set_HDA( VM_HDD(true, Edit_Intel_Mac_Existing_Disk->text()) );
		}
		else if( Is_Apple_Silicon_Or_iOS_Template() )
		{
			New_VM->Set_HDA( VM_HDD( false, QString() ) );
		}
		else if( RB_Typical_Existing_Disk && RB_Typical_Existing_Disk->isChecked()
		         && Edit_Typical_Disk_Path
		         && ! Edit_Typical_Disk_Path->text().trimmed().isEmpty() )
		{
			VM_HDD hda( true,
				QDir::toNativeSeparators( Edit_Typical_Disk_Path->text().trimmed() ) );
			if( CB_Typical_Sector_Size )
			{
				const QString sec = CB_Typical_Sector_Size->currentData().toString();
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				if( sec == "4096" )
				{
					native.Use_Block_Size( true );
					native.Set_Logical_Block_Size( 4096 );
					native.Set_Physical_Block_Size( 4096 );
					if( ! native.Use_Interface() || native.Get_Interface() == VM::DI_IDE )
					{
						native.Use_Interface( true );
						native.Set_Interface( VM::DI_Virtio );
					}
				}
				else if( sec == "512e" )
				{
					native.Use_Block_Size( true );
					native.Set_Logical_Block_Size( 512 );
					native.Set_Physical_Block_Size( 4096 );
				}
				else
				{
					native.Use_Block_Size( false );
					native.Set_Logical_Block_Size( 512 );
					native.Set_Physical_Block_Size( 512 );
				}
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
			}
			New_VM->Set_HDA( hda );
		}
		else
		{
			// Create new hard disk at chosen path (default: VM folder)
			QString hda_file;
			if( Edit_Typical_Disk_Path && ! Edit_Typical_Disk_Path->text().trimmed().isEmpty() )
				hda_file = QDir::toNativeSeparators( Edit_Typical_Disk_Path->text().trimmed() );
			else
				hda_file = Default_Typical_HDA_Path();

			VM::Device_Size hd_size;
			hd_size.Size = ui.SB_HDD_Size->value();
			hd_size.Suffix = VM::Size_Suf_Gb;

			const QString sec = CB_Typical_Sector_Size ? CB_Typical_Sector_Size->currentData().toString() : QStringLiteral( "512" );
			const int cluster_sz = ( sec == "4096" ) ? 4096 : 0;

			if( ! simulate )
				Create_New_HDD_Image( hda_file, hd_size, cluster_sz );

			VM_HDD hda( true, hda_file );
			if( CB_Typical_Sector_Size )
			{
				VM_Native_Storage_Device native = hda.Get_Native_Device();
				if( sec == "4096" )
				{
					native.Use_Block_Size( true );
					native.Set_Logical_Block_Size( 4096 );
					native.Set_Physical_Block_Size( 4096 );
					if( ! native.Use_Interface() || native.Get_Interface() == VM::DI_IDE )
					{
						native.Use_Interface( true );
						native.Set_Interface( VM::DI_Virtio );
					}
				}
				else if( sec == "512e" )
				{
					native.Use_Block_Size( true );
					native.Set_Logical_Block_Size( 512 );
					native.Set_Physical_Block_Size( 4096 );
				}
				else
				{
					native.Use_Block_Size( false );
					native.Set_Logical_Block_Size( 512 );
					native.Set_Physical_Block_Size( 512 );
				}
				if( ! native.Use_File_Path() || native.Get_File_Path().trimmed().isEmpty() )
				{
					native.Use_File_Path( true );
					native.Set_File_Path( hda.Get_File_Name() );
				}
				hda.Set_Native_Device( native );
			}
			New_VM->Set_HDA( hda );
		}

		// Other HDD's
		if( New_VM->Get_HDB().Get_Enabled() )
		{
            if ( ! simulate )
                Create_New_HDD_Image( hd_path + "_HDB.img", New_VM->Get_HDB().Get_Virtual_Size() );
			New_VM->Set_HDB( VM_HDD(true, hd_path + "_HDB.img") );
		}
		
		if( New_VM->Get_HDC().Get_Enabled() )
		{
            if ( ! simulate )
                Create_New_HDD_Image( hd_path + "_HDC.img", New_VM->Get_HDC().Get_Virtual_Size() );
			New_VM->Set_HDC( VM_HDD(true, hd_path + "_HDC.img") );
		}
		
		if( New_VM->Get_HDD().Get_Enabled() )
		{
            if ( ! simulate )
                Create_New_HDD_Image( hd_path + "_HDD.img", New_VM->Get_HDD().Get_Virtual_Size() );
			New_VM->Set_HDD( VM_HDD(true, hd_path + "_HDD.img") );
		}
		} // ! companion
	}
	else
	{
		bool devices_found = false;
		
		// CPU Type
		if( ui.RB_VM_Template->isChecked() )
		{
			Current_Devices = &All_Systems[ New_VM->Get_Computer_Type() ];
			if( ! Current_Devices->System.QEMU_Name.isEmpty() ) devices_found = true;
		}
		else
		{
			// Find QEMU System Name in CB_Computer_Type (do not force x86_64 just because KVM is on)
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin(); it != All_Systems.constEnd(); it++ )
			{
				if( it.value().System.Caption == ui.CB_Computer_Type->currentText() )
				{
					Current_Devices = &it.value();
					devices_found = true;
					break;
				}
			}
			if( ! devices_found && Three_Path_Active && ! Selected_Target.isEmpty() )
			{
				QString qemu_name = "qemu-system-" + Selected_Target;
				if( All_Systems.contains( qemu_name ) )
				{
					Current_Devices = &All_Systems[ qemu_name ];
					devices_found = true;
				}
			}
		}
		
		if( ! devices_found )
		{
			AQGraphic_Error( "bool VM_Wizard_Window::Create_New_VM()", tr("Error!"),
							 tr("Cannot Find QEMU System ID!") );
			return false;
		}
		
		New_VM->Set_CPU_Type( Recommended_CPU_Type() );
		// Custom mode: honour the user's combo selection when it is a real choice
		if( ! ui.RB_Typical->isChecked() &&
		    Current_Devices &&
		    ui.CB_CPU_Type->currentIndex() >= 0 &&
		    ui.CB_CPU_Type->currentIndex() < Current_Devices->CPU_List.count() )
		{
			New_VM->Set_CPU_Type(
				Current_Devices->CPU_List[ui.CB_CPU_Type->currentIndex()].QEMU_Name );
		}
		
		// Hard Disk
		if( ! ui.Edit_HDA_File_Name->text().isEmpty() )
			New_VM->Set_HDA( VM_HDD(true, ui.Edit_HDA_File_Name->text()) );
		else
			New_VM->Set_HDA( VM_HDD(false, "") );
	}
	
	// Network
	if( ui.RB_No_Network->isChecked() )
	{
		New_VM->Set_Use_Network( false );
		for( int rx = 0; rx < New_VM->Get_Network_Cards_Count(); ++rx )
			New_VM->Delete_Network_Card( 0 );
	}
	else
	{
		New_VM->Set_Use_Network( true );
		VM_Net_Card net_card;
		if( ui.RB_Bridge_Network && ui.RB_Bridge_Network->isChecked() )
			net_card.Set_Net_Mode( VM::Net_Mode_Tuntap ); // bridge-like; refine in Network tab
		else if( ui.RB_Tap_Network && ui.RB_Tap_Network->isChecked() )
			net_card.Set_Net_Mode( VM::Net_Mode_Tuntap );
		else
			net_card.Set_Net_Mode( VM::Net_Mode_Usermode );
		if( ! Guest_NIC_Model.isEmpty() )
			net_card.Set_Card_Model( Guest_NIC_Model );
		if( New_VM->Get_Network_Cards_Count() == 0 )
			New_VM->Add_Network_Card( net_card );
		else
		{
			QList<VM_Net_Card> cards = New_VM->Get_Network_Cards();
			cards[0].Set_Net_Mode( net_card.Get_Net_Mode() );
			if( ! Guest_NIC_Model.isEmpty() )
				cards[0].Set_Card_Model( Guest_NIC_Model );
			New_VM->Set_Network_Cards( cards );
		}
	}

	// Optional install ISO / URL / network kernel (virt-manager-style media)
	if( Edit_Install_ISO )
		Guest_Install_ISO = Edit_Install_ISO->text().trimmed();
	if( Edit_Kernel_Local )
		Guest_Kernel_Path = Edit_Kernel_Local->text().trimmed();
	if( Edit_Initrd_Local )
		Guest_Initrd_Path = Edit_Initrd_Local->text().trimmed();
	if( Edit_Kernel_Append )
		Guest_Kernel_Append = Edit_Kernel_Append->text().trimmed();

	const bool use_network_kernel = RB_Install_Network_Kernel &&
		RB_Install_Network_Kernel->isChecked() &&
		! Guest_Kernel_Path.isEmpty() && QFile::exists( Guest_Kernel_Path );

	if( use_network_kernel )
	{
		New_VM->Set_Use_Linux_Boot( true );
		New_VM->Set_bzImage_Path( Guest_Kernel_Path );
		New_VM->Set_Initrd_Path( Guest_Initrd_Path );
		New_VM->Set_Kernel_ComLine( Guest_Kernel_Append );
		QList<VM::Boot_Order> boot;
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_HDD );
		New_VM->Set_Boot_Order_List( boot );
	}
	else if( ! Guest_Install_ISO.isEmpty() && QFile::exists( Guest_Install_ISO ) )
	{
		New_VM->Set_CD_ROM( VM_Storage_Device( true, Guest_Install_ISO ) );
		QList<VM::Boot_Order> boot;
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_CDROM, VM::Boot_From_HDD );
		New_VM->Set_Boot_Order_List( boot );
	}
	
	// Set Emulator Name (version) to Default ("")
	Emulator tmp_emul = New_VM->Get_Emulator();
	tmp_emul.Set_Name( "" );
	New_VM->Set_Emulator( tmp_emul );
	
	if( Is_Windows11_ARM_Template() )
		Apply_Windows11_ARM_Profile( simulate );
	else if( Is_Inferno_Companion_Template() )
	{
		if( ! Apply_Inferno_Companion_Profile( simulate ) && ! simulate )
			return false;
	}
	else if( Is_Apple_Silicon_Or_iOS_Template() )
		Apply_Apple_SoC_Profile( simulate );
	else if( Is_Intel_MacOS_Template() )
		Apply_Intel_MacOS_Profile( simulate );
	else if( New_VM->Get_Computer_Type().contains( "aarch64", Qt::CaseInsensitive ) ||
			 New_VM->Get_Computer_Type().contains( "qemu-system-arm", Qt::CaseInsensitive ) )
		Apply_AArch64_Generic_Profile( simulate );
	else if( Three_Path_Active )
		Apply_Guest_Hardware_To_New_VM();
	else
		Apply_Guest_Hardware_To_New_VM(); // still apply device-page / NIC overrides

	if( Guest_Storage_Network && ! Finish_Storage_Network( simulate ) )
		return false;

	Clamp_Guest_Devices_To_Probe();

	// Guests that opted into UEFI need a writable OVMF VARS file
	if( ! simulate && New_VM->Use_UEFI() )
	{
		Emulator emul = Get_Default_Emulator();
		QMap<QString, QString> bins = emul.Get_Binary_Files();
		QString qemu_bin = New_VM->Get_Computer_Type();
		if( bins.contains( qemu_bin ) )
			qemu_bin = bins[ qemu_bin ];
		else if( bins.contains( QStringLiteral( "qemu-system-x86_64" ) ) )
			qemu_bin = bins[ QStringLiteral( "qemu-system-x86_64" ) ];
		else
			qemu_bin.clear();
		const QString vars = New_VM->Get_UEFI_VARS_File();
		QString arch = Selected_Target;
		if( arch.isEmpty() && qemu_bin.contains( QLatin1String( "x86_64" ) ) )
			arch = QStringLiteral( "x86_64" );
		if( ! vars.isEmpty() && ! qemu_bin.isEmpty() )
			Prepare_UEFI_VARS_File( vars, qemu_bin, arch );
	}
	
    if ( ! simulate )
    {
        // Create New VM XML File
        const QString vm_folder = New_VM_Directory( VM_File_Name );
        QDir().mkpath( vm_folder );
        New_VM->Create_VM_File( vm_folder + VM_File_Name + ".aqemu", false );
    }

	return true;
}

void VM_Wizard_Window::Update_Finish_Page_Guidance()
{
	QString help;

	if( Guest_Storage_Network )
	{
		help = tr( "<p><b>Storage network</b></p><ul>"
			"<li>Finish creates four empty VMs. The name on this page is the TrueNAS primary.</li>"
			"<li>All four NICs join the same loopback multicast bus, so the traffic stays on this computer.</li>"
			"<li>No operating system and no pool is created. Attach your own ISO to each VM.</li>"
			"<li>After TrueNAS is installed, the Storage tab can read pool health from the guest API.</li>"
			"</ul>" );
	}
	else if( Is_Windows11_ARM_Template() )
	{
		if( CH_Win11_Already_Installed->isChecked() )
		{
			help = tr( "<p><b>Windows 11 ARM - ready to boot</b><br>"
				"Defaults match the BVM/kiosk QEMU profile (virt + VirtIO disk/net/GPU, UEFI, USB audio). "
				"Lifecycle mode is set to <b>Normal</b>. "
				"Use the Windows 11 ARM buttons on the VM page if you need Install or First boot profiles later.</p>" );
		}
		else
		{
			help = tr( "<p><b>Windows 11 ARM - install checklist</b></p><ol>"
				"<li>Lifecycle is set to <b>Install Windows</b> (ramfb + USB installer ISO).</li>"
				"<li>Start the VM and complete Windows Setup.</li>"
				"<li>After Setup finishes, click <b>First boot</b> (virtio-gpu, no ISO) to finish OOBE, then <b>Normal</b> for everyday use.</li>"
				"<li>Use <b>Normal</b> for everyday use.</li>"
				"</ol>"
				"<p>All machine/CPU/device options remain editable in the main GUI after creation.</p>" );
		}
	}
	else if( Selected_OS_Name.contains( "Mac OS X PPC" ) ||
	         Selected_OS_Name.startsWith( "Mac OS 7" ) ||
	         Selected_OS_Name.startsWith( "Mac OS 8" ) ||
	         Selected_OS_Name.startsWith( "Mac OS 9" ) )
	{
		help = tr( "<p><b>Classic Mac OS (PowerPC)</b></p><ul>"
			"<li>Uses <code>qemu-system-ppc</code> and machine <code>mac99</code>.</li>"
			"<li>Attach your own Mac OS CD/ISO or a prepared HDD image in Device Manager.</li>"
			"<li>AQEMU does not ship Apple install media.</li>"
			"<li>If Start fails finding a binary, install a QEMU build that includes "
			"<code>qemu-system-ppc</code> and re-run the First Start Wizard.</li>"
			"</ul>" );
	}
	else if( Is_Inferno_Companion_Template() )
	{
		help = tr( "<p><b>iPhone IPSW Restore Companion (Ubuntu Server)</b></p>"
			"<p>This creates a <b>real AQEMU VM</b> you can Power On from the machine list "
			"(and run <b>at the same time</b> as your iOS VM).</p>"
			"<ul>"
			"<li>On Finish, AQEMU <b>downloads Ubuntu Server</b> (or uses your ISO) and "
			"creates <code>companion.qcow2</code>.</li>"
			"<li><b>Mounts the ISO as CD-ROM</b> and boots the installer first.</li>"
			"<li>SSH from the host: <code>ssh -p 32222 user@127.0.0.1</code></li>"
			"<li>After Ubuntu is installed, use <b>VM → Apple → Apple SoC Restore… → Start companion</b> "
			"so Inferno presents the iPhone USB <b>inside</b> this Linux guest for "
			"<code>idevicerestore</code>.</li>"
			"</ul>"
			"<p>Also listed under <b>Linux</b> as "
			"<i>IPSW Restore Companion (Ubuntu)</i>.</p>" );
	}
	else if( Is_Apple_Silicon_Or_iOS_Template() )
	{
		help = tr( "<p><b>Apple SoC / iOS (Inferno) — AQEMU %1</b></p><ul>"
			"<li>Uses <code>qemu-system-applesoc</code> (ChefKiss Inferno). "
			"On Windows the default is the native <code>qemu-system-applesoc.exe</code> "
			"(TCG). Optional WSL is only for the Linux ELF / companion USB bridge path.</li>"
			"<li>The wizard <b>NAND (root) size</b> page: 16 / 32 / 64 / 128 / 256 GiB "
			"or Custom (16–2048 GiB). Default 32 GiB. Same control as MACHINE.</li>"
			"<li>Create the companion first: Guest OS → Apple → "
			"<b>iPhone IPSW Restore Companion</b>, then "
			"<b>VM → Apple → Apple SoC Restore…</b>.</li>"
			"<li>Use <b>VM → Apple → iOS Firmware Tool…</b> to unpack IPSW / IM4P when needed.</li>"
			"</ul>" ).arg( QLatin1String( CURRENT_AQEMU_VERSION ) );
	}
	else if( Selected_OS_Name.contains( "Reims", Qt::CaseInsensitive ) ||
	         Selected_OS_Name.contains( "macOS x86_64", Qt::CaseInsensitive ) ||
	         Selected_OS_Name.contains( "Mac OS X Intel" ) ||
	         Selected_OS_Name.compare( QLatin1String( "macOS" ), Qt::CaseInsensitive ) == 0 ||
	         Selected_OS_Name.compare( QLatin1String( "Darwin" ), Qt::CaseInsensitive ) == 0 )
	{
		help = tr( "<p><b>Intel macOS / Reims — AQEMU %1</b></p><ul>"
			"<li>You must supply OpenCore boot disk, OVMF firmware, OSK, and install/system disks.</li>"
			"<li><b>Reims vGPU</b> on Windows defaults to native "
			"<code>qemu-system-reims3d.exe</code> with <b>WHPX + Vulkan</b> "
			"(<code>apple-gfx-pci</code>). WSL/Dozen remains an optional override.</li>"
			"<li>After first boot to a blank desktop wallpaper, set Metal's error mode once "
			"from Recovery: <code>defaults write … METAL_ERROR_MODE -int 5</code> "
			"(see steelbrain Reims docs).</li>"
			"<li>AMD Metal <b>PCIe VFIO</b> remains bare-metal Linux only — not available on Windows.</li>"
			"</ul>" ).arg( QLatin1String( CURRENT_AQEMU_VERSION ) );
	}
	else if( Selected_OS_Name == QLatin1String( "SteamOS" ) )
	{
		help = tr( "<p><b>SteamOS (Deck recovery)</b></p><ol>"
			"<li>Download Valve’s recovery <code>.bz2</code>, extract the raw <code>.img</code>.</li>"
			"<li>Attach that <code>.img</code> as a second raw disk (Device Manager / HDB) — it is not an ISO.</li>"
			"<li>Primary disk is <b>NVMe</b> (installer looks for <code>/dev/nvme0n1</code>). UEFI/OVMF is enabled.</li>"
			"<li>Xbox / USB gamepads are auto-passed through when connected (Advanced Options).</li>"
			"<li>After install finishes: <b>do not reboot into Gaming Mode</b> — open a terminal "
			"(Ctrl+Alt+T) and set Plasma on A/B partitions, then reboot.</li>"
			"<li>Gaming Mode needs the Deck’s AMD GPU; optional AMD GPU passthrough is advanced "
			"and not required for Plasma desktop.</li>"
			"</ol>" );
	}
	else if( Selected_OS_Name.contains( QLatin1String( "Raspberry Pi" ) ) ||
	         Selected_OS_Name.contains( QLatin1String( "Arduino" ) ) ||
	         Selected_OS_Name.contains( QLatin1String( "micro:bit" ) ) ||
	         Selected_OS_Name == QLatin1String( "NeXT Cube" ) ||
	         Selected_OS_Name == QLatin1String( "AmigaOne" ) ||
	         Selected_OS_Name == QLatin1String( "Pegasos II" ) ||
	         Selected_OS_Name.contains( QLatin1String( "Quadra" ) ) ||
	         Selected_OS_Name.contains( QLatin1String( "Cubieboard" ) ) ||
	         Selected_OS_Name.contains( QLatin1String( "Orange Pi" ) ) ||
	         Selected_OS_Name.startsWith( QLatin1String( "ARM " ) ) )
	{
		help = tr( "<p><b>Consoles &amp; Retro (QEMU boards)</b></p><ul>"
			"<li>These are real QEMU machine models (Pi, micro:bit, Arduino AVR, NeXT, AmigaOne…), "
			"not MAME arcade/NES/PlayStation emulation.</li>"
			"<li>Many need firmware, SD images, or ELF/hex binaries instead of a desktop ISO.</li>"
			"<li>Check that your QEMU build includes the matching <code>qemu-system-*</code> binary "
			"and <code>-M</code> machine.</li>"
			"</ul>" );
	}
	else if( Selected_OS_Name == QLatin1String( "Chrome OS Flex" ) )
	{
		help = tr( "<p><b>Chrome OS Flex</b></p><ol>"
			"<li>Extract Google’s recovery archive to a raw <code>.bin</code> (not an ISO).</li>"
			"<li>Attach the <code>.bin</code> as a raw disk (HDB / Device Manager); install onto the VirtIO qcow2.</li>"
			"<li>Video defaults to VirtIO VGA. On Linux/KVM you can switch to "
			"<b>VirtIO VGA (GL / OpenGL)</b> for better graphics.</li>"
			"<li>Google does not officially support Flex in VMs — expect rough edges.</li>"
			"</ol>" );
	}
	else if( ui.RB_Generate_VM->isChecked() &&
			 ( ui.CB_Computer_Type->currentText().contains( "AArch64", Qt::CaseInsensitive ) ||
			   ui.CB_Computer_Type->currentText().contains( "ARM", Qt::CaseInsensitive ) ) )
	{
		help = tr( "<p><b>AArch64 / ARM custom VM</b><br>"
			"Starts with machine <code>virt</code> and VirtIO-friendly defaults so Linux and other ARM guests work. "
			"Pick any machine/CPU/video/network option in the main window for your OS.</p>" );
	}
	else
	{
		return;
	}
	
	ui.VM_Information_Text->setHtml( ui.VM_Information_Text->toHtml() + help );
}

void VM_Wizard_Window::Apply_Windows11_ARM_Profile( bool simulate )
{
	QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	QString vm_dir = New_VM_Directory( vm_base );
	
	// CPU: host with Linux KVM; max on Windows / TCG (Windows aarch64 QEMU has no 'host')
	if( New_VM->Get_Machine_Accelerator() == VM::KVM )
	{
		#ifdef Q_OS_WIN32
		New_VM->Set_CPU_Type( "max" );
		#else
		New_VM->Set_CPU_Type( "host" );
		#endif
	}
	else if( New_VM->Get_CPU_Type().isEmpty() )
		New_VM->Set_CPU_Type( "max" );
	
	New_VM->Set_Machine_Type( "virt" );
	New_VM->Set_Video_Card( "virtio-gpu-pci" );
	// Fixed EDID size — Win11 ARM often cannot change resolution in-guest; 720p is a good TCG default.
	// Install mode overrides video to ramfb below.
	New_VM->Set_Display_Resolution( QStringLiteral( "1280x720" ) );
	New_VM->Set_SMP_CPU_Count( 4 );
	New_VM->Set_Memory_Size( 8192 );
	New_VM->Use_USB_Hub( true );
	New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
	New_VM->Set_Mouse_USB_Controller( QStringLiteral( "xhci" ) );
	New_VM->Set_Mouse_USB_Version( 0 );
	New_VM->Use_VirtIO_RNG( true );
	New_VM->Use_VirtIO_Balloon( true );
	New_VM->Use_VirtIO_Keyboard( true );
	
	VM::Sound_Cards audio;
	// win11-pi5-kiosk uses usb-audio (virtio-win has no Windows ARM sound driver)
	audio.Audio_USB = true;
	audio.Audio_VirtIO = false;
	New_VM->Set_Audio_Cards( audio );
	
	// Network virtio-net-pci
	if( New_VM->Get_Network_Cards_Count() > 0 )
	{
		VM_Net_Card card = New_VM->Get_Network_Card( 0 );
		card.Set_Card_Model( "virtio-net-pci" );
		New_VM->Set_VM_Network_Card( 0, card );
	}
	
	// VirtIO disk
	VM_HDD hda = New_VM->Get_HDA();
	if( hda.Get_Enabled() )
	{
		VM_Native_Storage_Device native;
		native.Use_File_Path( true );
		native.Set_File_Path( hda.Get_File_Name() );
		native.Use_Interface( true );
		native.Set_Interface( VM::DI_Virtio_SCSI );
		native.Use_Cache( true );
		#ifdef Q_OS_WIN32
		// cache=none (O_DIRECT) breaks qcow2 on Windows with a misleading format error
		native.Set_Cache( "writeback" );
		#else
		native.Set_Cache( "none" );
		#endif
		native.Use_AIO( true );
		native.Set_AIO( "threads" );
		native.Use_Media( true );
		native.Set_Media( VM::DM_Disk );
		hda.Set_Native_Device( native );
		New_VM->Set_HDA( hda );
	}
	
	// Install ISO / boot order
	if( CH_Win11_Already_Installed->isChecked() )
	{
		New_VM->Set_CD_ROM( VM_Storage_Device( false, "" ) );
		QList<VM::Boot_Order> boot;
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_HDD );
		New_VM->Set_Boot_Order_List( boot );
		New_VM->Set_Win11_Lifecycle_Mode( VM::Win11_Normal );
		New_VM->Set_Video_Card( "virtio-gpu-pci" );
	}
	else if( ! Edit_Win11_ISO->text().isEmpty() )
	{
		VM_Storage_Device cd( true, Edit_Win11_ISO->text() );
		New_VM->Set_CD_ROM( cd );
		
		QList<VM::Boot_Order> boot;
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_CDROM, VM::Boot_From_HDD );
		New_VM->Set_Boot_Order_List( boot );
		New_VM->Set_Win11_Lifecycle_Mode( VM::Win11_Install );
		// BVM firstboot: ramfb only during install
		New_VM->Set_Video_Card( "ramfb" );
		
		if( CH_Win11_VirtIO_ISO->isChecked() && ! Edit_Win11_VirtIO_ISO->text().isEmpty() )
		{
			VM_Native_Storage_Device virtio_cd;
			virtio_cd.Use_File_Path( true );
			virtio_cd.Set_File_Path( Edit_Win11_VirtIO_ISO->text() );
			virtio_cd.Use_Media( true );
			virtio_cd.Set_Media( VM::DM_CD_ROM );
			virtio_cd.Use_Interface( true );
			virtio_cd.Set_Interface( VM::DI_Virtio_SCSI );
			virtio_cd.Set_Disk_Serial( QStringLiteral( "aqemu-virtio-drivers" ) );
			QList<VM_Native_Storage_Device> extras = New_VM->Get_Storage_Devices_List();
			extras.append( virtio_cd );
			New_VM->Set_Storage_Devices_List( extras );
		}
	}
	
	// UEFI dual pflash
	Emulator emul = Get_Default_Emulator();
	QString qemu_bin;
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	if( bins.contains( "qemu-system-aarch64" ) )
		qemu_bin = bins[ "qemu-system-aarch64" ];
	
	QString code = Find_UEFI_Firmware_CODE( qemu_bin );
	QString vars_dest = vm_dir + vm_base + "_VARS.fd";
	
	const bool secure_boot = CH_Win11_Secure_Boot && CH_Win11_Secure_Boot->isChecked();
	New_VM->Use_UEFI( true );
	QString secure_vars;
	if( secure_boot )
	{
		const QString secure_code = Find_UEFI_Secure_CODE( qemu_bin, QStringLiteral( "aarch64" ) );
		if( ! secure_code.isEmpty() )
			code = secure_code;
		secure_vars = Find_UEFI_Secure_VARS_Template( qemu_bin, QStringLiteral( "aarch64" ) );
	}
	if( ! code.isEmpty() )
		New_VM->Set_UEFI_CODE_File( code );
	New_VM->Set_UEFI_VARS_File( vars_dest );
	if( ! simulate )
	{
		if( ! secure_vars.isEmpty() && ! QFile::exists( vars_dest ) )
		{
			QDir().mkpath( QFileInfo( vars_dest ).absolutePath() );
			QFile::copy( secure_vars, vars_dest );
		}
		else
			Prepare_UEFI_VARS_File( vars_dest, qemu_bin );
	}
	if( CH_Win11_TPM && CH_Win11_TPM->isChecked() )
	{
		New_VM->Set_TPM_Type( QStringLiteral( "emulator" ) );
		New_VM->Set_TPM_Path( QDir( vm_dir ).filePath( vm_base + QStringLiteral( "-swtpm.sock" ) ) );
	}
}

void VM_Wizard_Window::Apply_Apple_SoC_Profile( bool simulate )
{
	QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	QString vm_dir = New_VM_Directory( vm_base );
	// XML path is assigned later in Create_VM_File; set it early so image dir resolves.
	New_VM->Set_VM_XML_File_Path( QDir( vm_dir ).filePath( vm_base + QStringLiteral( ".aqemu" ) ) );
	const QString vm_folder = AQ_Apple_SoC_Image_Dir( New_VM );
	New_VM->Use_Apple_SoC_Profile( true );
	New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-applesoc" ) );
	if( ! New_VM->Get_Machine_Type().startsWith( QLatin1String( "t8030" ), Qt::CaseInsensitive ) )
		New_VM->Set_Machine_Type( QStringLiteral( "t8030" ) );
	New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
	if( New_VM->Get_Memory_Size() < 4096 )
		New_VM->Set_Memory_Size( 4096 );
	New_VM->Set_SMP_CPU_Count( 4 );
	New_VM->Set_Video_Card( QString() ); // Inferno onboard display — never PC std VGA
	New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
	New_VM->Use_USB_Hub( true );
	New_VM->Use_Launch_Via_WSL( true );
	New_VM->Set_Kernel_ComLine( AQ_Apple_SoC_Suggested_Append() );
	New_VM->Use_Apple_KASLR_Off( true );
	// Inferno uses SEP pflash, not EDK2 — never enable UEFI on this profile.
	New_VM->Use_UEFI( false );
	New_VM->Set_UEFI_CODE_File( QString() );
	New_VM->Set_UEFI_VARS_File( QString() );
#ifdef Q_OS_WIN32
	// Inferno tip (Visual): ipv4 localhost instead of unix; identical on companion + main VM.
	New_VM->Set_Apple_USB_Conn_Type( QStringLiteral( "ipv4" ) );
	New_VM->Set_Apple_USB_Conn_Addr( QStringLiteral( "127.0.0.1" ) );
	Settings.setValue( QStringLiteral( "WSL_Launch/Enabled" ), true );
#else
	New_VM->Set_Apple_USB_Conn_Type( QStringLiteral( "unix" ) );
	New_VM->Set_Apple_USB_Conn_Addr( QStringLiteral( "/tmp/InfernoUSBRemote" ) );
#endif
	New_VM->Set_Apple_USB_Conn_Port( 8030 );
	New_VM->Set_Apple_Nand_Size_GiB( AQ_Read_Apple_SoC_Nand_Controls(
		CB_Wizard_Nand, SB_Wizard_Nand ) );

	if( ! simulate )
	{
		QString err;
		if( ! AQ_Ensure_Apple_SoC_Disk_Images( vm_folder,
			AQ_Apple_SoC_Nand_Bytes( New_VM->Get_Apple_Nand_Size_GiB() ), &err ) )
			AQWarning( "VM_Wizard_Window::Apply_Apple_SoC_Profile", err );
	}
}

bool VM_Wizard_Window::Apply_Inferno_Companion_Profile( bool simulate )
{
	QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	if( vm_base.trimmed().isEmpty() )
		vm_base = Get_FS_Compatible_VM_Name( AQ_Inferno_Companion_OS_Name() );
	QString vm_dir = New_VM_Directory( vm_base );
	New_VM->Set_VM_XML_File_Path( QDir( vm_dir ).filePath( vm_base + QStringLiteral( ".aqemu" ) ) );
	const QString vm_folder = QDir( vm_dir ).absolutePath();

	New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-x86_64" ) );
	New_VM->Set_Emulator( Get_Default_Emulator() );
	New_VM->Set_Machine_Type( QStringLiteral( "q35" ) );
	New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
	if( New_VM->Get_Machine_Name().trimmed().isEmpty() ||
	    New_VM->Get_Machine_Name() == Selected_OS_Name )
		New_VM->Set_Machine_Name( AQ_Inferno_Companion_OS_Name() );
	New_VM->Set_Memory_Size( 2048 );
	if( New_VM->Get_SMP_CPU_Count() < 2 )
		New_VM->Set_SMP_CPU_Count( 2 );
	New_VM->Use_UEFI( false );
	// Do not force WSL here — companion Ubuntu uses Windows QEMU so SSH :32222 works.

	if( simulate )
		return true;

	QString disk, iso, err;
	QString preferred_iso;
	if( RB_Companion_Local_ISO && RB_Companion_Local_ISO->isChecked() &&
	    Edit_Companion_Local_ISO )
		preferred_iso = Edit_Companion_Local_ISO->text().trimmed();

	if( ! AQ_Inferno_Companion_Prepare_Assets( this, vm_folder, &disk, &iso, &err,
	                                           preferred_iso ) )
	{
		AQGraphic_Warning( tr( "Companion setup" ),
			tr( "Could not prepare companion disk/ISO:\n%1\n\n"
			    "VM was not created. Try again or place the Ubuntu Server ISO "
			    "manually, then use Apple SoC Restore → Create…" ).arg( err ) );
		return false;
	}

	// Defaults set virtio HDA + non-native CD (index=2). Do not Set_HDA/Set_CD_ROM
	// again here — a plain VM_HDD reverts to IDE index 0 and clashes with the ISO.
	AQ_Apply_Inferno_Companion_VM_Defaults( New_VM, disk, iso );
	Guest_Install_ISO = iso;

	const QString user_hint = Settings.value( QStringLiteral( "WSL_Launch/Username" ),
		QStringLiteral( "ubuntu" ) ).toString();
	AQ_Inferno_Companion_Show_Notes( this,
		AQ_Inferno_Companion_Post_Install_Notes( disk, iso, user_hint ) );
	return true;
}

void VM_Wizard_Window::Apply_Intel_MacOS_Profile( bool simulate )
{
	QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
	QString vm_dir = New_VM_Directory( vm_base );

	const bool wants_reims = Selected_Target == QLatin1String( "reimsvgpu" )
		|| Selected_OS_Name.contains( QLatin1String( "Reims" ), Qt::CaseInsensitive )
		|| New_VM->Get_Computer_Type().contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );
	if( wants_reims )
		New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-reimsvgpu" ) );
	const bool is_reims = New_VM->Get_Computer_Type().contains( QLatin1String( "reimsvgpu" ), Qt::CaseInsensitive );

	New_VM->Use_Intel_MacOS_Profile( true );
	if( ! is_reims )
	{
		New_VM->Set_Computer_Type( QStringLiteral( "qemu-system-x86_64" ) );
		New_VM->Set_Video_Card( QStringLiteral( "vmware" ) ); // vmware-svga — HiDPI/4K friendly vs std VGA
	}
	else
	{
		New_VM->Set_Video_Card( Reims_Video_For_Probe( All_Systems ) );
		New_VM->Set_Display_Window_Mode( QStringLiteral( "embedded" ) );
	}
	New_VM->Set_Machine_Type( QStringLiteral( "q35" ) );
	New_VM->Set_CPU_Type( QStringLiteral( "Skylake-Client-v4" ) );
	New_VM->Set_SMP_CPU_Count( is_reims ? 4 : 2 );
	if( New_VM->Get_Memory_Size() < 4096 )
		New_VM->Set_Memory_Size( is_reims ? 8192 : 4096 );
	New_VM->Set_Display_Resolution( QStringLiteral( "native" ) ); // match host; OpenCore patched on start
	New_VM->Use_USB_Hub( true );
	New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
	New_VM->Set_Mouse_USB_Controller( QStringLiteral( "xhci" ) );
	New_VM->Set_Mouse_USB_Version( 0 );
	New_VM->Use_ACPI( true );

	VM::Sound_Cards audio;
	audio.Audio_HDA = true;
	New_VM->Set_Audio_Cards( audio );

	if( New_VM->Get_Network_Cards_Count() > 0 )
	{
		VM_Net_Card card = New_VM->Get_Network_Card( 0 );
		card.Set_Card_Model( QStringLiteral( "virtio-net-pci" ) );
		New_VM->Set_VM_Network_Card( 0, card );
	}

	New_VM->Set_OpenCore_Boot_Path( QDir::toNativeSeparators( AQ_Normalize_File_Path( Edit_Intel_Mac_OpenCore->text() ) ) );
	New_VM->Set_Mac_Recovery_Image_Path( QDir::toNativeSeparators( AQ_Normalize_File_Path( Edit_Intel_Mac_Recovery->text() ) ) );
	New_VM->Set_Apple_SMC_OSK( Edit_Intel_Mac_OSK->text() );
	New_VM->Use_Apple_SMC( ! Edit_Intel_Mac_OSK->text().trimmed().isEmpty() );
	New_VM->Use_Launch_Via_WSL( is_reims || CH_Intel_Mac_Prefer_WSL->isChecked() );

#ifdef Q_OS_WIN32
	if( is_reims || CH_Intel_Mac_Prefer_WSL->isChecked() )
	{
		Settings.setValue( QStringLiteral( "WSL_Launch/Enabled" ), true );
	}
	if( is_reims && ! simulate )
	{
		QString distro = Settings.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
		QString user = Settings.value( QStringLiteral( "WSL_Launch/Username" ), QString() ).toString();
		if( distro.trimmed().isEmpty() || user.trimmed().isEmpty() ||
		    ! WSL_Is_Valid_Username( user ) )
		{
			WSL_Wizard_Window wizard( this );
			if( wizard.exec() == QDialog::Accepted )
			{
				distro = Settings.value( QStringLiteral( "WSL_Launch/Distro" ), QString() ).toString();
			}
		}
		QString status;
		QMessageBox::information( this, tr( "Reims WSL Vulkan" ),
			tr( "Provisioning WSL for Reims vGPU:\n"
			    "AQEMU will ensure Mesa Dozen (dzn) — Vulkan over WSLg D3D12 — "
			    "is installed inside your distro.\n\n"
			    "This is required for every Reims VM (not optional). "
			    "It may take a few minutes (apt)." ) );
		QApplication::setOverrideCursor( Qt::WaitCursor );
		QApplication::processEvents();
		const bool ok = WSL_Ensure_Reims_Vulkan_Stack( distro, &status, true );
		QApplication::restoreOverrideCursor();
		if( ok )
		{
			AQDebug( "VM_Wizard_Window::Apply_Intel_MacOS_Profile", status );
			QMessageBox::information( this, tr( "Reims WSL Vulkan" ),
				tr( "WSL Vulkan is ready for Reims.\n\n%1" ).arg( status ) );
		}
		else
		{
			AQWarning( "VM_Wizard_Window::Apply_Intel_MacOS_Profile", status );
			QMessageBox::warning( this, tr( "Reims WSL Vulkan" ),
				tr( "Could not finish WSL Vulkan provisioning for Reims.\n\n%1\n\n"
				    "The VM was still created — fix Vulkan in WSL before expecting "
				    "accelerated graphics." ).arg( status ) );
		}
	}
#endif

	QString qemu_bin = New_VM->Get_Computer_Type();
	Emulator emul = Get_Default_Emulator();
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	if( bins.contains( qemu_bin ) )
		qemu_bin = bins[ qemu_bin ];
	else if( bins.contains( "qemu-system-x86_64" ) )
		qemu_bin = bins[ "qemu-system-x86_64" ];

	QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "x86_64" ) );
	if( is_reims )
	{
		const QString app = QDir::cleanPath( QCoreApplication::applicationDirPath() );
		const QStringList ovmf4 = QStringList()
			<< ( app + QStringLiteral( "/share/OVMF_CODE_4M.fd" ) )
			<< ( app + QStringLiteral( "/resources/OVMF_CODE_4M.fd" ) )
			<< QDir( app ).absoluteFilePath( QStringLiteral( "../scripts/OSX-KVM/OVMF_CODE_4M.fd" ) )
			<< QDir( app ).absoluteFilePath( QStringLiteral( "../../scripts/OSX-KVM/OVMF_CODE_4M.fd" ) )
			<< QDir( app ).absoluteFilePath( QStringLiteral( "../resources/OVMF_CODE_4M.fd" ) );
		for( const QString &cand : ovmf4 )
		{
			if( QFile::exists( cand ) )
			{
				code = cand;
				break;
			}
		}
	}
	QString vars_dest = vm_dir + vm_base + "_OVMF_VARS.fd";
	New_VM->Use_UEFI( true );
	if( ! code.isEmpty() )
		New_VM->Set_UEFI_CODE_File( code );
	New_VM->Set_UEFI_VARS_File( vars_dest );
	if( ! simulate )
		Prepare_UEFI_VARS_File( vars_dest, qemu_bin, QStringLiteral( "x86_64" ) );

	if( is_reims && ! simulate )
	{
		QString oc = AQ_Normalize_File_Path( New_VM->Get_OpenCore_Boot_Path() );
		if( ! oc.isEmpty() && QFile::exists( oc ) )
		{
			const QString lower = oc.toLower();
			if( lower.endsWith( QLatin1String( ".iso" ) ) )
			{
				QString dest = oc;
				dest.chop( 4 );
				dest += QStringLiteral( "_BOOT.img" );
				dest = vm_dir + vm_base + QStringLiteral( "_OpenCore_BOOT.img" );
				const QString prepared = AQ_Ensure_OpenCore_Boot_With_PartitionDxe( oc, dest );
				if( ! prepared.isEmpty() )
					oc = prepared;
			}
			if( oc.toLower().endsWith( QLatin1String( ".img" ) ) ||
			    oc.toLower().endsWith( QLatin1String( ".raw" ) ) )
			{
				if( ! AQ_Ensure_OpenCore_Reims_GOP( oc ) )
				{
					AQWarning( "VM_Wizard_Window::Apply_Intel_MacOS_Profile",
						QStringLiteral( "Could not inject Reims GOP EFI into %1" ).arg( oc ) );
				}
				else if( oc != New_VM->Get_OpenCore_Boot_Path() )
				{
					New_VM->Set_OpenCore_Boot_Path( QDir::toNativeSeparators( oc ) );
				}
			}
		}
	}

	QList<VM::Boot_Order> boot;
	const QString oc_path = Edit_Intel_Mac_OpenCore->text().trimmed().toLower();
	if( oc_path.endsWith( QLatin1String( ".iso" ) ) )
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_CDROM, VM::Boot_From_HDD );
	else
		VM::Set_Boot_Order_Enabled( boot, VM::Boot_From_HDD );
	New_VM->Set_Boot_Order_List( boot );
}

void VM_Wizard_Window::Apply_AArch64_Generic_Profile( bool simulate )
{
	// Flexible defaults for any aarch64/ARM guest (Linux, BSD, etc.) - not Win11-specific
	if( New_VM->Get_Machine_Type().isEmpty() )
		New_VM->Set_Machine_Type( "virt" );
	
	const QString host_arch = AQ_Get_Host_CPU_Architecture();
	const bool host_is_arm = ( host_arch == QLatin1String( "aarch64" ) );

#ifdef Q_OS_WIN
	const bool use_host_cpu = false;
#else
	const bool use_host_cpu = host_is_arm;
#endif
	if( use_host_cpu )
	{
		New_VM->Set_Machine_Accelerator( VM::KVM );
		New_VM->Set_CPU_Type( QStringLiteral( "host" ) );
	}
	else
	{
		if( ! host_is_arm )
			New_VM->Set_Machine_Accelerator( VM::TCG );
		New_VM->Set_CPU_Type( QStringLiteral( "max" ) );
	}
	
	if( New_VM->Get_Video_Card().isEmpty() || New_VM->Get_Video_Card() == "std" ||
	    New_VM->Get_Video_Card() == "cirrus" || New_VM->Get_Video_Card() == "qxl" )
	{
		New_VM->Set_Video_Card( QStringLiteral( "virtio-gpu-pci" ) );
	}
	
	// VirtIO-friendly defaults; user can change everything in the main window
	New_VM->Use_USB_Hub( true );
	New_VM->Set_Mouse_Type( QStringLiteral( "usb-tablet" ) );
	New_VM->Set_Mouse_USB_Controller( QStringLiteral( "xhci" ) );
	New_VM->Use_VirtIO_RNG( true );
	New_VM->Use_VirtIO_Keyboard( true );
	
	if( New_VM->Get_Network_Cards_Count() > 0 )
	{
		VM_Net_Card card = New_VM->Get_Network_Card( 0 );
		QString model = card.Get_Card_Model();
		if( model.isEmpty() || model == "virtio" || model == "ne2k_pci" )
		{
			card.Set_Card_Model( "virtio-net-pci" );
			New_VM->Set_VM_Network_Card( 0, card );
		}
	}
	
	VM_HDD hda = New_VM->Get_HDA();
	if( hda.Get_Enabled() && ! hda.Get_Native_Mode() )
	{
		VM_Native_Storage_Device native;
		native.Use_File_Path( true );
		native.Set_File_Path( hda.Get_File_Name() );
		native.Use_Interface( true );
		native.Set_Interface( VM::DI_Virtio );
		native.Use_Cache( true );
		native.Set_Cache( "writeback" );
		native.Use_AIO( true );
		native.Set_AIO( "threads" );
		native.Use_Media( true );
		native.Set_Media( VM::DM_Disk );
		hda.Set_Native_Device( native );
		New_VM->Set_HDA( hda );
	}
	
	// UEFI when firmware is available (modern ARM guests)
	Emulator emul = Get_Default_Emulator();
	QMap<QString, QString> bins = emul.Get_Binary_Files();
	QString qemu_bin;
	if( bins.contains( New_VM->Get_Computer_Type() ) )
		qemu_bin = bins[ New_VM->Get_Computer_Type() ];
	else if( bins.contains( "qemu-system-aarch64" ) )
		qemu_bin = bins[ "qemu-system-aarch64" ];
	
	QString code = Find_UEFI_Firmware_CODE( qemu_bin, QStringLiteral( "aarch64" ) );
	if( ! code.isEmpty() )
	{
		QString vm_base = Get_FS_Compatible_VM_Name( ui.Edit_VM_Name->text() );
		QString vm_dir = New_VM_Directory( vm_base );
		QString vars_dest = vm_dir + vm_base + "_VARS.fd";
		New_VM->Use_UEFI( true );
		New_VM->Set_UEFI_CODE_File( code );
		New_VM->Set_UEFI_VARS_File( vars_dest );
		if( ! simulate )
			Prepare_UEFI_VARS_File( vars_dest, qemu_bin, QStringLiteral( "aarch64" ) );
	}
}

QString VM_Wizard_Window::Find_OS_Icon( const QString os_name )
{
	if( os_name.isEmpty() )
	{
		AQError( "QString VM_Wizard_Window::Find_OS_Icon( const QString os_name )",
				 "os_name is Empty!" );
		return "";
	}

	// Find all os icons
	QDir icons_dir( QDir::toNativeSeparators(Settings.value("AQEMU_Data_Folder","").toString() + "/os_icons/") );
	QFileInfoList all_os_icons = icons_dir.entryInfoList( QStringList("*.png"), QDir::Files, QDir::Unsorted );

	QRegExp rex;
	rex.setPatternSyntax( QRegExp::Wildcard );
	rex.setCaseSensitivity( Qt::CaseInsensitive );

	for( int i = 0; i < all_os_icons.count(); i++ )
	{
		rex.setPattern( "*" + all_os_icons[i].baseName() + "*" );

		if( rex.exactMatch(os_name) )
		{
			return all_os_icons[ i ].absoluteFilePath();
		}
	}

	// select os family...

	// TrueNAS / FreeNAS
	if( os_name.contains( "truenas scale", Qt::CaseInsensitive ) )
	{
		QString p = icons_dir.filePath( "debian.png" );
		if( QFile::exists( p ) ) return p;
	}
	if( os_name.contains( "truenas", Qt::CaseInsensitive ) ||
	    os_name.contains( "freenas", Qt::CaseInsensitive ) )
	{
		QString p = icons_dir.filePath( "freebsd.png" );
		if( QFile::exists( p ) ) return p;
	}

	// Linux
	rex.setPattern( "*linux*" );
	if( rex.exactMatch(os_name) )
		return ":/default_linux.png";

	// Windows
	rex.setPattern( "*windows*" );
	if( rex.exactMatch(os_name) )
		return ":/default_windows.png";

	// Apple / macOS / Darwin
	rex.setPattern( "*mac*os*" );
	if( rex.exactMatch(os_name) )
		return ":/default_macos.png";
	rex.setPattern( "*macos*" );
	if( rex.exactMatch(os_name) )
		return ":/default_macos.png";
	rex.setPattern( "*darwin*" );
	if( rex.exactMatch(os_name) )
		return ":/default_macos.png";
	rex.setPattern( "*osx*" );
	if( rex.exactMatch(os_name) )
		return ":/default_macos.png";
	rex.setPattern( "*apple*" );
	if( rex.exactMatch(os_name) )
		return ":/default_macos.png";

	return ":/other.png";
}

void VM_Wizard_Window::on_RB_VM_Template_toggled( bool on )
{
	if( on )
	{
		if( ui.CB_OS_Type->currentIndex() == 0 )
			ui.Button_Next->setEnabled( false );
		else
			ui.Button_Next->setEnabled( true );
	}
}

void VM_Wizard_Window::on_RB_Generate_VM_toggled( bool on )
{
	if( on )
	{
		if( Label_Wizard_Machine && CB_Wizard_Machine )
		{
			Label_Wizard_Machine->setVisible( true );
			CB_Wizard_Machine->setVisible( true );
			Label_Wizard_Machine->setEnabled( true );
			CB_Wizard_Machine->setEnabled( true );
		}
		if( ui.CB_Computer_Type->count() > 0 )
		{
			int defaultIndex = ui.CB_Computer_Type->currentIndex();

			// Guest OS / Platform / Arch already chose a target — honour it (never force 64-bit)
			if( ! Selected_Target.isEmpty() )
			{
				const QString qemu_name = QStringLiteral( "qemu-system-" ) + Selected_Target;
				if( All_Systems.contains( qemu_name ) )
				{
					const QString want = All_Systems[ qemu_name ].System.Caption;
					for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
					{
						if( ui.CB_Computer_Type->itemText( ix ) == want )
						{
							defaultIndex = ix;
							break;
						}
					}
				}
			}
			else if( defaultIndex < 0 )
			{
				// No prior selection: prefer host arch, else first item
				defaultIndex = 0;
				const QString host_arch = AQ_Get_Host_CPU_Architecture();
				for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
				{
					const QString text = ui.CB_Computer_Type->itemText( ix );
					const QString lower = text.toLower();
					if( host_arch == QLatin1String( "aarch64" ) &&
					    ( lower.contains( "aarch64" ) || lower.contains( "arm 64" ) ) )
					{
						defaultIndex = ix;
						break;
					}
					if( host_arch == QLatin1String( "x86_64" ) &&
					    ( lower.contains( "x86_64" ) || text.contains( "64Bit" ) ) )
					{
						defaultIndex = ix;
						break;
					}
				}
			}

			if( defaultIndex >= 0 )
				ui.CB_Computer_Type->setCurrentIndex( defaultIndex );
		}

		if( ui.CB_Computer_Type->currentIndex() == -1 )
			ui.Button_Next->setEnabled( false );
		else
			ui.Button_Next->setEnabled( true );
		Refresh_Wizard_Machine_Combo();
	}
	else if( Label_Wizard_Machine && CB_Wizard_Machine )
	{
		Label_Wizard_Machine->setVisible( false );
		CB_Wizard_Machine->setVisible( false );
	}
}

void VM_Wizard_Window::on_CB_OS_Type_currentIndexChanged( int index )
{
	if( index == 0 )
		ui.Button_Next->setEnabled( false );
	else
		ui.Button_Next->setEnabled( true );
}

void VM_Wizard_Window::on_CB_Computer_Type_currentIndexChanged( int index )
{
	if( index == -1 )
	{
		ui.Button_Next->setEnabled( false );
	}
	else
	{
		ui.Button_Next->setEnabled( true );
		// Keep Selected_Target and hardware devices in sync when user overrides Computer Type.
		// Match the combo UserRole key. Captions can repeat when a probe fallback
		// labels more than one architecture with the same text.
		const QString picked = ui.CB_Computer_Type->currentData( Qt::UserRole ).toString();
		if( ! picked.isEmpty() && All_Systems.contains( picked ) )
		{
			QString qn = All_Systems[ picked ].System.QEMU_Name;
			if( qn.isEmpty() )
				qn = picked;
			Selected_Target = qn;
			Selected_Target.remove( "qemu-system-" );
			QEMU_Probe_Catalog::Merge_Into( All_Systems[ picked ] );
			Current_Devices = &All_Systems[ picked ];
			New_VM->Set_Computer_Type( qn );
		}
		else
		{
			for( QMap<QString, Available_Devices>::const_iterator it = All_Systems.constBegin();
			     it != All_Systems.constEnd(); ++it )
			{
				if( it.value().System.Caption == ui.CB_Computer_Type->currentText() )
				{
					QString qn = it.value().System.QEMU_Name;
					Selected_Target = qn;
					Selected_Target.remove( "qemu-system-" );
					QEMU_Probe_Catalog::Merge_Into( All_Systems[ it.key() ] );
					Current_Devices = &All_Systems[ it.key() ];
					New_VM->Set_Computer_Type( qn );
					break;
				}
			}
		}
		Refresh_Wizard_Machine_Combo();
		if( Devices_Page )
			Refresh_Devices_Page();
		Prefer_Accelerator_For_Target( Selected_Target );
		Update_Guest_Compat_Tip();
	}
}

void VM_Wizard_Window::on_Memory_Size_valueChanged( int value )
{
	int cursorPos = ui.CB_RAM_Size->lineEdit()->cursorPosition();
	
	if( value % 1024 == 0 )
	    ui.CB_RAM_Size->setEditText( QString("%1 GB").arg(value / 1024) );
	else
	    ui.CB_RAM_Size->setEditText( QString("%1 MB").arg(value) );
	
	ui.CB_RAM_Size->lineEdit()->setCursorPosition( cursorPos );
}

void VM_Wizard_Window::on_CB_RAM_Size_editTextChanged( const QString &text )
{
	if( text.isEmpty() )
	    return;
	
	QRegExp rx( "\\s*([\\d]+)\\s*(MB|GB|M|G|)\\s*" ); // like: 512MB or 512
	if( ! rx.exactMatch(text.toUpper()) )
	{
		AQGraphic_Warning( tr("Error"),
						   tr("Cannot convert \"%1\" to memory size!").arg(text) );
		return;
	}
	
	QStringList ramStrings = rx.capturedTexts();
	if( ramStrings.count() != 3 )
	{
		AQGraphic_Warning( tr("Error"),
						   tr("Cannot convert \"%1\" to memory size!").arg(text) );
		return;
	}
	
	bool ok = false;
	int value = ramStrings[1].toInt( &ok, 10 );
	if( ! ok )
	{
		AQGraphic_Warning( tr("Error"),
						   tr("Cannot convert \"%1\" to integer!").arg(ramStrings[1]) );
		return;
	}
	
	if( ramStrings[2] == "MB" || ramStrings[2] == "M" ); // Size in megabytes
	else if( ramStrings[2] == "GB" || ramStrings[2] == "G" ) value *= 1024;
	else
	{
		AQGraphic_Warning( tr("Error"),
						   tr("Cannot convert \"%1\" to size suffix! Valid suffixes: MB, GB").arg(ramStrings[2]) );
		return;
	}
	
	if( value <= 0 )
	{
		AQGraphic_Warning( tr("Error"), tr("Memory size < 0! Valid size is 1 or more") );
		return;
	}
	
	on_TB_Update_Available_RAM_Size_clicked();
	if( (value > ui.Memory_Size->maximum()) &&
		(ui.CH_Remove_RAM_Size_Limitation->isChecked() == false) )
	{
		AQGraphic_Warning( tr("Error"),
						   tr("Your memory size %1 MB > %2 MB - all free RAM on this system!\n"
							  "To setup this value, check \"Remove limitation on maximum amount of memory\".")
						   .arg(value).arg(ui.Memory_Size->maximum()) );
		
		on_Memory_Size_valueChanged( ui.Memory_Size->value() ); // Set valid size
		return;
	}
	
	// All OK. Set memory size
	ui.Memory_Size->setValue( value );
}

void VM_Wizard_Window::on_CH_Remove_RAM_Size_Limitation_stateChanged( int state )
{
	if( state == Qt::Checked )
	{
		ui.Memory_Size->setMaximum( 32768 );
		ui.Label_Available_Free_Memory->setText( "32 GB" );
		Update_RAM_Size_ComboBox( 32768 );
	}
	else
	{
		int allRAM = 0, freeRAM = 0;
		System_Info::Get_Free_Memory_Size( allRAM, freeRAM );
		
		if( allRAM < ui.Memory_Size->value() )
			AQGraphic_Warning( tr("Error"), tr("Current memory size bigger than all existing host memory!\nUsing maximum available size.") );
		
		ui.Memory_Size->setMaximum( allRAM );
		ui.Label_Available_Free_Memory->setText( QString("%1 MB").arg(allRAM) );
		Update_RAM_Size_ComboBox( allRAM );
	}
}

void VM_Wizard_Window::on_TB_Update_Available_RAM_Size_clicked()
{
	int allRAM = 0, freeRAM = 0;
	System_Info::Get_Free_Memory_Size( allRAM, freeRAM );
	ui.TB_Update_Available_RAM_Size->setText( tr("Free memory: %1 MB").arg(freeRAM) );
	
	if( ! ui.CH_Remove_RAM_Size_Limitation->isChecked() )
	{
		ui.Memory_Size->setMaximum( allRAM );
		Update_RAM_Size_ComboBox( allRAM );
	}
}

void VM_Wizard_Window::Update_RAM_Size_ComboBox( int freeRAM )
{
	static int oldRamSize = 0;
	if( freeRAM == oldRamSize ) return;
	else oldRamSize = freeRAM;
	
	QStringList ramSizes;
	ramSizes << "32 MB" << "64 MB" << "128 MB" << "256 MB" << "512 MB"
			 << "1 GB" << "2 GB" << "3 GB" << "4 GB" << "8 GB" << "16 GB" << "32 GB";
	int maxRamIndex = 0;
	if( freeRAM >= 32768 ) maxRamIndex = 12;
	else if( freeRAM >= 16384 ) maxRamIndex = 11;
	else if( freeRAM >= 8192 ) maxRamIndex = 10;
	else if( freeRAM >= 4096 ) maxRamIndex = 9;
	else if( freeRAM >= 3072 ) maxRamIndex = 8;
	else if( freeRAM >= 2048 ) maxRamIndex = 7;
	else if( freeRAM >= 1024 ) maxRamIndex = 6;
	else if( freeRAM >= 512 ) maxRamIndex = 5;
	else if( freeRAM >= 256 ) maxRamIndex = 4;
	else if( freeRAM >= 128 ) maxRamIndex = 3;
	else if( freeRAM >= 64 ) maxRamIndex = 2;
	else if( freeRAM >= 32 ) maxRamIndex = 1;
	else
	{
		AQGraphic_Warning( tr("Error"), tr("Free memory on this system is lower than 32 MB!") );
		return;
	}
	
	if( maxRamIndex > ramSizes.count() )
	{
		AQError( "void VM_Wizard_Window::Update_RAM_Size_ComboBox( int freeRAM )",
				 "maxRamIndex > ramSizes.count()" );
		return;
	}
	
	QString oldText = ui.CB_RAM_Size->currentText();
	
	ui.CB_RAM_Size->clear();
	for( int ix = 0; ix < maxRamIndex; ix++ ) ui.CB_RAM_Size->addItem( ramSizes[ix] );
	
	ui.CB_RAM_Size->setEditText( oldText );
}

void VM_Wizard_Window::on_Edit_VM_Name_textEdited( const QString &text )
{
	if( ui.Edit_VM_Name->text().isEmpty() ) ui.Button_Next->setEnabled( false );
	else ui.Button_Next->setEnabled( true );
}

void VM_Wizard_Window::on_Button_New_HDD_clicked()
{
	Create_HDD_Image_Window Create_HDD_Win( this );
	
	Create_HDD_Win.Set_Image_Size( ui.SB_HDD_Size->value() ); // Set Initial HDA Size
	
	if( Create_HDD_Win.exec() == QDialog::Accepted )
		ui.Edit_HDA_File_Name->setText( Create_HDD_Win.Get_Image_File_Name() );
}

void VM_Wizard_Window::on_Button_Existing_clicked()
{
	QString hddPath = QFileDialog::getOpenFileName( this, tr("Select HDD Image"),
													Get_Last_Dir_Path(ui.Edit_HDA_File_Name->text()),
													tr("All Files (*)") );

	if( ! hddPath.isEmpty() )
		ui.Edit_HDA_File_Name->setText( QDir::toNativeSeparators(hddPath) );
}

void VM_Wizard_Window::Debug_Next()
{
	on_Button_Next_clicked();
}

bool VM_Wizard_Window::Debug_Select_Computer( const QString &qemu_name )
{
	for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
	{
		const QString key = ui.CB_Computer_Type->itemData( ix, Qt::UserRole ).toString();
		const QString text = ui.CB_Computer_Type->itemText( ix );
		if( key.compare( qemu_name, Qt::CaseInsensitive ) == 0 ||
		    text.compare( qemu_name, Qt::CaseInsensitive ) == 0 ||
		    text.contains( QLatin1Char( '(' ) + qemu_name + QLatin1Char( ')' ), Qt::CaseInsensitive ) )
		{
			ui.CB_Computer_Type->setCurrentIndex( ix );
			return true;
		}
	}
	return false;
}

void VM_Wizard_Window::Debug_Back()
{
	on_Button_Back_clicked();
}

bool VM_Wizard_Window::Debug_Choose_Method( const QString &method )
{
	const QString m = method.trimmed().toLower();
	if( m == QLatin1String( "os" ) || m == QLatin1String( "guest" ) )
	{
		if( RB_Method_Guest_OS )
			RB_Method_Guest_OS->setChecked( true );
		return true;
	}
	if( m == QLatin1String( "platform" ) )
	{
		if( RB_Method_Platform )
			RB_Method_Platform->setChecked( true );
		return RB_Method_Platform != nullptr;
	}
	if( m == QLatin1String( "arch" ) || m == QLatin1String( "architecture" ) )
	{
		if( RB_Method_Architecture )
			RB_Method_Architecture->setChecked( true );
		return RB_Method_Architecture != nullptr;
	}
	return false;
}

static void Collect_Tree_Leaves( QTreeWidgetItem *item, QStringList &out )
{
	if( ! item )
		return;
	if( item->childCount() == 0 )
	{
		const QString name = item->text( 0 ).trimmed();
		if( ! name.isEmpty() )
			out << name;
		return;
	}
	for( int i = 0; i < item->childCount(); ++i )
		Collect_Tree_Leaves( item->child( i ), out );
}

QStringList VM_Wizard_Window::Debug_OS_Leaves() const
{
	QStringList out;
	if( ! Tree_OS )
		return out;
	for( int i = 0; i < Tree_OS->topLevelItemCount(); ++i )
		Collect_Tree_Leaves( Tree_OS->topLevelItem( i ), out );
	return out;
}

QStringList VM_Wizard_Window::Debug_Platform_Leaves() const
{
	QStringList out;
	if( ! Tree_Platform )
		return out;
	for( int i = 0; i < Tree_Platform->topLevelItemCount(); ++i )
		Collect_Tree_Leaves( Tree_Platform->topLevelItem( i ), out );
	out.removeAll( tr( "Custom / Advanced setup…" ) );
	return out;
}

QStringList VM_Wizard_Window::Debug_Arch_Names() const
{
	QStringList out;
	if( ! List_Arch )
		return out;
	for( int i = 0; i < List_Arch->count(); ++i )
		out << List_Arch->item( i )->text();
	return out;
}

QStringList VM_Wizard_Window::Debug_Arch_Machine_Leaves() const
{
	QStringList out;
	if( ! Tree_Arch_Machines )
		return out;
	for( int i = 0; i < Tree_Arch_Machines->topLevelItemCount(); ++i )
		Collect_Tree_Leaves( Tree_Arch_Machines->topLevelItem( i ), out );
	return out;
}

bool VM_Wizard_Window::Debug_Select_Platform( const QString &name )
{
	QTreeWidgetItem *leaf = Find_Tree_Leaf( Tree_Platform, name );
	if( ! leaf )
		return false;
	Tree_Platform->setCurrentItem( leaf );
	leaf->setSelected( true );
	return true;
}

bool VM_Wizard_Window::Debug_Select_Arch( const QString &name )
{
	if( ! List_Arch )
		return false;
	const QList<QListWidgetItem*> hits = List_Arch->findItems( name, Qt::MatchExactly );
	if( hits.isEmpty() )
		return false;
	List_Arch->setCurrentItem( hits.first() );
	return true;
}

bool VM_Wizard_Window::Debug_Select_Arch_Machine( const QString &name )
{
	QTreeWidgetItem *leaf = Find_Tree_Leaf( Tree_Arch_Machines, name );
	if( ! leaf )
		return false;
	Tree_Arch_Machines->setCurrentItem( leaf );
	leaf->setSelected( true );
	return true;
}

bool VM_Wizard_Window::Debug_Preview_Finish()
{
	if( ! New_VM )
		return false;
	return Create_New_VM( true );
}

QString VM_Wizard_Window::Debug_Page_Name() const
{
	return ui.Label_Page ? ui.Label_Page->text() : QString();
}

QJsonObject VM_Wizard_Window::Debug_Snapshot() const
{
	QJsonObject o;
	o.insert( QStringLiteral( "page" ), Debug_Page_Name() );
	o.insert( QStringLiteral( "os" ), Selected_OS_Name );
	o.insert( QStringLiteral( "platform" ), Selected_Platform_Name );
	o.insert( QStringLiteral( "arch" ), Selected_Arch_Name );
	o.insert( QStringLiteral( "target" ), Selected_Target );
	o.insert( QStringLiteral( "machine" ), Selected_Machine_Id );
	o.insert( QStringLiteral( "computer_ui" ), ui.CB_Computer_Type->currentText() );
	o.insert( QStringLiteral( "computer_key" ), ui.CB_Computer_Type->currentData( Qt::UserRole ).toString() );
	o.insert( QStringLiteral( "computer_count" ), ui.CB_Computer_Type->count() );
	QJsonArray computers;
	for( int ix = 0; ix < ui.CB_Computer_Type->count(); ++ix )
	{
		QJsonObject row;
		row.insert( QStringLiteral( "i" ), ix );
		row.insert( QStringLiteral( "text" ), ui.CB_Computer_Type->itemText( ix ) );
		row.insert( QStringLiteral( "key" ), ui.CB_Computer_Type->itemData( ix, Qt::UserRole ).toString() );
		computers.append( row );
	}
	o.insert( QStringLiteral( "computers" ), computers );
	o.insert( QStringLiteral( "disk" ), Guest_Disk_Bus );
	o.insert( QStringLiteral( "video" ), Guest_Video_Card );
	o.insert( QStringLiteral( "nic" ), Guest_NIC_Model );
	o.insert( QStringLiteral( "cpu" ), Guest_CPU_Type );
	o.insert( QStringLiteral( "ram_mb" ), Guest_RAM_MB );
	if( CB_Wizard_Machine )
		o.insert( QStringLiteral( "machine_ui" ), CB_Wizard_Machine->currentText() );
	if( New_VM )
	{
		o.insert( QStringLiteral( "vm_computer" ), New_VM->Get_Computer_Type() );
		o.insert( QStringLiteral( "vm_machine" ), New_VM->Get_Machine_Type() );
		o.insert( QStringLiteral( "vm_cpu" ), New_VM->Get_CPU_Type() );
		o.insert( QStringLiteral( "vm_video" ), New_VM->Get_Video_Card() );
		o.insert( QStringLiteral( "uefi" ), New_VM->Use_UEFI() );
		o.insert( QStringLiteral( "firmware" ), New_VM->Use_UEFI() ? QStringLiteral( "uefi" ) : QStringLiteral( "bios" ) );
		if( New_VM->Get_Network_Cards_Count() > 0 )
			o.insert( QStringLiteral( "vm_nic" ), New_VM->Get_Network_Card( 0 ).Get_Card_Model() );
	}
	return o;
}
