#include "BodyText.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace easypost
{
namespace
{
std::string_view Trim(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t\r");
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}
char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }
std::string_view MediaType(std::string_view value) { return Trim(value.substr(0, value.find(';'))); }
bool IsContentTypeLine(std::string_view line)
{
    const auto colon = line.find(':');
    return colon != line.npos && HeaderNameEquals(Trim(line.substr(0, colon)), "Content-Type");
}

class JsonFormatter
{
public:
    JsonFormatter(std::string_view text, bool variables) : source(text), allowVariables(variables),
        newline(text.find("\r\n") == text.npos ? "\n" : "\r\n") {}
    std::string Run()
    {
        if (source.size() > limit) Fail("JSON exceeds the 32 MiB formatting limit");
        Space(); Value(0); Space();
        if (pos != source.size()) Fail("Expected the end of JSON");
        return std::move(output);
    }
private:
    static constexpr size_t limit = 32 * 1024 * 1024;
    std::string_view source;
    bool allowVariables;
    std::string_view newline;
    size_t pos = 0;
    std::string output;
    [[noreturn]] void Fail(const char* reason) const
    {
        size_t line = 1, column = 1;
        for (size_t i = 0; i < pos; ++i)
        {
            if (source[i] == '\n') { ++line; column = 1; }
            else ++column;
        }
        throw std::runtime_error(std::string(reason) + " at line " + std::to_string(line) +
            ", column " + std::to_string(column) + ".");
    }
    void Add(std::string_view text)
    {
        if (text.size() > limit - output.size()) Fail("Formatted JSON exceeds the 32 MiB limit");
        output += text;
    }
    void Line(size_t depth) { Add(newline); Add(std::string(depth * 2, ' ')); }
    void Space() { while (pos < source.size() && (source[pos] == ' ' || source[pos] == '\t' || source[pos] == '\r' || source[pos] == '\n')) ++pos; }
    bool Take(char c) { if (pos < source.size() && source[pos] == c) { ++pos; return true; } return false; }
    void Need(char c, const char* reason) { if (!Take(c)) Fail(reason); }
    void String()
    {
        const auto start = pos;
        Need('"', "Expected a quoted property name or string");
        while (pos < source.size())
        {
            const char c = source[pos++];
            if (c == '\\') { if (pos < source.size()) ++pos; }
            else if (c == '"')
            {
                const auto token = source.substr(start, pos - start);
                if (!nlohmann::json::accept(token.begin(), token.end())) Fail("Invalid JSON string or Unicode escape");
                Add(token);
                return;
            }
        }
        Fail("Unclosed JSON string");
    }
    void Variable()
    {
        const auto start = pos;
        pos += 2;
        const auto name = pos;
        while (pos < source.size())
        {
            const char c = source[pos];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') ++pos;
            else break;
        }
        if (pos == name || pos - name > 64 || source.substr(pos, 2) != "}}") Fail("Invalid variable placeholder");
        pos += 2;
        Add(source.substr(start, pos - start));
    }
    void Digits()
    {
        const auto start = pos;
        while (pos < source.size() && source[pos] >= '0' && source[pos] <= '9') ++pos;
        if (start == pos) Fail("Expected a digit");
    }
    void Number()
    {
        const auto start = pos;
        Take('-');
        if (!Take('0')) Digits();
        if (Take('.')) Digits();
        if (Take('e') || Take('E')) { if (!Take('+')) Take('-'); Digits(); }
        Add(source.substr(start, pos - start));
    }
    void Value(size_t depth)
    {
        if (depth > 128) Fail("JSON exceeds the nesting limit of 128");
        if (pos == source.size()) Fail("Expected a JSON value");
        if (allowVariables && source.substr(pos, 2) == "{{") { Variable(); return; }
        const char c = source[pos];
        if (c == '"') { String(); return; }
        if (c == '{' || c == '[')
        {
            ++pos; Add(source.substr(pos - 1, 1)); Space();
            const char close = c == '{' ? '}' : ']';
            if (Take(close)) { Add(source.substr(pos - 1, 1)); return; }
            while (true)
            {
                Line(depth + 1);
                if (c == '{') { String(); Space(); Need(':', "Expected ':' after a property name"); Add(": "); Space(); }
                Value(depth + 1); Space();
                if (Take(close)) { Line(depth); Add(source.substr(pos - 1, 1)); return; }
                Need(',', "Expected a comma or closing bracket"); Add(","); Space();
            }
        }
        if (c == '-' || (c >= '0' && c <= '9')) { Number(); return; }
        for (std::string_view literal : { "true", "false", "null" })
            if (source.substr(pos, literal.size()) == literal) { pos += literal.size(); Add(literal); return; }
        Fail("Expected a JSON value");
    }
};
}

bool HeaderNameEquals(std::string_view left, std::string_view right)
{
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) if (Lower(left[i]) != Lower(right[i])) return false;
    return true;
}
bool IsJsonMediaType(std::string_view value)
{
    const auto type = MediaType(value);
    const auto slash = type.find('/');
    return HeaderNameEquals(type, "application/json") ||
        (slash != type.npos && slash > 0 && type.size() > slash + 6 && HeaderNameEquals(type.substr(type.size() - 5), "+json"));
}
BodyType MediaBodyType(std::string_view value)
{
    if (IsJsonMediaType(value)) return BodyType::Json;
    const auto type = MediaType(value);
    const auto slash = type.find('/');
    if (HeaderNameEquals(type, "application/xml") || HeaderNameEquals(type, "text/xml") ||
        (slash != type.npos && slash > 0 && type.size() > slash + 5 && HeaderNameEquals(type.substr(type.size() - 4), "+xml")))
        return BodyType::Xml;
    return HeaderNameEquals(type, "text/plain") ? BodyType::Plain : BodyType::Custom;
}
BodyType RequestBodyType(std::string_view headers)
{
    BodyType result = BodyType::None;
    bool found = false;
    for (size_t pos = 0; pos < headers.size();)
    {
        const auto end = headers.find('\n', pos);
        const auto line = headers.substr(pos, end == headers.npos ? headers.size() - pos : end - pos);
        if (IsContentTypeLine(line))
        {
            if (found) return BodyType::Custom;
            found = true;
            const auto value = Trim(line.substr(line.find(':') + 1));
            result = MediaBodyType(value);
        }
        if (end == headers.npos) break;
        pos = end + 1;
    }
    return result;
}
std::string WithContentType(std::string_view headers, std::string_view value)
{
    std::string result;
    const std::string_view newline = headers.find('\n') != headers.npos && headers.find("\r\n") == headers.npos ? "\n" : "\r\n";
    bool replaced = false;
    for (size_t pos = 0; pos < headers.size();)
    {
        const auto end = headers.find('\n', pos);
        const auto length = end == headers.npos ? headers.size() - pos : end - pos + 1;
        const auto line = headers.substr(pos, length);
        if (IsContentTypeLine(line))
        {
            if (!replaced)
            {
                result += "Content-Type: "; result += value;
                if (end != headers.npos) result += line.ends_with("\r\n") ? "\r\n" : "\n";
                replaced = true;
            }
        }
        else result += line;
        pos += length;
    }
    if (!replaced)
    {
        if (!result.empty() && result.back() != '\n') result += newline;
        result += "Content-Type: "; result += value;
    }
    return result;
}
std::string FormatJson(std::string_view source, bool allowVariables) { return JsonFormatter(source, allowVariables).Run(); }
}
