#include "framework.h"
#include "Resource.h"
#include "CollectionWindow.h"
#include "RequestEditor.h"
#include "ResponseView.h"
#include "Core/BodyText.h"
#include <algorithm>
#include <charconv>

namespace
{
const UINT findReplaceMessage = RegisterWindowMessage(FINDMSGSTRING);
}

CString FromUtf8(const std::string& text)
{
    if (text.empty())
        return {};
    const int length = static_cast<int>(text.size());
    const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0);
    CString result;
    MultiByteToWideChar(CP_UTF8, 0, text.data(), length, result.GetBuffer(count), count);
    result.ReleaseBuffer(count);
    return result;
}

std::string ToUtf8(const CString& text)
{
    if (text.IsEmpty())
        return {};
    const int count = WideCharToMultiByte(CP_UTF8, 0, text.GetString(), text.GetLength(),
        nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.GetString(), text.GetLength(),
        result.data(), count, nullptr, nullptr);
    return result;
}

IMPLEMENT_DYNCREATE(CRequestEditor, CFormView)

CRequestEditor::CRequestEditor() : CFormView(IDD_REQUEST_EDITOR) {}

BEGIN_MESSAGE_MAP(CRequestEditor, CFormView)
    ON_WM_SIZE()
    ON_CBN_SELCHANGE(IDC_REQUEST_METHOD, &CRequestEditor::OnDraftChanged)
    ON_EN_CHANGE(IDC_REQUEST_URL, &CRequestEditor::OnDraftChanged)
    ON_EN_CHANGE(IDC_REQUEST_HEADERS, &CRequestEditor::OnDraftChanged)
    ON_NOTIFY(SCN_MODIFIED, IDC_REQUEST_BODY, &CRequestEditor::OnBodyChanged)
    ON_CBN_SELCHANGE(IDC_REQUEST_CONTENT_TYPE, &CRequestEditor::OnContentTypeChanged)
    ON_BN_CLICKED(IDC_FORMAT_JSON, &CRequestEditor::OnFormatJson)
    ON_BN_CLICKED(IDC_BODY_FIND_REPLACE, &CRequestEditor::OnFindReplace)
    ON_REGISTERED_MESSAGE(findReplaceMessage, &CRequestEditor::OnFindReplaceMessage)
    ON_BN_CLICKED(IDC_BODY_GOTO, &CRequestEditor::OnGoToLine)
    ON_BN_CLICKED(IDC_VERIFY_TLS, &CRequestEditor::OnDraftChanged)
    ON_BN_CLICKED(IDC_REQUEST_SEND, &CRequestEditor::OnSend)
    ON_BN_CLICKED(IDC_REQUEST_CANCEL, &CRequestEditor::OnCancel)
    ON_WM_TIMER()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

void CRequestEditor::DoDataExchange(CDataExchange* exchange)
{
    CFormView::DoDataExchange(exchange);
    DDX_Control(exchange, IDC_REQUEST_METHOD, m_method);
    DDX_Control(exchange, IDC_REQUEST_URL, m_url);
    DDX_Control(exchange, IDC_REQUEST_HEADERS, m_headers);
    DDX_Control(exchange, IDC_REQUEST_BODY, m_body);
    DDX_Control(exchange, IDC_REQUEST_CONTENT_TYPE, m_contentType);
    DDX_Control(exchange, IDC_BODY_GOTO_LINE, m_goToLine);
}

void CRequestEditor::OnInitialUpdate()
{
    CFormView::OnInitialUpdate();
    for (const auto* method : { L"GET", L"POST", L"PUT", L"PATCH", L"DELETE", L"HEAD", L"OPTIONS" })
        m_method.AddString(method);
    m_url.SetLimitText(0);
    m_headers.SetLimitText(0);
    m_body.Initialize(false);
    m_goToLine.SetLimitText(20);
    m_goToLine.SetCueBanner(L"go to", TRUE);
    for (const auto* type : { L"application/json", L"text/plain", L"application/xml", L"None / Custom (edit headers)" })
        m_contentType.AddString(type);
    m_sourceFont.CreatePointFont(100, L"Consolas");
    m_headers.SetFont(&m_sourceFont);
    OnUpdate(nullptr, 0, nullptr);
    LayoutEditor();
    // UI-thread completion dispatcher. Workers never post to a child HWND;
    // destroying the view removes this timer and cannot leave a late callback.
    if (!SetTimer(1, 100, nullptr))
        AfxThrowResourceException();
}

void CRequestEditor::OnUpdate(CView*, LPARAM hint, CObject*)
{
    if (!m_method.GetSafeHwnd())
        return;
    if (hint == 1 || hint == 3) { UpdateActions(); return; }
    m_loading = true;
    const auto& request = static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest();
    m_method.SelectString(-1, FromUtf8(request.method));
    m_url.SetWindowText(FromUtf8(request.url));
    m_headers.SetWindowText(FromUtf8(request.headersText));
    m_body.SetText(request.body);
    UpdateBodyType();
    CheckDlgButton(IDC_VERIFY_TLS, request.verifyTls ? BST_CHECKED : BST_UNCHECKED);
    m_loading = false;
    UpdateActions();
}

void CRequestEditor::UpdateActions()
{
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    const bool hasRequest = document->HasRequest();
    for (int id : { IDC_REQUEST_METHOD, IDC_REQUEST_URL, IDC_REQUEST_HEADERS, IDC_REQUEST_BODY, IDC_REQUEST_CONTENT_TYPE,
        IDC_BODY_FIND_REPLACE, IDC_BODY_GOTO_LINE, IDC_BODY_GOTO })
        GetDlgItem(id)->EnableWindow(hasRequest);
    GetDlgItem(IDC_FORMAT_JSON)->EnableWindow(hasRequest &&
        easypost::RequestBodyType(document->CurrentRequest().headersText) == easypost::BodyType::Json);
    const auto& run = document->CurrentRun();
    GetDlgItem(IDC_REQUEST_SEND)->EnableWindow(!run.Pending() && !document->CurrentRequest().url.empty());
    GetDlgItem(IDC_REQUEST_CANCEL)->EnableWindow(run.Pending() && !run.cancelling);
    GetDlgItem(IDC_VERIFY_TLS)->EnableWindow(hasRequest && !run.Pending());
    SetDlgItemText(IDC_VERIFY_TLS, L"&Verify TLS ");
    if (auto* frame = static_cast<CMainFrame*>(AfxGetMainWnd())) frame->RefreshStatus();
}

void CRequestEditor::OnSend() { static_cast<CCollectionDoc*>(GetDocument())->Send(); }
void CRequestEditor::OnCancel() { static_cast<CCollectionDoc*>(GetDocument())->Cancel(); }
void CRequestEditor::OnTimer(UINT_PTR timer)
{
    if (timer == 1) static_cast<CCollectionDoc*>(GetDocument())->PollCompletions();
    CFormView::OnTimer(timer);
}
void CRequestEditor::OnDestroy()
{
    KillTimer(1);
    if (m_findDialog)
    {
        auto* dialog = m_findDialog;
        m_findDialog = nullptr;
        dialog->DestroyWindow();
    }
    CFormView::OnDestroy();
}

void CRequestEditor::OnDraftChanged()
{
    if (m_loading || !m_method.GetSafeHwnd() || m_method.GetCurSel() == CB_ERR)
        return;
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    if (!document->HasRequest()) return;
    auto& request = document->CurrentRequest();
    const auto previous = request;
    CString text;
    m_method.GetLBText(m_method.GetCurSel(), text);
    request.method = ToUtf8(text);
    m_url.GetWindowText(text);
    request.url = ToUtf8(text);
    m_headers.GetWindowText(text);
    request.headersText = ToUtf8(text);
    request.body = m_body.Text();
    request.verifyTls = IsDlgButtonChecked(IDC_VERIFY_TLS) == BST_CHECKED;
    UpdateBodyType();
    UpdateActions();
    if (request == previous) return;
    document->SetStatusNotice({});
    document->Changed(this); // Refresh method labels without reloading this editor.
}

void CRequestEditor::UpdateBodyType()
{
    const auto type = easypost::RequestBodyType(static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest().headersText);
    m_contentType.SetCurSel(type == easypost::BodyType::Json ? 0 : type == easypost::BodyType::Plain ? 1 : type == easypost::BodyType::Xml ? 2 : 3);
    m_body.SetBodyType(type);
}
void CRequestEditor::OnBodyChanged(NMHDR* notification, LRESULT* result)
{
    *result = 0;
    const auto* change = reinterpret_cast<SCNotification*>(notification);
    if (change->modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) OnDraftChanged();
}
void CRequestEditor::OnContentTypeChanged()
{
    const int selected = m_contentType.GetCurSel();
    if (m_loading || selected == CB_ERR) return;
    if (selected == 3) { UpdateBodyType(); return; } // Custom headers stay editable.
    const auto& request = static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest();
    const auto headers = easypost::WithContentType(request.headersText,
        selected == 0 ? "application/json" : selected == 2 ? "application/xml" : "text/plain");
    // A multiline EDIT does not emit EN_CHANGE for WM_SETTEXT.
    m_loading = true;
    m_headers.SetWindowText(FromUtf8(headers));
    m_loading = false;
    OnDraftChanged();
}
void CRequestEditor::OnFormatJson()
{
    try
    {
        const auto original = m_body.Text();
        const auto formatted = easypost::FormatJson(original, true);
        if (original != formatted)
        {
            m_loading = true;
            m_body.ReplaceText(formatted);
            m_loading = false;
            OnDraftChanged();
        }
        ShowFormatNotice(L"JSON formatted. Ctrl+Z in the body undoes formatting.");
        m_body.SetFocus();
    }
    catch (const std::exception& error)
    {
        m_loading = false;
        ShowFormatNotice(FromUtf8(error.what()));
    }
}
void CRequestEditor::ShowFormatNotice(const CString& text)
{
    static_cast<CCollectionDoc*>(GetDocument())->SetStatusNotice(ToUtf8(text));
}

void CRequestEditor::OnFindReplace()
{
    if (!static_cast<CCollectionDoc*>(GetDocument())->HasRequest()) return;
    if (m_findDialog)
    {
        m_findDialog->SetForegroundWindow();
        return;
    }
    const auto start = m_body.SendMessage(SCI_GETSELECTIONSTART), end = m_body.SendMessage(SCI_GETSELECTIONEND);
    if (end > start && end - start <= 512)
    {
        const auto selection = FromUtf8(m_body.Text().substr(static_cast<size_t>(start), static_cast<size_t>(end - start)));
        if (selection.FindOneOf(L"\r\n") < 0) m_findText = selection;
    }
    m_findDialog = new CFindReplaceDialog;
    if (!m_findDialog->Create(FALSE, m_findText, m_replaceText, m_findFlags, this))
    {
        m_findDialog = nullptr; // Create failure also deletes the MFC dialog.
        ShowFormatNotice(L"Could not open Find/Replace.");
    }
}

LRESULT CRequestEditor::OnFindReplaceMessage(WPARAM, LPARAM notification)
{
    auto* dialog = CFindReplaceDialog::GetNotifier(notification);
    if (dialog->IsTerminating())
    {
        m_findDialog = nullptr;
        return 0;
    }
    if (!static_cast<CCollectionDoc*>(GetDocument())->HasRequest()) return 0;
    m_findText = dialog->GetFindString();
    m_replaceText = dialog->GetReplaceString();
    m_findFlags = FR_DOWN | (dialog->MatchCase() ? FR_MATCHCASE : 0) | (dialog->MatchWholeWord() ? FR_WHOLEWORD : 0);
    const auto text = ToUtf8(m_findText), replacement = ToUtf8(m_replaceText);
    if (text.empty()) return 0;
    const int flags = (dialog->MatchCase() ? SCFIND_MATCHCASE : 0) | (dialog->MatchWholeWord() ? SCFIND_WHOLEWORD : 0);
    if (dialog->ReplaceAll())
    {
        m_loading = true;
        const auto count = m_body.ReplaceAll(text, replacement, flags);
        m_loading = false;
        OnDraftChanged();
        CString notice;
        notice.Format(L"Replaced %zu occurrence(s).", count);
        ShowFormatNotice(notice);
    }
    else
    {
        if (dialog->ReplaceCurrent()) m_body.ReplaceCurrent(text, replacement, flags);
        ShowFormatNotice(m_body.FindNext(text, flags) ? L"" : L"Text not found in request body.");
    }
    return 0;
}

void CRequestEditor::OnGoToLine()
{
    if (!static_cast<CCollectionDoc*>(GetDocument())->HasRequest()) return;
    CString text;
    m_goToLine.GetWindowText(text);
    text.Trim();
    const auto input = ToUtf8(text);
    size_t line = 0;
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), line);
    const auto count = static_cast<size_t>(m_body.SendMessage(SCI_GETLINECOUNT));
    if (parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size() || line < 1 || line > count)
    {
        CString notice;
        notice.Format(L"Enter a line number from 1 to %zu.", count);
        ShowFormatNotice(notice);
        m_goToLine.SetFocus();
        m_goToLine.SetSel(0, -1);
        return;
    }
    m_body.SetFocus();
    m_body.SendMessage(SCI_GOTOLINE, line - 1);
    m_body.SendMessage(SCI_SCROLLCARET);
    ShowFormatNotice(L"");
}

void CRequestEditor::OnSize(UINT type, int width, int height)
{
    CFormView::OnSize(type, width, height);
    LayoutEditor();
}

void CRequestEditor::LayoutEditor()
{
    if (!m_method.GetSafeHwnd() || m_layoutActive)
        return;
    m_layoutActive = true;
    const int dpi = static_cast<int>(GetDpiForWindow(m_hWnd));
    auto scale = [dpi](int value) { return MulDiv(value, dpi, 96); };
    CRect client;
    GetClientRect(client);
    const int width = (std::max)(client.Width(), scale(460));
    const int height = (std::max)(client.Height(), scale(360));
    SetScrollSizes(MM_TEXT, CSize(width, height));
    const CPoint scroll = GetScrollPosition();
    auto place = [this, scroll](int id, int x, int y, int cx, int cy)
    {
        GetDlgItem(id)->MoveWindow(x - scroll.x, y - scroll.y, cx, cy);
    };
    const int margin = scale(10), gap = scale(8), label = scale(20), row = scale(28);
    const int methodWidth = scale(90), sendWidth = scale(76);
    const int urlX = margin + methodWidth + gap;
    const int cancelX = width - margin - sendWidth;
    const int sendX = cancelX - gap - sendWidth;
    place(IDC_METHOD_LABEL, margin, margin, methodWidth, label);
    place(IDC_URL_LABEL, urlX, margin, sendX - gap - urlX, label);
    // Combo's window height includes its drop-down list, unlike an edit control.
    place(IDC_REQUEST_METHOD, margin, margin + label, methodWidth, scale(220));
    place(IDC_REQUEST_URL, urlX, margin + label, sendX - gap - urlX, row);
    place(IDC_REQUEST_SEND, sendX, margin + label, sendWidth, row);
    place(IDC_REQUEST_CANCEL, cancelX, margin + label, sendWidth, row);
    place(IDC_VERIFY_TLS, margin, scale(62), width - 2 * margin, scale(22));
    const int headersY = scale(108);
    const int headersHeight = (std::max)(scale(64), (height - scale(190)) / 3);
    place(IDC_HEADERS_LABEL, margin, headersY - label, width - 2 * margin, label);
    place(IDC_REQUEST_HEADERS, margin, headersY, width - 2 * margin, headersHeight);
    const int bodyToolsY = headersY + headersHeight + gap;
    const int formatWidth = scale(100), findWidth = scale(110), typeX = margin + scale(68);
    const int formatX = width - margin - formatWidth;
    const int findX = formatX - gap - findWidth;
    const int goWidth = scale(62), lineWidth = scale(64);
    const int goX = findX - gap - goWidth, lineX = goX - gap - lineWidth;
    const bool wrapTools = lineX - gap - typeX < scale(150);
    const int toolsY = bodyToolsY + (wrapTools ? row + scale(4) : 0);
    const int bodyY = toolsY + row + scale(4);
    place(IDC_BODY_LABEL, margin, bodyToolsY + scale(4), scale(65), label);
    place(IDC_REQUEST_CONTENT_TYPE, typeX, bodyToolsY, (wrapTools ? width - margin : lineX - gap) - typeX, scale(160));
    place(IDC_BODY_GOTO_LINE, lineX, toolsY, lineWidth, row);
    place(IDC_BODY_GOTO, goX, toolsY, goWidth, row);
    place(IDC_BODY_FIND_REPLACE, findX, toolsY, findWidth, row);
    place(IDC_FORMAT_JSON, formatX, toolsY, formatWidth, row);
    place(IDC_REQUEST_BODY, margin, bodyY, width - 2 * margin, height - bodyY - margin);
    m_layoutActive = false;
}

void CRequestEditor::FocusEditor(bool last)
{
    GetParentFrame()->SetActiveView(this);
    if (last)
        m_body.SetFocus();
    else
        m_method.SetFocus();
}

BOOL CRequestEditor::PreTranslateMessage(MSG* message)
{
    // Source controls claim more dialog keys than EDIT. Route request shortcuts
    // before CFormView's dialog translation can consume them.
    if (message->message == WM_KEYDOWN)
    {
        if (message->wParam == 'F' && GetKeyState(VK_CONTROL) < 0)
        { OnFindReplace(); return TRUE; }
        if (message->wParam == VK_F6 && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0)
        {
            // A tree selection can leave the frame's active view on the tree
            // while keyboard focus remains in a request control.
            auto* frame = GetParentFrame();
            frame->SetActiveView(this);
            frame->SendMessage(WM_COMMAND, GetKeyState(VK_SHIFT) < 0 ? ID_COLLECTION_PREV_PANE : ID_COLLECTION_NEXT_PANE);
            return TRUE;
        }
        if (message->wParam == VK_RETURN &&
            message->hwnd == m_goToLine.m_hWnd && GetKeyState(VK_CONTROL) >= 0)
        { OnGoToLine(); return TRUE; }
        if (message->wParam == VK_RETURN &&
            (GetKeyState(VK_CONTROL) < 0 || message->hwnd == m_url.m_hWnd))
        { OnSend(); return TRUE; }
        if (message->wParam == VK_ESCAPE && static_cast<CCollectionDoc*>(GetDocument())->CurrentRun().Pending())
        { OnCancel(); return TRUE; }
    }
    if (message->message == WM_KEYDOWN && message->wParam == VK_TAB &&
        GetKeyState(VK_CONTROL) >= 0)
    {
        const bool backwards = GetKeyState(VK_SHIFT) < 0;
        if (message->hwnd == m_body.m_hWnd)
        {
            m_body.SendMessage(backwards ? SCI_LINEDEDENT : SCI_TAB);
            return TRUE;
        }
        if (backwards && message->hwnd == m_method.m_hWnd)
        {
            auto* frame = static_cast<CCollectionFrame*>(GetParentFrame());
            frame->SetActiveView(frame->Tree());
            frame->Tree()->SetFocus();
            return TRUE;
        }
    }
    return CFormView::PreTranslateMessage(message);
}
