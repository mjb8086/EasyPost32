#pragma once
#include <string>
#include <scintilla/Scintilla.h>

// The only Scintilla boundary; collection/HTTP code continues to own UTF-8 text.
class CBodyEditor : public CWnd
{
public:
    static bool LoadLibraries();
    void Initialize(bool readOnly);
    std::string Text() const;
    void SetText(const std::string& text);
    void ReplaceText(const std::string& text);
    void SetJson(bool enabled);
private:
    bool m_json = false;
    bool m_readOnly = false;
};
