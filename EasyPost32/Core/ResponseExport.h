#pragma once
#include "../Http/HttpClient.h"

namespace easypost
{
// One HAR 1.2 entry for the captured final transfer. Explicit exports include
// supplied credentials/content; nothing here is used for automatic disk history.
std::string ExportResponseHar(const HttpResponse& response);
std::string ResponseBodyExtension(const HttpResponse& response);
}
