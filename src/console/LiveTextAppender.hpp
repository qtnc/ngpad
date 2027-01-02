#ifndef _____LIVE_TEXT_APPENDER
#define _____LIVE_TEXT_APPENDER
#include "../common/wxUtils.hpp"
#include <wx/stream.h>
#include <wx/txtstrm.h>
#include <wx/process.h>
#include<atomic>
#include<memory>
#include<mutex>
#include<thread>

class LiveTextAppender {
private:
wxTextEntryBase* te;
int& insertionPoint;
int realInsertionPoint;

public:
LiveTextAppender (wxTextEntryBase* te, LiveTextAppender* otherAppender = nullptr);
int& GetInsertionPoint () { return insertionPoint; }
virtual void Append (const wxString& text, bool say = true);
virtual ~LiveTextAppender () {}
};

// The stream is read in a thread, and the text is added on the main thread. The object belongs to the main thread.
// It must be destroyed before the process, which owns the stream.
class CommandLiveTextAppender: public LiveTextAppender {
private:
wxInputStream& in;
wxMBConv& conv;
std::atomic<bool> ended { false }, stopped { false };
std::mutex mutex;
wxString pending; // Read but not added yet, protected by mutex
std::shared_ptr<bool> alive = std::make_shared<bool>(true); // For the calls already queued when the object is destroyed
std::thread thread;

void Run ();
void Post (const wxString& text);
void AppendPending ();

public:
CommandLiveTextAppender (wxInputStream& in, wxTextEntryBase* te, wxMBConv& conv, LiveTextAppender* otherAppender = nullptr);
// To call when the process has ended: read and add everything that remains
void Finish ();
// What wasn't added yet is lost
virtual ~CommandLiveTextAppender ();
};

class LiveTextSubmitter {
private:
wxTextEntryBase* te;
int& insertionPoint;
int realInsertionPoint;

public:
LiveTextSubmitter (wxTextEntryBase* te, LiveTextAppender* otherAppender=nullptr);
virtual void Submit ();
virtual void Submit (const wxString& text) = 0;
virtual ~LiveTextSubmitter() {}
};

class CommandLiveTextSubmitter: public LiveTextSubmitter  {
private:
wxTextOutputStream out;

public:
CommandLiveTextSubmitter (wxOutputStream& out, wxTextEntryBase* te, wxMBConv& conv, LiveTextAppender* otherAppender = nullptr);
void Submit (const wxString& text) override;
};

class LuaConsoleTextAppender: public LiveTextAppender {
private:
static LuaConsoleTextAppender* instance;
struct wxView* view;

public:
static LuaConsoleTextAppender* GetInstance ();
LuaConsoleTextAppender (wxView* view0, wxTextEntryBase* te0);
wxView* GetView () { return view; }
virtual ~LuaConsoleTextAppender();
};

class LuaConsoleTextSubmitter: public LiveTextSubmitter {
private:
wxString buffer;

public:
LuaConsoleTextSubmitter (wxTextEntryBase* te0, LiveTextAppender* otherAppender = nullptr);
void Submit (const wxString& text) override;
};


#endif
