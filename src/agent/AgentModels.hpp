#ifndef _____AGENT_MODELS_HPP
#define _____AGENT_MODELS_HPP
#include "AgentConfig.hpp"
#include "nlohmann/json.hpp"
#include <wx/datetime.h>
#include<functional>
#include<memory>
#include<string>
#include<vector>

struct AgentModel {
std::string id;
bool text = true; // Reads and writes text, or the server doesn't tell
bool announced = false; // The server tells what the model can do: without efforts, its reasoning level can't be chosen
std::vector<std::string> efforts; // Reasoning levels, from the lowest to the highest

// From an item of the answer of the server
static AgentModel FromServer (const nlohmann::json& j);
// From and to the cache file
static AgentModel FromJson (const nlohmann::json& j);
nlohmann::json ToJson () const;
};

struct AgentModelList {
std::vector<AgentModel> models; // Sorted, case-insensitively
wxDateTime date; // When it was received

// The case is ignored; null if the server doesn't have this model
const AgentModel* Find (const std::string& id) const;
// Names to show to the user: text models, and always the current one
std::vector<std::string> GetNames (const std::string& current) const;
bool IsFresh (double hours) const;
};
typedef std::shared_ptr<const AgentModelList> AgentModelListPtr;

// Model lists by base URL, shared by all windows, and kept in a file of the local user directory. Main thread only.
namespace AgentModels {
// Last known list, whatever its age; null if there is none
AgentModelListPtr GetKnown (const std::string& url);
// list is null in case of error
typedef std::function<void(const AgentModelListPtr& list, const wxString& error)> Callback;
// Ask the server. The previous list is kept if it fails. The callback is always called later, from the event loop.
void Fetch (const AgentConfig& config, const Callback& callback);
}

#endif
