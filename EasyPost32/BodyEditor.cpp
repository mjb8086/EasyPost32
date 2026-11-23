#include "framework.h"
#include "BodyEditor.h"
#include <scintilla/ILexer.h>
#include <lexilla/SciLexer.h>
#include <filesystem>

namespace
{
struct EditorLibraries
{
    HMODULE scintilla = nullptr, lexilla = nullptr;
    using CreateLexerFunction = Scintilla::ILexer5* (__stdcall*)(const char*);
    CreateLexerFunction createLexer = nullptr;
    ~EditorLibraries() { if (lexilla) FreeLibrary(lexilla); if (scintilla) FreeLibrary(scintilla); }
};
EditorLibraries libraries;
}

bool CBodyEditor::LoadLibraries()
{
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(nullptr, path, _countof(path));
    if (!length || length >= _countof(path)) return false;
    const auto directory = std::filesystem::path(path).parent_path();
    constexpr DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;
    libraries.scintilla = LoadLibraryExW((directory / L"Scintilla.dll").c_str(), nullptr, flags);
    libraries.lexilla = LoadLibraryExW((directory / L"Lexilla.dll").c_str(), nullptr, flags);
    if (!libraries.scintilla || !libraries.lexilla) return false;
    // Copy the address without a non-portable object/function pointer cast.
    const auto address = GetProcAddress(libraries.lexilla, "CreateLexer");
    static_assert(sizeof(address) == sizeof(libraries.createLexer));
    memcpy(&libraries.createLexer, &address, sizeof(address));
    return libraries.createLexer != nullptr;
}

void CBodyEditor::Initialize(bool readOnly)
{
    m_readOnly = readOnly;
    SendMessage(SCI_SETCODEPAGE, SC_CP_UTF8);
    SendMessage(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<LPARAM>("Consolas"));
    SendMessage(SCI_STYLESETSIZE, STYLE_DEFAULT, 10);
    SendMessage(SCI_STYLESETFORE, STYLE_DEFAULT, RGB(24, 24, 24));
    SendMessage(SCI_STYLESETBACK, STYLE_DEFAULT, GetSysColor(COLOR_WINDOW));
    SendMessage(SCI_STYLECLEARALL);
    SendMessage(SCI_SETMARGINWIDTHN, 0, 0);
    SendMessage(SCI_SETMARGINWIDTHN, 1, 0);
    SendMessage(SCI_SETMARGINWIDTHN, 2, 0);
    SendMessage(SCI_SETSCROLLWIDTH, 1);
    SendMessage(SCI_SETSCROLLWIDTHTRACKING, TRUE);
    SendMessage(SCI_SETTABWIDTH, 2);
    SendMessage(SCI_SETUSETABS, FALSE);
    SendMessage(SCI_SETEOLMODE, SC_EOL_CRLF);
    SendMessage(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);
    SendMessage(SCI_SETREADONLY, readOnly);
    // Form traversal owns Tab; Enter remains a source-editing newline.
    SendMessage(SCI_CLEARCMDKEY, SCK_TAB);
    SendMessage(SCI_CLEARCMDKEY, SCK_TAB | (SCMOD_SHIFT << 16));
}

std::string CBodyEditor::Text() const
{
    const auto length = static_cast<size_t>(SendMessage(SCI_GETTEXTLENGTH));
    std::string text(length + 1, '\0');
    SendMessage(SCI_GETTEXT, length + 1, reinterpret_cast<LPARAM>(text.data()));
    text.resize(length);
    return text;
}
void CBodyEditor::SetText(const std::string& text)
{
    SendMessage(SCI_SETREADONLY, FALSE);
    SendMessage(SCI_SETTEXT, 0, reinterpret_cast<LPARAM>(text.c_str()));
    SendMessage(SCI_EMPTYUNDOBUFFER);
    SendMessage(SCI_SETSAVEPOINT);
    SendMessage(SCI_SETREADONLY, m_readOnly);
}
void CBodyEditor::ReplaceText(const std::string& text)
{
    SendMessage(SCI_BEGINUNDOACTION);
    SendMessage(SCI_SETTARGETSTART, 0);
    SendMessage(SCI_SETTARGETEND, SendMessage(SCI_GETTEXTLENGTH));
    SendMessage(SCI_REPLACETARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
    SendMessage(SCI_ENDUNDOACTION);
    SendMessage(SCI_GOTOPOS, 0);
}
void CBodyEditor::SetJson(bool enabled)
{
    if (m_json == enabled) return;
    m_json = enabled;
    SendMessage(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(libraries.createLexer(enabled ? "json" : "null")));
    // The null lexer does not overwrite existing token styles.
    SendMessage(SCI_CLEARDOCUMENTSTYLE);
    if (enabled)
    {
        SendMessage(SCI_STYLESETFORE, SCE_JSON_PROPERTYNAME, RGB(128, 32, 96));
        SendMessage(SCI_STYLESETFORE, SCE_JSON_STRING, RGB(0, 112, 48));
        SendMessage(SCI_STYLESETFORE, SCE_JSON_STRINGEOL, RGB(0, 112, 48));
        SendMessage(SCI_STYLESETFORE, SCE_JSON_NUMBER, RGB(0, 80, 176));
        SendMessage(SCI_STYLESETFORE, SCE_JSON_KEYWORD, RGB(0, 64, 192));
        SendMessage(SCI_STYLESETFORE, SCE_JSON_ESCAPESEQUENCE, RGB(160, 64, 0));
        SendMessage(SCI_SETKEYWORDS, 0, reinterpret_cast<LPARAM>("true false null"));
        SendMessage(SCI_SETPROPERTY, reinterpret_cast<WPARAM>("lexer.json.escape.sequence"), reinterpret_cast<LPARAM>("1"));
    }
    SendMessage(SCI_COLOURISE, 0, -1);
}
