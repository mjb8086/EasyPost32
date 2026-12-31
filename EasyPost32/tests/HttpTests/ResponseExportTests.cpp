#include "ResponseExportTests.h"
#include "../../Core/ResponseExport.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>

using namespace easypost;
using nlohmann::json;
namespace
{
void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
json Entry(const HttpResponse& response)
{
    const auto har = json::parse(ExportResponseHar(response));
    Require(har.at("log").at("version") == "1.2" && har.at("log").at("entries").size() == 1, "Expected one HAR 1.2 entry");
    return har.at("log").at("entries").at(0);
}
}

void RunResponseExportTests(const std::string& base, const std::string& truncated,
    const std::function<void(const char*, std::function<void()>)>& test)
{
    test("HAR retains the sent snapshot, duplicate headers, query parameters and exact Unicode body", [&]
    {
        HttpRequest request{ "POST", base + "/echo?x=1&x=2&word=caf%C3%A9+test#fragment",
            {{"Content-Type", "application/json"}, {"X-Repeat", "one"}, {"X-Repeat", "two"}},
            " {\r\n\t\"text\":\"caf\xc3\xa9\"}\r\n " };
        const auto original = *request.body;
        const auto response = Execute(request);
        request.body = "changed later";
        request.url = base + "/ready";
        const auto entry = Entry(response);
        const auto& sent = entry.at("request");
        Require(sent.at("method") == "POST" && sent.at("url") == base + "/echo?x=1&x=2&word=caf%C3%A9+test", "Wrong sent URL/method");
        Require(sent.at("postData").at("text") == original && entry.at("response").at("content").at("text") == original, "Body bytes changed");
        Require(sent.at("headers").size() == 3 && sent.at("headers").at(2).at("value") == "two", "Duplicate request headers lost");
        Require(sent.at("queryString").size() == 3 && sent.at("queryString").at(1).at("value") == "2" &&
            sent.at("queryString").at(2).at("value") == "caf\xc3\xa9 test", "Query parameters lost or decoded incorrectly");
        Require(entry.at("startedDateTime").get<std::string>().ends_with("Z") && sent.at("headersSize") == -1, "Unknown size/timestamp incorrect");
        double sum = 0;
        for (const auto* name : {"blocked", "dns", "connect", "send", "wait", "receive"})
        {
            const double duration = entry.at("timings").at(name);
            Require(duration >= 0, "Negative measured timing");
            sum += duration;
        }
        Require(std::abs(sum - entry.at("time").get<double>()) < 0.001, "HAR time does not equal its phases");
    });
    test("HAR binary content is Base64 and empty/padded encodings are exact", [&]
    {
        auto response = Execute(HttpRequest{ "GET", base + "/binary", {}, {} });
        auto entry = Entry(response);
        Require(entry.at("response").at("content").at("encoding") == "base64" &&
            entry.at("response").at("content").at("size") == 8, "Binary response was not encoded");
        for (const auto& [raw, encoded] : std::vector<std::pair<std::string, std::string>>{
            {"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {std::string("\0\xff", 2), "AP8="}})
        {
            response.body = raw;
            response.bodyIsText = false;
            Require(Entry(response).at("response").at("content").at("text") == encoded, "Base64 padding/bytes changed");
        }
    });
    test("HAR exports the final redirected GET rather than pairing the original POST with its response", [&]
    {
        const auto response = Execute(HttpRequest{ "POST", base + "/redirect303", {{"Content-Type", "text/plain"}, {"X-Keep", "yes"}}, "before redirect" });
        const auto entry = Entry(response);
        Require(entry.at("_redirectCount") == 1 && entry.at("request").at("method") == "GET", "Redirect method incorrect");
        Require(entry.at("request").at("url") == base + "/inspect" && !entry.at("request").contains("postData"), "Redirect target/body incorrect");
        Require(entry.at("request").at("headers").size() == 1 && entry.at("request").at("headers").at(0).at("name") == "X-Keep", "Redirect body headers survived");
    });
    test("HAR includes HTTP error bodies and marks an interrupted response incomplete", [&]
    {
        const auto failure = Entry(Execute(HttpRequest{ "GET", base + "/status/500", {}, {} }));
        Require(failure.at("response").at("status") == 500 && !failure.contains("_incomplete"), "HTTP error treated as transport failure");
        const auto partial = Entry(Execute(HttpRequest{ "GET", truncated, {}, {} }));
        Require(partial.at("_incomplete") == true && partial.at("response").at("content").at("text") == "short" &&
            partial.at("response").at("bodySize") == -1, "Partial response presented as complete");
    });
    test("HAR tolerates non-UTF-8 header bytes and retains binary request data in a custom field", [&]
    {
        auto response = Execute(HttpRequest{ "GET", base + "/ready", {}, {} });
        response.headers.emplace_back("X-Latin", std::string(1, '\xff'));
        response.sentRequest->body = std::string("\0\xff", 2);
        const auto entry = Entry(response);
        Require(entry.at("response").at("headers").back().at("value") == "\xef\xbf\xbd", "Invalid header did not get a UTF-8 replacement");
        Require(entry.at("request").at("postData").at("_bodyBase64") == "AP8=" &&
            !entry.at("request").at("postData").contains("text"), "Binary request misrepresented as text");
    });
    test("Response export extensions follow MIME types and empty results cannot become HAR entries", [&]
    {
        HttpResponse response;
        Require(ResponseBodyExtension(response) == "txt", "Text fallback incorrect");
        response.bodyIsText = false;
        Require(ResponseBodyExtension(response) == "bin", "Binary fallback incorrect");
        for (const auto& [type, extension] : std::vector<std::pair<std::string, std::string>>{
            {"Application/Problem+JSON; charset=utf-8", "json"}, {"text/xml", "xml"}, {"text/html", "html"}})
        {
            response.headers = {{"Content-Type", type}};
            Require(ResponseBodyExtension(response) == extension, "MIME extension incorrect");
        }
        try { ExportResponseHar(response); }
        catch (const std::invalid_argument&) { return; }
        throw std::runtime_error("HAR without a response was accepted");
    });
}
