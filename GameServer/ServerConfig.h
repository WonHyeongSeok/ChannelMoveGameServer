#pragma once
#include <string>
#include <unordered_map>

// ============================================================
//  ServerConfig  — simple INI-style config file loader
//
//  File format (server.cfg):
//  --------------------------
//  [server]
//  server_id    = 1
//  channel_name = Channel A
//  port         = 8080
//  max_players  = 10
//
//  [channel_server]
//  ip   = 127.0.0.1
//  port = 9090
//
//  Rules:
//    - Lines starting with '#' or ';' are comments.
//    - Keys are looked up as  "section.key"  (lower-cased).
//    - Whitespace around '=' and values is stripped.
//    - Missing keys return the supplied default value.
// ============================================================
class ServerConfig
{
public:
    static ServerConfig& Instance();

    // Load from file.  Returns false if the file cannot be opened.
    bool Load(const std::string& path = "server.cfg");

    // String accessor (returns defaultVal if key not found)
    std::string GetString(const std::string& section,
                          const std::string& key,
                          const std::string& defaultVal = "") const;

    // Numeric accessors
    int32_t     GetInt   (const std::string& section,
                          const std::string& key,
                          int32_t  defaultVal = 0)    const;

    uint16_t    GetUInt16(const std::string& section,
                          const std::string& key,
                          uint16_t defaultVal = 0)    const;

private:
    ServerConfig() = default;

    static std::string Trim(const std::string& s);
    static std::string ToLower(std::string s);

    // key = "section.key", value = raw string
    std::unordered_map<std::string, std::string> _entries;
};
