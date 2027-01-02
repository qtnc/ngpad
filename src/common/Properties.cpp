#include "Properties.hpp"
#include "stringUtils.hpp"

// A value continues on the next line if it ends with a backslash, unless this backslash is itself escaped
static bool isContinued (const std::string& value) {
size_t count = 0;
while (count<value.size() && value[value.size() -1 -count]=='\\') count++;
return count%2==1;
}

void Properties::load (std::istream& in) {
std::string line;
while(std::getline(in, line)) {
trim(line);
if (line.empty() || line[0]=='#' || line[0]==';') continue;
auto i = line.find('=');
if (i==std::string::npos) continue;
std::string key = line.substr(0, i), value = line.substr(i+1);
while (isContinued(value) && std::getline(in, line)) {
trim(line);
value.pop_back();
value += '\n';
value += line;
}
unescape(value);
trim(key); trim(value);
put(key, value);
}}

void Properties::save (std::ostream& out) {
for (auto& it: entries()) {
auto& key = it.first;
auto value = it.second;
escape(value);
out << key << '=' << value << std::endl;
}}
