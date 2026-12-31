#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "CollectionTests.h"
#include "../../Core/Collection.h"
#include "../../Core/Storage.h"
#include "../../Core/BodyText.h"
#include "../../RequestComposer.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <set>

using namespace easypost;
using nlohmann::json;
namespace
{
void Require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
template<typename F> void Reject(F action)
{
    try { action(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Invalid input unexpectedly accepted");
}
struct Temporary
{
    std::filesystem::path root = std::filesystem::absolute("build");
    std::filesystem::path path = root / ("core-tests-" + NewId());
    Temporary() { std::filesystem::create_directories(root); Require(std::filesystem::create_directory(path), "Test directory collision"); }
    ~Temporary()
    {
        // These are freshly created private fixtures, never a supplied path.
        if (path.is_absolute() && path.parent_path() == root && path.filename().wstring().starts_with(L"core-tests-"))
        { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
    }
};
Collection Sample()
{
    auto value = NewCollection("Synthetic caf\xc3\xa9 collection");
    value.variables = { {"baseUrl", "http://127.0.0.1:8080"}, {"message", "caf\xc3\xa9"} };
    value.items[0].request->method = "POST";
    value.items[0].request->url = "{{baseUrl}}/inspect?token=synthetic-query";
    value.items[0].request->headersText = "X-Repeat: one\r\nX-Repeat: two\r\nUnfinished header";
    value.items[0].request->body = "{\r\n\t\"message\" : \"{{message}}\"\r\n}\r\n  ";
    value.items[0].request->verifyTls = false;
    CollectionItem folder{ NewId(), "Outer", {}, {} };
    CollectionItem nested{ NewId(), "Inner", {}, {} };
    nested.items.push_back(value.items.back());
    value.items.pop_back();
    folder.items.push_back(std::move(nested));
    value.items.push_back(std::move(folder));
    return value;
}
}
void RunCollectionTests(const std::string& base, const std::function<void(const char*, std::function<void()>)>& test)
{
    test("JSON formatting changes whitespace only and preserves duplicate keys and number tokens", []
    {
        const std::string source = R"({"z":1e+9999,"a":-0.000,"a":123456789012345678901234567890,"s":"\u0061\/","v":[true,false,null,{},[]]})";
        const auto pretty = FormatJson(source);
        Require(pretty == "{\n  \"z\": 1e+9999,\n  \"a\": -0.000,\n  \"a\": 123456789012345678901234567890,\n  \"s\": \"\\u0061\\/\",\n  \"v\": [\n    true,\n    false,\n    null,\n    {},\n    []\n  ]\n}", "Formatter changed JSON tokens");
        Require(FormatJson(pretty) == pretty, "Formatting was not idempotent");
        Require(FormatJson(" {\r\n\"a\":1} ") == "{\r\n  \"a\": 1\r\n}", "CRLF style lost");
        Require(FormatJson(" \"caf\xc3\xa9\" ") == "\"caf\xc3\xa9\"", "UTF-8 changed");
    });
    test("JSON templates retain opaque variables and never require secret values", []
    {
        const std::string source = R"({"n":{{count}},"secret":"{{token}}","a":[{{value}},null]})";
        const auto pretty = FormatJson(source, true);
        Require(pretty.find("\"n\": {{count}}") != pretty.npos && pretty.find("\"secret\": \"{{token}}\"") != pretty.npos,
            "Template placeholder changed");
        Require(FormatJson(pretty, true) == pretty, "Template formatting not idempotent");
        Reject([&] { FormatJson(source); }); // Responses must be actual JSON.
        Reject([] { FormatJson("{{invalid name}}", true); });
    });
    test("Invalid JSON formatting fails safely without quoting body content", []
    {
        for (const std::string source : { "", "{", "[1,]", "{\"a\":}", "01", "-", "1.", "1e+", "true false", "{a:1}",
            "{\"a\":1,}", "[1 2]", "/* comment */{}", "\"\\uD800\"", "\"\\xFF\"", "\"line\nline\"" })
            Reject([&] { FormatJson(source); });
        const std::string secret = "{\n\"SYNTHETIC_SECRET\": }";
        try { FormatJson(secret); throw std::logic_error("Invalid JSON accepted"); }
        catch (const std::runtime_error& error)
        {
            const std::string message = error.what();
            Require(message.find("line 2") != message.npos && message.find("column") != message.npos &&
                message.find("SYNTHETIC_SECRET") == message.npos, "Unsafe or missing position diagnostic");
        }
        Reject([] { FormatJson(std::string(130, '[') + "0" + std::string(130, ']')); });
        Reject([] { FormatJson(std::string(32 * 1024 * 1024 + 1, ' ')); });
    });
    test("Content types follow case-insensitive headers and JSON suffixes without guessing bodies", []
    {
        Require(RequestBodyType("") == BodyType::None && RequestBodyType("X-Type: application/json") == BodyType::None, "Absent type inferred");
        Require(RequestBodyType("cOnTeNt-TyPe: Application/JSON; charset=utf-8\r\nX-A: b") == BodyType::Json, "JSON parameters not recognised");
        Require(IsJsonMediaType("application/problem+json") && IsJsonMediaType("application/vnd.api+json; charset=UTF-8") &&
            !IsJsonMediaType("application/jsonp") && !IsJsonMediaType("+json"), "JSON suffix handling incorrect");
        Require(RequestBodyType("Content-Type: text/plain; charset=utf-8") == BodyType::Plain, "Plain text not recognised");
        Require(RequestBodyType("Content-Type: {{type}}") == BodyType::Custom &&
            RequestBodyType("Content-Type: application/octet-stream") == BodyType::Custom &&
            RequestBodyType("Content-Type: application/json\nContent-Type: text/plain") == BodyType::Custom, "Custom/conflicting headers overwritten");
    });
    test("XML media types recognise parameters, text/xml and structured suffixes without altering headers", []
    {
        for (const auto* type : { "application/xml", "TEXT/XML; charset=utf-8", "application/soap+xml", "image/svg+xml; charset=UTF-8" })
        {
            Require(MediaBodyType(type) == BodyType::Xml &&
                RequestBodyType(std::string("content-type: ") + type) == BodyType::Xml, "XML type not recognised");
        }
        Require(MediaBodyType("application/xml-dtd") == BodyType::Custom && MediaBodyType("text/html") == BodyType::Custom &&
            MediaBodyType("+xml") == BodyType::Custom, "Non-XML type incorrectly recognised");
        Require(RequestBodyType("Content-Type: application/xml\nContent-Type: text/plain") == BodyType::Custom, "Conflicting XML headers guessed");
        const std::string headers = "X-Repeat: one\r\nContent-Type: text/xml; charset=utf-8\r\nX-Repeat: two";
        Require(WithContentType(headers, "application/xml") == "X-Repeat: one\r\nContent-Type: application/xml\r\nX-Repeat: two", "XML selection changed unrelated headers");
    });
    test("Content type selection retains arbitrary header source and consolidates duplicates", []
    {
        Require(WithContentType("X-A: one\nContent-Type: text/plain; charset=utf-8\nX-A: two\nunfinished", "application/json") ==
            "X-A: one\nContent-Type: application/json\nX-A: two\nunfinished", "Other header source changed");
        Require(WithContentType("Content-Type: a\r\nX-A: b\r\ncontent-type: c", "text/plain") ==
            "Content-Type: text/plain\r\nX-A: b\r\n", "Duplicate type not consolidated");
        Require(WithContentType("", "application/json") == "Content-Type: application/json" &&
            WithContentType("X-A: b", "text/plain") == "X-A: b\r\nContent-Type: text/plain", "Header insertion incorrect");
    });
    test("Only newly created requests default to JSON and old native/imported headers stay unchanged", []
    {
        Require(NewCollection("Defaults").items.front().request->headersText == "Content-Type: application/json" &&
            NewRequestDraft("New request").headersText == "Content-Type: application/json", "New request type missing");
        auto collection = NewCollection("Old collection");
        collection.items.front().request->headersText.clear();
        Require(DecodeCollection(EncodeCollection(collection)) == collection, "Loading added default headers");
        Require(RequestDraft{}.headersText.empty(), "Neutral draft acquired defaults");
    });
    test("Request moves reorder siblings in both directions and leave no-ops unchanged", []
    {
        auto collection = NewCollection("Reorder");
        const auto first = collection.items[0];
        const auto second = collection.items[1];
        Require(MoveRequest(collection, first.id, second.id, RequestDrop::After), "Cannot move request down");
        Require(collection.items[0] == second && collection.items[1] == first, "Downward move lost order or content");
        const auto unchanged = collection;
        Require(!MoveRequest(collection, first.id, second.id, RequestDrop::After), "Unchanged position reported a move");
        Require(!MoveRequest(collection, first.id, first.id, RequestDrop::Before), "Self drop reported a move");
        Require(!MoveRequest(collection, first.id, "", RequestDrop::Into), "Appending last request reported a move");
        Require(collection == unchanged, "No-op move changed collection data");
        Require(MoveRequest(collection, first.id, second.id, RequestDrop::Before), "Cannot move request up");
        Require(collection.items[0] == first && collection.items[1] == second, "Upward move lost order or content");
    });
    test("Cross-folder request moves preserve identifiers, raw source, TLS and collection metadata", []
    {
        auto collection = Sample();
        collection.description = "Keep collection metadata";
        collection.compatibilityNotes = { "Keep compatibility notes" };
        collection.items[0].description = "Keep request metadata";
        const auto request = collection.items[0];
        const auto outer = collection.items[1].id;
        const auto inner = collection.items[1].items[0].id;
        const auto nested = collection.items[1].items[0].items[0];
        const auto variables = collection.variables;
        Require(MoveRequest(collection, request.id, inner, RequestDrop::Into), "Cannot move into nested folder");
        Require(collection.items.size() == 1 && FindItem(collection.items, inner)->items.back() == request,
            "Moving root sibling invalidated the destination or request");
        Require(MoveRequest(collection, request.id, nested.id, RequestDrop::Before), "Cannot insert in destination order");
        Require(FindItem(collection.items, inner)->items[0] == request, "Destination order is wrong");
        Require(MoveRequest(collection, request.id, outer, RequestDrop::Into), "Cannot move to ancestor folder");
        Require(FindItem(collection.items, outer)->items.back() == request, "Ancestor move lost request data");
        Require(collection.variables == variables && collection.description == "Keep collection metadata" &&
            collection.compatibilityNotes == std::vector<std::string>{ "Keep compatibility notes" }, "Move changed collection metadata");
        Require(DecodeCollection(EncodeCollection(collection)) == collection, "Moved hierarchy is not persistable");
    });
    test("Moving requests out to the root remains safe when ancestor vectors relocate", []
    {
        auto collection = Sample();
        const auto inner = collection.items[1].items[0].id;
        const auto nested = collection.items[1].items[0].items[0];
        collection.items.shrink_to_fit();
        Require(MoveRequest(collection, nested.id, "", RequestDrop::Into), "Cannot move nested request to root");
        Require(collection.items.back() == nested && FindItem(collection.items, inner)->items.empty(),
            "Root vector relocation damaged the source subtree");
        Require(MoveRequest(collection, nested.id, inner, RequestDrop::After), "Cannot insert beside nested folder");
        Require(collection.items[1].items.back() == nested, "After-folder insertion chose wrong parent");
        Require(MoveRequest(collection, nested.id, collection.items[0].id, RequestDrop::Before),
            "Cannot move before root sibling using model-owned IDs");
        Require(collection.items.front() == nested, "Move before ancestor sibling damaged the request");
    });
    test("Invalid request move targets cannot remove data or turn requests into folders", []
    {
        auto collection = Sample();
        const auto original = collection;
        const auto request = collection.items[0].id;
        const auto folder = collection.items[1].id;
        const auto other = collection.items[1].items[0].items[0].id;
        Require(!MoveRequest(collection, "missing", folder, RequestDrop::Into), "Missing source accepted");
        Require(!MoveRequest(collection, request, "missing", RequestDrop::After), "Missing target accepted");
        Require(!MoveRequest(collection, request, other, RequestDrop::Into), "Request accepted child item");
        Require(!MoveRequest(collection, folder, request, RequestDrop::Before), "Folder accepted as request source");
        Require(!MoveRequest(collection, request, "", RequestDrop::Before), "Invalid root position accepted");
        Require(collection == original, "Rejected move changed the collection");
    });
    test("Request moves enforce the native depth limit before changing the model", []
    {
        auto collection = NewCollection("Depth boundary");
        const auto request = collection.items[0].id;
        collection.items.push_back({ NewId(), "Level 1", {}, {} });
        auto* folder = &collection.items.back();
        std::string allowed;
        for (int depth = 2; depth <= 32; ++depth)
        {
            if (depth == 32) allowed = folder->id;
            folder->items.push_back({ NewId(), "Nested", {}, {} });
            folder = &folder->items.back();
        }
        const auto deepest = folder->id;
        const auto original = collection;
        Require(!MoveRequest(collection, request, deepest, RequestDrop::Into), "Request exceeded depth limit");
        Require(collection == original, "Rejected deep move changed the collection");
        Require(MoveRequest(collection, request, allowed, RequestDrop::Into), "Valid boundary depth rejected");
        Require(DecodeCollection(EncodeCollection(collection)) == collection, "Boundary move cannot be saved");
    });
    test("Saved collection retains cross-folder moves and exact new sibling order on reopen", []
    {
        Temporary temporary;
        auto collection = Sample();
        const auto first = collection.items[0];
        const auto inner = collection.items[1].items[0].id;
        const auto second = collection.items[1].items[0].items[0];
        Require(MoveRequest(collection, first.id, second.id, RequestDrop::Before), "Cross-folder reorder failed");
        const auto path = temporary.path / "moved.dp32.json";
        SaveCollection(path, collection);
        auto loaded = LoadCollection(path);
        Require(loaded == collection, "Saved move did not survive reopen");
        Require(FindItem(loaded.items, inner)->items == std::vector<CollectionItem>{ first, second }, "Reopened order differs");
    });
    test("Native collection round trip preserves nested order, UTF-8, raw source and TLS", []
    {
        const auto source = Sample();
        Require(DecodeCollection(EncodeCollection(source)) == source, "Native round trip lost supported fields");
    });
    test("Atomic save and reopen preserve an existing collection", []
    {
        Temporary temporary;
        const auto path = temporary.path / L"caf\x00e9.dp32.json";
        auto source = Sample();
        SaveCollection(path, source);
        source.name = "Replacement";
        SaveCollection(path, source);
        Require(LoadCollection(path) == source, "Atomic replacement lost collection data");
        Require(std::distance(std::filesystem::directory_iterator(temporary.path), std::filesystem::directory_iterator{}) == 1,
            "Temporary save file was left behind");
    });
    test("Failed atomic replacement retains the complete original file", []
    {
        Temporary temporary;
        const auto path = temporary.path / "locked.dp32.json";
        const auto source = Sample();
        SaveCollection(path, source);
        HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        Require(lock != INVALID_HANDLE_VALUE, "Cannot lock fixture");
        try
        {
            auto changed = source;
            changed.name = "Must not replace";
            Reject([&] { SaveCollection(path, changed); });
        }
        catch (...) { CloseHandle(lock); throw; }
        CloseHandle(lock);
        Require(LoadCollection(path) == source, "Failed save damaged the original");
    });
    test("Secret variable values are omitted and require re-entry after reopen", []
    {
        auto source = Sample();
        source.variables.push_back({"token", "synthetic-secret-never-save", true});
        const auto encoded = EncodeCollection(source);
        Require(encoded.find("synthetic-secret-never-save") == encoded.npos, "Secret value persisted");
        const auto loaded = DecodeCollection(encoded);
        Require(loaded.variables.back().secret && loaded.variables.back().value.empty(), "Secret marker lost");
        RequestDraft draft;
        draft.url = "http://127.0.0.1/{{token}}";
        Reject([&] { (void)ResolveDraft(draft, loaded.variables); });
    });
    test("Malformed JSON, versions and field types fail without mutating the model", []
    {
        const auto source = Sample();
        Reject([] { (void)DecodeCollection("{"); });
        auto value = json::parse(EncodeCollection(source));
        value["version"] = 2;
        Reject([&] { (void)DecodeCollection(value.dump()); });
        value["version"] = "1";
        Reject([&] { (void)DecodeCollection(value.dump()); });
        Require(source.name == "Synthetic caf\xc3\xa9 collection", "Rejected load mutated existing content");
    });
    test("Duplicate JSON keys, identifiers and unknown native fields are rejected", []
    {
        Reject([] { (void)DecodeCollection("{\"version\":1,\"version\":2}"); });
        auto value = json::parse(EncodeCollection(Sample()));
        value["items"][1]["id"] = value["items"][0]["id"];
        Reject([&] { (void)DecodeCollection(value.dump()); });
        value = json::parse(EncodeCollection(Sample()));
        value["futureField"] = true;
        Reject([&] { (void)DecodeCollection(value.dump()); });
    });
    test("Plaintext values on marked secret fields are rejected on load", []
    {
        auto value = json::parse(EncodeCollection(Sample()));
        value["variables"].push_back({{"name", "token"}, {"secret", true}, {"value", "must-not-load"}});
        Reject([&] { (void)DecodeCollection(value.dump()); });
    });
    test("Oversized files, excessive folder depth and embedded NUL text are rejected", []
    {
        Reject([] { (void)DecodeCollection(std::string(32 * 1024 * 1024 + 1, ' ')); });
        auto value = json::parse(EncodeCollection(Sample()));
        value["name"] = std::string("a\0b", 3);
        Reject([&] { (void)DecodeCollection(value.dump()); });
        auto source = Sample();
        for (int depth = 0; depth < 34; ++depth)
        {
            CollectionItem folder{NewId(), "Nested", {}, std::move(source.items)};
            source.items = {std::move(folder)};
        }
        Reject([&] { (void)EncodeCollection(source); });
    });
    test("Variable substitution is send-only and does not URL-encode or format bytes", []
    {
        auto source = Sample();
        auto draft = *source.items[0].request;
        draft.headersText = "X-Message: {{message}}\r\nX-Repeat: one\r\nX-Repeat: two";
        draft.url += "&literal=%2F+a";
        const auto resolved = ResolveDraft(draft, source.variables);
        Require(resolved.url.ends_with("&literal=%2F+a") && resolved.body == "{\r\n\t\"message\" : \"caf\xc3\xa9\"\r\n}\r\n  ",
            "Expansion formatted or encoded source");
        Require(draft.body.find("{{message}}") != draft.body.npos && draft.url.starts_with("{{baseUrl}}"), "Source was mutated");
    });
    test("Resolved variable request reaches the real loopback HTTP engine", [&]
    {
        RequestDraft draft;
        draft.method = "POST";
        draft.url = "{{baseUrl}}/inspect?raw=%2F+a";
        draft.headersText = "X-Token: {{token}}";
        draft.body = "  {{payload}}\r\n";
        const auto resolved = ResolveDraft(draft, {{"baseUrl", base}, {"token", "synthetic-session-secret", true}, {"payload", "{ \"a\" : 1 }"}});
        HttpRequest request;
        std::string error;
        Require(ComposeRequest(resolved, request, error), "Composition failed");
        const auto response = Execute(request);
        Require(!response.error && response.status == 200, "Resolved HTTP request failed");
        const auto body = json::parse(response.body);
        Require(body["query"] == "raw=%2F+a" && body["body_hex"] == "20207b20226122203a2031207d0d0a", "Resolved wire bytes differ");
    });
    test("Unresolved, duplicate, malformed and recursive variables fail clearly", []
    {
        RequestDraft draft;
        draft.url = "{{missing}}/ready";
        Reject([&] { (void)ResolveDraft(draft, {}); });
        Reject([&] { (void)ResolveDraft(draft, {{"a", "one"}, {"a", "two"}}); });
        draft.url = "{{a}}";
        Reject([&] { (void)ResolveDraft(draft, {{"a", "{{b}}"}, {"b", "value"}}); });
        draft.url = "{{unclosed";
        Reject([&] { (void)ResolveDraft(draft, {}); });
        draft.url = "stray}}";
        Reject([&] { (void)ResolveDraft(draft, {}); });
    });
    test("URL and header variable values cannot inject new lines", []
    {
        RequestDraft draft;
        draft.url = "http://127.0.0.1/ready";
        draft.headersText = "X-Value: {{value}}";
        Reject([&] { (void)ResolveDraft(draft, {{"value", "ok\r\nAuthorization: synthetic"}}); });
        draft.headersText.clear();
        draft.body = "{{value}}";
        Require(ResolveDraft(draft, {{"value", "body\r\nallowed"}}).body == "body\r\nallowed", "Body expansion lost line breaks");
    });
    test("Folder duplication renews nested IDs and preserves original ordering", []
    {
        const auto source = Sample();
        auto copy = source.items[1];
        RenewIds(copy);
        Require(copy.id != source.items[1].id && copy.items[0].items[0].id != source.items[1].items[0].items[0].id &&
            copy.items[0].items[0].request == source.items[1].items[0].items[0].request, "Duplicate shared IDs or lost data");
    });
    test("Recent collection files round-trip UTF-8 paths without inspecting the named files", []
    {
        Temporary temporary;
        const auto file = temporary.path / "preferences" / "recent-files.json";
        Require(LoadRecentFiles(file).empty(), "Missing recent files list was not empty");
        const std::vector<std::string> paths{ "C:\\synthetic\\caf\xc3\xa9 & API.dp32.json", "\\\\unavailable-server\\share\\collection.dp32.json" };
        SaveRecentFiles(file, paths);
        Require(LoadRecentFiles(file) == paths, "Recent file paths changed on round-trip");
        const auto root = json::parse(ReadTextFile(file));
        Require(root.size() == 3 && root["format"] == "EasyPost32.recentFiles" && root["version"] == 1,
            "Recent files persisted unexpected data");
    });
    test("Recent collection preferences reject malformed, oversized and unsupported input", []
    {
        Temporary temporary;
        const auto file = temporary.path / "recent-files.json";
        for (const auto* text : { "{", "{}", R"({"format":"EasyPost32.recentFiles","version":99,"files":[]})",
            R"({"format":"EasyPost32.recentFiles","version":1,"files":[12]})" })
        {
            WriteTextAtomic(file, text);
            Reject([&] { LoadRecentFiles(file); });
        }
        WriteTextAtomic(file, std::string(32 * 1024 + 1, ' '));
        Reject([&] { LoadRecentFiles(file); });
        for (const auto& path : std::vector<std::string>{ "", "relative.dp32.json", "C:\\synthetic\nfile.dp32.json", std::string("C:\\synthetic\0file", 17), "C:\\" + std::string(260, 'x') })
            Reject([&] { SaveRecentFiles(file, {path}); });
        Reject([&] { SaveRecentFiles(file, std::vector<std::string>(RecentFileLimit + 1, "C:\\synthetic.dp32.json")); });
    });
    test("Failed recent collection preference saves preserve the previous complete list", []
    {
        Temporary temporary;
        const auto file = temporary.path / "recent-files.json";
        const std::vector<std::string> original{ "C:\\synthetic.dp32.json" };
        SaveRecentFiles(file, original);
        const auto handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        Require(handle != INVALID_HANDLE_VALUE, "Could not lock synthetic recent files list");
        try { Reject([&] { SaveRecentFiles(file, { "C:\\different.dp32.json" }); }); }
        catch (...) { CloseHandle(handle); throw; }
        CloseHandle(handle);
        Require(LoadRecentFiles(file) == original, "Failed recent files save changed the original list");
    });
    test("History URL omits user info, paths, queries, fragments and secret endpoints", []
    {
        Require(HistoryUrl("https://user:synthetic-password@example.invalid:8443/secret/token?api_key=synthetic#fragment", {}) ==
            "https://example.invalid:8443", "History retained sensitive URL components");
        Require(HistoryUrl("https://secret-host.invalid/", {{"private", "secret-host.invalid", true}}) == "[endpoint omitted]",
            "History retained a secret endpoint");
    });
    test("History is opt-in and stores only metadata fields", []
    {
        Temporary temporary;
        const auto path = temporary.path / "history.json";
        HistoryStore store(path);
        HistoryEntry entry{ UtcTimestamp(), "POST", HistoryUrl("http://127.0.0.1/hidden?token=synthetic", {}), 200, 12, false };
        store.Record(entry);
        Require(!std::filesystem::exists(path), "Disabled history wrote a file");
        store.enabled = true;
        store.Record(entry);
        const auto text = ReadTextFile(path);
        Require(text.find("hidden") == text.npos && text.find("synthetic") == text.npos && text.find("body") == text.npos &&
            json::parse(text)["entries"][0].size() == 6, "History included non-metadata content");
        HistoryStore loaded(path);
        loaded.Load();
        Require(!loaded.enabled && loaded.Entries().size() == 1, "History enabled itself or lost entries");
        loaded.Clear();
        HistoryStore cleared(path);
        cleared.Load();
        Require(cleared.Entries().empty(), "Cleared history remained on disk");
    });
    test("Malformed history is rejected without replacing visible entries", []
    {
        Temporary temporary;
        const auto path = temporary.path / "history.json";
        HistoryStore store(path);
        store.enabled = true;
        store.Record({UtcTimestamp(), "GET", "http://127.0.0.1", 200, 1});
        WriteTextAtomic(path, "{\"format\":\"unknown\"}");
        Reject([&] { store.Load(); });
        Require(store.Entries().size() == 1, "Failed history load changed existing entries");
        store.Clear();
    });
    test("History sanitizes caller URLs again and bounds retained entries to 500", []
    {
        Temporary temporary;
        const auto path = temporary.path / "history.json";
        HistoryStore store(path);
        store.enabled = true;
        store.Record({UtcTimestamp(), "GET", "https://name:password@example.invalid/private?secret=value", 200, 0});
        auto root = json::parse(ReadTextFile(path));
        Require(root["entries"][0]["url"] == "https://example.invalid", "History trusted an unsanitized caller URL");
        auto entry = root["entries"][0];
        root["entries"] = json::array();
        for (int index = 0; index < 500; ++index)
        {
            entry["elapsedMs"] = index;
            root["entries"].push_back(entry);
        }
        WriteTextAtomic(path, root.dump());
        store.Load();
        store.Record({UtcTimestamp(), "POST", "https://example.invalid", 201, 500});
        HistoryStore loaded(path);
        loaded.Load();
        Require(loaded.Entries().size() == 500 && loaded.Entries().front().elapsedMs == 1 &&
            loaded.Entries().back().elapsedMs == 500, "History retention did not discard the oldest entry");
    });
    test("History duplicates resolve original templates with current variables without changing captured sends", []
    {
        RequestDraft original = NewRequestDraft("Historical");
        original.method = "POST";
        original.url = "{{baseUrl}}/items";
        original.headersText = "Authorization: Bearer {{token}}\r\nX-Repeat: one\r\nX-Repeat: two";
        original.body = " {\r\n \"value\" : \"{{value}}\"\r\n} ";
        original.verifyTls = false;
        const std::vector<Variable> before{ {"baseUrl", "https://old.example"}, {"token", "old-token", true}, {"value", "old"} };
        const std::vector<Variable> after{ {"baseUrl", "https://new.example"}, {"token", "new-token", true}, {"value", "new"} };
        HistoryDetails details{ ResolveDraft(original, before), {}, original };
        const auto duplicate = DuplicateHistoryRequest(details, after);
        Require(duplicate.url == "https://new.example/items" && duplicate.name == "Historical copy" &&
            duplicate.headersText == "Authorization: Bearer new-token\r\nX-Repeat: one\r\nX-Repeat: two" &&
            duplicate.body == " {\r\n \"value\" : \"new\"\r\n} " && !duplicate.verifyTls,
            "Duplicate did not use current variables while retaining exact authored formatting and TLS");
        Require(details.request.url == "https://old.example/items" && details.request.headersText.find("old-token") != std::string::npos &&
            details.original->url == original.url, "Duplicate mutated the captured send or original template");
        Reject([&] { DuplicateHistoryRequest(details, {}); });
    });
    test("Collection history uses safe separate paths and clearing one collection leaves another intact", []
    {
        Temporary temporary;
        const auto first = CollectionHistoryPath(temporary.path, "../../unsafe:collection");
        const auto second = CollectionHistoryPath(temporary.path, "another collection");
        Require(first.parent_path() == temporary.path / "history" && first.filename().string().size() == 69 &&
            first != second && first == CollectionHistoryPath(temporary.path, "../../unsafe:collection"), "History identity escaped its directory or was unstable");
        HistoryStore a(first), b(second);
        a.Record({ UtcTimestamp(), "GET", "https://example.invalid", 200, 1 }, true);
        b.Record({ UtcTimestamp(), "POST", "https://example.invalid", 201, 2 }, true);
        a.Clear();
        HistoryStore reopened(second); reopened.Load();
        Require(a.Entries().empty() && reopened.Entries().size() == 1 && reopened.Entries()[0].status == 201,
            "Clearing collection history affected another collection");
    });
    test("History details retain the sent snapshot but never reach the metadata file", []
    {
        Temporary temporary;
        const auto path = temporary.path / "history.json";
        HistoryStore store(path);
        store.enabled = true;
        RequestDraft draft{"Synthetic send"};
        draft.method = "POST";
        draft.url = "https://example.invalid/path?token=SYNTHETIC_QUERY";
        draft.headersText = "Authorization: Bearer SYNTHETIC_HEADER\r\nX-Repeat: one\r\nX-Repeat: two";
        draft.body = "{\r\n \"body\" : \"SYNTHETIC_REQUEST\"\r\n}\r\n";
        draft.verifyTls = false;
        HttpResponse response;
        response.status = 200;
        response.rawHeaders = "Set-Cookie: SYNTHETIC_COOKIE\r\n";
        response.body = "SYNTHETIC_RESPONSE";
        HistoryEntry entry{UtcTimestamp(), "POST", HistoryUrl(draft.url, {}), 200, 5};
        entry.details = std::make_shared<const HistoryDetails>(HistoryDetails{draft, response, draft});
        store.Record(entry);
        draft.body = "Changed after Send";
        Require(store.Entries()[0].details->request.body.find("SYNTHETIC_REQUEST") != std::string::npos &&
            !store.Entries()[0].details->request.verifyTls && store.Entries()[0].details->response.body == response.body,
            "History lost its original request, response or TLS snapshot");
        const auto text = ReadTextFile(path);
        Require(text.find("SYNTHETIC_") == text.npos && json::parse(text)["entries"][0].size() == 6,
            "Detailed history leaked into persistent metadata");
        HistoryStore reopened(path); reopened.Load();
        Require(reopened.Entries().size() == 1 && !reopened.Entries()[0].details && reopened.Entries()[0].id != 0 &&
            !reopened.enabled, "Reopened metadata pretended to have request/response details");
    });
    test("Explicit history resend appends a new result without enabling automatic recording", []
    {
        Temporary temporary;
        HistoryStore store(temporary.path / "history.json");
        HistoryEntry original{UtcTimestamp(), "GET", "http://127.0.0.1", 200, 1};
        original.details = std::make_shared<const HistoryDetails>(HistoryDetails{RequestDraft{"Original"}, HttpResponse{}});
        store.Record(original);
        Require(store.Entries().empty(), "Default recording was enabled");
        store.Record(original, true);
        const auto id = store.Entries()[0].id;
        const auto revision = store.Revision();
        auto replay = original; replay.status = 500; replay.elapsedMs = 2;
        store.Record(replay, true);
        Require(!store.enabled && store.Entries().size() == 2 && store.Entries()[0].id == id &&
            store.Entries()[1].id > id && store.Entries()[0].status == 200 && store.Entries()[1].status == 500 &&
            store.Revision() > revision, "Resend overwrote the original, reused an ID or enabled automatic recording");
        store.Clear();
        Require(store.Entries().empty(), "Clear retained replay rows");
    });
    test("History releases the oldest detailed snapshots at the memory budget while keeping metadata", []
    {
        Temporary temporary;
        HistoryStore store(temporary.path / "history.json");
        store.enabled = true;
        std::weak_ptr<const HistoryDetails> oldest, newest;
        for (int index = 0; index < 2; ++index)
        {
            HistoryDetails details;
            details.request.body.assign(HistoryStore::DetailsBudget / 2 + 1, 'x');
            HistoryEntry entry{UtcTimestamp(), "POST", "http://127.0.0.1", 200, index};
            entry.details = std::make_shared<const HistoryDetails>(std::move(details));
            if (index == 0) oldest = entry.details; else newest = entry.details;
            store.Record(entry);
        }
        Require(store.Entries().size() == 2 && !store.Entries()[0].details && store.Entries()[1].details &&
            oldest.expired() && !newest.expired(), "History memory budget did not release the oldest snapshot");
        store.Clear();
        Require(newest.expired(), "Clear retained session detail buffers");
    });
    test("History memory budget includes both authored templates and resolved request bytes", []
    {
        Temporary temporary;
        HistoryStore store(temporary.path / "history.json");
        HistoryDetails details;
        details.request.body.assign(HistoryStore::DetailsBudget / 2 + 1, 'a');
        details.original = RequestDraft{};
        details.original->body.assign(HistoryStore::DetailsBudget / 2 + 1, 'b');
        HistoryEntry entry{ UtcTimestamp(), "POST", "http://127.0.0.1", 200, 1 };
        entry.details = std::make_shared<const HistoryDetails>(std::move(details));
        store.Record(entry, true);
        Require(store.Entries().size() == 1 && !store.Entries()[0].details,
            "Authored templates escaped the collection history memory budget");
    });
    test("Failed history writes retain the original visible detail snapshot and revision", []
    {
        Temporary temporary;
        const auto path = temporary.path / "history.json";
        HistoryStore store(path); store.enabled = true;
        HistoryEntry entry{UtcTimestamp(), "GET", "http://127.0.0.1", 200, 1};
        entry.details = std::make_shared<const HistoryDetails>();
        store.Record(entry);
        const auto original = store.Entries()[0].details;
        const auto revision = store.Revision();
        const auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        Require(handle != INVALID_HANDLE_VALUE, "Could not lock synthetic history file");
        try { Reject([&] { store.Record(entry); }); }
        catch (...) { CloseHandle(handle); throw; }
        CloseHandle(handle);
        Require(store.Entries().size() == 1 && store.Entries()[0].details == original && store.Revision() == revision,
            "Failed save altered history snapshots");
    });
    test("Checked-in loopback collection is a valid native sample", []
    {
        const auto sample = LoadCollection(std::filesystem::path("tests") / "Fixtures" / "loopback.dp32.json");
        Require(sample.items.size() == 2 && sample.items[0].items.size() == 2 && sample.variables[0].name == "baseUrl",
            "Sample collection has unexpected structure");
        Require(DecodeCollection(EncodeCollection(sample)) == sample, "Sample did not round trip");
    });
    test("Comprehensive sample collection loads, resolves and round trips with all methods and five XML examples", [&]
    {
        auto sample = LoadCollection(std::filesystem::path("tests") / "Fixtures" / "sample-api.dp32.json");
        Require(DecodeCollection(EncodeCollection(sample)) == sample, "Comprehensive sample did not round trip");
        Require(sample.items.size() == 2 && sample.items[1].items.size() == 5,
            "Sample must keep XML to five examples");
        sample.variables[0].value = base;
        std::set<std::string> methods;
        size_t count = 0;
        auto inspect = [&](auto&& self, const std::vector<CollectionItem>& items) -> void
        {
            for (const auto& item : items)
                if (item.request)
                {
                    const auto resolved = ResolveDraft(*item.request, sample.variables);
                    Require(resolved.url.starts_with(base + "/") && resolved.verifyTls,
                        "Sample must target the chosen loopback address with TLS verification enabled");
                    Require(resolved.url.find("{{") == std::string::npos && resolved.body.find("{{") == std::string::npos,
                        "Sample left unresolved variables");
                    HttpRequest request;
                    std::string error;
                    Require(ComposeRequest(resolved, request, error), "Sample request headers cannot be sent");
                    methods.insert(resolved.method);
                    ++count;
                }
                else self(self, item.items);
        };
        inspect(inspect, sample.items);
        Require(count == 39 && methods == std::set<std::string>{"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"},
            "Sample must cover 39 requests and all seven supported methods");
    });
}
