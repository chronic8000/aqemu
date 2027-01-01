/****************************************************************************
** Off-by-default local control path for automated AQEMU debugging.
** Enabled only with --debug-control. Normal GUI / CLI users are unchanged.
****************************************************************************/

#ifndef DEBUG_CONTROL_H
#define DEBUG_CONTROL_H

#include <QString>

class AQEMU_Main;

/** True when argv requested --debug-control (checked before docopt). */
bool AQ_Debug_Control_Requested( int argc, char *argv[] );

/** Parse --debug-script / --debug-result from argv. */
void AQ_Debug_Control_Parse_Args( int argc, char *argv[],
                                  QString *script_path,
                                  QString *result_path );

/**
 * Run the control script against a live Main_Window.
 * Writes a JSON result file and returns a process exit code.
 */
int AQ_Debug_Control_Run( AQEMU_Main *main_app,
                          const QString &script_path,
                          const QString &result_path );

/** True while the control runner owns the process. */
bool AQ_Debug_Control_Active();
void AQ_Debug_Control_Set_Active( bool on );

#endif
