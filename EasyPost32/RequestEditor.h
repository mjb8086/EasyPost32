#pragma once

#include <string>
#include <afxdlgs.h>
#include "BodyEditor.h"

// Explicit UTF-8 conversions are confined to the Windows UI boundary.
CString FromUtf8(const std::string& text);
std::string ToUtf8(const CString& text);

class CRequestEditor : public CFormView
{
    DECLARE_DYNCREATE(CRequestEditor)
public:
    CRequestEditor();
    void FocusEditor(bool last);

protected:
    void DoDataExchange(CDataExchange* exchange) override;
    void OnInitialUpdate() override;
    void OnUpdate(CView* sender, LPARAM hint, CObject* object) override;
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnSize(UINT type, int width, int height);
    afx_msg void OnDraftChanged();
    afx_msg void OnBodyChanged(NMHDR* notification, LRESULT* result);
    afx_msg void OnContentTypeChanged();
    afx_msg void OnFormatJson();
    afx_msg void OnFindReplace();
    afx_msg LRESULT OnFindReplaceMessage(WPARAM, LPARAM notification);
    afx_msg void OnGoToLine();
    afx_msg void OnSend();
    afx_msg void OnCancel();
    afx_msg void OnTimer(UINT_PTR timer);
    afx_msg void OnDestroy();
    DECLARE_MESSAGE_MAP()

private:
    void LayoutEditor();
    void UpdateActions();
    void UpdateBodyType();
    void ShowFormatNotice(const CString& text);
    CComboBox m_method;
    CComboBox m_contentType;
    CEdit m_url;
    CEdit m_headers;
    CEdit m_goToLine;
    CBodyEditor m_body;
    CFont m_sourceFont;
    // Modeless MFC common dialogs delete themselves after their HWND is destroyed.
    CFindReplaceDialog* m_findDialog = nullptr;
    CString m_findText, m_replaceText;
    DWORD m_findFlags = FR_DOWN;
    bool m_loading = false;
    bool m_layoutActive = false;
};
