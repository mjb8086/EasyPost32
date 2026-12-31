#include "framework.h"
#include "Resource.h"
#include "CollectionWindow.h"
#include "RequestEditor.h"
#include "ResponseView.h"
#include "RequestComposer.h"
#include "EasyPost32.h"
#include "CollectionDialogs.h"
#include "Core/ResponseExport.h"
#include <algorithm>
#include <set>
#include <vector>
#include <afxdlgs.h>

IMPLEMENT_DYNCREATE(CCollectionDoc, CDocument)
IMPLEMENT_DYNCREATE(CCollectionView, CTreeView)
IMPLEMENT_DYNCREATE(CCollectionFrame, CMDIChildWnd)

CCollectionDoc::~CCollectionDoc()
{
    for (auto& [id, run] : m_runs)
        if (run.job) run.job->Cancel();
}

BOOL CCollectionDoc::OnNewDocument()
{
    if (!CDocument::OnNewDocument())
        return FALSE;

    m_collection = easypost::NewCollection(ToUtf8(GetTitle()));
    m_selectedId = easypost::FirstRequestId(m_collection.items);
    RememberSavedState();
    SetModifiedFlag(FALSE);
    return TRUE;
}

void CCollectionDoc::Send()
{
    if (!HasRequest()) return;
    auto& run = m_runs[m_selectedId];
    if (run.Pending() || CurrentRequest().url.empty()) return;
    easypost::HttpRequest request;
    std::string error;
    RequestDraft resolved;
    try { resolved = easypost::ResolveDraft(CurrentRequest(), m_collection.variables); }
    catch (const std::exception& failure) { error = failure.what(); }
    if (!error.empty() || !ComposeRequest(resolved, request, error))
    {
        run = {};
        run.preparationError = std::move(error);
    }
    else
    {
        try
        {
            if (easypost::ApplyUserAgent(request, theApp.Options().userAgent))
            {
                // History Resend must keep the effective agent from this Send.
                if (!resolved.headersText.empty() && !resolved.headersText.ends_with('\n')) resolved.headersText += "\r\n";
                resolved.headersText += "User-Agent: " + theApp.Options().userAgent;
            }
            easypost::HttpOptions options;
            options.verifyTls = CurrentRequest().verifyTls;
            // Retain detailed history only while global recording is enabled.
            std::optional<RequestDraft> historyDraft;
            const bool recordHistory = theApp.HistoryRecording() && InitializeHistory();
            if (recordHistory) historyDraft = resolved;
            auto job = theApp.httpJobs.Start(std::move(request), options);
            run = {};
            run.job = std::move(job);
            run.recordHistory = recordHistory;
            run.historyDraft = std::move(historyDraft);
            if (run.recordHistory) run.historyOriginal = CurrentRequest();
            if (run.recordHistory)
                run.history = { easypost::UtcTimestamp(), resolved.method,
                    easypost::HistoryUrl(resolved.url, m_collection.variables) };
        }
        catch (...)
        {
            run = {};
            run.preparationError = "Unable to start the HTTP worker.";
        }
    }
    UpdateAllViews(nullptr, 1);
}

void CCollectionDoc::Cancel()
{
    auto& run = m_runs[m_selectedId];
    if (run.Pending())
    {
        run.cancelling = true;
        run.job->Cancel();
        UpdateAllViews(nullptr, 1);
    }
}

void CCollectionDoc::PollCompletions()
{
    bool changed = false;
    for (auto& [id, run] : m_runs)
        if (run.Pending() && run.job->Done())
        {
            run.completionDispatched = true;
            run.statusNotice.clear();
            changed = true;
            if (run.recordHistory && theApp.HistoryRecording())
            {
                const auto& response = run.job->Response();
                run.history.status = response.status;
                run.history.elapsedMs = response.elapsed.count();
                run.history.transportError = response.error.has_value();
                try
                {
                    auto entry = run.history;
                    if (run.historyDraft)
                        entry.details = std::make_shared<const easypost::HistoryDetails>(easypost::HistoryDetails{
                            std::move(*run.historyDraft), response, std::move(run.historyOriginal) });
                    m_history.Record(entry);
                }
                catch (const std::exception&)
                {
                    theApp.SetHistoryRecording(false);
                    AfxMessageBox(L"Unable to save local history. Recording has been disabled; your response is still available.");
                }
            }
            run.historyDraft.reset();
            run.historyOriginal.reset();
        }
    theApp.httpJobs.Reap();
    if (changed) UpdateAllViews(nullptr, 1);
}

bool CCollectionDoc::HasRequest()
{
    const auto* item = easypost::FindItem(m_collection.items, m_selectedId);
    return item && item->request.has_value();
}
RequestDraft& CCollectionDoc::CurrentRequest()
{
    auto* item = easypost::FindItem(m_collection.items, m_selectedId);
    return item && item->request ? *item->request : m_noRequest;
}
const CCollectionDoc::RequestRun& CCollectionDoc::CurrentRun() const
{
    static const RequestRun empty;
    const auto found = m_runs.find(m_selectedId);
    return found == m_runs.end() ? empty : found->second;
}
CString CCollectionDoc::StatusText()
{
    if (!HasRequest()) return L"Select a request in the collection tree.";
    const auto& run = CurrentRun();
    if (!run.statusNotice.empty()) return FromUtf8(run.statusNotice);
    if (run.Pending()) return run.cancelling ? L"Cancelling..." : L"Sending...";
    if (!run.preparationError.empty()) return FromUtf8("Request not sent: " + run.preparationError);
    if (run.job) return L"Done"; // HTTP and transport details remain in the response pane.
    if (run.recorded) return FromUtf8("Recorded response: " + run.recordedTimestamp);
    return L"Ready";
}

bool CCollectionDoc::InitializeHistory()
{
    if (m_historyInitialized) return true;
    std::vector<wchar_t> directory(32768);
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", directory.data(), static_cast<DWORD>(directory.size())))
    {
        AfxMessageBox(L"Local application data is unavailable; collection history cannot be enabled.");
        return false;
    }
    try
    {
        m_history = easypost::HistoryStore(easypost::CollectionHistoryPath(
            std::filesystem::path(directory.data()) / L"EasyPost32", m_collection.id));
        m_historyInitialized = true;
        m_history.Load();
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); }
    m_history.enabled = theApp.HistoryRecording();
    return m_historyInitialized;
}

void CCollectionDoc::HistoryRecordingChanged()
{
    m_history.enabled = theApp.HistoryRecording();
    if (!theApp.HistoryRecording())
        for (auto& [id, run] : m_runs)
        {
            run.recordHistory = false;
            run.historyDraft.reset();
            run.historyOriginal.reset();
        }
    auto position = GetFirstViewPosition();
    if (position)
        static_cast<CCollectionFrame*>(GetNextView(position)->GetParentFrame())->UpdateHistoryAvailability();
}

bool CCollectionDoc::ViewHistoryRequest(std::shared_ptr<const easypost::HistoryDetails> details, std::string timestamp)
{
    if (!details || !HasRequest() || CurrentRun().Pending()) return false;
    const auto* item = easypost::FindItem(m_collection.items, m_selectedId);
    if (IsRequestModified(*item))
    {
        const CString explanation = L"Unsaved changes to \"" + FromUtf8(item->Name()) +
            L"\" will be overwritten by the historical request. Its name and tree position will be kept.";
        const TASKDIALOG_BUTTON buttons[]{ { IDYES, L"Replace request" }, { IDCANCEL, L"Cancel" } };
        TASKDIALOGCONFIG config{ sizeof(config) };
        config.hwndParent = AfxGetMainWnd()->GetSafeHwnd();
        config.pszWindowTitle = L"EasyPost32";
        config.pszMainInstruction = L"Replace unsaved request changes?";
        config.pszContent = explanation;
        config.pszMainIcon = TD_WARNING_ICON;
        config.cButtons = _countof(buttons);
        config.pButtons = buttons;
        config.nDefaultButton = IDCANCEL;
        int selected = IDCANCEL;
        if (FAILED(TaskDialogIndirect(&config, &selected, nullptr, nullptr)) || selected != IDYES) return false;
    }
    auto draft = details->original.value_or(details->request);
    draft.name = CurrentRequest().name;
    CurrentRequest() = std::move(draft);
    auto& run = m_runs[m_selectedId];
    run = {};
    run.recorded = std::move(details);
    run.recordedTimestamp = std::move(timestamp);
    Changed();
    return true;
}

bool CCollectionDoc::DuplicateHistoryRequest(const easypost::HistoryDetails& details)
{
    try
    {
        auto draft = easypost::DuplicateHistoryRequest(details, m_collection.variables);
        auto* selected = easypost::FindItem(m_collection.items, m_selectedId);
        auto* destination = selected && !selected->request ? &selected->items :
            selected ? easypost::ItemSiblings(m_collection.items, selected->id) : &m_collection.items;
        const auto index = selected && selected->request ?
            std::find_if(destination->begin(), destination->end(), [selected](const auto& item) { return &item == selected; }) - destination->begin() + 1 :
            destination->size();
        easypost::CollectionItem copy;
        copy.id = easypost::NewId();
        copy.request = std::move(draft);
        m_selectedId = copy.id;
        destination->insert(destination->begin() + index, std::move(copy));
        Changed(nullptr, 2);
        return true;
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); return false; }
}
void CCollectionDoc::SetStatusNotice(std::string text)
{
    m_runs[m_selectedId].statusNotice = std::move(text);
    if (auto* frame = static_cast<CMainFrame*>(AfxGetMainWnd())) frame->RefreshStatus();
}
void CCollectionDoc::SelectItem(const std::string& id)
{
    if (id == m_selectedId) return;
    m_selectedId = id;
    UpdateAllViews(nullptr);
}
void CCollectionDoc::Changed(CView* sender, LPARAM hint)
{
    // Check the edited request first to avoid scanning an unchanged prefix of
    // the collection on every keystroke. Compare the whole model on reversion.
    const auto* selected = easypost::FindItem(m_collection.items, m_selectedId);
    SetModifiedFlag((selected && IsRequestModified(*selected)) || m_collection != m_savedCollection);
    UpdateAllViews(sender, hint);
}

void CCollectionDoc::RememberSavedState()
{
    m_savedRequests.clear();
    m_savedCollection = m_collection;
    const auto index = [this](const auto& self, const std::vector<easypost::CollectionItem>& items) -> void
    {
        for (const auto& item : items)
        {
            if (item.request) m_savedRequests.emplace(item.id, &item);
            self(self, item.items);
        }
    };
    index(index, m_savedCollection.items);
}

bool CCollectionDoc::IsRequestModified(const easypost::CollectionItem& item) const
{
    if (!item.request) return false;
    const auto saved = m_savedRequests.find(item.id);
    return saved == m_savedRequests.end() || item.request != saved->second->request ||
        item.description != saved->second->description;
}

CString CCollectionDoc::ItemLabel(const easypost::CollectionItem& item) const
{
    return FromUtf8(item.request ? item.request->method + "  " + item.Name() +
        (IsRequestModified(item) ? " *" : "") : item.Name());
}

void CCollectionDoc::SetModifiedFlag(BOOL modified)
{
    const bool changed = IsModified() != modified;
    CDocument::SetModifiedFlag(modified);
    if (!changed) return;
    std::set<CFrameWnd*> frames;
    auto position = GetFirstViewPosition();
    while (position)
        if (auto* frame = GetNextView(position)->GetParentFrame(); frame && frames.insert(frame).second)
            frame->OnUpdateFrameTitle(TRUE);
}
void CCollectionDoc::AdoptImport(easypost::Collection collection)
{
    for (auto& [id, run] : m_runs) if (run.job) run.job->Cancel();
    m_runs.clear();
    m_collection = std::move(collection);
    m_savedRequests.clear();
    m_savedCollection = {};
    m_selectedId = easypost::FirstRequestId(m_collection.items);
    SetTitle(FromUtf8(m_collection.name));
    Changed(nullptr, 2); // Replace the initial blank tree and its old item IDs.
}
BOOL CCollectionDoc::OnOpenDocument(LPCTSTR path)
{
    try
    {
        auto candidate = easypost::LoadCollection(path);
        for (auto& [id, run] : m_runs) if (run.job) run.job->Cancel();
        m_collection = std::move(candidate);
        m_selectedId = easypost::FirstRequestId(m_collection.items);
        m_runs.clear();
        RememberSavedState();
        SetModifiedFlag(FALSE);
        return TRUE;
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); return FALSE; }
}
BOOL CCollectionDoc::OnSaveDocument(LPCTSTR path)
{
    try
    {
        easypost::SaveCollection(path, m_collection);
        RememberSavedState();
        SetModifiedFlag(FALSE);
        UpdateAllViews(nullptr, 3); // Refresh every marker without reloading editor text or undo.
        return TRUE;
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); return FALSE; }
}
BOOL CCollectionDoc::DoSave(LPCTSTR path, BOOL replace)
{
    // CDocument::DoSave deletes the destination after a failed Save As. Our
    // atomic writer already owns cleanup; retain the original on every failure.
    CString destination(path);
    if (destination.IsEmpty())
    {
        destination = GetPathName();
        if (destination.IsEmpty()) destination = GetTitle() + L".dp32.json";
        if (!AfxGetApp()->DoPromptFileName(destination, replace ? AFX_IDS_SAVEFILE : AFX_IDS_SAVEFILECOPY,
                OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT, FALSE, GetDocTemplate())) return FALSE;
    }
    CWaitCursor wait;
    if (!OnSaveDocument(destination)) return FALSE;
    if (replace) SetPathName(destination);
    return TRUE;
}
void CCollectionDoc::EditItem(UINT command)
{
    auto* selected = easypost::FindItem(m_collection.items, m_selectedId);
    if (command == ID_ITEM_RENAME)
    {
        CNameDialog dialog(FromUtf8(selected ? selected->Name() : m_collection.name));
        if (dialog.DoModal() != IDOK) return;
        const auto name = ToUtf8(dialog.name);
        if (!selected) m_collection.name = name;
        else if (selected->request) selected->request->name = name;
        else selected->folderName = name;
    }
    else if (command == ID_ITEM_NEW_REQUEST || command == ID_ITEM_NEW_FOLDER)
    {
        CNameDialog dialog(command == ID_ITEM_NEW_FOLDER ? L"New folder" : L"New request");
        if (dialog.DoModal() != IDOK) return;
        auto* destination = selected && !selected->request ? &selected->items :
            selected ? easypost::ItemSiblings(m_collection.items, selected->id) : &m_collection.items;
        easypost::CollectionItem item;
        item.id = easypost::NewId();
        if (command == ID_ITEM_NEW_REQUEST) item.request = NewRequestDraft(ToUtf8(dialog.name));
        else item.folderName = ToUtf8(dialog.name);
        m_selectedId = item.id;
        destination->push_back(std::move(item));
    }
    else if (selected)
    {
        auto* siblings = easypost::ItemSiblings(m_collection.items, selected->id);
        auto position = std::find_if(siblings->begin(), siblings->end(), [selected](const auto& item) { return &item == selected; });
        if (command == ID_ITEM_DUPLICATE)
        {
            auto copy = *selected;
            easypost::RenewIds(copy);
            if (copy.request) copy.request->name += " copy"; else copy.folderName += " copy";
            m_selectedId = copy.id;
            siblings->insert(position + 1, std::move(copy));
        }
        else if (command == ID_ITEM_DELETE)
        {
            if (AfxMessageBox(L"Delete the selected item and its contents?", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
            // Cancel jobs below a removed subtree before invalidating its IDs.
            std::erase_if(m_runs, [selected](auto& entry)
            {
                if (entry.first != selected->id && !easypost::FindItem(selected->items, entry.first)) return false;
                if (entry.second.job) entry.second.job->Cancel();
                return true;
            });
            siblings->erase(position);
            m_selectedId = easypost::FirstRequestId(m_collection.items);
        }
        else if (command == ID_ITEM_MOVE_UP && position != siblings->begin()) std::iter_swap(position, position - 1);
        else if (command == ID_ITEM_MOVE_DOWN && position + 1 != siblings->end()) std::iter_swap(position, position + 1);
        else return;
    }
    else return;
    Changed(nullptr, 2);
}

void CCollectionDoc::MoveRequest(const std::string& requestId, const std::string& targetId, easypost::RequestDrop position)
{
    try
    {
        if (!easypost::MoveRequest(m_collection, requestId, targetId, position)) return;
        m_selectedId = requestId;
        Changed(nullptr, 2);
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); }
}

BEGIN_MESSAGE_MAP(CCollectionView, CTreeView)
    ON_NOTIFY_REFLECT(TVN_SELCHANGED, &CCollectionView::OnSelectionChanged)
    ON_NOTIFY_REFLECT(TVN_BEGINDRAG, &CCollectionView::OnBeginDrag)
    ON_WM_LBUTTONDBLCLK()
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONUP()
    ON_WM_RBUTTONDOWN()
    ON_WM_CAPTURECHANGED()
    ON_WM_CANCELMODE()
    ON_WM_DESTROY()
    ON_WM_TIMER()
    ON_WM_SETCURSOR()
END_MESSAGE_MAP()

void CCollectionView::OnInitialUpdate()
{
    CTreeView::OnInitialUpdate();
    auto& tree = GetTreeCtrl();
    tree.ModifyStyle(0, TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT |
        TVS_SHOWSELALWAYS | WS_TABSTOP);
    OnUpdate(nullptr, 0, nullptr);
}

void CCollectionView::InsertItems(const std::vector<easypost::CollectionItem>& items, HTREEITEM parent)
{
    auto& tree = GetTreeCtrl();
    for (const auto& item : items)
    {
        const auto handle = tree.InsertItem(static_cast<CCollectionDoc*>(GetDocument())->ItemLabel(item), parent);
        m_ids[handle] = item.id;
        InsertItems(item.items, handle);
        if (!item.request) tree.Expand(handle, TVE_EXPAND);
    }
}
void CCollectionView::OnUpdate(CView*, LPARAM hint, CObject*)
{
    if (!GetSafeHwnd()) return;
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    auto& tree = GetTreeCtrl();
    if (!m_root || hint == 2)
    {
        CancelDrag();
        std::set<std::string> collapsed;
        for (const auto& [handle, id] : m_ids)
            if (tree.ItemHasChildren(handle) && !(tree.GetItemState(handle, TVIS_EXPANDED) & TVIS_EXPANDED))
                collapsed.insert(id);
        m_rebuilding = true;
        tree.DeleteAllItems();
        m_ids.clear();
        m_root = tree.InsertItem(FromUtf8(document->Collection().name));
        m_ids[m_root] = "";
        InsertItems(document->Collection().items, m_root);
        tree.Expand(m_root, TVE_EXPAND);
        for (const auto& [handle, id] : m_ids)
            if (collapsed.contains(id)) tree.Expand(handle, TVE_COLLAPSE);
        for (const auto& [handle, id] : m_ids)
            if (id == document->SelectedId()) { tree.SelectItem(handle); tree.EnsureVisible(handle); break; }
        m_rebuilding = false;
    }
    else if (hint == 3)
    {
        for (const auto& [handle, id] : m_ids)
            if (const auto* item = easypost::FindItem(document->Collection().items, id))
                tree.SetItemText(handle, document->ItemLabel(*item));
    }
    else if (hint != 1)
    {
        // Draft edits can only change the selected label. Avoid searching the
        // whole model for every tree node on each keystroke in large collections.
        const auto* item = easypost::FindItem(document->Collection().items, document->SelectedId());
        if (item)
            for (const auto& [handle, id] : m_ids)
                if (id == item->id)
                {
                    tree.SetItemText(handle, document->ItemLabel(*item));
                    break;
                }
    }
}

void CCollectionView::OnSelectionChanged(NMHDR* header, LRESULT* result)
{
    *result = 0;
    auto* change = reinterpret_cast<NMTREEVIEW*>(header);
    if (!m_rebuilding && m_ids.contains(change->itemNew.hItem))
    {
        static_cast<CCollectionDoc*>(GetDocument())->SelectItem(m_ids.at(change->itemNew.hItem));
        auto* frame = static_cast<CCollectionFrame*>(GetParentFrame());
        frame->ShowRequest(false);
        frame->SetActiveView(this);
    }
}

BOOL CCollectionView::PreTranslateMessage(MSG* message)
{
    if (!m_dragId.empty() && message->message == WM_KEYDOWN && message->wParam == VK_ESCAPE)
    {
        CancelDrag();
        return TRUE;
    }
    if (message->message == WM_KEYDOWN && message->wParam == VK_TAB &&
        GetKeyState(VK_CONTROL) >= 0)
    {
        auto* frame = static_cast<CCollectionFrame*>(GetParentFrame());
        if (frame->HistoryVisible()) { frame->FocusHistory(); return TRUE; }
        if (GetKeyState(VK_SHIFT) < 0)
            static_cast<CResponseView*>(frame->Response())->FocusResponse(true);
        else
            static_cast<CRequestEditor*>(frame->Editor())->FocusEditor(false);
        return TRUE;
    }
    return CTreeView::PreTranslateMessage(message);
}

void CCollectionView::OnLButtonDblClk(UINT flags, CPoint point)
{
    UINT hit = 0;
    const auto handle = GetTreeCtrl().HitTest(point, &hit);
    const auto found = m_ids.find(handle);
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    const auto* item = found != m_ids.end() ? easypost::FindItem(document->Collection().items, found->second) : nullptr;
    if ((hit & TVHT_ONITEM) && item && item->request)
    {
        CancelDrag();
        GetTreeCtrl().SelectItem(handle);
        GetParentFrame()->SetActiveView(this);
        SetFocus();
        // Reuse the name-only dialog; the HTTP method and dirty marker are display text.
        GetParentFrame()->PostMessage(WM_COMMAND, ID_ITEM_RENAME);
        return;
    }
    CTreeView::OnLButtonDblClk(flags, point);
}

void CCollectionView::OnBeginDrag(NMHDR* header, LRESULT* result)
{
    *result = 0;
    const auto* drag = reinterpret_cast<NMTREEVIEW*>(header);
    const auto found = m_ids.find(drag->itemNew.hItem);
    if (found == m_ids.end()) return;
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    const auto* item = easypost::FindItem(document->Collection().items, found->second);
    if (!item || !item->request) return;

    CancelDrag();
    GetTreeCtrl().SelectItem(drag->itemNew.hItem);
    GetParentFrame()->SetActiveView(this);
    SetFocus();
    m_dragId = found->second;
    SetCapture();
    if (GetCapture() != this || !SetTimer(DragTimer, 100, nullptr)) { CancelDrag(); return; }
    UpdateDrag(drag->ptDrag);
}

void CCollectionView::UpdateDrag(CPoint point)
{
    auto& tree = GetTreeCtrl();
    const auto previous = m_dropItem;
    const auto previousPosition = m_dropPosition;
    m_dropItem = nullptr;
    m_dropPosition = easypost::RequestDrop::Into;
    tree.SelectDropTarget(nullptr);
    tree.SetInsertMark(nullptr);
    CRect client;
    tree.GetClientRect(client);
    auto screen = point;
    tree.ClientToScreen(&screen);
    if (client.PtInRect(point) && ::WindowFromPoint(screen) == m_hWnd)
    {
        UINT flags = 0;
        auto target = tree.HitTest(point, &flags);
        if (!target && (flags & TVHT_NOWHERE)) target = m_root;
        const auto found = m_ids.find(target);
        if (found != m_ids.end() && found->second != m_dragId)
        {
            auto* document = static_cast<CCollectionDoc*>(GetDocument());
            const auto* item = easypost::FindItem(document->Collection().items, found->second);
            CRect row;
            if (target != m_root && tree.GetItemRect(target, row, TRUE))
            {
                const int offset = point.y - row.top;
                const int margin = (std::max)(1, row.Height() / 4);
                if (item && item->request)
                    m_dropPosition = offset < row.Height() / 2 ? easypost::RequestDrop::Before : easypost::RequestDrop::After;
                else if (offset < margin) m_dropPosition = easypost::RequestDrop::Before;
                else if (offset >= row.Height() - margin) m_dropPosition = easypost::RequestDrop::After;
            }
            int depth = 0;
            for (auto parent = target; parent && parent != m_root; parent = tree.GetParentItem(parent)) ++depth;
            if (m_dropPosition != easypost::RequestDrop::Into || depth < 32) m_dropItem = target;
        }
    }
    if (m_dropItem)
    {
        if (m_dropPosition == easypost::RequestDrop::Into) tree.SelectDropTarget(m_dropItem);
        else tree.SetInsertMark(m_dropItem, m_dropPosition == easypost::RequestDrop::After);
    }
    if (m_dropItem != previous || m_dropPosition != previousPosition) m_hoverSince = GetTickCount64();
    ::SetCursor(::LoadCursor(nullptr, m_dropItem ? IDC_ARROW : IDC_NO));
}

void CCollectionView::CancelDrag()
{
    if (m_dragId.empty()) return;
    m_dragId.clear();
    m_dropItem = nullptr;
    KillTimer(DragTimer);
    GetTreeCtrl().SelectDropTarget(nullptr);
    GetTreeCtrl().SetInsertMark(nullptr);
    if (GetCapture() == this) ReleaseCapture();
    ::SetCursor(::LoadCursor(nullptr, IDC_ARROW));
}

void CCollectionView::OnMouseMove(UINT flags, CPoint point)
{
    if (!m_dragId.empty()) UpdateDrag(point);
    else CTreeView::OnMouseMove(flags, point);
}
void CCollectionView::OnLButtonUp(UINT flags, CPoint point)
{
    if (m_dragId.empty()) { CTreeView::OnLButtonUp(flags, point); return; }
    UpdateDrag(point);
    const auto requestId = m_dragId;
    const auto targetId = m_dropItem ? m_ids.at(m_dropItem) : std::string{};
    const auto position = m_dropPosition;
    const bool valid = m_dropItem != nullptr;
    CancelDrag();
    if (valid) static_cast<CCollectionDoc*>(GetDocument())->MoveRequest(requestId, targetId, position);
}
void CCollectionView::OnRButtonDown(UINT flags, CPoint point)
{
    if (!m_dragId.empty()) CancelDrag();
    else CTreeView::OnRButtonDown(flags, point);
}
void CCollectionView::OnCaptureChanged(CWnd* window) { CancelDrag(); CTreeView::OnCaptureChanged(window); }
void CCollectionView::OnCancelMode() { CancelDrag(); CTreeView::OnCancelMode(); }
void CCollectionView::OnDestroy() { CancelDrag(); CTreeView::OnDestroy(); }
BOOL CCollectionView::OnSetCursor(CWnd* window, UINT hitTest, UINT message)
{
    if (m_dragId.empty()) return CTreeView::OnSetCursor(window, hitTest, message);
    ::SetCursor(::LoadCursor(nullptr, m_dropItem ? IDC_ARROW : IDC_NO));
    return TRUE;
}
void CCollectionView::OnTimer(UINT_PTR timer)
{
    if (timer != DragTimer || m_dragId.empty()) { CTreeView::OnTimer(timer); return; }
    CPoint point;
    ::GetCursorPos(&point);
    ScreenToClient(&point);
    CRect client;
    GetClientRect(client);
    if (client.PtInRect(point))
    {
        const int edge = MulDiv(16, static_cast<int>(GetDpiForWindow(m_hWnd)), 96);
        if (point.y < client.top + edge) GetTreeCtrl().SendMessage(WM_VSCROLL, SB_LINEUP);
        else if (point.y >= client.bottom - edge) GetTreeCtrl().SendMessage(WM_VSCROLL, SB_LINEDOWN);
    }
    UpdateDrag(point);
    if (m_dropItem && m_dropPosition == easypost::RequestDrop::Into && GetTickCount64() - m_hoverSince >= 600)
        GetTreeCtrl().Expand(m_dropItem, TVE_EXPAND);
}

BOOL CCollectionFrame::OnCreateClient(LPCREATESTRUCT, CCreateContext* context)
{
    const int treeWidth = MulDiv(220, static_cast<int>(GetDpiForWindow(m_hWnd)), 96);
    CRect client;
    GetClientRect(client);
    const int requestHeight = client.Height() * 3 / 5;
    return m_splitter.CreateStatic(this, 1, 2) &&
        m_splitter.CreateView(0, 0, RUNTIME_CLASS(CCollectionView), CSize(treeWidth, 100), context) &&
        m_content.CreatePane(&m_splitter, m_splitter.IdFromRowCol(0, 1), context, requestHeight);
}

void CCollectionFrame::OnUpdateFrameTitle(BOOL addToTitle)
{
    CMDIChildWnd::OnUpdateFrameTitle(addToTitle);
    auto* document = GetActiveDocument();
    if (addToTitle && (GetStyle() & FWS_ADDTOTITLE) && document && document->IsModified())
    {
        CString title;
        GetWindowText(title);
        SetWindowText(title + L" *");
    }
}

BEGIN_MESSAGE_MAP(CResponseSplitter, CSplitterWnd)
    ON_WM_SIZE()
END_MESSAGE_MAP()

void CResponseSplitter::OnSize(UINT type, int width, int height)
{
    if (m_nRows == 2 && m_previousHeight > 0 && height > 0)
    {
        int rowHeight = 0, minimum = 0;
        GetRowInfo(0, rowHeight, minimum);
        SetRowInfo(0, MulDiv(rowHeight, height, m_previousHeight), minimum);
    }
    m_previousHeight = height;
    CSplitterWnd::OnSize(type, width, height);
}

BEGIN_MESSAGE_MAP(CCollectionFrame, CMDIChildWnd)
    ON_COMMAND(ID_REQUEST_SEND, &CCollectionFrame::OnSend)
    ON_COMMAND(ID_REQUEST_CANCEL, &CCollectionFrame::OnCancel)
    ON_UPDATE_COMMAND_UI(ID_REQUEST_SEND, &CCollectionFrame::OnUpdateSend)
    ON_UPDATE_COMMAND_UI(ID_REQUEST_CANCEL, &CCollectionFrame::OnUpdateCancel)
    ON_COMMAND(ID_COLLECTION_NEXT_PANE, &CCollectionFrame::OnNextPane)
    ON_COMMAND(ID_COLLECTION_PREV_PANE, &CCollectionFrame::OnPreviousPane)
    ON_COMMAND_RANGE(ID_ITEM_NEW_REQUEST, ID_ITEM_MOVE_DOWN, &CCollectionFrame::OnItemCommand)
    ON_UPDATE_COMMAND_UI_RANGE(ID_ITEM_NEW_REQUEST, ID_ITEM_MOVE_DOWN, &CCollectionFrame::OnUpdateItemCommand)
    ON_COMMAND(ID_COLLECTION_VARIABLES, &CCollectionFrame::OnVariables)
    ON_COMMAND(ID_LOCAL_HISTORY, &CCollectionFrame::OnHistory)
    ON_UPDATE_COMMAND_UI(ID_LOCAL_HISTORY, &CCollectionFrame::OnUpdateHistory)
    ON_COMMAND_RANGE(ID_RESPONSE_EXPORT_BODY, ID_RESPONSE_EXPORT_HAR, &CCollectionFrame::OnExportResponse)
    ON_UPDATE_COMMAND_UI_RANGE(ID_RESPONSE_EXPORT_BODY, ID_RESPONSE_EXPORT_HAR, &CCollectionFrame::OnUpdateExportResponse)
END_MESSAGE_MAP()

void CCollectionFrame::OnItemCommand(UINT command)
{
    static_cast<CCollectionDoc*>(GetActiveDocument())->EditItem(command);
}
void CCollectionFrame::OnUpdateItemCommand(CCmdUI* command)
{
    auto* document = static_cast<CCollectionDoc*>(GetActiveDocument());
    command->Enable(document && (command->m_nID <= ID_ITEM_RENAME || !document->SelectedId().empty()));
}
void CCollectionFrame::OnVariables()
{
    auto* document = static_cast<CCollectionDoc*>(GetActiveDocument());
    CVariablesDialog dialog(document->Collection().variables);
    if (dialog.DoModal() == IDOK && document->Collection().variables != dialog.variables)
    {
        document->Collection().variables = std::move(dialog.variables);
        document->Changed();
    }
}

void CCollectionFrame::OnHistory() { m_content.ShowHistory(); }
void CCollectionFrame::OnUpdateHistory(CCmdUI* command) { command->Enable(theApp.HistoryRecording()); }
void CCollectionFrame::OnUpdateExportResponse(CCmdUI* command)
{
    const auto& run = static_cast<CCollectionDoc*>(GetActiveDocument())->CurrentRun();
    const auto* response = !run.Pending() && run.preparationError.empty() ?
        (run.recorded ? &run.recorded->response : run.job ? &run.job->Response() : nullptr) : nullptr;
    command->Enable(response && response->status > 0 &&
        (command->m_nID != ID_RESPONSE_EXPORT_HAR || (response->sentRequest && response->timings)));
}

void CCollectionFrame::OnExportResponse(UINT command)
{
    const auto& run = static_cast<CCollectionDoc*>(GetActiveDocument())->CurrentRun();
    if (run.Pending() || !run.preparationError.empty()) return;
    // Pin the selected result across the save dialog's nested message loop.
    const auto job = run.job;
    const auto recorded = run.recorded;
    const auto* response = recorded ? &recorded->response : job ? &job->Response() : nullptr;
    if (!response || response->status == 0 ||
        (command == ID_RESPONSE_EXPORT_HAR && (!response->sentRequest || !response->timings))) return;
    try
    {
        const bool har = command == ID_RESPONSE_EXPORT_HAR;
        const bool headers = command == ID_RESPONSE_EXPORT_HEADERS;
        const CString extension = har ? CString(L"har") : headers ? CString(L"txt") : FromUtf8(easypost::ResponseBodyExtension(*response));
        const CString filename = har ? CString(L"response.har") : headers ? CString(L"response-headers.txt") : CString(L"response.") + extension;
        CFileDialog file(FALSE, extension, filename,
            OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT,
            har ? L"HTTP Archive (*.har)|*.har|All files (*.*)|*.*||" :
                headers ? L"Response headers (*.txt)|*.txt|All files (*.*)|*.*||" : L"Response body (*.*)|*.*||",
            this, 0, FALSE);
        file.m_ofn.lpstrTitle = har ? L"Export Response as HAR" : headers ? L"Export Response Headers" : L"Export Response Body";
        if (file.DoModal() != IDOK) return;
        easypost::WriteTextAtomic(file.GetPathName().GetString(),
            har ? easypost::ExportResponseHar(*response) : headers ? response->rawHeaders : response->body);
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); }
}

void CCollectionFrame::FocusHistory() { static_cast<CCollectionHistoryView*>(m_content.HistoryView())->FocusHistory(); }
void CCollectionFrame::OnSend() { ShowRequest(); static_cast<CCollectionDoc*>(GetActiveDocument())->Send(); }
void CCollectionFrame::OnCancel() { static_cast<CCollectionDoc*>(GetActiveDocument())->Cancel(); }
void CCollectionFrame::OnUpdateSend(CCmdUI* command)
{
    auto* document = static_cast<CCollectionDoc*>(GetActiveDocument());
    command->Enable(document && !document->CurrentRequest().url.empty() && !document->CurrentRun().Pending());
}
void CCollectionFrame::OnUpdateCancel(CCmdUI* command)
{
    auto* document = static_cast<CCollectionDoc*>(GetActiveDocument());
    command->Enable(document && document->CurrentRun().Pending() && !document->CurrentRun().cancelling);
}
void CCollectionFrame::OnNextPane()
{
    if (HistoryVisible())
    {
        if (GetActiveView() == Tree()) static_cast<CCollectionHistoryView*>(m_content.HistoryView())->FocusHistory();
        else { SetActiveView(Tree()); Tree()->SetFocus(); }
        return;
    }
    if (GetActiveView() == Tree()) static_cast<CRequestEditor*>(Editor())->FocusEditor(false);
    else if (GetActiveView() == Editor()) static_cast<CResponseView*>(Response())->FocusResponse(false);
    else { SetActiveView(Tree()); Tree()->SetFocus(); }
}
void CCollectionFrame::OnPreviousPane()
{
    if (HistoryVisible()) { OnNextPane(); return; }
    if (GetActiveView() == Tree()) static_cast<CResponseView*>(Response())->FocusResponse(false);
    else if (GetActiveView() == Response()) static_cast<CRequestEditor*>(Editor())->FocusEditor(false);
    else { SetActiveView(Tree()); Tree()->SetFocus(); }
}

BEGIN_MESSAGE_MAP(CMainFrame, CMDIFrameWnd)
    ON_WM_CREATE()
    ON_WM_TIMER()
END_MESSAGE_MAP()

void CMainFrame::GetMessageString(UINT id, CString& text) const
{
    // MFC restores this idle message after menu/toolbar help is dismissed.
    if (id == AFX_IDS_IDLEMESSAGE) text = m_idleStatus;
    else CMDIFrameWnd::GetMessageString(id, text);
}

void CMainFrame::RefreshStatus()
{
    if (!m_statusBar.GetSafeHwnd()) return;
    auto* child = MDIGetActive();
    auto* document = child ? DYNAMIC_DOWNCAST(CCollectionDoc, child->GetActiveDocument()) : nullptr;
    m_idleStatus = document ? document->StatusText() : CString(L"Ready");
    // Keep native menu/toolbar help until the pointer or menu leaves it.
    // Child frames can also restore MFC's default Ready text, so compare the pane.
    if (GetTrackingID() == AFX_IDS_IDLEMESSAGE && m_statusBar.GetPaneText(0) != m_idleStatus)
        SetMessageText(AFX_IDS_IDLEMESSAGE);
}

void CMainFrame::OnTimer(UINT_PTR timer)
{
    if (timer == 1) RefreshStatus(); // Also follow MDI activation and closed documents.
    CMDIFrameWnd::OnTimer(timer);
}

int CMainFrame::OnCreate(LPCREATESTRUCT create)
{
    if (CMDIFrameWnd::OnCreate(create) == -1)
        return -1;

    const UINT buttons[] = { ID_FILE_SAVE, ID_FILE_OPEN, ID_FILE_NEW, ID_SEPARATOR, ID_WINDOW_CASCADE,
        ID_SEPARATOR, ID_RECORD_HISTORY };
    if (!m_toolbar.CreateEx(this, TBSTYLE_FLAT | TBSTYLE_LIST,
            WS_CHILD | WS_VISIBLE | CBRS_TOP | CBRS_TOOLTIPS | CBRS_FLYBY) ||
        !m_toolbar.SetButtons(buttons, _countof(buttons)))
        return -1;

    const UINT dpi = ::GetDpiForWindow(m_hWnd);
    const int imageSize = MulDiv(16, dpi, 96);
    if (!m_toolbarImages.Create(imageSize, imageSize, ILC_COLOR32 | ILC_MASK, 4, 0))
        return -1;

    HICON newCollection = static_cast<HICON>(::LoadImage(AfxGetResourceHandle(),
        MAKEINTRESOURCE(IDI_NEW_COLLECTION), IMAGE_ICON, imageSize, imageSize, 0));
    if (!newCollection) return -1;
    const int newImage = m_toolbarImages.Add(newCollection);
    ::DestroyIcon(newCollection);
    if (newImage < 0) return -1;

    const UINT bitmaps[] = { IDB_OPEN_COLLECTION, IDB_SAVE_COLLECTION, IDB_CASCADE };
    const UINT bitmapCommands[] = { ID_FILE_OPEN, ID_FILE_SAVE, ID_WINDOW_CASCADE };
    for (int i = 0; i < _countof(bitmaps); ++i)
    {
        CBitmap bitmap;
        if (!bitmap.Attach(static_cast<HBITMAP>(::LoadImage(AfxGetResourceHandle(),
            MAKEINTRESOURCE(bitmaps[i]), IMAGE_BITMAP, imageSize, imageSize, LR_CREATEDIBSECTION))))
            return -1;
        const int image = m_toolbarImages.Add(&bitmap, RGB(255, 0, 255));
        if (image < 0) return -1;
        m_toolbar.SetButtonInfo(m_toolbar.CommandToIndex(bitmapCommands[i]), bitmapCommands[i], TBBS_BUTTON | BTNS_AUTOSIZE, image);
    }

    m_toolbar.GetToolBarCtrl().SetImageList(&m_toolbarImages);
    m_toolbar.GetToolBarCtrl().SetExtendedStyle(TBSTYLE_EX_MIXEDBUTTONS);
    m_toolbar.SetButtonInfo(m_toolbar.CommandToIndex(ID_FILE_NEW), ID_FILE_NEW, TBBS_BUTTON | BTNS_AUTOSIZE, newImage);
    m_toolbar.SetButtonInfo(3, ID_SEPARATOR, TBBS_SEPARATOR, MulDiv(8, dpi, 96));
    m_toolbar.SetSizes(CSize(imageSize + MulDiv(8, dpi, 96), imageSize + MulDiv(8, dpi, 96)),
        CSize(imageSize, imageSize));
    m_toolbar.SetButtonInfo(5, ID_SEPARATOR, TBBS_SEPARATOR, MulDiv(8, dpi, 96));
    m_toolbar.SetButtonInfo(6, ID_RECORD_HISTORY, TBBS_CHECKBOX, I_IMAGENONE);
    m_toolbar.SetButtonText(6, L"Record History");
    TBBUTTONINFO historyButton{ sizeof(historyButton) };
    historyButton.dwMask = TBIF_STYLE;
    historyButton.fsStyle = BTNS_CHECK | BTNS_SHOWTEXT | BTNS_AUTOSIZE;
    m_toolbar.GetToolBarCtrl().SetButtonInfo(ID_RECORD_HISTORY, &historyButton);

    const UINT indicators[] = { ID_SEPARATOR };
    if (!m_statusBar.Create(this) ||
        !m_statusBar.SetIndicators(indicators, _countof(indicators)))
        return -1;

    if (!SetTimer(1, 100, nullptr)) return -1;

    return 0;
}
