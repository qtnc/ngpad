#ifndef _____AGENT_STREAM_HPP
#define _____AGENT_STREAM_HPP
#include "nlohmann/json.hpp"
#include<string>

// Reads the answer of a chat request received piece by piece (server-sent events), and puts together the message of the assistant.
// A server which ignores the streaming answers with a single JSON object: GetResponse gives the same result in both cases.
class ChatStream {
private:
std::string raw; // What was received, until the first event
std::string line, data; // Line and event not complete yet
nlohmann::json message = nlohmann::json::object(), usage;
std::string content, error;
bool started = false; // At least one event was received
bool finished = false; // The server told that the answer is complete

void OnLine ();
void OnEvent ();

public:
void Append (const char* bytes, size_t size);
// To call once everything is received
void Finish ();
// Text of the answer received up to now
const std::string& GetContent () const { return content; }
// Error sent by the server in the middle of the answer, empty if none
const std::string& GetError () const { return error; }
// Tells if the end of the answer is missing. Only meaningful after Finish, and if there are events.
bool IsInterrupted () const { return started && !finished; }
bool HasEvents () const { return started; }
// Body of an answer without events
const std::string& GetRaw () const { return raw; }
// In the format of an answer without streaming. Throws if the server sent something else than JSON.
nlohmann::json GetResponse () const;
};

#endif
