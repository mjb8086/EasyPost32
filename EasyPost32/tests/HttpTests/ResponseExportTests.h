#pragma once
#include <functional>
#include <string>
void RunResponseExportTests(const std::string& base, const std::string& truncated,
    const std::function<void(const char*, std::function<void()>)>& test);
