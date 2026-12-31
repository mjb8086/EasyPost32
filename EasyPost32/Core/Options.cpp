#include "Options.h"
#include "Storage.h"
#include "BodyText.h"
#include "../build/Version.g.h"
#include <curl/curlver.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>

namespace easypost
{
std::string AppVersion() { return EASYPOST32_BUILD_VERSION; }

std::vector<UserAgentPreset> UserAgentPresets()
{
    // Editable samples, checked December 2026. Sources are in docs/Options.md.
    constexpr auto chromium = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Safari/537.36";
    return {
        {"easypost32", "EasyPost32 (" + AppVersion() + ")", "EasyPost32/" + AppVersion()},
        {"firefox", "Firefox 162 (Windows)", "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:162.0) Gecko/20100101 Firefox/162.0"},
        {"chrome", "Chrome 159 (Windows)", chromium},
        {"safari", "Safari 27.2 (macOS)", "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.2 Safari/605.1.15"},
        {"edge", "Edge 159 (Windows)", std::string(chromium) + " Edg/159.0.0.0"},
        {"curl", "curl " LIBCURL_VERSION, "curl/" LIBCURL_VERSION},
        {"requests", "Python Requests 2.34.2", "python-requests/2.34.2"},
        {"postman", "Postman Runtime 7.53.0", "PostmanRuntime/7.53.0"},
        {"netscape", "Netscape 4.71", "Mozilla/4.71 [en] (Win98; I)"},
        {"ie6", "Internet Explorer 6.0", "Mozilla/4.0 (compatible; MSIE 6.0; Windows NT 5.1)"},
        {"custom", "Custom", ""}
    };
}

bool ValidUserAgent(const std::string& value)
{
    return value.size() <= 8192 && std::none_of(value.begin(), value.end(),
        [](unsigned char c) { return c < 32 || c == 127; });
}

namespace
{
void Validate(const AppOptions& options)
{
    const auto presets = UserAgentPresets();
    if (!ValidUserAgent(options.userAgent) || std::none_of(presets.begin(), presets.end(),
        [&options](const auto& preset) { return preset.id == options.userAgentPreset; }))
        throw std::invalid_argument("Use a known preset and a single-line User-Agent of at most 8192 UTF-8 bytes.");
}
}

AppOptions LoadOptions(const std::filesystem::path& path)
{
    if (!std::filesystem::exists(path)) return {};
    const auto json = nlohmann::json::parse(ReadTextFile(path, 64 * 1024));
    if (!json.is_object() || json.at("version") != 1)
        throw std::invalid_argument("Unsupported options file version.");
    AppOptions options{ json.at("userAgentPreset").get<std::string>(), json.at("userAgent").get<std::string>() };
    Validate(options);
    // Edits select Custom, so the unmodified application preset follows the build.
    if (options.userAgentPreset == "easypost32") options.userAgent = AppOptions{}.userAgent;
    return options;
}

void SaveOptions(const std::filesystem::path& path, const AppOptions& options)
{
    Validate(options);
    if (path.empty()) throw std::runtime_error("Local AppData is unavailable; options could not be saved.");
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    WriteTextAtomic(path, nlohmann::ordered_json{ {"version", 1},
        {"userAgentPreset", options.userAgentPreset}, {"userAgent", options.userAgent} }.dump(2) + '\n');
}

bool ApplyUserAgent(HttpRequest& request, const std::string& value)
{
    if (!ValidUserAgent(value)) throw std::invalid_argument("Invalid application User-Agent.");
    if (value.empty() || std::any_of(request.headers.begin(), request.headers.end(),
        [](const auto& header) { return HeaderNameEquals(header.first, "User-Agent"); })) return false;
    request.headers.emplace_back("User-Agent", value);
    return true;
}
}
