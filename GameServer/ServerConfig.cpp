#include "pch.h"
#include "ServerConfig.h"
#include "Logger.h"
#include <fstream>
#include <algorithm>
#include <cctype>

ServerConfig& ServerConfig::Instance()
{
    static ServerConfig instance;
    return instance;
}

bool ServerConfig::Load(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        LOG_WARN("[ServerConfig] Cannot open config file: " << path << " — using defaults");
        return false;
    }

    std::string currentSection;
    std::string line;

    while (std::getline(file, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;

        // Section header: [section_name]
        if (line.front() == '[' && line.back() == ']')
        {
            currentSection = ToLower(line.substr(1, line.size() - 2));
            continue;
        }

        // Key=value pair
        auto eq = line.find('=');
        if (eq == std::string::npos || currentSection.empty())
            continue;

        std::string key   = ToLower(Trim(line.substr(0, eq)));
        std::string value = Trim(line.substr(eq + 1));

        _entries[currentSection + "." + key] = value;
    }

    LOG_INFO("[ServerConfig] Loaded: " << path
        << " (" << _entries.size() << " entries)");
    return true;
}

std::string ServerConfig::GetString(const std::string& section,
                                     const std::string& key,
                                     const std::string& defaultVal) const
{
    auto it = _entries.find(ToLower(section) + "." + ToLower(key));
    return (it != _entries.end()) ? it->second : defaultVal;
}

int32_t ServerConfig::GetInt(const std::string& section,
                               const std::string& key,
                               int32_t defaultVal) const
{
    std::string val = GetString(section, key);
    if (val.empty()) return defaultVal;
    try   { return std::stoi(val); }
    catch (...) { return defaultVal; }
}

uint16_t ServerConfig::GetUInt16(const std::string& section,
                                   const std::string& key,
                                   uint16_t defaultVal) const
{
    int32_t v = GetInt(section, key, static_cast<int32_t>(defaultVal));
    if (v < 0 || v > 65535) return defaultVal;
    return static_cast<uint16_t>(v);
}

// ── Helpers ──────────────────────────────────────────────────

std::string ServerConfig::Trim(const std::string& s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string ServerConfig::ToLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
