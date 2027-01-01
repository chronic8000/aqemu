/****************************************************************************
** Full-window VM session: toolbar + guest display (SPICE preferred, VNC fallback)
****************************************************************************/
#ifndef VM_SESSION_WIDGET_H
#define VM_SESSION_WIDGET_H

#include <QVBoxLayout>
#include <QWidget>
#include <QToolBar>
#include <QAction>
#include <QStackedWidget>
#include <QLabel>
#include <QTimer>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QAbstractAnimation>
#include <QHash>
#include <QJsonArray>
#include <QPoint>
#include <QSet>
#include <QList>
#include <QMenu>
#include <QToolButton>
#include <QThread>
#include <QPointer>
#include <QAtomicInt>
#include <QVariantMap>
#include <QRegularExpression>

#include "VM_Devices.h"
#include "Serial_Console_Window.h"

class Virtual_Machine;
class QMP_Client;
class Spice_View;
class Guest_Display_View;
class Apple_SoC_Button_Pad;

#ifdef VNC_DISPLAY
class MachineView;
#endif

class VM_Session_Widget : public QWidget
{
	Q_OBJECT
	public:
		explicit VM_Session_Widget( QWidget *parent = 0 );
		~VM_Session_Widget();

		void Attach_VM( Virtual_Machine *vm, QMP_Client *qmp,
		                const QString &display_host,
		                int spice_port, int vnc_port,
		                const QString &preferred_backend );
		void Detach();

	signals:
		void Exit_Session_View();
		void Request_Stop();
		void Request_Shutdown();
		void Request_Reset();
		void Request_Pause();
		void Request_Save();
		void Request_Restore_IPSW();

	protected:
		bool eventFilter( QObject *obj, QEvent *event ) override;
		void dragEnterEvent( QDragEnterEvent *event ) override;
		void dropEvent( QDropEvent *event ) override;
		void resizeEvent( QResizeEvent *event ) override;
		void changeEvent( QEvent *event ) override;

	private slots:
		void On_Change_CD();
		void On_Eject_CD();
		void On_Change_FD0();
		void On_Eject_FD0();
		void On_Change_FD1();
		void On_Eject_FD1();
		void On_Paste_Files();
		void On_Copy_To_Guest_Path();
		void On_Copy_From_Guest();
		void On_Insert_Guest_Tools();
		void On_CAD();
		void On_Shift_F10();
		void On_Fullscreen();
		void On_Pause();
		void On_Migrate();
		void On_Save();
		void On_Power_Off();
		void On_Shutdown();
		void On_Reset();
		void On_Exit_View();
		void On_Display_Connected();
		void On_Spice_Fallback_Timeout();
		void On_Display_Disconnected();
		void On_Display_Error( const QString &msg );
		void Try_Connect_Display();
		void Schedule_Display_Connect( int delay_ms );
		bool Tcp_Port_Is_Open( const QString &host, int port, int timeout_ms = 200 ) const;
		void On_Toolbar_Hide_Timeout();
		void On_Toolbar_Show_Timeout();
		void On_QMP_Connected();
		void On_Drive_Poll();
		void On_Block_Stats( const QJsonArray &stats );
		void On_USB_Menu_About_To_Show();
		void On_USB_Device_Toggled( bool checked );
		void On_QMP_Command_Result( int id, const QString &cmd, bool ok, const QString &error_desc, const QJsonObject &raw_reply );
		void On_Serial_Console();
		void On_Restore_IPSW();
		void On_Grab_Mouse();
		void Update_Grab_Mouse_Action();
		void On_Apple_Home();
		void On_Apple_Home_Double();
		void On_Apple_Power();
		void On_Apple_Power_Hold();
		void On_Apple_Vol_Down();
		void On_Apple_Vol_Up();
		void On_Apple_SOS();
		void On_Apple_Ringer();
		void On_Toggle_Button_Pad();
		void On_Apple_More_Buttons();
		void On_Guest_Internet();

	private:
		void Build_Toolbar();
		void Update_Pause_Action();
		QString Pick_Backend( const QString &preferred ) const;
		QAction *Add_Toolbar_Action( const QIcon &icon, const QString &tip, const char *slot );
		void Set_Toolbar_In_Layout();
		void Set_Toolbar_Fullscreen_Overlay();
		void Show_Fullscreen_Toolbar();
		void Hide_Fullscreen_Toolbar();
		void Update_Fullscreen_State();
		void Set_Main_Window_Chrome_Visible( bool visible );
		void Handle_Fullscreen_Mouse( const QPoint &global_pos );
		bool Hot_Zone_Contains_Global( const QPoint &global_pos ) const;
		bool Toolbar_Contains_Global( const QPoint &global_pos ) const;
		QMP_Client *Active_QMP() const;
		bool Change_Medium_Id( const QString &block_id, const QString &path );
		bool Eject_Medium_Id( const QString &block_id );
		void Send_CAD_To_Guest();
		void Send_Monitor( const QString &cmd );
		void Send_Apple_Key( const QString &key_name, int hold_ms = 0 );
		void Send_Apple_Key_Double( const QString &key_name );
		void Send_Apple_SOS_Combo();
		bool Send_Qmp_Key( const QString &qcode, bool down );
		void Update_Apple_Controls_Visibility();
		void Ensure_Button_Pad();
		void Position_Button_Pad();
		void Enable_Boot_Device( VM::Boot_Device type );
		void Apply_Runtime_Boot_Order();
		void Persist_Media_Config();
		void Update_Media_Actions();
		void Set_Drive_Light( QLabel *light, bool loaded, bool active, const QString &tip );
		QLabel *Make_Drive_Light( const QString &letter );
		QString Hmp_Device_Name( const QString &block_id ) const;
		static QString Media_Base_Name( const QString &path );
		void Rebuild_USB_Menu();
		void Start_USB_Host_Scan();
		void Send_Hmp_Command( const QString &cmd );
		QString USB_Instance_Key( const VM_USB &u, int index ) const;
		QString USB_Qemu_Device_Id( const QString &instance_key ) const;
		QString USB_Device_Add_Command( const VM_USB &u, const QString &qemu_id ) const;
		QString USB_Target_Bus() const;
		void Deliver_Files( const QStringList &paths );
		void Confirm_And_Deliver_Files( const QStringList &paths );
		void Start_Guest_Copy( bool to_guest, const QString &host, const QString &guest );

		Virtual_Machine *VM;
		QMP_Client *QMP;
		QVBoxLayout *Main_Layout;
		QToolBar *Toolbar;
		QStackedWidget *Stack;
		QLabel *Placeholder;
		Spice_View *Spice;
#ifdef VNC_DISPLAY
		MachineView *Vnc;
#endif
		QString Host;
		int Spice_Port;
		int Vnc_Port;
		QString Backend;

		QAction *Act_Fullscreen;
		QAction *Act_Pause;
		QAction *Act_Insert_CD;
		QAction *Act_Eject_CD;
		QAction *Act_Insert_FD0;
		QAction *Act_Eject_FD0;
		QAction *Act_Insert_FD1;
		QAction *Act_Eject_FD1;
		QAction *Sep_Floppy;
		QAction *Act_Restore_IPSW;
		QAction *Act_Grab_Mouse;
		QAction *Act_CAD;
		QAction *Act_Shift_F10;
		QAction *Act_Apple_Home;
		QAction *Act_Apple_Power;
		QAction *Act_Apple_Vol_Down;
		QAction *Act_Apple_Vol_Up;
		QAction *Act_Apple_SOS;
		QAction *Act_Apple_More;
		QAction *Act_Button_Pad;
		QAction *Act_Guest_Internet;
		QList<QAction *> Apple_Sep_Actions;
		QToolButton *TB_USB;
		QMenu *Menu_USB;
		QHash<QString, QString> Connected_USB_Ids; // instance key -> qemu device id
		struct Pending_USB_Op {
			QString key;
			QString qemu_id;
			QString label;
			bool checked;
			QPointer<QAction> action;
		};
		QHash<int, Pending_USB_Op> Pending_USB_Ops;
		QSet<int> Paste_Qmp_Ids;
		int Paste_Serial;
		bool Guest_Copy_Busy;
		int Guest_Copy_Epoch;
		QAtomicInt *Guest_Copy_Stop;
		class Guest_File_Channel *File_Channel;
		bool USB_Enum_Busy;
		bool Apple_SOS_Busy;
		quint64 Apple_SOS_Generation;
		QPointer<QThread> USB_Scan_Thread;
		Serial_Console_Window *Serial_Win;
		Apple_SoC_Button_Pad *Button_Pad;

		QLabel *Light_FD0;
		QLabel *Light_FD1;
		QLabel *Light_CD;
		QLabel *Light_HD;
		QTimer *Toolbar_Hide_Timer;
		QTimer *Toolbar_Show_Timer;
		QTimer *Drive_Poll_Timer;
		QTimer *Display_Connect_Timer;
		QTimer *Spice_Fallback_Timer;
		int Display_Connect_Attempts;
		bool Display_Connect_In_Progress;
		QHash<QString, qint64> Last_Drive_IO;
		bool Fullscreen_Active;
		bool Fullscreen_Toolbar_Visible;
		bool Main_Chrome_Hidden;
};

#endif
