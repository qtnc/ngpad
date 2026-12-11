// run_lua tool: executed in the tool thread of the agent, with the Lua lock held.
// Bindings marked SYNC run on the main thread and release the lock meanwhile.
#include "AgentTools.hpp"
#include "../lua/app/base.hpp"
#include "../app/App.hpp"
#include "../common/println.hpp"
#include<map>
#include<cstring>

using json = nlohmann::json;

LuaEnvironment::~LuaEnvironment () {
if (ref==LUA_NOREF) return;
lua_State* L = wxGetApp().GetLuaState();
LockLuaCS(L);
luaL_unref(L, LUA_REGISTRYINDEX, ref);
}

// Values of the stack from index first to the top, converted to strings and separated by tabs
static std::string ValuesToString (lua_State* L, int first) {
std::string result;
for (int i=first, n=lua_gettop(L); i<=n; i++) {
size_t len = 0;
const char* s = luaL_tolstring(L, i, &len);
if (i>first) result += '\t';
result.append(s, len);
lua_pop(L, 1);
}
return result;
}

// print of the agent environment: appends a line to the output table given as upvalue
static int AgentPrint (lua_State* L) {
std::string line = ValuesToString(L, 1);
lua_pushlstring(L, line.data(), line.size());
lua_rawseti(L, lua_upvalueindex(1), lua_rawlen(L, lua_upvalueindex(1)) +1);
return 0;
}

static std::string GetOutput (lua_State* L, int outputIndex) {
std::string output;
for (lua_Integer i=1, n=lua_rawlen(L, outputIndex); i<=n; i++) {
lua_rawgeti(L, outputIndex, i);
size_t len = 0;
const char* s = lua_tolstring(L, -1, &len);
if (s) output.append(s, len);
output += '\n';
lua_pop(L, 1);
}
return output;
}

ToolResult ToolRunLua (const json& args, const ToolContext& context) {
auto it = args.find("code");
std::string code = it!=args.end() && it->is_string()? it->get<std::string>() : "";
if (code.find_first_not_of(" \t\r\n")==std::string::npos) return ToolResult::Error("code is required.");
if (!context.luaEnv) return ToolResult::Error("Lua isn't available.");
auto answer = context.Confirm(MSG("AgentConfirmLua"), true, U(code), GrantKind::None);
if (answer==ToolConfirmation::Stop) return ToolResult::Stop();
if (answer!=ToolConfirmation::Allow) return ToolResult::Error("The user denied running this code. Don't retry it: ask the user what to do instead.");
println("Agent Lua code: {}", code);

// The Lua state is created on the main thread on first use
lua_State* L = RunEDTSync([](){ return wxGetApp().GetLuaState(); });
LockLuaCS(L);
int top = lua_gettop(L);
auto& env = *context.luaEnv;
if (env.ref==LUA_NOREF) {
// Globals of the agent are kept in their own table; other globals are read from the global table
lua_newtable(L);
lua_newtable(L);
lua_pushglobaltable(L);
lua_setfield(L, -2, "__index");
lua_setmetatable(L, -2);
env.ref = luaL_ref(L, LUA_REGISTRYINDEX);
}
lua_rawgeti(L, LUA_REGISTRYINDEX, env.ref);
int envIndex = lua_gettop(L);
lua_newtable(L);
int outputIndex = lua_gettop(L);
lua_pushvalue(L, outputIndex);
lua_pushcclosure(L, AgentPrint, 1);
lua_setfield(L, envIndex, "print");

// As in the Lua console: first try as an expression, then as statements
std::string expr = "return " + code;
int status = luaL_loadbufferx(L, expr.data(), expr.size(), "=run_lua", "t");
if (status!=LUA_OK) {
lua_pop(L, 1);
status = luaL_loadbufferx(L, code.data(), code.size(), "=run_lua", "t");
}
ToolResult result;
if (status!=LUA_OK) result = ToolResult::Error(format("Lua syntax error: {}", lua_tostring(L, -1)));
else {
lua_pushvalue(L, envIndex);
lua_setupvalue(L, -2, 1); // _ENV
int base = lua_gettop(L);
status = luaL_call(L, 0, LUA_MULTRET);
std::string output = GetOutput(L, outputIndex);
if (status!=LUA_OK) {
const char* msg = lua_tostring(L, -1);
result = ToolResult::Error(format("Lua error: {}", msg? msg : "(no message)"));
if (!output.empty()) result.text += "\nOutput before the error:\n" + output;
}
else {
// luaL_call leaves its traceback handler at the former index of the function
std::string values = lua_gettop(L)>base? ValuesToString(L, base+1) : "";
std::string text = output;
if (!values.empty()) text += (output.empty()? "" : "Returned: ") + values + "\n";
if (text.empty()) text = "Executed successfully (no output, nothing returned).\n";
result = ToolResult::Ok(text);
}}
// print of the environment falls back to the global print once the script is finished
lua_pushnil(L);
lua_setfield(L, envIndex, "print");
lua_settop(L, top);
wxCSConv conv(wxFONTENCODING_ISO8859_1);
result.text = ToValidUTF8(result.text, conv);
return result;
}

// Tools defined by scripts with app:addAgentTool.
// Handlers are kept in a table of the Lua registry, by a unique id: a tool replaced or removed while it is being executed
// can't call another function, and nothing has to be released when the Lua state is closed.
#define AGENT_TOOL_HANDLERS "ngpad.agentToolHandlers"
static std::map<std::string, int> luaToolIds; // Name -> id of the handler; only accessed with the Lua lock held
static int lastLuaToolId = 0;

// Push the table of handlers on the stack, creating it if needed
static void PushToolHandlers (lua_State* L) {
if (lua_getfield(L, LUA_REGISTRYINDEX, AGENT_TOOL_HANDLERS)==LUA_TTABLE) return;
lua_pop(L, 1);
lua_newtable(L);
lua_pushvalue(L, -1);
lua_setfield(L, LUA_REGISTRYINDEX, AGENT_TOOL_HANDLERS);
}

static void PushJson (lua_State* L, const json& j) {
switch(j.type()) {
case json::value_t::boolean: lua_pushboolean(L, j.get<bool>()); break;
case json::value_t::number_integer:
case json::value_t::number_unsigned: lua_pushinteger(L, j.get<lua_Integer>()); break;
case json::value_t::number_float: lua_pushnumber(L, j.get<double>()); break;
case json::value_t::string: {
auto& s = j.get_ref<const std::string&>();
lua_pushlstring(L, s.data(), s.size());
}break;
case json::value_t::array: {
lua_createtable(L, j.size(), 0);
lua_Integer i = 0;
for (auto& item: j) {
PushJson(L, item);
lua_rawseti(L, -2, ++i);
}}break;
case json::value_t::object:
lua_createtable(L, 0, j.size());
for (auto& [key, value]: j.items()) {
if (value.is_null()) continue;
PushJson(L, value);
lua_setfield(L, -2, key.c_str());
}
break;
default: lua_pushnil(L); break;
}}

// Lua value to JSON, never raising a Lua error. A table with a sequence (or empty) is an array if forceArray or if it has a sequence, else an object.
static json LuaToJson (lua_State* L, int idx, int depth = 0) {
idx = lua_absindex(L, idx);
switch(lua_type(L, idx)) {
case LUA_TBOOLEAN: return static_cast<bool>(lua_toboolean(L, idx));
case LUA_TNUMBER: return lua_isinteger(L, idx)? json(lua_tointeger(L, idx)) : json(lua_tonumber(L, idx));
case LUA_TSTRING: {
size_t len = 0;
const char* s = lua_tolstring(L, idx, &len);
return std::string(s, len);
}
case LUA_TTABLE: {
if (depth>32) return nullptr;
lua_Integer n = lua_rawlen(L, idx);
if (n>0) {
json a = json::array();
for (lua_Integer i=1; i<=n; i++) {
lua_rawgeti(L, idx, i);
a.push_back(LuaToJson(L, -1, depth+1));
lua_pop(L, 1);
}
return a;
}
json o = json::object();
lua_pushnil(L);
while (lua_next(L, idx)) {
std::string key;
if (lua_type(L, -2)==LUA_TSTRING) key = lua_tostring(L, -2);
else if (lua_type(L, -2)==LUA_TNUMBER) {
lua_pushvalue(L, -2);
key = lua_tostring(L, -1);
lua_pop(L, 1);
}
if (!key.empty()) o[key] = LuaToJson(L, -1, depth+1);
lua_pop(L, 1);
}
return o;
}
default: return nullptr;
}}

// Empty Lua tables are converted to objects: fix the keys of JSON schemas whose value must be an array
static void FixSchemaArrays (json& j) {
if (!j.is_object()) return;
for (auto& [key, value]: j.items()) {
if ((key=="required" || key=="enum") && value.is_object() && value.empty()) value = json::array();
else FixSchemaArrays(value);
}}

// parameters of app:addAgentTool: either a complete JSON schema (with type = "object"),
// or a simplified table { name = { type = "string", description = "...", required = true }, ... }; a string alone gives the type
static json MakeParametersSchema (lua_State* L, int idx) {
if (lua_isnoneornil(L, idx)) return { {"type", "object"}, {"properties", json::object()} };
if (!lua_istable(L, idx)) throw std::invalid_argument("parameters must be a table");
json p = LuaToJson(L, idx);
if (p.is_array()) throw std::invalid_argument("parameters must be a table whose keys are the names of the parameters");
if (p.is_object() && p.contains("type") && p["type"].is_string()) {
if (p["type"]!="object") throw std::invalid_argument("the type of parameters must be \"object\"");
if (!p.contains("properties")) p["properties"] = json::object();
FixSchemaArrays(p);
return p;
}
json properties = json::object(), required = json::array();
for (auto& [name, value]: p.items()) {
json prop;
if (value.is_string()) prop = { {"type", value} };
else if (value.is_object()) prop = value;
else throw std::invalid_argument(format("parameter {} must be a table or a type name", name));
if (prop.contains("required")) {
if (prop["required"].is_boolean() && prop["required"].get<bool>()) required.push_back(name);
prop.erase("required");
}
if (!prop.contains("type")) prop["type"] = "string";
FixSchemaArrays(prop);
properties[name] = prop;
}
json schema = { {"type", "object"}, {"properties", properties} };
if (!required.empty()) schema["required"] = required;
return schema;
}

// Release the Lua lock while the main thread shows a confirmation, which may run Lua code
struct LuaUnlocker {
wxCriticalSection& cs;
LuaUnlocker (lua_State* L): cs(GetLuaCS(L)) { cs.Leave(); }
~LuaUnlocker () { cs.Enter(); }
};

// The ctx table given to handlers: its functions refer to the context through a box, emptied when the handler returns
struct ToolContextBox { const ToolContext* context; };

static const ToolContext& GetBoxedContext (lua_State* L) {
auto box = static_cast<ToolContextBox*>(lua_touserdata(L, lua_upvalueindex(1)));
if (!box || !box->context) luaL_error(L, "the context of an agent tool can only be used while its handler is running");
return *box->context;
}

// ctx.f(...) and ctx:f(...) are both accepted
static int FirstArg (lua_State* L) {
return lua_istable(L, 1)? 2 : 1;
}

static int CtxResolvePath (lua_State* L) {
auto& context = GetBoxedContext(L);
int a = FirstArg(L);
// Lua errors are raised before any C++ object is built
const char* pathArg = luaL_checkstring(L, a);
const char* modeArg = luaL_optstring(L, a+1, "read");
if (strcmp(modeArg, "read")!=0 && strcmp(modeArg, "write")!=0) luaL_argerror(L, a+1, "expected \"read\" or \"write\"");
std::string path = pathArg, mode = modeArg;
wxString absPath;
std::string error;
bool ok, stopped = false;
{
LuaUnlocker unlock(L);
bool wasOutside = context.outsideWorkspace;
ok = context.ResolvePath(path, absPath, error, mode=="write"? PathAccess::Write : PathAccess::Read);
// Writing outside of the workspace: asked immediately, since the handler may not ask any confirmation itself
if (ok && mode=="write" && context.outsideWorkspace && !wasOutside) {
auto answer = context.Confirm(U(format(GetTranslation("AgentConfirmToolWrite"), context.toolName, context.GetRelativePath(absPath))));
if (answer!=ToolConfirmation::Allow) {
ok = false;
if (answer==ToolConfirmation::Stop) context.stopped = true;
error = format("The user denied access to {}, which is outside the workspace. Don't retry: work inside the workspace, or ask the user what to do.", context.GetRelativePath(absPath));
}}
stopped = context.stopped;
}
if (stopped) error = "The user stopped the agent.";
if (!ok) {
lua_pushnil(L);
lua_pushlstring(L, error.data(), error.size());
return 2;
}
std::string result = U(absPath);
lua_pushlstring(L, result.data(), result.size());
return 1;
}

static int CtxRelativePath (lua_State* L) {
auto& context = GetBoxedContext(L);
const char* pathArg = luaL_checkstring(L, FirstArg(L));
std::string result = context.GetRelativePath(U(std::string(pathArg)));
lua_pushlstring(L, result.data(), result.size());
return 1;
}

static int CtxConfirm (lua_State* L) {
auto& context = GetBoxedContext(L);
int a = FirstArg(L);
const char* messageArg = luaL_checkstring(L, a);
const char* detailsArg = luaL_optstring(L, a+1, "");
wxString message = U(std::string(messageArg)), details = U(std::string(detailsArg));
ToolConfirmation answer;
{
LuaUnlocker unlock(L);
answer = context.Confirm(message, false, details);
}
if (answer==ToolConfirmation::Stop) context.stopped = true;
lua_pushboolean(L, answer==ToolConfirmation::Allow);
return 1;
}

static int CtxIsCancelled (lua_State* L) {
auto& context = GetBoxedContext(L);
lua_pushboolean(L, context.IsCancelled() || context.stopped);
return 1;
}

// The box is on the top of the stack: it is replaced by the ctx table
static void PushContextTable (lua_State* L, const ToolContext& context) {
int boxIndex = lua_gettop(L);
lua_newtable(L);
wxString root = context.rootDir;
while (root.size()>1 && root.EndsWith(wxFILE_SEP_PATH)) root.RemoveLast();
lua_pushstring(L, U(root).c_str());
lua_setfield(L, -2, "root");
lua_pushstring(L, context.toolName.c_str());
lua_setfield(L, -2, "toolName");
std::pair<const char*, lua_CFunction> functions[] = {
{ "resolvePath", CtxResolvePath },
{ "relativePath", CtxRelativePath },
{ "confirm", CtxConfirm },
{ "isCancelled", CtxIsCancelled },
};
for (auto& [name, f]: functions) {
lua_pushvalue(L, boxIndex);
lua_pushcclosure(L, f, 1);
lua_setfield(L, -2, name);
}
lua_remove(L, boxIndex);
}

// Text of the result of a handler: a string as is, a table as JSON, nil followed by a message for an error
static ToolResult MakeLuaToolResult (lua_State* L, int first, int last) {
if (first>last || lua_isnil(L, first)) {
if (first+1<=last && lua_type(L, first+1)==LUA_TSTRING) return ToolResult::Error(lua_tostring(L, first+1));
return ToolResult::Ok("Done (the tool returned no result).");
}
if (lua_istable(L, first)) return ToolResult::Ok(LuaToJson(L, first).dump());
// Called outside of a protected call: no metamethod (__tostring) may be run here
std::string text;
switch(lua_type(L, first)) {
case LUA_TSTRING:
case LUA_TNUMBER: {
lua_pushvalue(L, first);
size_t len = 0;
const char* s = lua_tolstring(L, -1, &len);
text.assign(s, len);
lua_pop(L, 1);
}break;
case LUA_TBOOLEAN: text = lua_toboolean(L, first)? "true" : "false"; break;
default: text = format("({})", luaL_typename(L, first)); break;
}
if (text.empty()) text = "Done (the tool returned an empty result).";
return ToolResult::Ok(text);
}

static ToolResult CallLuaTool (int id, bool confirm, const json& args, const ToolContext& context) {
if (confirm) {
auto answer = context.Confirm(U(format(GetTranslation("AgentConfirmCustomTool"), context.toolName)), false, U(args.dump(2)));
if (answer==ToolConfirmation::Stop) return ToolResult::Stop();
if (answer!=ToolConfirmation::Allow) return ToolResult::Error(format("The user denied using the tool {} with these arguments. Don't retry: ask the user what to do instead.", context.toolName));
}
lua_State* L = RunEDTSync([](){ return wxGetApp().GetLuaState(); });
LockLuaCS(L);
int top = lua_gettop(L);
PushToolHandlers(L);
if (lua_rawgeti(L, -1, id)!=LUA_TFUNCTION) {
lua_settop(L, top);
return ToolResult::Error(format("The tool {} isn't available anymore.", context.toolName));
}
int base = lua_gettop(L) -1; // Index of the function after luaL_call, which leaves its message handler below the results
PushJson(L, args);
auto box = static_cast<ToolContextBox*>(lua_newuserdatauv(L, sizeof(ToolContextBox), 0));
box->context = &context;
PushContextTable(L, context);
int status = luaL_call(L, 2, LUA_MULTRET);
ToolResult result;
if (status!=LUA_OK) {
const char* msg = lua_tostring(L, -1);
result = ToolResult::Error(msg? msg : "(no message)");
}
else result = MakeLuaToolResult(L, base+2, lua_gettop(L));
// The ctx table may have been kept by the script: its functions can't be used anymore
box->context = nullptr;
lua_settop(L, top);
wxCSConv conv(wxFONTENCODING_ISO8859_1);
result.text = ToValidUTF8(result.text, conv);
return result;
}

static bool IsValidToolName (const std::string& name) {
if (name.empty() || name.size()>64) return false;
for (char c: name) if (!isalnum(static_cast<unsigned char>(c)) && c!='_' && c!='-') return false;
return true;
}

// app:addAgentTool { name=..., description=..., parameters=..., readOnly=..., confirm=..., handler=... }
int LuaAddAgentTool (lua_State* L) {
int t = lua_istable(L, 1)? 1 : 2; // app:addAgentTool{} or app.addAgentTool{}
std::string error;
{
try {
if (!lua_istable(L, t)) throw std::invalid_argument("a table describing the tool is expected");
lua_getfield(L, t, "name");
std::string name = lua_type(L, -1)==LUA_TSTRING? lua_tostring(L, -1) : "";
lua_getfield(L, t, "description");
std::string description = lua_type(L, -1)==LUA_TSTRING? lua_tostring(L, -1) : "";
lua_pop(L, 2);
if (!IsValidToolName(name)) throw std::invalid_argument("name must be a string of 1 to 64 letters, digits, '_' or '-'");
if (description.empty()) throw std::invalid_argument("description is required");
auto existing = AgentTools::Find(name);
if (existing && !existing->custom) throw std::invalid_argument(format("{} is a built-in tool and can't be replaced", name));
lua_getfield(L, t, "parameters");
json parameters = MakeParametersSchema(L, -1);
lua_pop(L, 1);
lua_getfield(L, t, "readOnly");
bool readOnly = lua_toboolean(L, -1);
lua_getfield(L, t, "confirm");
bool confirm = lua_isnil(L, -1)? !readOnly : lua_toboolean(L, -1);
lua_pop(L, 2);
if (lua_getfield(L, t, "handler")!=LUA_TFUNCTION) {
lua_pop(L, 1);
throw std::invalid_argument("handler must be a function");
}
// Handler stored under a new id; the previous handler with the same name, if any, is removed
int id = ++lastLuaToolId;
PushToolHandlers(L);
lua_insert(L, -2);
lua_rawseti(L, -2, id);
auto it = luaToolIds.find(name);
if (it!=luaToolIds.end()) {
lua_pushnil(L);
lua_rawseti(L, -2, it->second);
}
lua_pop(L, 1);
luaToolIds[name] = id;
AgentTool tool;
tool.name = name;
tool.description = description;
tool.parameters = parameters;
tool.readOnly = readOnly;
tool.custom = true;
tool.handler = [id, confirm](const json& args, const ToolContext& context){ return CallLuaTool(id, confirm, args, context); };
AgentTools::Register(tool);
println("Agent tool registered by a script: {}", name);
} catch (std::exception& e) {
error = std::string("addAgentTool: ") + e.what();
}}
if (!error.empty()) {
lua_pushlstring(L, error.data(), error.size());
error.clear();
error.shrink_to_fit();
return lua_error(L);
}
return 0;
}

// app:removeAgentTool(name): only tools added by scripts can be removed
int LuaRemoveAgentTool (lua_State* L) {
int a = lua_isuserdata(L, 1)? 2 : 1;
const char* s = luaL_checkstring(L, a);
std::string name = s;
bool removed = false;
auto it = luaToolIds.find(name);
if (it!=luaToolIds.end()) {
PushToolHandlers(L);
lua_pushnil(L);
lua_rawseti(L, -2, it->second);
lua_pop(L, 1);
luaToolIds.erase(it);
removed = AgentTools::Unregister(name);
}
lua_pushboolean(L, removed);
return 1;
}
