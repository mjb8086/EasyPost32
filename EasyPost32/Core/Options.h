#pragma once
#include "../Http/HttpClient.h"
#include <filesystem>
#include <vector>

namespace easypost
{
std::string AppVersion();
struct UserAgentPreset { std::string id, name, value; };
std::vector<UserAgentPreset> UserAgentPresets();
struct AppOptions
{
    std::string userAgentPreset = "easypost32";
    std::string userAgent = "EasyPost32/" + AppVersion();
    bool operator==(const AppOptions&) const = default;
};
bool ValidUserAgent(const std::string& value);
AppOptions LoadOptions(const std::filesystem::path& path);
void SaveOptions(const std::filesystem::path& path, const AppOptions& options);
// Returns true only when a default header was added; an explicit header wins.
bool ApplyUserAgent(HttpRequest& request, const std::string& value);
}
