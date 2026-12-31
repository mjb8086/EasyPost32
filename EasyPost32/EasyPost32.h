#pragma once

#include "Resource.h"
#include "Http/HttpJobs.h"
#include "Core/Storage.h"

class CEasyPost32App : public CWinApp
{
public:
    BOOL InitInstance() override;
    int ExitInstance() override;
    void AddToRecentFileList(LPCTSTR path) override;
    easypost::HttpJobs httpJobs;
    bool HistoryRecording() const { return m_historyRecording; }
    void SetHistoryRecording(bool enabled);

private:
    bool m_historyRecording = true; // Session-wide setting; never saved in collections.
    afx_msg void OnRecordHistory();
    afx_msg void OnUpdateRecordHistory(CCmdUI* command);
    afx_msg void OnImport(UINT command);
    afx_msg void OnExportPostman();
    afx_msg void OnUpdateExport(CCmdUI* command);
    afx_msg void OnAppAbout();
    afx_msg void OnOpenRecentCollection(UINT command);
    afx_msg void OnUpdateRecentCollections(CCmdUI* command);
    DECLARE_MESSAGE_MAP()
};

extern CEasyPost32App theApp;
