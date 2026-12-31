#include "OptionsTests.h"
#include "../../Core/Options.h"
#include "../../Core/Storage.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>

using namespace easypost;
namespace
{
void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
template<typename F> void Reject(F action)
{
    try { action(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Invalid options unexpectedly accepted");
}
}
void RunOptionsTests(const std::string& base, const std::function<void(const char*, std::function<void()>)>& test)
{
    test("Application options default to a versioned agent and contain all editable presets", [&]
    {
        const AppOptions defaults;
        Require(!AppVersion().empty() && defaults.userAgent == "EasyPost32/" + AppVersion(), "Unversioned default");
        const auto presets = UserAgentPresets();
        Require(presets.size() == 11 && presets.back().id == "custom" && presets.back().value.empty(), "Preset list incomplete");
        for (const auto& preset : presets) Require(ValidUserAgent(preset.value), "Invalid built-in agent");
    });
    test("Options persist Unicode and explicit empty values without accepting header injection", [&]
    {
        const auto directory = std::filesystem::absolute("build") / ("options-tests-" + NewId());
        std::filesystem::create_directories(directory);
        const auto file = directory / "options.json";
        try
        {
            Require(LoadOptions(file) == AppOptions{}, "Missing file did not use defaults");
            const AppOptions custom{ "custom", "Test/caf\xc3\xa9" };
            SaveOptions(file, custom);
            Require(LoadOptions(file) == custom, "Custom agent did not round trip");
            SaveOptions(file, { "custom", "" });
            Require(LoadOptions(file).userAgent.empty(), "Empty custom agent lost");
            const auto previous = ReadTextFile(file);
            for (const auto& bad : {std::string("test\r\nX-Injected: yes"), std::string("a\0b", 3), std::string(8193, 'a')})
                Reject([&] { SaveOptions(file, {"custom", bad}); });
            Require(ReadTextFile(file) == previous, "Invalid save damaged preferences");
            SaveOptions(file, {"easypost32", "EasyPost32/old-build"});
            Require(LoadOptions(file).userAgent == AppOptions{}.userAgent, "Application preset did not follow the build version");
            for (const auto* invalid : {"{}", "{\"version\":2}", "{\"version\":1,\"userAgentPreset\":\"unknown\",\"userAgent\":\"x\"}"})
            {
                WriteTextAtomic(file, invalid);
                Reject([&] { LoadOptions(file); });
            }
        }
        catch (...) { std::filesystem::remove(file); std::filesystem::remove(directory); throw; }
        std::filesystem::remove(file);
        std::filesystem::remove(directory);
    });
    test("Default User-Agent reaches the wire, explicit headers win, and empty omits it", [&]
    {
        HttpRequest request{ "GET", base + "/inspect", {}, {} };
        Require(ApplyUserAgent(request, "ApplicationOptions/test"), "Default not added");
        auto response = Execute(request);
        auto wire = nlohmann::json::parse(response.body);
        auto agent = [](const auto& headers)
        {
            std::vector<std::string> values;
            for (const auto& header : headers) if (header[0] == "user-agent") values.push_back(header[1].template get<std::string>());
            return values;
        };
        Require(agent(wire.at("headers")) == std::vector<std::string>{"ApplicationOptions/test"}, "Wrong default on wire");
        request.headers = {{"uSeR-aGeNt", "Explicit/test"}};
        Require(!ApplyUserAgent(request, "Another/default"), "Explicit agent overwritten");
        Require(agent(nlohmann::json::parse(Execute(request).body).at("headers")) == std::vector<std::string>{"Explicit/test"}, "Explicit agent duplicated");
        request.headers.clear();
        Require(!ApplyUserAgent(request, ""), "Empty default added a header");
        Require(agent(nlohmann::json::parse(Execute(request).body).at("headers")).empty(), "Empty default sent a header");
    });
}
