#include "framework.h"
#include "OptionsDialog.h"
#include "EasyPost32.h"
#include "RequestEditor.h"

COptionsDialog::COptionsDialog() : CDialog(IDD_OPTIONS), m_presets(easypost::UserAgentPresets()) {}

BEGIN_MESSAGE_MAP(COptionsDialog, CDialog)
    ON_CBN_SELCHANGE(IDC_OPTIONS_PRESET, &COptionsDialog::OnPreset)
    ON_EN_CHANGE(IDC_OPTIONS_USER_AGENT, &COptionsDialog::OnUserAgent)
    ON_BN_CLICKED(IDC_OPTIONS_APPLY, &COptionsDialog::OnApply)
END_MESSAGE_MAP()

BOOL COptionsDialog::OnInitDialog()
{
    CDialog::OnInitDialog();
    m_appliedIeIcon = theApp.SessionInternetExplorerIcon();
    m_loading = true;
    auto* combo = static_cast<CComboBox*>(GetDlgItem(IDC_OPTIONS_PRESET));
    for (size_t i = 0; i < m_presets.size(); ++i)
    {
        combo->AddString(FromUtf8(m_presets[i].name));
        if (m_presets[i].id == theApp.Options().userAgentPreset) combo->SetCurSel(static_cast<int>(i));
    }
    static_cast<CEdit*>(GetDlgItem(IDC_OPTIONS_USER_AGENT))->SetLimitText(8192);
    SetDlgItemText(IDC_OPTIONS_USER_AGENT, FromUtf8(theApp.Options().userAgent));
    m_loading = false;
    SetModified(false);
    return TRUE;
}

void COptionsDialog::SetModified(bool modified)
{
    m_modified = modified;
    GetDlgItem(IDC_OPTIONS_APPLY)->EnableWindow(modified);
}

void COptionsDialog::OnPreset()
{
    const int index = static_cast<CComboBox*>(GetDlgItem(IDC_OPTIONS_PRESET))->GetCurSel();
    if (index == CB_ERR) return;
    m_loading = true;
    SetDlgItemText(IDC_OPTIONS_USER_AGENT, FromUtf8(m_presets.at(static_cast<size_t>(index)).value));
    m_loading = false;
    theApp.SetSessionInternetExplorerIcon(m_presets.at(static_cast<size_t>(index)).id == "ie6");
    SetModified(true);
}

void COptionsDialog::OnUserAgent()
{
    if (m_loading) return;
    auto* combo = static_cast<CComboBox*>(GetDlgItem(IDC_OPTIONS_PRESET));
    for (size_t i = 0; i < m_presets.size(); ++i)
        if (m_presets[i].id == "custom") combo->SetCurSel(static_cast<int>(i));
    theApp.SetSessionInternetExplorerIcon(false);
    SetModified(true);
}

bool COptionsDialog::Apply()
{
    if (!m_modified) return true;
    CString value;
    GetDlgItemText(IDC_OPTIONS_USER_AGENT, value);
    const int index = static_cast<CComboBox*>(GetDlgItem(IDC_OPTIONS_PRESET))->GetCurSel();
    if (index == CB_ERR) return false;
    easypost::AppOptions options{ m_presets.at(static_cast<size_t>(index)).id, ToUtf8(value) };
    if (!easypost::ValidUserAgent(options.userAgent))
    {
        AfxMessageBox(L"Use a single-line User-Agent of at most 8192 UTF-8 bytes.");
        return false;
    }
    if (options.userAgent.empty() && AfxMessageBox(
        L"User-Agent is empty. Apply these options and send requests without a default User-Agent header?",
        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return false;
    try { theApp.ApplyOptions(options); }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); return false; }
    m_appliedIeIcon = theApp.SessionInternetExplorerIcon();
    SetModified(false);
    return true;
}

void COptionsDialog::OnApply() { Apply(); }
void COptionsDialog::OnOK() { if (Apply()) CDialog::OnOK(); }
void COptionsDialog::OnCancel()
{
    theApp.SetSessionInternetExplorerIcon(m_appliedIeIcon);
    CDialog::OnCancel();
}
