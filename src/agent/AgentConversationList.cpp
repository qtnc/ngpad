#include "AgentConversationList.hpp"
#include "AgentConfig.hpp"
#include "AgentTranscript.hpp"
#include <wx/dir.h>
#include <wx/filename.h>
#include<algorithm>

static wxString NormalizeRoot (const wxString& root) {
return wxFileName::DirName(root).GetPath(wxPATH_GET_VOLUME | wxPATH_NO_SEPARATOR);
}

AgentConversationList::AgentConversationList (wxWindow* parent, AgentConversationListListener* l):
wxListView(parent, wxID_ANY, wxDefaultPosition, parent->FromDIP(wxSize(280, -1)), wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_EDIT_LABELS),
listener(l)
{
// The name must be in the first column: it is the only one which can be modified in place
AppendColumn(MSG("AgentListName"));
AppendColumn(MSG("AgentListDate"));
SetColumnWidth(1, FromDIP(110));
Bind(wxEVT_SIZE, [this](wxSizeEvent& e){
SetColumnWidth(0, std::max(FromDIP(80), GetClientSize().x - GetColumnWidth(1)));
e.Skip();
});
// Double-click or space; Enter is handled by HandleKey
Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent& e){
size_t row = e.GetIndex();
if (row>=items.size()) return;
wxString path = items[row].path;
bool newWindow = wxGetKeyState(WXK_SHIFT);
CallAfter([this, path, newWindow](){ listener->OnListOpen(path, newWindow); });
});
Bind(wxEVT_LIST_BEGIN_LABEL_EDIT, [this](wxListEvent&){ editing = true; });
Bind(wxEVT_LIST_END_LABEL_EDIT, [this](wxListEvent& e){
editing = false;
size_t row = e.GetIndex();
// The row is modified by Update, once the title is really saved
wxString name = e.GetLabel();
bool changed = !e.IsEditCancelled() && row<items.size() && name.Trim(true).Trim(false)!=items[row].name;
e.Veto();
if (!changed) return;
wxString path = items[row].path;
CallAfter([this, path, name](){ listener->OnListRename(path, name); });
});
}

std::vector<AgentConversationList::Item> AgentConversationList::FindConversations (const AgentConfig& config, const wxString& root) {
std::vector<Item> found;
wxString dir = GetConversationsDir(config, root), wantedRoot = NormalizeRoot(root);
if (!wxDirExists(dir)) return found;
wxArrayString files;
wxDir::GetAllFiles(dir, &files, wxString("*") + AGENT_CONVERSATION_EXT, wxDIR_FILES);
for (auto& path: files) {
ConversationInfo info;
if (!HasConversationExtension(path) || !ReadConversationInfo(path, info)) continue;
// Conversations of other agents aren't shown: they don't have the same tools and permissions
if (info.agent!=U(config.name)) continue;
if (!NormalizeRoot(GetConversationRoot(info, path, root, { config })).IsSameAs(wantedRoot, false)) continue;
wxString name = !info.title.empty()? info.title : !info.preview.empty()? info.preview : wxFileName(path).GetFullName();
found.push_back({ path, name, AgentTranscript::FormatDate(info.date, true), info.date });
}
std::sort(found.begin(), found.end(), [](const Item& a, const Item& b){
return a.time!=b.time? a.time>b.time : a.path>b.path;
});
return found;
}

int AgentConversationList::FindRow (const wxString& path) const {
for (size_t i=0; i<items.size(); i++) if (items[i].path.IsSameAs(path, false)) return i;
return -1;
}

wxString AgentConversationList::GetName (const wxString& path) const {
int row = FindRow(path);
return row<0? wxString() : items[row].name;
}

void AgentConversationList::InsertRow (size_t row, const Item& item) {
InsertItem(row, item.name);
SetItem(row, 1, item.date);
items.insert(items.begin() +row, item);
}

void AgentConversationList::RemoveRow (size_t row) {
DeleteItem(row);
items.erase(items.begin() +row);
}

void AgentConversationList::SelectRow (int row) {
Select(row);
Focus(row);
}

void AgentConversationList::Update (const AgentConfig& config, const wxString& root, const wxString& currentPath) {
// The row being modified must stay where it is
if (editing) return;
auto found = FindConversations(config, root);
int selectedRow = GetFirstSelected();
wxString selected = selectedRow>=0? items[selectedRow].path : wxString();
for (size_t i=items.size(); i-->0; ) {
bool exists = std::any_of(found.begin(), found.end(), [&](const Item& item){ return item.path.IsSameAs(items[i].path, false); });
if (!exists) RemoveRow(i);
}
// All the remaining rows are in found: a row is only moved up
for (size_t i=0; i<found.size(); i++) {
int row = FindRow(found[i].path);
if (row!=static_cast<int>(i)) {
if (row>=0) RemoveRow(row);
InsertRow(i, found[i]);
continue;
}
if (items[i].name!=found[i].name) SetItemText(i, found[i].name);
if (items[i].date!=found[i].date) SetItem(i, 1, found[i].date);
items[i] = found[i];
}
bool currentChanged = !currentPath.IsSameAs(current, false);
current = currentPath;
int wanted = FindRow(selected);
int currentRow = current.empty()? -1 : FindRow(current);
if (currentRow>=0 && currentChanged && !HasFocus()) wanted = currentRow;
// The selected conversation was deleted: the one which took its place
if (wanted<0 && !items.empty()) wanted = std::clamp(selectedRow, 0, static_cast<int>(items.size()) -1);
if (wanted>=0 && (GetFirstSelected()!=wanted || GetFocusedItem()!=wanted)) SelectRow(wanted);
}

bool AgentConversationList::HandleKey (int key, int modifiers) {
int row = GetFirstSelected();
if (editing || row<0 || !HasFocus()) return false;
wxString path = items[row].path;
if ((key==WXK_RETURN || key==WXK_NUMPAD_ENTER) && (modifiers==wxMOD_NONE || modifiers==wxMOD_SHIFT)) {
bool newWindow = modifiers==wxMOD_SHIFT;
CallAfter([this, path, newWindow](){ listener->OnListOpen(path, newWindow); });
}
// As the other actions, once the key has been processed
else if (key==WXK_F2 && modifiers==wxMOD_NONE) CallAfter([this, row](){ if (row<GetItemCount()) EditLabel(row); });
else if ((key==WXK_DELETE || key==WXK_NUMPAD_DELETE) && modifiers==wxMOD_NONE) CallAfter([this, path](){ listener->OnListDelete(path); });
else return false;
return true;
}
