#ifdef DEBUG
#include "AgentWebViewTest.hpp"
#include "../app/App.hpp"
#include "../common/WebViewDialog.hpp"
#include "../common/LiveRegion.hpp"
#include "nlohmann/json.hpp"
#include <wx/webview.h>
#include <wx/dynlib.h>
#include <wx/timer.h>
#include <wx/msw/wrapwin.h>
#include <oleauto.h>

enum { ID_FOCUS_SWITCH = wxID_HIGHEST + 1, ID_FOCUS_PROMPT, ID_FOCUS_PAGE, ID_SEND_LATER };
enum { ANNOUNCE_NATIVE_POLITE, ANNOUNCE_NATIVE_ASSERTIVE, ANNOUNCE_UIA, ANNOUNCE_ARIA_NOTIFY, ANNOUNCE_ARIA_LIVE, ANNOUNCE_NONE };

static const char* PAGE = R"HTML(<!DOCTYPE html>
<html lang="fr"><head><meta charset="utf-8"><meta http-equiv="X-UA-Compatible" content="IE=edge">
<title>Conversation</title>
<style>
body { font-family: sans-serif; margin: 1em; }
pre { background: #eee; padding: 0.5em; overflow: auto; }
table { border-collapse: collapse; } td, th { border: 1px solid #888; padding: 0.3em; }
#live { position: absolute; width: 1px; height: 1px; overflow: hidden; clip: rect(0,0,0,0); }
</style></head>
<body><h1>Conversation de test</h1><div id="messages"></div><div id="live" aria-live="polite"></div></body></html>)HTML";

// Installed once the page is loaded. Keys pressed in Edge never reach wxWidgets, so the page has to report them.
// Edge: window.wx.postMessage; IE has no script messages, so a navigation to ngpad:xxx is started, and vetoed on the C++ side.
static const char* SCRIPT = R"JS((function(){
if (!document.getElementById('messages')) return '0';
if (window.ngpad) return '1';
var n = window.ngpad = { tabExit: true };
var edge = !!(window.chrome && window.chrome.webview);
function post (s) {
if (edge) window.chrome.webview.postMessage(s);
else location.href = 'ngpad:' + s;
}
n.add = function (html) {
var d = document.createElement('div');
d.className = 'message';
d.innerHTML = html;
document.getElementById('messages').appendChild(d);
};
n.removeLast = function () {
var m = document.getElementById('messages');
if (m.lastChild) m.removeChild(m.lastChild);
};
n.notify = function (s) {
if (document.ariaNotify) document.ariaNotify(s);
else post('unsupported');
};
n.say = function (s) {
var l = document.getElementById('live');
l.textContent = '';
setTimeout(function(){ l.textContent = s; }, 50);
};
document.addEventListener('keydown', function (e) {
var k = e.keyCode, cmd = null;
if (edge && k==117 && !e.ctrlKey && !e.altKey) cmd = 'prompt';
else if (edge && e.ctrlKey && !e.altKey && !e.shiftKey && k==49) cmd = 'prompt';
else if (edge && ((e.ctrlKey && !e.altKey && k==51) || (e.altKey && !e.ctrlKey && k==53))) cmd = 'later';
else if (k==9 && !e.ctrlKey && !e.altKey && n.tabExit) {
var f = document.querySelectorAll('a[href], button, input, select, textarea, [tabindex="0"]');
var a = document.activeElement;
if (!f.length) cmd = e.shiftKey? 'previous' : 'next';
else if (e.shiftKey && (!a || a==document.body || a==f[0])) cmd = 'previous';
else if (!e.shiftKey && a==f[f.length-1]) cmd = 'next';
}
if (cmd) { e.preventDefault(); post(cmd); }
}, true);
if (edge) {
window.addEventListener('focus', function(){ post('focus'); });
post('ready');
if (document.hasFocus()) post('focus');
}
return '1';
})())JS";

static const char* FAKE_ANSWER = R"HTML(<p>Voici une réponse factice avec du <strong>gras</strong>, du <code>code en ligne</code> et un <a href="https://www.wxwidgets.org/">lien</a>.</p>
<h3>Une liste</h3>
<ul><li>Premier élément</li><li>Deuxième élément<ul><li>Sous-élément</li></ul></li><li>Troisième élément</li></ul>
<h3>Un tableau</h3>
<table><thead><tr><th>Outil</th><th>Permission</th></tr></thead>
<tbody><tr><td>read_file</td><td>allow</td></tr><tr><td>write_file</td><td>ask</td></tr></tbody></table>
<h3>Du code</h3>
<pre><code>int main () {
  return 0;
}</code></pre>
<p>Fin de la réponse.</p>)HTML";

static wxString EscapeHtml (wxString s) {
s.Replace("&", "&amp;");
s.Replace("<", "&lt;");
s.Replace(">", "&gt;");
s.Replace("\n", "<br>");
return s;
}

static wxString JsString (const wxString& s) {
return U(nlohmann::json(U(s)).dump(-1, ' ', true));
}

// Native UI Automation notification (Windows 10 1709 and later). Looked up at runtime: MinGW has no import library for it.
static bool RaiseUiaNotification (HWND hwnd, const wxString& text) {
typedef HRESULT (WINAPI *HostProviderFunc)(HWND, IUnknown**);
typedef HRESULT (WINAPI *NotificationFunc)(IUnknown*, int, int, BSTR, BSTR);
static HMODULE dll = LoadLibraryW(L"uiautomationcore.dll");
if (!dll) return false;
static auto hostProvider = reinterpret_cast<HostProviderFunc>(reinterpret_cast<void*>(GetProcAddress(dll, "UiaHostProviderFromHwnd")));
static auto notify = reinterpret_cast<NotificationFunc>(reinterpret_cast<void*>(GetProcAddress(dll, "UiaRaiseNotificationEvent")));
if (!hostProvider || !notify) return false;
IUnknown* provider = nullptr;
if (FAILED(hostProvider(hwnd, &provider)) || !provider) return false;
BSTR str = SysAllocString(text.wc_str()), id = SysAllocString(L"NGPadAgent");
HRESULT hr = notify(provider, 4 /* Other */, 2 /* All */, str, id);
SysFreeString(str);
SysFreeString(id);
provider->Release();
return SUCCEEDED(hr);
}

class AgentWebViewTest: public wxDialog {
bool edge, ready = false;
int count = 0;
wxWebView* webview = nullptr;
wxTextCtrl* prompt = nullptr;
wxChoice* announce = nullptr;
wxCheckBox* tabExit = nullptr;
wxStaticText *livePolite = nullptr, *liveAssertive = nullptr;
wxButton* closeButton = nullptr;
wxWindow* lastFocus = nullptr;
wxTimer timer;
wxString delayedPrompt;

void Run (const wxString& js) {
if (!ready) { wxBell(); return; }
// The synchronous version runs a nested event loop with Edge, and is the only one available with IE
if (edge) webview->RunScriptAsync(js);
else webview->RunScript(js);
}

void InstallScript () {
if (ready) return;
if (edge) webview->RunScriptAsync(SCRIPT); // The page answers with the message "ready"
else {
wxString result;
if (webview->RunScript(SCRIPT, &result) && result=="1") OnReady();
}}

void OnReady () {
if (ready) return;
ready = true;
ApplyOptions();
AddExchange(U("Bonjour"), false);
}

void ApplyOptions () {
if (!ready) return;
Run(wxString("ngpad.tabExit = ") + (tabExit->GetValue()? "true" : "false") + ";");
}

void AddExchange (const wxString& text, bool say = true) {
if (!ready) { wxBell(); return; }
++count;
Run("ngpad.add(" + JsString(U("<h2>Vous, message ") + wxString::Format("%d</h2><p>", count) + EscapeHtml(text) + "</p>") + ");");
Run("ngpad.add(" + JsString(U("<h2>Assistant, réponse ") + wxString::Format("%d</h2>", count) + U(FAKE_ANSWER)) + ");");
if (!say) return;
wxString msg = U("Réponse ") + wxString::Format("%d", count) + U(" reçue");
Beep(1000, 60); // So that a message which arrives without being announced can still be noticed
switch(announce->GetSelection()){
case ANNOUNCE_NATIVE_POLITE: SayNative(livePolite, msg); break;
case ANNOUNCE_NATIVE_ASSERTIVE: SayNative(liveAssertive, msg); break;
case ANNOUNCE_UIA: if (!RaiseUiaNotification((HWND)GetHandle(), msg)) OnUnsupported(); break;
case ANNOUNCE_ARIA_NOTIFY: Run("ngpad.notify(" + JsString(msg) + ");"); break;
case ANNOUNCE_ARIA_LIVE: Run("ngpad.say(" + JsString(msg) + ");"); break;
default: break;
}}

void SayNative (wxStaticText* region, const wxString& msg) {
region->SetLabel(msg);
LiveRegionUpdated(region);
}

void OnUnsupported () { wxMessageBox(U("Ce mode d'annonce n'est pas disponible ici."), GetTitle(), wxICON_WARNING | wxOK, this); }

wxString TakePrompt () {
wxString text = prompt->GetValue();
prompt->Clear();
return text.empty()? U("(message vide)") : text;
}

void Send () { AddExchange(TakePrompt()); }

void SendLater () {
if (timer.IsRunning()) { wxBell(); return; }
delayedPrompt = TakePrompt();
timer.StartOnce(5000);
}

void FocusWindow (wxWindow* win) {
if (win!=webview) { win->SetFocus(); return; }
bool already = webview->HasFocus();
webview->SetFocus();
if (!edge) {
// IE leaves the focus on the host window: the page only gets it if its own window is focused directly
HWND page = nullptr;
EnumChildWindows((HWND)webview->GetHandle(), [](HWND h, LPARAM p)->BOOL {
wchar_t name[64] = L"";
GetClassNameW(h, name, 64);
if (wcscmp(name, L"Internet Explorer_Server")) return TRUE;
*reinterpret_cast<HWND*>(p) = h;
return FALSE;
}, reinterpret_cast<LPARAM>(&page));
if (page) ::SetFocus(page);
}
// Edge only takes the focus when the host window receives wxEVT_SET_FOCUS, which doesn't happen if it had it already
if (edge && already) {
wxFocusEvent e(wxEVT_SET_FOCUS, webview->GetId());
webview->GetEventHandler()->ProcessEvent(e);
}}

bool PageHasFocus () {
// wxWidgets isn't told when the focus enters the windows of IE by a mouse click
return lastFocus==webview || IsChild((HWND)webview->GetHandle(), ::GetFocus());
}

void SwitchPane () { FocusWindow(PageHasFocus()? static_cast<wxWindow*>(prompt) : webview); }

// Command sent by the page. Called outside of the web view event.
void OnPageCommand (const wxString& cmd) {
if (cmd=="ready") OnReady();
else if (cmd=="focus") lastFocus = webview;
else if (cmd=="prompt" || cmd=="next") FocusWindow(prompt);
else if (cmd=="later") SendLater();
else if (cmd=="unsupported") OnUnsupported();
else if (cmd=="previous") FocusWindow(closeButton);
}

void OnNavigating (wxWebViewEvent& e) {
wxString url = e.GetURL(), cmd;
if (url.StartsWith("ngpad:", &cmd)) {
e.Veto();
CallAfter([this, cmd](){ OnPageCommand(cmd); });
}
else if (url.StartsWith("http")) {
e.Veto();
wxLaunchDefaultBrowser(url);
}}

public:
AgentWebViewTest (wxWindow* parent, bool edge):
wxDialog(parent, wxID_ANY, U(edge? "Test vue web Edge" : "Test vue web IE"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMINIMIZE_BOX | wxMAXIMIZE_BOX | wxDIALOG_NO_PARENT),
edge(edge)
{
auto sizer = new wxBoxSizer(wxVERTICAL);
webview = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxDefaultSize, edge? wxWebViewBackendEdge : wxWebViewBackendIE);
sizer->Add(webview, 1, wxEXPAND);

sizer->Add(new wxStaticText(this, wxID_ANY, U("&Prompt (Maj+Entrée pour envoyer) :")), 0, wxLEFT | wxRIGHT | wxTOP, 5);
prompt = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(-1, 90)), wxTE_MULTILINE);
sizer->Add(prompt, 0, wxALL | wxEXPAND, 5);

auto row = new wxBoxSizer(wxHORIZONTAL);
auto send = new wxButton(this, wxID_ANY, U("&Envoyer"));
auto sendLater = new wxButton(this, wxID_ANY, U("Envoyer, réponse dans &5 secondes"));
auto remove = new wxButton(this, wxID_ANY, U("&Retirer le dernier message"));
for (auto btn: { send, sendLater, remove }) row->Add(btn, 0, wxALL, 5);
sizer->Add(row);

row = new wxBoxSizer(wxHORIZONTAL);
row->Add(new wxStaticText(this, wxID_ANY, U("&Annonce des réponses :")), 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
wxArrayString modes;
modes.push_back(U("Zone live native de cette fenêtre, polie"));
modes.push_back(U("Zone live native de cette fenêtre, assertive"));
modes.push_back(U("Notification UI Automation native"));
modes.push_back(U("ariaNotify dans la page"));
modes.push_back(U("Région aria-live cachée dans la page"));
modes.push_back(U("Aucune"));
announce = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, modes);
announce->SetSelection(ANNOUNCE_NATIVE_POLITE);
row->Add(announce, 0, wxALL, 5);
tabExit = new wxCheckBox(this, wxID_ANY, U("&Tab sort de la page (script)"));
tabExit->SetValue(true);
row->Add(tabExit, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
closeButton = new wxButton(this, wxID_CLOSE, U("Fer&mer"));
row->Add(closeButton, 0, wxALL, 5);
sizer->Add(row);
SetSizer(sizer);
// Same as App::SayText, but in this window
for (auto region: { &livePolite, &liveAssertive }) {
*region = new wxStaticText(this, wxID_ANY, wxEmptyString, wxPoint(0, 0), wxSize(1, 1));
(*region)->Hide();
SetLiveRegion(*region, region==&livePolite? LIVE_REGION_POLITE : LIVE_REGION_ASSERTIVE);
}
SetSize(FromDIP(wxSize(900, 700)));
CentreOnScreen();

wxAcceleratorEntry accelerators[] = {
{ wxACCEL_NORMAL, WXK_F6, ID_FOCUS_SWITCH },
{ wxACCEL_CTRL, '1', ID_FOCUS_PROMPT },
{ wxACCEL_CTRL, '2', ID_FOCUS_PAGE },
{ wxACCEL_CTRL, '3', ID_SEND_LATER }
};
SetAcceleratorTable(wxAcceleratorTable(4, accelerators));
SetEscapeId(wxID_NONE);

Bind(wxEVT_MENU, [this](wxCommandEvent&){ SwitchPane(); }, ID_FOCUS_SWITCH);
Bind(wxEVT_MENU, [this](wxCommandEvent&){ FocusWindow(prompt); }, ID_FOCUS_PROMPT);
Bind(wxEVT_MENU, [this](wxCommandEvent&){ FocusWindow(webview); }, ID_FOCUS_PAGE);
Bind(wxEVT_MENU, [this](wxCommandEvent&){ SendLater(); }, ID_SEND_LATER);
Bind(wxEVT_CHILD_FOCUS, [this](wxChildFocusEvent& e){
if (e.GetWindow() && e.GetWindow()!=this) lastFocus = e.GetWindow();
e.Skip();
});
Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&){ timer.Stop(); Destroy(); });
Bind(wxEVT_TIMER, [this](wxTimerEvent&){ AddExchange(delayedPrompt); });
timer.SetOwner(this);
prompt->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e){
if (e.GetKeyCode()==WXK_RETURN && e.GetModifiers()==wxMOD_SHIFT) Send();
else e.Skip();
});
send->Bind(wxEVT_BUTTON, [this](wxCommandEvent&){ Send(); });
sendLater->Bind(wxEVT_BUTTON, [this](wxCommandEvent&){ SendLater(); });
remove->Bind(wxEVT_BUTTON, [this](wxCommandEvent&){ Run("ngpad.removeLast();"); });
announce->Bind(wxEVT_CHOICE, [this](wxCommandEvent&){ ApplyOptions(); });
tabExit->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&){ ApplyOptions(); });
closeButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&){ Close(); });
webview->Bind(wxEVT_WEBVIEW_NAVIGATING, &AgentWebViewTest::OnNavigating, this);
webview->Bind(wxEVT_WEBVIEW_LOADED, [this](wxWebViewEvent&){ CallAfter([this](){ InstallScript(); }); });
webview->Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, [this](wxWebViewEvent& e){
wxString cmd = e.GetString();
CallAfter([this, cmd](){ OnPageCommand(cmd); });
});
if (edge) webview->AddScriptMessageHandler("wx");
webview->SetPage(U(PAGE), "about:blank");
prompt->SetFocus();
}
};

void OpenAgentWebViewTest (wxWindow* parent, bool edge) {
if (edge) {
// Loaded by full path from its own directory: next to the executable, it would make Edge the default backend of WebViewDialog.
// wxWidgets then finds the module already in memory. Never freed.
static wxDynamicLibrary loader;
if (!loader.IsLoaded()) {
wxLogNull logNull;
loader.Load(wxGetApp().GetAppDir() + "/webview2/WebView2Loader.dll", wxDL_VERBATIM);
}
if (!wxWebView::IsBackendAvailable(wxWebViewBackendEdge)) {
wxMessageBox(U("Edge n'est pas disponible : webview2/WebView2Loader.dll ou le runtime WebView2 manque."), U("Test vue web"), wxICON_ERROR | wxOK, parent);
return;
}}
else WebViewDialog::initialize();
(new AgentWebViewTest(parent, edge))->Show();
}

#endif
