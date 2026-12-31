#include "framework.h"
#include "BodyEditor.h"
#include <scintilla/ILexer.h>
#include <lexilla/SciLexer.h>
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <vector>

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

BEGIN_MESSAGE_MAP(CBodyEditor, CWnd)
    ON_NOTIFY_REFLECT_EX(SCN_MODIFIED, &CBodyEditor::OnTextModified)
    ON_NOTIFY_REFLECT_EX(SCN_ZOOM, &CBodyEditor::OnZoomChanged)
END_MESSAGE_MAP()

bool CBodyEditor::LoadLibraries()
{
    std::vector<wchar_t> path(32768);
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return false;
    const auto directory = std::filesystem::path(path.data()).parent_path();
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
    SendMessage(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    SendMessage(SCI_SETMARGINMASKN, 0, 0);
    SendMessage(SCI_SETMARGINWIDTHN, 1, 0);
    SendMessage(SCI_SETMARGINWIDTHN, 2, 0);
    StyleLineNumbers();
    SendMessage(SCI_SETSCROLLWIDTH, 1);
    SendMessage(SCI_SETSCROLLWIDTHTRACKING, TRUE);
    SendMessage(SCI_SETTABWIDTH, 2);
    SendMessage(SCI_SETUSETABS, TRUE);
    SendMessage(SCI_SETEOLMODE, SC_EOL_CRLF);
    SendMessage(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);
    SendMessage(SCI_SETREADONLY, readOnly);
    // The request form routes these explicitly; response panes retain traversal.
    SendMessage(SCI_CLEARCMDKEY, SCK_TAB);
    SendMessage(SCI_CLEARCMDKEY, SCK_TAB | (SCMOD_SHIFT << 16));
}

void CBodyEditor::StyleLineNumbers()
{
    SendMessage(SCI_STYLESETFORE, STYLE_LINENUMBER, GetSysColor(COLOR_GRAYTEXT));
    SendMessage(SCI_STYLESETBACK, STYLE_LINENUMBER, GetSysColor(COLOR_BTNFACE));
    UpdateLineNumberWidth();
}

void CBodyEditor::UpdateLineNumberWidth()
{
    const auto digits = (std::max)(size_t{3}, std::to_string(SendMessage(SCI_GETLINECOUNT)).size());
    const auto sample = " " + std::string(digits, '9') + " ";
    const auto width = SendMessage(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<LPARAM>(sample.c_str()));
    if (SendMessage(SCI_GETMARGINWIDTHN, 0) != width)
        SendMessage(SCI_SETMARGINWIDTHN, 0, width);
}

BOOL CBodyEditor::OnTextModified(NMHDR* notification, LRESULT* result)
{
    *result = 0;
    const auto* change = reinterpret_cast<SCNotification*>(notification);
    if (change->linesAdded != 0) UpdateLineNumberWidth();
    // The request view must still receive this notification to retain edits.
    return FALSE;
}

BOOL CBodyEditor::OnZoomChanged(NMHDR*, LRESULT* result)
{
    *result = 0;
    UpdateLineNumberWidth();
    return FALSE;
}

LRESULT CBodyEditor::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
    const auto result = CWnd::WindowProc(message, wParam, lParam);
    if (message == WM_DPICHANGED || message == WM_DPICHANGED_AFTERPARENT)
        UpdateLineNumberWidth();
    return result;
}

std::string CBodyEditor::Text() const
{
    const auto length = static_cast<size_t>(SendMessage(SCI_GETTEXTLENGTH));
    std::string text(length + 1, '\0');
    SendMessage(SCI_GETTEXT, length + 1, reinterpret_cast<LPARAM>(text.data()));
    text.resize(length);
    return text;
}

bool CBodyEditor::GoToLine(const std::string& number)
{
    size_t line = 0;
    const auto parsed = std::from_chars(number.data(), number.data() + number.size(), line);
    if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() ||
        line < 1 || line > static_cast<size_t>(SendMessage(SCI_GETLINECOUNT))) return false;
    SendMessage(SCI_GOTOLINE, line - 1);
    SendMessage(SCI_SCROLLCARET);
    return true;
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

LRESULT CBodyEditor::Search(const std::string& text, LRESULT start, LRESULT end, int flags)
{
    SendMessage(SCI_SETSEARCHFLAGS, flags);
    SendMessage(SCI_SETTARGETSTART, start);
    SendMessage(SCI_SETTARGETEND, end);
    return SendMessage(SCI_SEARCHINTARGET, text.size(), reinterpret_cast<LPARAM>(text.data()));
}

bool CBodyEditor::FindNext(const std::string& text, int flags)
{
    if (text.empty()) return false;
    const auto start = SendMessage(SCI_GETSELECTIONEND);
    const auto length = SendMessage(SCI_GETTEXTLENGTH);
    // Wrap once, including the current occurrence when it is the only match.
    if (Search(text, start, length, flags) < 0 && Search(text, 0, length, flags) < 0)
        return false;
    SendMessage(SCI_SETSEL, SendMessage(SCI_GETTARGETSTART), SendMessage(SCI_GETTARGETEND));
    SendMessage(SCI_SCROLLCARET);
    return true;
}

bool CBodyEditor::ReplaceCurrent(const std::string& text, const std::string& replacement, int flags)
{
    if (text.empty() || m_readOnly) return false;
    const auto start = SendMessage(SCI_GETSELECTIONSTART), end = SendMessage(SCI_GETSELECTIONEND);
    // Replace only a complete matching selection; otherwise the dialog finds next.
    if (start == end || Search(text, start, end, flags) != start || SendMessage(SCI_GETTARGETEND) != end)
        return false;
    SendMessage(SCI_REPLACETARGET, replacement.size(), reinterpret_cast<LPARAM>(replacement.data()));
    SendMessage(SCI_SETSEL, start + replacement.size(), start + replacement.size());
    return true;
}

size_t CBodyEditor::ReplaceAll(const std::string& text, const std::string& replacement, int flags)
{
    if (text.empty() || m_readOnly) return 0;
    size_t count = 0;
    LRESULT start = 0;
    SendMessage(SCI_BEGINUNDOACTION);
    while (Search(text, start, SendMessage(SCI_GETTEXTLENGTH), flags) >= 0)
    {
        const auto position = SendMessage(SCI_GETTARGETSTART);
        SendMessage(SCI_REPLACETARGET, replacement.size(), reinterpret_cast<LPARAM>(replacement.data()));
        start = position + static_cast<LRESULT>(replacement.size());
        ++count;
    }
    SendMessage(SCI_ENDUNDOACTION);
    return count;
}

void CBodyEditor::SetBodyType(easypost::BodyType type)
{
    using enum easypost::BodyType;
    if (type != Json && type != Xml) type = Plain;
    if (m_type == type) return;
    m_type = type;
    SendMessage(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(libraries.createLexer(type == Json ? "json" : type == Xml ? "xml" : "null")));
    // The null lexer does not overwrite existing token styles.
    SendMessage(SCI_CLEARDOCUMENTSTYLE);
    SendMessage(SCI_STYLECLEARALL); // Lexer style numbers overlap; reset the previous palette.
    StyleLineNumbers();
    SendMessage(SCI_SETKEYWORDS, 0, reinterpret_cast<LPARAM>(""));
    if (type == Json)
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
    else if (type == Xml)
    {
        for (int style : { SCE_H_TAG, SCE_H_TAGUNKNOWN, SCE_H_TAGEND, SCE_H_XMLSTART, SCE_H_XMLEND, SCE_H_SGML_COMMAND })
            SendMessage(SCI_STYLESETFORE, style, RGB(0, 64, 192));
        for (int style : { SCE_H_ATTRIBUTE, SCE_H_ATTRIBUTEUNKNOWN })
            SendMessage(SCI_STYLESETFORE, style, RGB(128, 32, 96));
        for (int style : { SCE_H_DOUBLESTRING, SCE_H_SINGLESTRING, SCE_H_CDATA, SCE_H_SGML_DOUBLESTRING, SCE_H_SGML_SIMPLESTRING })
            SendMessage(SCI_STYLESETFORE, style, RGB(0, 112, 48));
        for (int style : { SCE_H_COMMENT, SCE_H_SGML_COMMENT })
            SendMessage(SCI_STYLESETFORE, style, RGB(112, 112, 112));
        SendMessage(SCI_STYLESETFORE, SCE_H_ENTITY, RGB(160, 64, 0));
        SendMessage(SCI_SETPROPERTY, reinterpret_cast<WPARAM>("lexer.xml.allow.scripts"), reinterpret_cast<LPARAM>("0"));
    }
    SendMessage(SCI_COLOURISE, 0, -1);
}
