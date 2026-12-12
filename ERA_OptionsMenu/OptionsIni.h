#pragma once

#include "../headers/Era/eraJSON.hpp"
#include <string>
#include <vector>

namespace era_options
{
inline bool ReadIniString(const std::string &path, const char *section, const char *key, std::string &value)
{
    // ERA's ABI has no buffer-length argument. Leave room for long INI values,
    // rather than using a small numeric buffer with this string API.
    std::vector<char> buffer(65536, 0);
    if (!Era::ReadStrFromIni(key, section, path.c_str(), buffer.data())) return false;
    value = buffer.data();
    return true;
}

inline int ReadIniInteger(const std::string &path, const char *section, const char *key, int fallback = 0)
{
    std::string text;
    int value = fallback;
    return ReadIniString(path, section, key, text) && EraJS::ParseNumber(text.c_str(), value) ? value : fallback;
}

inline bool SaveIniValue(const std::string &path, const char *section, const char *key, const char *value)
{
    return Era::WriteStrToIni(key, value, section, path.c_str()) && Era::SaveIni(path.c_str());
}
} // namespace era_options
