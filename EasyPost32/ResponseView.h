#pragma once
#include "Http/HttpJobs.h"
#include "BodyEditor.h"
namespace easypost { struct HistoryDetails; }

class CResponseView : public CFormView
{
    DECLARE_DYNCREATE(CResponseView)
public:
    CResponseView();
    void FocusResponse(bool last);
protected:
    void DoDataExchange(CDataExchange* exchange) override;
    void OnInitialUpdate() override;
    void OnUpdate(CView* sender, LPARAM hint, CObject* object) override;
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnSize(UINT type, int width, int height);
    afx_msg void OnModeChanged();
    afx_msg void OnGoToLine();
    DECLARE_MESSAGE_MAP()
private:
    void LayoutResponse();
    void DisplayBody(bool reportFormatError = false);
    CEdit m_headers;
    CBodyEditor m_body;
    CComboBox m_mode;
    CEdit m_goToLine;
    std::string m_rawBody, m_prettyBody;
    std::string m_summaryText;
    easypost::BodyType m_bodyType = easypost::BodyType::Plain;
    bool m_prettyReady = false;
    bool m_preferPretty = false;
    bool m_hasTextResponse = false;
    CFont m_sourceFont;
    std::shared_ptr<easypost::HttpJob> m_displayedJob;
    std::shared_ptr<const easypost::HistoryDetails> m_displayedRecorded;
    std::string m_displayedError;
    bool m_pending = false, m_cancelling = false, m_initialized = false, m_layoutActive = false;
};
