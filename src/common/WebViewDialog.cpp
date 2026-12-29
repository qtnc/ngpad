#include "WebViewDialog.hpp"
#include "wx/webview.h"
#include <wx/uiaction.h>
#include <wx/filename.h>
#include <wx/filesys.h>
#include <wx/uri.h>
#ifdef __WIN32
#include "wx/msw/webview_ie.h"
#endif

extern unsigned long long mtime ();

bool WebViewDialog::initialized = false;

// Keys pressed in Edge never reach wxWidgets: the page has to report them.
// Only the main page can send messages to the application, so frames go through it.
static const char* EDGE_KEYS = R"JS((function(){
var main = window===window.top;
document.addEventListener('keydown', function(e){
if (e.altKey || e.shiftKey || e.metaKey) return;
var command = !e.ctrlKey && e.key=='Escape'? 'close' : e.ctrlKey && (e.key=='n' || e.key=='N')? 'browser' : null;
if (!command) return;
e.preventDefault();
e.stopImmediatePropagation();
if (main) window.chrome.webview.postMessage(command);
else window.top.postMessage({ ngpad: command }, '*');
}, true);
if (main) window.addEventListener('message', function(e){
if (e.data && e.data.ngpad) window.chrome.webview.postMessage(e.data.ngpad);
});
})();)JS";

void WebViewDialog::initialize () {
if (initialized) return;
#ifdef __WIN32
wxWebViewIE::MSWSetEmulationLevel(wxWEBVIEWIE_EMU_IE11);
#endif
initialized=true;
}

bool WebViewDialog::IsEdgeAvailable () {
#ifdef __WIN32
// An error would be shown if the runtime is missing
wxLogNull logNull;
return wxWebView::IsBackendAvailable(wxWebViewBackendEdge);
#else
return false;
#endif
}

// Edge is created in the background, and wxWidgets crashes if the view is destroyed before the end of it.
// In this case, the view is kept hidden until then.
void WebViewDialog::DestroyWebView (wxWebView* webview, bool edge) {
if (!edge || webview->GetNativeBackend()) {
webview->Destroy();
return;
}
// What was bound to it may use its parent, which is about to disappear. Events now only go to the holder.
webview->SetEvtHandlerEnabled(false);
auto holder = new wxFrame(nullptr, wxID_ANY, "");
auto destroy = [holder](wxWebViewEvent&){ holder->Destroy(); };
holder->Bind(wxEVT_WEBVIEW_CREATED, destroy);
holder->Bind(wxEVT_WEBVIEW_ERROR, destroy);
if (auto sizer = webview->GetContainingSizer()) sizer->Detach(webview);
webview->Hide();
webview->Reparent(holder);
}

// Unlike IE, Edge only accepts complete addresses
static wxString CompleteURL (const wxString& url) {
if (wxFileName::Exists(url)) {
wxFileName file(url);
file.MakeAbsolute();
return wxFileSystem::FileNameToURL(file);
}
if (url.empty() || wxURI(url).HasScheme()) return url;
return "http://" + url;
}

WebViewDialog::WebViewDialog (wxWindow* parent, const wxString& initialURL):
wxDialog(parent, wxID_ANY, "WebViewDialog", wxDefaultPosition, wxDefaultSize, wxCAPTION | wxRESIZE_BORDER | wxSYSTEM_MENU | wxCLOSE_BOX)
{
curURL = initialURL;
magicClicked=false;
initialize();
edge = IsEdgeAvailable();
#ifdef __WIN32
webview = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxSize(640, 480), edge? wxWebViewBackendEdge : wxWebViewBackendIE);
#else
webview = wxWebView::New(this, wxID_ANY, "about:blank", wxDefaultPosition, wxSize(640, 480), wxWebViewBackendDefault);
#endif
webview->EnableContextMenu(false);
if (edge) {
webview->AddScriptMessageHandler("wx");
webview->AddUserScript(EDGE_KEYS);
webview->Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, [this](wxWebViewEvent& e){
wxString command = e.GetString();
// The dialog can't be closed from here
CallAfter([this, command](){
if (command=="close" && IsModal()) EndModal(wxOK);
else if (command=="browser") wxLaunchDefaultBrowser(curURL, wxBROWSER_NEW_WINDOW);
});
});
}
SetPage("<html><h1>Loading...</h1></html>");

auto sizer = new wxBoxSizer(wxVERTICAL);
sizer->Add(webview, 1, wxEXPAND);

Bind(wxEVT_INIT_DIALOG, &WebViewDialog::OnInitDialog, this);
Bind(wxEVT_ACTIVATE, &WebViewDialog::OnActivate, this);
webview->Bind(wxEVT_WEBVIEW_TITLE_CHANGED, &WebViewDialog::OnTitleChanged, this);
webview->Bind(wxEVT_WEBVIEW_NEWWINDOW, &WebViewDialog::OnNewWindow, this);
webview->Bind(wxEVT_WEBVIEW_NAVIGATING, &WebViewDialog::OnNavigating, this);
webview->Bind(wxEVT_WEBVIEW_LOADED, &WebViewDialog::OnDocumentLoaded, this);
webview->Bind(wxEVT_CHAR_HOOK, &WebViewDialog::OnWebviewCharHook, this);
if (initialURL[0]=='<') SetPage(initialURL);
else LoadURL(initialURL); 
SetSizerAndFit(sizer);
webview->SetFocus();
}

WebViewDialog::~WebViewDialog () {
DestroyWebView(webview, edge);
}

void WebViewDialog::SetPage (const wxString& str) {
curURL = "about:blank";
webview->SetPage(str, curURL);
}

void WebViewDialog::LoadURL (const wxString& url) {
curURL = edge? CompleteURL(url) : url;
webview->LoadURL(curURL);
}

// JAWS can't read a page in IE before a click in it
void WebViewDialog::DoMagicClick () {
if (edge || magicClicked) return;
webview->SetFocus();
wxUIActionSimulator bot;
auto position = webview->GetPosition();
auto size = webview->GetSize();
position = webview->ClientToScreen(position);
position.x += 10; position.y += 10;
bot.MouseMove(position);
bot.MouseClick();
magicClicked=true;
}

void WebViewDialog::Open (wxWindow* parent, const wxString& url) {
WebViewDialog wd(parent, url);
wd.ShowModal();
}

void WebViewDialog:: OnWebviewCharHook (wxKeyEvent& e) {
if (e.GetModifiers()==0 && e.GetKeyCode()==WXK_ESCAPE) EndModal(wxOK);
if (e.GetModifiers()==wxMOD_CONTROL && e.GetKeyCode()=='N') wxLaunchDefaultBrowser(curURL, wxBROWSER_NEW_WINDOW);
e.Skip();
}

void WebViewDialog:: OnTitleChanged (wxWebViewEvent& e) {
SetTitle(e.GetString());
}

void WebViewDialog:: OnNewWindow (wxWebViewEvent& e) {
OnURLClicked(e.GetURL(), true);
// Otherwise Edge would also create a new view for it
e.Veto();
}

void WebViewDialog:: OnNavigating (wxWebViewEvent& e) {
// Only Edge tells whether it is a frame inside of the page
if (edge && !e.IsTargetMainFrame()) return;
OnURLClicked(e.GetURL(), false); 
loadTime=mtime(); 
}

void WebViewDialog:: OnDocumentLoaded (wxWebViewEvent& e) {
curURL = e.GetURL();
}

void WebViewDialog::OnInitDialog (wxInitDialogEvent& e) {
DoMagicClick();  
e.Skip();
}

void WebViewDialog:: OnActivate (wxActivateEvent& e) {
if (e.GetActive()) {
DoMagicClick(); 
}
else {
magicClicked=false;  
}
e.Skip(); 
}

void WebViewDialog::OnURLClicked (const wxString& url, bool newWindow) {
if (newWindow) wxLaunchDefaultBrowser(url, wxBROWSER_NEW_WINDOW);
else curURL = url;
}
