#pragma once

class CAboutDialog : public CDialog
{
public:
    CAboutDialog();
    ~CAboutDialog() override;

protected:
    BOOL OnInitDialog() override;
    afx_msg void OnTabChanged(NMHDR* header, LRESULT* result);
    afx_msg void OnWebsite(NMHDR* header, LRESULT* result);
    afx_msg HBRUSH OnCtlColor(CDC* dc, CWnd* window, UINT type);
    DECLARE_MESSAGE_MAP()

private:
    CTabCtrl m_tabs;
    CFont m_titleFont, m_creditFont;
    HICON m_icon = nullptr;
};
