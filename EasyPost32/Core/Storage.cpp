#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include "Storage.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#pragma comment(lib, "bcrypt.lib")

namespace easypost
{
namespace
{
struct FileCloser { void operator()(void* handle) const { CloseHandle(handle); } };
using File = std::unique_ptr<void, FileCloser>;
void Require(bool success, const char* error) { if (!success) throw std::runtime_error(error); }
void ValidateRecentFiles(const std::vector<std::string>& files)
{
    Require(files.size() <= RecentFileLimit, "Too many recent collection files.");
    for (const auto& file : files)
    {
        Require(!file.empty() && file.find_first_of("\r\n\0", 0, 3) == file.npos,
            "Invalid recent collection path.");
        const auto path = std::filesystem::path(std::u8string(file.begin(), file.end()));
        Require(path.is_absolute() && path.native().size() < MAX_PATH,
            "Unsupported recent collection path.");
    }
}
void ValidateHistory(const HistoryEntry& entry)
{
    static const std::set<std::string> methods{ "GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS" };
    Require(methods.contains(entry.method) && entry.timestamp.size() == 20 &&
        entry.timestamp.find_first_not_of("0123456789-T:Z") == entry.timestamp.npos &&
        entry.status >= 0 && entry.status <= 999 && entry.elapsedMs >= 0 && entry.url.size() <= 520,
        "Invalid local history metadata.");
}
nlohmann::json HistoryJson(const std::vector<HistoryEntry>& entries)
{
    auto rows = nlohmann::json::array();
    for (const auto& entry : entries)
        rows.push_back({ {"timestamp", entry.timestamp}, {"method", entry.method}, {"url", entry.url},
            {"status", entry.status}, {"elapsedMs", entry.elapsedMs}, {"transportError", entry.transportError} });
    return { {"format", "EasyPost32.history"}, {"version", 1}, {"entries", rows} };
}
size_t DetailsBytes(const HistoryDetails& details)
{
    const auto& request = details.request;
    const auto& response = details.response;
    size_t bytes = request.name.size() + request.method.size() + request.url.size() +
        request.headersText.size() + request.body.size() + response.statusText.size() +
        response.finalUrl.size() + response.rawHeaders.size() + response.body.size();
    for (const auto& [name, value] : response.headers) bytes += name.size() + value.size();
    if (response.sentRequest)
    {
        const auto& sent = *response.sentRequest;
        bytes += sent.method.size() + sent.url.size() + (sent.body ? sent.body->size() : 0);
        for (const auto& [name, value] : sent.headers) bytes += name.size() + value.size();
    }
    if (details.original)
    {
        const auto& original = *details.original;
        bytes += original.name.size() + original.method.size() + original.url.size() +
            original.headersText.size() + original.body.size();
    }
    if (response.error) bytes += response.error->message.size();
    return bytes;
}
void TrimDetails(std::vector<HistoryEntry>& entries)
{
    size_t bytes = 0;
    for (const auto& entry : entries) if (entry.details) bytes += DetailsBytes(*entry.details);
    for (auto& entry : entries)
    {
        if (bytes <= HistoryStore::DetailsBudget) break;
        if (entry.details) { bytes -= DetailsBytes(*entry.details); entry.details.reset(); }
    }
}
}
std::string ReadTextFile(const std::filesystem::path& path, size_t maxBytes)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    Require(input.good(), "Unable to open the local file.");
    const auto size = input.tellg();
    Require(size >= 0 && static_cast<unsigned long long>(size) <= maxBytes, "Local file exceeds its size limit.");
    std::string text(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!text.empty()) input.read(text.data(), static_cast<std::streamsize>(text.size()));
    Require(input.good(), "Unable to read the complete local file.");
    return text;
}
void WriteTextAtomic(const std::filesystem::path& path, const std::string& text)
{
    const auto temporary = path.parent_path() / (L".dp32-" + std::filesystem::path(NewId()).wstring() + L".tmp");
    const auto raw = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    Require(raw != INVALID_HANDLE_VALUE, "Unable to create a temporary file beside the destination.");
    File output(raw);
    try
    {
        for (size_t offset = 0; offset < text.size();)
        {
            const auto size = static_cast<DWORD>((std::min)(text.size() - offset, size_t{1024 * 1024}));
            DWORD written = 0;
            Require(WriteFile(output.get(), text.data() + offset, size, &written, nullptr) && written != 0,
                "Unable to write the complete local file.");
            offset += written;
        }
        Require(FlushFileBuffers(output.get()) != FALSE, "Unable to flush the local file.");
        output.reset();
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
            Require(ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr) != FALSE,
                "Unable to replace the destination; its previous contents were retained.");
        else
            Require(MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE,
                "Unable to install the new local file.");
    }
    catch (...)
    {
        output.reset();
        DeleteFileW(temporary.c_str());
        throw;
    }
}
Collection LoadCollection(const std::filesystem::path& path) { return DecodeCollection(ReadTextFile(path)); }
std::vector<std::string> LoadRecentFiles(const std::filesystem::path& path)
{
    if (!std::filesystem::exists(path)) return {};
    const auto root = nlohmann::json::parse(ReadTextFile(path, 32 * 1024));
    Require(root.at("format") == "EasyPost32.recentFiles" && root.at("version") == 1,
        "Unsupported recent collections format.");
    auto files = root.at("files").get<std::vector<std::string>>();
    ValidateRecentFiles(files);
    return files;
}
void SaveRecentFiles(const std::filesystem::path& path, const std::vector<std::string>& files)
{
    ValidateRecentFiles(files);
    const nlohmann::json root{ {"format", "EasyPost32.recentFiles"}, {"version", 1}, {"files", files} };
    std::filesystem::create_directories(path.parent_path());
    WriteTextAtomic(path, root.dump(2) + "\n");
}
RequestDraft DuplicateHistoryRequest(const HistoryDetails& details, const std::vector<Variable>& variables)
{
    auto draft = ResolveDraft(details.original.value_or(details.request), variables);
    draft.name += " copy";
    return draft;
}

std::filesystem::path CollectionHistoryPath(const std::filesystem::path& directory, const std::string& collectionId)
{
    Require(!collectionId.empty() && collectionId.size() <= 128, "Invalid collection identity for history.");
    std::array<unsigned char, 32> hash{};
    Require(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(collectionId.data())), static_cast<ULONG>(collectionId.size()),
        hash.data(), static_cast<ULONG>(hash.size())) >= 0, "Unable to identify collection history.");
    constexpr char hex[] = "0123456789abcdef";
    std::string name;
    for (auto byte : hash) { name += hex[byte >> 4]; name += hex[byte & 15]; }
    return directory / "history" / (name + ".json");
}

void SaveCollection(const std::filesystem::path& path, const Collection& collection)
{
    WriteTextAtomic(path, EncodeCollection(collection));
}
std::string UtcTimestamp()
{
    SYSTEMTIME time{};
    GetSystemTime(&time);
    char text[32]{};
    sprintf_s(text, "%04u-%02u-%02uT%02u:%02u:%02uZ", time.wYear, time.wMonth, time.wDay,
        time.wHour, time.wMinute, time.wSecond);
    return text;
}
std::string HistoryUrl(const std::string& url, const std::vector<Variable>& variables)
{
    if (std::any_of(variables.begin(), variables.end(), [](const auto& var) { return var.secret; }))
        return "[endpoint omitted]";
    const auto start = url.starts_with("https://") ? size_t{8} : url.starts_with("http://") ? size_t{7} : 0;
    if (!start || url.find_first_of("\r\n\t") != url.npos) return "[endpoint omitted]";
    auto authority = url.substr(start, url.find_first_of("/?#", start) - start);
    if (const auto user = authority.rfind('@'); user != authority.npos) authority.erase(0, user + 1);
    if (authority.empty() || authority.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.:[]") != authority.npos)
        return "[endpoint omitted]";
    return authority.size() <= 512 ? url.substr(0, start) + authority : "[endpoint omitted]";
}
void HistoryStore::Load()
{
    if (m_file.empty() || !std::filesystem::exists(m_file)) return;
    try
    {
        const auto root = nlohmann::json::parse(ReadTextFile(m_file, 512 * 1024));
        Require(root.at("format") == "EasyPost32.history" && root.at("version") == 1 &&
            root.at("entries").is_array() && root.at("entries").size() <= 500, "Unsupported local history format.");
        std::vector<HistoryEntry> entries;
        for (const auto& value : root.at("entries"))
        {
            HistoryEntry entry{ value.at("timestamp").get<std::string>(), value.at("method").get<std::string>(),
                value.at("url").get<std::string>(), value.at("status").get<long>(), value.at("elapsedMs").get<long long>(),
                value.at("transportError").get<bool>() };
            // Loaded history must meet the same conservative URL policy.
            Require(entry.url == "[endpoint omitted]" || HistoryUrl(entry.url, {}) == entry.url, "Unsafe URL in local history.");
            ValidateHistory(entry);
            entries.push_back(std::move(entry));
        }
        for (auto& entry : entries) entry.id = m_nextId++;
        m_entries = std::move(entries);
        ++m_revision;
    }
    catch (const nlohmann::json::exception&) { throw std::runtime_error("Invalid local history JSON."); }
}
void HistoryStore::Record(const HistoryEntry& entry, bool explicitResend)
{
    if (!enabled && !explicitResend) return;
    auto safe = entry;
    safe.url = HistoryUrl(entry.url, {});
    safe.id = m_nextId;
    ValidateHistory(safe);
    auto next = m_entries;
    next.push_back(std::move(safe));
    if (next.size() > 500) next.erase(next.begin());
    TrimDetails(next);
    Require(!m_file.empty(), "Local history storage is unavailable.");
    std::filesystem::create_directories(m_file.parent_path());
    WriteTextAtomic(m_file, HistoryJson(next).dump(2) + "\n");
    m_entries = std::move(next);
    ++m_nextId;
    ++m_revision;
}
void HistoryStore::Clear()
{
    // Persist an empty valid history; failure retains the visible entries.
    if (!m_file.empty() && std::filesystem::exists(m_file)) WriteTextAtomic(m_file, HistoryJson({}).dump(2) + "\n");
    m_entries.clear();
    ++m_revision;
}
}
