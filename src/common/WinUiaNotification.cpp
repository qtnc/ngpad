#ifdef __WIN32
#include "UiaNotification.hpp"
#include <wx/window.h>
#include <wx/msw/wrapwin.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <atomic>

typedef HRESULT (WINAPI *HostProviderFunc)(HWND, IRawElementProviderSimple**);
typedef HRESULT (WINAPI *NotificationFunc)(IRawElementProviderSimple*, NotificationKind, NotificationProcessing, BSTR, BSTR);
typedef LRESULT (WINAPI *ReturnProviderFunc)(HWND, WPARAM, LPARAM, IRawElementProviderSimple*);

// Looked up at runtime: MinGW has no import library for it, and UiaRaiseNotificationEvent only exists since Windows 10 1709
template <class F> static F GetUiaFunction (const char* name) {
static HMODULE dll = LoadLibraryW(L"uiautomationcore.dll");
return dll? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(dll, name))) : nullptr;
}

static HostProviderFunc GetHostProviderFunc () {
static auto func = GetUiaFunction<HostProviderFunc>("UiaHostProviderFromHwnd");
return func;
}

static NotificationFunc GetNotificationFunc () {
static auto func = GetUiaFunction<NotificationFunc>("UiaRaiseNotificationEvent");
return func;
}

static ReturnProviderFunc GetReturnProviderFunc () {
static auto func = GetUiaFunction<ReturnProviderFunc>("UiaReturnRawElementProvider");
return func;
}

// Minimal provider standing for a window; everything is delegated to the default provider of that window.
// Events raised directly with the default provider are received by JAWS, but not by regular UI Automation clients such as NVDA.
class WindowProvider: public IRawElementProviderSimple {
std::atomic<ULONG> refCount{1};
HWND hwnd;
virtual ~WindowProvider () = default;
public:
WindowProvider (HWND h): hwnd(h) {}
ULONG STDMETHODCALLTYPE AddRef () override { return ++refCount; }
ULONG STDMETHODCALLTYPE Release () override {
ULONG count = --refCount;
if (!count) delete this;
return count;
}
HRESULT STDMETHODCALLTYPE QueryInterface (REFIID iid, void** out) override {
if (!out) return E_POINTER;
*out = nullptr;
if (iid!=__uuidof(IUnknown) && iid!=__uuidof(IRawElementProviderSimple)) return E_NOINTERFACE;
*out = static_cast<IRawElementProviderSimple*>(this);
AddRef();
return S_OK;
}
HRESULT STDMETHODCALLTYPE get_ProviderOptions (ProviderOptions* out) override {
*out = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
return S_OK;
}
HRESULT STDMETHODCALLTYPE GetPatternProvider (PATTERNID, IUnknown** out) override {
*out = nullptr;
return S_OK;
}
HRESULT STDMETHODCALLTYPE GetPropertyValue (PROPERTYID, VARIANT* out) override {
out->vt = VT_EMPTY;
return S_OK;
}
HRESULT STDMETHODCALLTYPE get_HostRawElementProvider (IRawElementProviderSimple** out) override {
return GetHostProviderFunc()(hwnd, out);
}
};

static LRESULT CALLBACK ResponderProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
if (msg==WM_GETOBJECT && static_cast<long>(lp)==UiaRootObjectId) {
auto provider = new WindowProvider(hwnd);
LRESULT result = GetReturnProviderFunc()(hwnd, wp, lp, provider);
provider->Release();
return result;
}
return DefWindowProcW(hwnd, msg, wp, lp);
}

// UI Automation clients only listen to processes having a window that answers to WM_GETOBJECT with its own provider.
// This window is there only for that. It must be visible, otherwise it is never queried, but it has no size and can't be activated.
// The windows of the application don't answer themselves, so what screen readers know about them is unchanged.
void EnableUiaNotifications () {
if (!GetHostProviderFunc() || !GetNotificationFunc() || !GetReturnProviderFunc()) return;
static HWND responder = nullptr;
if (responder) {
// Screen readers started after the application look at the window only when it is shown
NotifyWinEvent(EVENT_OBJECT_SHOW, responder, OBJID_WINDOW, CHILDID_SELF);
return;
}
WNDCLASSW wc = {};
wc.lpfnWndProc = ResponderProc;
wc.hInstance = GetModuleHandleW(nullptr);
wc.lpszClassName = L"NGPadUiaResponder";
RegisterClassW(&wc);
responder = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
// Creating it visible would make it the active window
ShowWindow(responder, SW_SHOWNOACTIVATE);
}

bool RaiseUiaNotification (wxWindow* fallback, const wxString& text, bool interrupt) {
if (!GetHostProviderFunc() || !GetNotificationFunc()) return false;

// Unlike wxGetActiveWindow, it also works with native dialogs (message boxes, file dialogs), which aren't known by wxWidgets
HWND hwnd = GetActiveWindow();
if (!hwnd && fallback) hwnd = (HWND)(fallback->GetHandle());
if (!hwnd) return false;

auto provider = new WindowProvider(hwnd);
BSTR str = SysAllocString(text.wc_str()), id = SysAllocString(L"NGPad");
HRESULT hr = GetNotificationFunc()(provider, NotificationKind_Other, interrupt? NotificationProcessing_ImportantMostRecent : NotificationProcessing_All, str, id);
SysFreeString(str);
SysFreeString(id);
provider->Release();
return SUCCEEDED(hr);
}

#endif
