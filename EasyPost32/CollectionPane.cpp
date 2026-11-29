#include "framework.h"
#include "Resource.h"
#include "CollectionWindow.h"
#include "CollectionDialogs.h"
#include "RequestEditor.h"
#include "ResponseView.h"

BEGIN_MESSAGE_MAP(CCollectionPane, CWnd)
    ON_WM_SIZE()
    ON_NOTIFY(TCN_SELCHANGE, IDC_COLLECTION_TABS, &CCollectionPane::OnTabChanged)
END_MESSAGE_MAP()

BOOL CCollectionPane::CreatePane(CWnd* parent, UINT id, CCreateContext* context, int requestHeight)
{
    if (!CreateEx(0, AfxRegisterWndClass(0), L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        CRect(0, 0, 400, 400), parent, id)) return FALSE;
    if (!m_tabs.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS,
        CRect(0, 0, 400, 400), this, IDC_COLLECTION_TABS)) return FALSE;
    m_tabs.SetFont(CFont::FromHandle(static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT))));
    m_tabs.InsertItem(0, L"Request");
    m_tabs.InsertItem(1, L"History");
    m_tabs.SetCurSel(0);
    if (!m_requests.CreateStatic(this, 2, 1, WS_CHILD | WS_VISIBLE, AFX_IDW_PANE_FIRST) ||
        !m_requests.CreateView(0, 0, RUNTIME_CLASS(CRequestEditor), CSize(400, requestHeight), context) ||
        !m_requests.CreateView(1, 0, RUNTIME_CLASS(CResponseView), CSize(400, 200), context)) return FALSE;
    auto* history = new CCollectionHistoryView;
    if (!history->CreateInPane(this, context)) return FALSE;
    m_history = history;
    Layout();
    return TRUE;
}

CView* CCollectionPane::HistoryView() { return m_history; }
void CCollectionPane::ShowRequest(bool focusEditor) { SelectTab(0, focusEditor); }
void CCollectionPane::ShowHistory() { SelectTab(1); }

void CCollectionPane::SelectTab(int index, bool focusEditor)
{
    if (!m_history) return;
    if (index == 1 && !static_cast<CCollectionDoc*>(m_history->GetDocument())->InitializeHistory()) index = 0;
    m_tabs.SetCurSel(index);
    m_requests.ShowWindow(index == 0 ? SW_SHOW : SW_HIDE);
    m_history->ShowWindow(index == 1 ? SW_SHOW : SW_HIDE);
    if (index == 1) { m_history->Activate(); m_history->FocusHistory(); }
    else if (focusEditor) static_cast<CRequestEditor*>(Editor())->FocusEditor(false);
    Layout();
}

void CCollectionPane::OnTabChanged(NMHDR*, LRESULT* result)
{
    *result = 0;
    SelectTab(m_tabs.GetCurSel());
}

void CCollectionPane::Layout()
{
    if (!m_tabs.GetSafeHwnd() || !m_requests.GetSafeHwnd() || !m_history) return;
    CRect client;
    GetClientRect(client);
    m_tabs.MoveWindow(client);
    m_tabs.AdjustRect(FALSE, client);
    m_requests.MoveWindow(client);
    m_history->MoveWindow(client);
    // Keep the native tab behind its page windows while retaining its header.
    m_tabs.SetWindowPos(&wndBottom, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void CCollectionPane::OnSize(UINT type, int width, int height)
{
    CWnd::OnSize(type, width, height);
    Layout();
}
