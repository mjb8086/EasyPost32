#pragma once

#include "RequestDraft.h"
#include "Http/HttpJobs.h"
#include "Core/Collection.h"
#include "Core/Storage.h"
#include <map>
#include <vector>

class CCollectionDoc : public CDocument
{
    DECLARE_DYNCREATE(CCollectionDoc)
public:
    ~CCollectionDoc() override;
    BOOL OnNewDocument() override;
    BOOL OnOpenDocument(LPCTSTR path) override;
    BOOL OnSaveDocument(LPCTSTR path) override;
    BOOL DoSave(LPCTSTR path, BOOL replace = TRUE) override;
    void SetModifiedFlag(BOOL modified = TRUE) override;
    bool IsRequestModified(const easypost::CollectionItem& item) const;
    CString ItemLabel(const easypost::CollectionItem& item) const;
    void AdoptImport(easypost::Collection collection);

    easypost::Collection& Collection() { return m_collection; }
    bool HasRequest();
    RequestDraft& CurrentRequest();
    const std::string& SelectedId() const { return m_selectedId; }
    void SelectItem(const std::string& id);
    void Changed(CView* sender = nullptr, LPARAM hint = 0);
    void EditItem(UINT command);
    void MoveRequest(const std::string& requestId, const std::string& targetId, easypost::RequestDrop position);
    bool InitializeHistory();
    void HistoryRecordingChanged();
    easypost::HistoryStore& History() { return m_history; }
    bool ViewHistoryRequest(std::shared_ptr<const easypost::HistoryDetails> details, std::string timestamp);
    bool DuplicateHistoryRequest(const easypost::HistoryDetails& details);
    struct RequestRun
    {
        std::shared_ptr<easypost::HttpJob> job;
        std::string preparationError;
        std::string statusNotice;
        bool completionDispatched = false;
        bool cancelling = false;
        bool recordHistory = false;
        easypost::HistoryEntry history;
        std::optional<RequestDraft> historyDraft;
        std::optional<RequestDraft> historyOriginal;
        std::shared_ptr<const easypost::HistoryDetails> recorded;
        std::string recordedTimestamp;
        bool Pending() const { return job && !completionDispatched; }
    };
    const RequestRun& CurrentRun() const;
    CString StatusText();
    void SetStatusNotice(std::string text);
    void Send();
    void Cancel();
    void PollCompletions();

private:
    void RememberSavedState();
    easypost::Collection m_collection;
    easypost::Collection m_savedCollection;
    std::map<std::string, const easypost::CollectionItem*> m_savedRequests;
    std::string m_selectedId;
    RequestDraft m_noRequest;
    std::map<std::string, RequestRun> m_runs;
    easypost::HistoryStore m_history;
    bool m_historyInitialized = false;
};

class CCollectionView : public CTreeView
{
    DECLARE_DYNCREATE(CCollectionView)
protected:
    void OnInitialUpdate() override;
    void OnUpdate(CView* sender, LPARAM hint, CObject* object) override;
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnSelectionChanged(NMHDR* header, LRESULT* result);
    afx_msg void OnBeginDrag(NMHDR* header, LRESULT* result);
    afx_msg void OnLButtonDblClk(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnRButtonDown(UINT flags, CPoint point);
    afx_msg void OnCaptureChanged(CWnd* window);
    afx_msg void OnCancelMode();
    afx_msg void OnDestroy();
    afx_msg void OnTimer(UINT_PTR timer);
    afx_msg BOOL OnSetCursor(CWnd* window, UINT hitTest, UINT message);
    DECLARE_MESSAGE_MAP()

private:
    HTREEITEM m_root = nullptr;
    std::map<HTREEITEM, std::string> m_ids;
    bool m_rebuilding = false;
    static constexpr UINT_PTR DragTimer = 0x44524147;
    std::string m_dragId;
    HTREEITEM m_dropItem = nullptr;
    easypost::RequestDrop m_dropPosition = easypost::RequestDrop::Into;
    ULONGLONG m_hoverSince = 0;
    void UpdateDrag(CPoint point);
    void CancelDrag();
    void InsertItems(const std::vector<easypost::CollectionItem>& items, HTREEITEM parent);
};

// Preserve the user's request/response proportion when its MDI child resizes.
class CResponseSplitter : public CSplitterWnd
{
protected:
    afx_msg void OnSize(UINT type, int width, int height);
    DECLARE_MESSAGE_MAP()
private:
    int m_previousHeight = 0;
};

class CCollectionHistoryView;
// Native tabs have no per-item enabled state; draw the disabled label and veto selection.
class CCollectionTabs : public CTabCtrl
{
protected:
    void DrawItem(LPDRAWITEMSTRUCT item) override;
};
class CCollectionPane : public CWnd
{
public:
    BOOL CreatePane(CWnd* parent, UINT id, CCreateContext* context, int requestHeight);
    CView* Editor() { return static_cast<CView*>(m_requests.GetPane(0, 0)); }
    CView* Response() { return static_cast<CView*>(m_requests.GetPane(1, 0)); }
    void ShowRequest(bool focusEditor = true);
    void ShowHistory();
    void UpdateHistoryAvailability();
    bool HistoryVisible() const { return m_tabs.GetCurSel() == 1; }
    CView* HistoryView();
protected:
    afx_msg void OnSize(UINT type, int width, int height);
    afx_msg void OnTabChanged(NMHDR* header, LRESULT* result);
    afx_msg void OnTabChanging(NMHDR* header, LRESULT* result);
    DECLARE_MESSAGE_MAP()
private:
    void Layout();
    void SelectTab(int index, bool focusEditor = true);
    CCollectionTabs m_tabs;
    CResponseSplitter m_requests;
    CCollectionHistoryView* m_history = nullptr; // CView deletes itself with its HWND.
};

class CCollectionFrame : public CMDIChildWnd
{
    DECLARE_DYNCREATE(CCollectionFrame)
public:
    CView* Tree() { return static_cast<CView*>(m_splitter.GetPane(0, 0)); }
    CView* Editor() { return m_content.Editor(); }
    CView* Response() { return m_content.Response(); }
    void ShowRequest(bool focusEditor = true) { m_content.ShowRequest(focusEditor); }
    void FocusHistory();
    void UpdateHistoryAvailability() { m_content.UpdateHistoryAvailability(); }
    bool HistoryVisible() const { return m_content.HistoryVisible(); }
protected:
    BOOL OnCreateClient(LPCREATESTRUCT create, CCreateContext* context) override;
    void OnUpdateFrameTitle(BOOL addToTitle) override;
    afx_msg void OnSend();
    afx_msg void OnCancel();
    afx_msg void OnUpdateSend(CCmdUI* command);
    afx_msg void OnUpdateCancel(CCmdUI* command);
    afx_msg void OnNextPane();
    afx_msg void OnPreviousPane();
    afx_msg void OnItemCommand(UINT command);
    afx_msg void OnUpdateItemCommand(CCmdUI* command);
    afx_msg void OnVariables();
    afx_msg void OnHistory();
    afx_msg void OnUpdateHistory(CCmdUI* command);
    afx_msg void OnExportResponse(UINT command);
    afx_msg void OnUpdateExportResponse(CCmdUI* command);
    DECLARE_MESSAGE_MAP()

private:
    CSplitterWnd m_splitter;
    CCollectionPane m_content;
};

class CMainFrame : public CMDIFrameWnd
{
public:
    void RefreshStatus();
protected:
    void GetMessageString(UINT id, CString& text) const override;
    afx_msg int OnCreate(LPCREATESTRUCT create);
    afx_msg void OnTimer(UINT_PTR timer);
    DECLARE_MESSAGE_MAP()

private:
    CImageList m_toolbarImages;
    CToolBar m_toolbar;
    CStatusBar m_statusBar;
    CString m_idleStatus = L"Ready";
};
