#ifndef _____AGENT_WEB_VIEW_HPP
#define _____AGENT_WEB_VIEW_HPP
#include "../common/wxUtils.hpp"
#include "nlohmann/json.hpp"
#include <wx/accel.h>
#include<string>
#include<vector>

// What happens in the page. Always called from the event loop, never while the web view is processing an event.
struct AgentWebViewListener {
// One of the keys of the table given to SetShortcuts, pressed while the page has the focus
virtual void OnPageShortcut (int id) = 0;
// Context menu, at a position relative to the web view. entry: the one under the mouse, or AgentTranscript::NONE:
// from the keyboard, it is unknown, as the page isn't told where the reading cursor of the screen reader is.
virtual void OnPageMenu (size_t entry, const wxString& selection, const wxPoint& pos) = 0;
virtual void OnPageFocus () = 0;
// Tab after the last link, or Shift+Tab before the first one
virtual void OnPageLeave (bool forward) = 0;
// Copy button of an entry
virtual void OnPageCopy (size_t entry) = 0;
};

// Shows the journal of a conversation (AgentTranscript) in a web page. Entries are designated by their number.
// The page is loaded once, then modified by scripts, so that the reading position of screen readers is kept.
// Edge (WebView2) is used if it is available, IE otherwise.
class AgentWebView {
private:
AgentWebViewListener* listener;
class wxWebView* webview;
bool edge, ready = false, clicked = false;
std::vector<wxString> queue; // Scripts waiting for the page to be ready
std::vector<wxAcceleratorEntry> shortcuts; // Only used with IE

void Run (const wxString& script);
// The result is only available with IE
bool Execute (const wxString& script, wxString* result = nullptr);
void OnMessage (const nlohmann::json& message);
void OpenLink (const wxString& url, const wxString& text);

// Only for IE
void InitIE ();
void ReadMessages ();
void FocusPage ();
void ClickPage ();

public:
AgentWebView (wxWindow* parent, AgentWebViewListener* listener);
~AgentWebView ();
AgentWebView (const AgentWebView&) = delete;
AgentWebView& operator= (const AgentWebView&) = delete;
wxWindow* GetWindow () const;

void SetShortcuts (const std::vector<wxAcceleratorEntry>& shortcuts);
// Entries of the journal must be shown in order, each one once
void ShowEntry (const nlohmann::json& entry);
// Show the beginning of an answer being received, after the last entry, or complete it. Only what changes is modified in the page.
// It isn't an entry: the next one shown takes its place if it is written by the model, otherwise it is removed.
void ShowPartialAnswer (const std::string& text);
// Replace everything by the given entries
void ShowTranscript (const nlohmann::json& entries);
// Remove the entry of the given number and all the following ones
void TruncateFrom (size_t index);
void Reset ();
bool HasFocus () const;
void Focus ();
void SelectAll ();
};

#endif
