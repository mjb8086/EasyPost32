#pragma once
#include <string>
#include "Core/BodyText.h"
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
    void SetBodyType(easypost::BodyType type);
protected:
    LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam) override;
    afx_msg BOOL OnTextModified(NMHDR* notification, LRESULT* result);
    afx_msg BOOL OnZoomChanged(NMHDR* notification, LRESULT* result);
    DECLARE_MESSAGE_MAP()
private:
    void StyleLineNumbers();
    void UpdateLineNumberWidth();
    easypost::BodyType m_type = easypost::BodyType::Plain;
    bool m_readOnly = false;
};
