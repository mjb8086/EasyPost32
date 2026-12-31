#pragma once
#include "Core/Options.h"

class COptionsDialog : public CDialog
{
public:
    COptionsDialog();
protected:
    BOOL OnInitDialog() override;
    void OnOK() override;
    void OnCancel() override;
    afx_msg void OnPreset();
    afx_msg void OnUserAgent();
    afx_msg void OnApply();
    DECLARE_MESSAGE_MAP()
private:
    bool Apply();
    void SetModified(bool modified);
    std::vector<easypost::UserAgentPreset> m_presets;
    bool m_loading = false, m_modified = false;
    bool m_appliedIeIcon = false;
};
