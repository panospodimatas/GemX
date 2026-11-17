/* Activity's words, English (the default pack); nrc makes them C.  Each other language is a .po,
 * po/LL.po (msgid the key below), made into its pack by the build (tools/msgpo.py, D19).  The ones
 * with % are formats. */

TXT_ACTIVITY        Activity

/* the menus */
TXT_FILE            File
TXT_PROCESS         Process
TXT_QUIT            Quit
TXT_QUIT_PROC       Quit process...
TXT_FORCE_PROC      Force quit process...
TXT_FIND            Find

/* the window */
TXT_FILTER          Find:
TXT_COL_NAME        Process
TXT_COL_PID         PID
TXT_COL_CPU         % CPU
TXT_COL_MEM         Memory
TXT_COL_THREADS     Threads
TXT_QUIT_BUTTON     Quit
TXT_FORCE_BUTTON    Force quit
TXT_SUMMARY         CPU %d%%  -  memory %s of %s  -  %d processes  -  up %s
TXT_QUIT_ASK        Quit "%s" (%d)? It is asked to end, and may save what it has first.
TXT_FORCE_ASK       Force "%s" (%d) to quit? It ends at once: what it has not saved is lost.
TXT_CANCEL          Cancel
TXT_OK              OK
TXT_NOT_ENDED       %s (%d) could not be ended: %s
