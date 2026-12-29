#ifndef _____UIA_NOTIFICATION_HPP
#define _____UIA_NOTIFICATION_HPP
#include "wxUtils.hpp"

// All these functions must be called from the main thread
#ifdef __WIN32
// Let screen readers know that this application sends UI Automation notifications.
// To be called at startup, as notifications sent right after may be lost, and again each time the application is activated:
// a screen reader started in the meantime wouldn't receive anything otherwise.
void EnableUiaNotifications ();
// Make screen readers say some text, whatever control has the focus, by raising an UI Automation notification.
// It is sent from the active window of the application, or from fallback if there is none (application in background).
// Return false if not supported (before Windows 10 1709).
bool RaiseUiaNotification (wxWindow* fallback, const wxString& text, bool interrupt = false);
#else
inline void EnableUiaNotifications () {}
inline bool RaiseUiaNotification (wxWindow* fallback, const wxString& text, bool interrupt = false) { return false; }
#endif

#endif
