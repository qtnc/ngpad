#ifndef _____AGENT_CONVERSATION_LIST_HPP
#define _____AGENT_CONVERSATION_LIST_HPP
#include "../common/wxUtils.hpp"
#include "AgentConversation.hpp"
#include <wx/listctrl.h>
#include<vector>

// What is asked in the list. Always called from the event loop, never while the list is processing an event.
struct AgentConversationListListener {
virtual void OnListOpen (const wxString& path, bool newWindow) = 0;
// title: empty to remove the custom title
virtual void OnListRename (const wxString& path, const wxString& title) = 0;
virtual void OnListDelete (const wxString& path) = 0;
};

// Saved conversations of an agent for a workspace, the one with the latest message first.
// Arrows only select. Enter opens, Shift+Enter opens in a new window, F2 renames in place, Delete deletes.
class AgentConversationList: public wxListView {
private:
struct Item { wxString path, name, date; wxDateTime time; };
AgentConversationListListener* listener;
std::vector<Item> items; // Same order as the rows
wxString current;
bool editing = false;

std::vector<Item> FindConversations (const AgentConfig& config, const wxString& root);
void InsertRow (size_t row, const Item& item);
void RemoveRow (size_t row);
int FindRow (const wxString& path) const;
void SelectRow (int row);

public:
AgentConversationList (wxWindow* parent, AgentConversationListListener* listener);
// Read the directory again. Only the rows which have changed are modified, so that a screen reader doesn't read the list again.
// current: file of the conversation of the window; it is selected when it changes, unless the user is in the list
void Update (const AgentConfig& config, const wxString& root, const wxString& current);
// Key pressed in the window; true if it was used by the list
bool HandleKey (int key, int modifiers);
// The keyboard is used by the name being modified
bool IsEditing () const { return editing; }
wxString GetName (const wxString& path) const;
using wxListView::Update;
};

#endif
