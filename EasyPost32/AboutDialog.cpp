#include "framework.h"
#include "Resource.h"
#include "AboutDialog.h"
#include "RequestEditor.h"
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

namespace
{
constexpr auto ProjectUrl = L"https://www.4casuals.com/easypost32";
constexpr auto GitHubUrl = L"https://github.com/mjb8086/EasyPost32";

CString EmbeddedText(UINT id)
{
    const auto module = AfxGetResourceHandle();
    const auto resource = FindResource(module, MAKEINTRESOURCE(id), RT_RCDATA);
    if (!resource) AfxThrowResourceException();
    const auto size = SizeofResource(module, resource);
    const auto loaded = LoadResource(module, resource);
    const auto* bytes = static_cast<const char*>(LockResource(loaded));
    if (!bytes || !size) AfxThrowResourceException();
    auto text = FromUtf8(std::string(bytes, size));
    // Native edit controls need CRLF; leave the embedded source file untouched.
    text.Replace(L"\r\n", L"\n");
    text.Replace(L"\n", L"\r\n");
    return text;
}
}

CAboutDialog::CAboutDialog() : CDialog(IDD_ABOUTBOX) {}
CAboutDialog::~CAboutDialog() { if (m_icon) DestroyIcon(m_icon); }

BEGIN_MESSAGE_MAP(CAboutDialog, CDialog)
    ON_NOTIFY(TCN_SELCHANGE, IDC_ABOUT_TABS, &CAboutDialog::OnTabChanged)
    ON_NOTIFY(NM_CLICK, IDC_ABOUT_WEBSITE, &CAboutDialog::OnWebsite)
    ON_NOTIFY(NM_RETURN, IDC_ABOUT_WEBSITE, &CAboutDialog::OnWebsite)
    ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

BOOL CAboutDialog::OnInitDialog()
{
    CDialog::OnInitDialog();
    m_titleFont.CreatePointFont(120, L"Segoe UI Semibold");
    m_creditFont.CreatePointFont(80, L"Segoe UI");
    GetDlgItem(IDC_ABOUT_TITLE)->SetFont(&m_titleFont);
    GetDlgItem(IDC_ABOUT_CREDIT)->SetFont(&m_creditFont);

    const int iconSize = MulDiv(96, static_cast<int>(GetDpiForWindow(m_hWnd)), 96);
    m_icon = static_cast<HICON>(LoadImage(AfxGetResourceHandle(), MAKEINTRESOURCE(IDI_EASYPOST32),
        IMAGE_ICON, iconSize, iconSize, 0));
    if (!m_icon) AfxThrowResourceException();
    static_cast<CStatic*>(GetDlgItem(IDC_ABOUT_ICON))->SetIcon(m_icon);

    m_tabs.SubclassDlgItem(IDC_ABOUT_TABS, this);
    m_tabs.InsertItem(0, L"Release Notes");
    m_tabs.InsertItem(1, L"GPLv3 Licence");
    m_tabs.SetCurSel(0);
    CRect page;
    m_tabs.GetClientRect(page);
    m_tabs.AdjustRect(FALSE, page);
    m_tabs.MapWindowPoints(this, page);
    const int padding = MulDiv(6, static_cast<int>(GetDpiForWindow(m_hWnd)), 96);
    page.DeflateRect(padding, padding);
    for (const int id : { IDC_ABOUT_RELEASE_NOTES, IDC_ABOUT_LICENCE })
    {
        auto* edit = static_cast<CEdit*>(GetDlgItem(id));
        edit->SetLimitText(0);
        edit->MoveWindow(page);
    }
    SetDlgItemText(IDC_ABOUT_RELEASE_NOTES, EmbeddedText(IDR_RELEASE_NOTES));
    SetDlgItemText(IDC_ABOUT_LICENCE, EmbeddedText(IDR_GPL_LICENCE));
    GetDlgItem(IDC_ABOUT_LICENCE)->ShowWindow(SW_HIDE);
    return TRUE;
}

void CAboutDialog::OnTabChanged(NMHDR*, LRESULT* result)
{
    *result = 0;
    const bool notes = m_tabs.GetCurSel() == 0;
    GetDlgItem(IDC_ABOUT_RELEASE_NOTES)->ShowWindow(notes ? SW_SHOW : SW_HIDE);
    GetDlgItem(IDC_ABOUT_LICENCE)->ShowWindow(notes ? SW_HIDE : SW_SHOW);
}

void CAboutDialog::OnWebsite(NMHDR* header, LRESULT* result)
{
    *result = 0;
    const int link = reinterpret_cast<NMLINK*>(header)->item.iLink;
    if (link != 0 && link != 1) return;
    const auto* url = link == 0 ? ProjectUrl : GitHubUrl;
    if (reinterpret_cast<INT_PTR>(ShellExecute(m_hWnd, L"open", url, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        MessageBox(L"Windows could not open this link in your browser.", L"EasyPost32", MB_OK | MB_ICONINFORMATION);
}

HBRUSH CAboutDialog::OnCtlColor(CDC* dc, CWnd* window, UINT type)
{
    const auto brush = CDialog::OnCtlColor(dc, window, type);
    if (window->GetDlgCtrlID() == IDC_ABOUT_CREDIT)
        dc->SetTextColor(GetSysColor(COLOR_GRAYTEXT));
    if (window->GetDlgCtrlID() == IDC_ABOUT_RELEASE_NOTES || window->GetDlgCtrlID() == IDC_ABOUT_LICENCE)
    {
        dc->SetTextColor(GetSysColor(COLOR_WINDOWTEXT));
        dc->SetBkColor(GetSysColor(COLOR_WINDOW));
        return GetSysColorBrush(COLOR_WINDOW);
    }
    return brush;
}
