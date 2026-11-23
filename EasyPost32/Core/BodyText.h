#pragma once
#include <string>
#include <string_view>

namespace easypost
{
enum class BodyType { None, Json, Xml, Plain, Custom };
bool IsJsonMediaType(std::string_view value);
BodyType MediaBodyType(std::string_view value);
bool HeaderNameEquals(std::string_view left, std::string_view right);
BodyType RequestBodyType(std::string_view headers);
// Replace Content-Type lines only, preserving all other header source bytes.
std::string WithContentType(std::string_view headers, std::string_view value);
// Whitespace-only formatting. Errors contain a position, never source content.
// Request templates may use opaque {{variables}} in value positions.
std::string FormatJson(std::string_view source, bool allowVariables = false);
}
