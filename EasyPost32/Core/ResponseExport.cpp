#include "ResponseExport.h"
#include "Collection.h"
#include "BodyText.h"
#include "Options.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <format>
#include <stdexcept>

namespace easypost
{
namespace
{
using nlohmann::ordered_json;

std::string HeaderValue(const std::vector<Header>& headers, std::string_view name)
{
    for (const auto& header : headers) if (HeaderNameEquals(header.first, name)) return header.second;
    return {};
}

ordered_json Headers(const std::vector<Header>& headers)
{
    auto values = ordered_json::array();
    for (const auto& [name, value] : headers) values.push_back({ {"name", name}, {"value", value} });
    return values;
}

std::string Base64(std::string_view bytes)
{
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3)
    {
        const unsigned value = (static_cast<unsigned char>(bytes[i]) << 16) |
            (i + 1 < bytes.size() ? static_cast<unsigned char>(bytes[i + 1]) << 8 : 0) |
            (i + 2 < bytes.size() ? static_cast<unsigned char>(bytes[i + 2]) : 0);
        result += alphabet[(value >> 18) & 63];
        result += alphabet[(value >> 12) & 63];
        result += i + 1 < bytes.size() ? alphabet[(value >> 6) & 63] : '=';
        result += i + 2 < bytes.size() ? alphabet[value & 63] : '=';
    }
    return result;
}

std::string Timestamp(std::chrono::system_clock::time_point point)
{
    using namespace std::chrono;
    const auto day = floor<days>(point);
    const year_month_day date{ day };
    const hh_mm_ss time{ floor<milliseconds>(point) - day };
    return std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}Z", int(date.year()),
        unsigned(date.month()), unsigned(date.day()), time.hours().count(), time.minutes().count(),
        time.seconds().count(), time.subseconds().count());
}

std::string DecodeQuery(std::string_view text)
{
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' :
        c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    std::string value;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0)
        {
            value += static_cast<char>((hex(text[i + 1]) << 4) | hex(text[i + 2]));
            i += 2;
        }
        else value += text[i] == '+' ? ' ' : text[i];
    }
    return value;
}

ordered_json Query(const std::string& url)
{
    auto values = ordered_json::array();
    const auto question = url.find('?');
    if (question == url.npos) return values;
    std::string_view rest(url.data() + question + 1, url.size() - question - 1);
    while (!rest.empty())
    {
        const auto amp = rest.find('&');
        const auto part = rest.substr(0, amp);
        if (!part.empty())
        {
            const auto equal = part.find('=');
            values.push_back({ {"name", DecodeQuery(part.substr(0, equal))},
                {"value", equal == part.npos ? "" : DecodeQuery(part.substr(equal + 1))} });
        }
        rest = amp == rest.npos ? std::string_view{} : rest.substr(amp + 1);
    }
    return values;
}
}

std::string ResponseBodyExtension(const HttpResponse& response)
{
    auto type = HeaderValue(response.headers, "Content-Type");
    std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    type = type.substr(0, type.find(';'));
    while (!type.empty() && type.back() == ' ') type.pop_back();
    if (type == "application/json" || type.ends_with("+json")) return "json";
    if (type == "application/xml" || type == "text/xml" || type.ends_with("+xml")) return "xml";
    if (type == "text/html") return "html";
    return response.bodyIsText ? "txt" : "bin";
}

std::string ExportResponseHar(const HttpResponse& response)
{
    if (!response.sentRequest || !response.timings || response.status == 0)
        throw std::invalid_argument("No captured HTTP response is available for HAR export.");
    const auto& sent = *response.sentRequest;
    const auto url = sent.url.substr(0, sent.url.find('#'));
    const auto version = response.rawHeaders.starts_with("HTTP/") ?
        response.rawHeaders.substr(0, response.rawHeaders.find_first_of(" \r\n")) : "";
    ordered_json request = { {"method", sent.method}, {"url", url}, {"httpVersion", version},
        {"cookies", ordered_json::array()}, {"headers", Headers(sent.headers)}, {"queryString", Query(url)},
        {"headersSize", -1}, {"bodySize", sent.body ? sent.body->size() : 0},
        {"comment", "Supplied request headers only; libcurl-generated headers and parsed cookies are not recorded."} };
    if (sent.body)
    {
        ordered_json post = { {"mimeType", HeaderValue(sent.headers, "Content-Type")} };
        if (IsTextBody(*sent.body)) post["text"] = *sent.body;
        else { post["_bodyBase64"] = Base64(*sent.body); post["comment"] = "Binary request body is in the custom _bodyBase64 field."; }
        request["postData"] = std::move(post);
    }
    ordered_json content = { {"size", response.body.size()}, {"mimeType", HeaderValue(response.headers, "Content-Type")},
        {"text", response.bodyIsText ? response.body : Base64(response.body)} };
    if (!response.bodyIsText) content["encoding"] = "base64";
    ordered_json reply = { {"status", response.status}, {"statusText", response.statusText}, {"httpVersion", version},
        {"cookies", ordered_json::array()}, {"headers", Headers(response.headers)}, {"content", std::move(content)},
        {"redirectURL", HeaderValue(response.headers, "Location")}, {"headersSize", response.rawHeaders.size()},
        {"bodySize", response.error ? ordered_json(-1) : ordered_json(response.body.size())},
        {"comment", "Parsed cookies are not recorded; original Set-Cookie headers are retained."} };
    const auto& t = *response.timings;
    auto ms = [](auto value) { return static_cast<double>(value.count()) / 1000.0; };
    const double total = (std::max)(0.0, ms(t.total));
    const double dns = std::clamp(ms(t.dns), 0.0, total);
    const double connected = std::clamp((std::max)(ms(t.connect), ms(t.tls)), dns, total);
    const double ready = std::clamp(ms(t.ready), connected, total);
    const double sentAt = std::clamp(ms(t.sent), ready, total);
    const double first = std::clamp(ms(t.firstByte), sentAt, total);
    ordered_json timings = { {"blocked", ready - connected}, {"dns", dns}, {"connect", connected - dns},
        {"send", sentAt - ready}, {"wait", first - sentAt}, {"receive", total - first},
        {"ssl", t.tls.count() > 0 ? (std::max)(0.0, ms(t.tls) - ms(t.connect)) : -1},
        {"comment", "Derived from libcurl cumulative milestones; overlapping phases are clamped to preserve order."} };
    ordered_json entry = { {"startedDateTime", Timestamp(response.startedAt)}, {"time", total},
        {"request", std::move(request)}, {"response", std::move(reply)}, {"cache", ordered_json::object()},
        {"timings", std::move(timings)}, {"_redirectCount", response.redirects}, {"_totalElapsedMs", response.elapsed.count()},
        {"_tlsVerificationEnabled", response.tlsVerificationEnabled},
        {"comment", "Final transfer only; earlier redirect hops are not retained. Non-UTF-8 header characters are replaced."} };
    if (response.error)
    {
        entry["_error"] = response.error->message;
        entry["_incomplete"] = true;
    }
    return ordered_json{ {"log", { {"version", "1.2"}, {"creator", { {"name", "EasyPost32"}, {"version", AppVersion()} }},
        {"entries", ordered_json::array({std::move(entry)})} }} }.dump(2, ' ', false, ordered_json::error_handler_t::replace) + '\n';
}
}
