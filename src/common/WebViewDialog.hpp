#ifndef ___WEBVIEWPOPUP___1
#define ___WEBVIEWPOPUP___1
#include "wxUtils.hpp"
#include<memory>
#include<cstdint>

struct WebViewDialog: wxDialog {
static bool initialized;
struct wxWebView* webview;
bool edge;
uint64_t loadTime;
bool magicClicked;
wxString curURL;

WebViewDialog  (wxWindow* parent, const wxString& initialURL = "about:blank");
~WebViewDialog ();
void SetPage (const wxString& html);
void LoadURL (const wxString& url);
void DoMagicClick ();

void OnURLClicked (const wxString& url, bool newWindow);
void OnActivate (wxActivateEvent& e);
void OnInitDialog (wxInitDialogEvent& e);
void OnDocumentLoaded (struct wxWebViewEvent& e);
void OnNavigating (wxWebViewEvent& e);
void OnTitleChanged (wxWebViewEvent& e);
void OnNewWindow (wxWebViewEvent& e);
void OnWebviewCharHook (wxKeyEvent& e);

static void initialize ();
// Edge needs WebView2Loader.dll and the WebView2 runtime; IE is used otherwise
static bool IsEdgeAvailable ();
// Must be used instead of Destroy, and before the destruction of its parent
static void DestroyWebView (wxWebView* webview, bool edge);
static void Open (wxWindow* parent, const wxString& url);
};

#endif
