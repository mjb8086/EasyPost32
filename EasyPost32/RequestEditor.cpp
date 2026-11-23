#include "framework.h"
#include "Resource.h"
#include "CollectionWindow.h"
#include "RequestEditor.h"
#include "ResponseView.h"
#include "Core/BodyText.h"
#include <algorithm>

void CContentTypeCombo::DrawItem(LPDRAWITEMSTRUCT item)
{
    CDC dc;
    dc.Attach(item->hDC);
    const bool selected = (item->itemState & ODS_SELECTED) != 0;
    dc.FillSolidRect(&item->rcItem, GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(GetSysColor(item->itemID == 3 || (item->itemState & ODS_DISABLED) ?
        COLOR_GRAYTEXT : selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    CString text;
    if (item->itemID != static_cast<UINT>(-1)) GetLBText(static_cast<int>(item->itemID), text);
    CRect rect(item->rcItem);
    rect.DeflateRect(4, 0);
    dc.DrawText(text, rect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    if (item->itemState & ODS_FOCUS) dc.DrawFocusRect(&item->rcItem);
    dc.Detach();
}
void CContentTypeCombo::MeasureItem(LPMEASUREITEMSTRUCT item)
{
    item->itemHeight = MulDiv(22, static_cast<int>(GetDpiForWindow(GetSafeHwnd())), 96);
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
}

void CRequestEditor::OnInitialUpdate()
{
    CFormView::OnInitialUpdate();
    for (const auto* method : { L"GET", L"POST", L"PUT", L"PATCH", L"DELETE", L"HEAD", L"OPTIONS" })
        m_method.AddString(method);
    m_url.SetLimitText(0);
    m_headers.SetLimitText(0);
    m_body.Initialize(false);
    for (const auto* type : { L"application/json", L"text/plain", L"None / Custom (edit headers)", L"application/xml (unavailable)" })
        m_contentType.AddString(type);
    const int itemHeight = MulDiv(22, static_cast<int>(GetDpiForWindow(m_hWnd)), 96);
    m_contentType.SetItemHeight(-1, itemHeight);
    m_contentType.SetItemHeight(0, itemHeight);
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
    if (hint == 1) { UpdateActions(); return; }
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
    for (int id : { IDC_REQUEST_METHOD, IDC_REQUEST_URL, IDC_REQUEST_HEADERS, IDC_REQUEST_BODY, IDC_REQUEST_CONTENT_TYPE })
        GetDlgItem(id)->EnableWindow(hasRequest);
    GetDlgItem(IDC_FORMAT_JSON)->EnableWindow(hasRequest &&
        easypost::RequestBodyType(document->CurrentRequest().headersText) == easypost::BodyType::Json);
    const auto& run = document->CurrentRun();
    GetDlgItem(IDC_REQUEST_SEND)->EnableWindow(!run.Pending() && !document->CurrentRequest().url.empty());
    GetDlgItem(IDC_REQUEST_CANCEL)->EnableWindow(run.Pending() && !run.cancelling);
    GetDlgItem(IDC_VERIFY_TLS)->EnableWindow(hasRequest && !run.Pending());
    SetDlgItemText(IDC_EDITOR_NOTICE, !hasRequest ? L"Select a request in the collection tree." :
        document->CurrentRequest().verifyTls ? L"TLS verification enabled." : L"WARNING: TLS verification is DISABLED.");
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
    document->Changed(this); // Refresh method labels without reloading this editor.
}

void CRequestEditor::UpdateBodyType()
{
    const auto type = easypost::RequestBodyType(static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest().headersText);
    m_contentType.SetCurSel(type == easypost::BodyType::Json ? 0 : type == easypost::BodyType::Plain ? 1 : 2);
    m_body.SetJson(type == easypost::BodyType::Json);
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
    if (selected >= 2) { UpdateBodyType(); return; } // Custom headers stay editable; XML is disabled.
    const auto& request = static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest();
    const auto headers = easypost::WithContentType(request.headersText, selected == 0 ? "application/json" : "text/plain");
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
    const auto& request = static_cast<CCollectionDoc*>(GetDocument())->CurrentRequest();
    SetDlgItemText(IDC_EDITOR_NOTICE, request.verifyTls ? text : CString(L"WARNING: TLS verification is DISABLED.\r\n") + text);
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
    place(IDC_EDITOR_NOTICE, margin, scale(88), width - 2 * margin, scale(36));
    const int headersY = scale(130);
    const int headersHeight = (std::max)(scale(64), (height - scale(212)) / 3);
    place(IDC_HEADERS_LABEL, margin, headersY - label, width - 2 * margin, label);
    place(IDC_REQUEST_HEADERS, margin, headersY, width - 2 * margin, headersHeight);
    const int bodyToolsY = headersY + headersHeight + gap;
    const int formatWidth = scale(100), typeX = margin + scale(68);
    const int formatX = width - margin - formatWidth;
    const int bodyY = bodyToolsY + row + scale(4);
    place(IDC_BODY_LABEL, margin, bodyToolsY + scale(4), scale(65), label);
    place(IDC_REQUEST_CONTENT_TYPE, typeX, bodyToolsY, formatX - gap - typeX, scale(160));
    place(IDC_FORMAT_JSON, formatX, bodyToolsY, formatWidth, row);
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
        if (message->wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) { OnSend(); return TRUE; }
        if (message->wParam == VK_ESCAPE && static_cast<CCollectionDoc*>(GetDocument())->CurrentRun().Pending())
        { OnCancel(); return TRUE; }
    }
    if (message->message == WM_KEYDOWN && message->wParam == VK_TAB &&
        GetKeyState(VK_CONTROL) >= 0)
    {
        const bool backwards = GetKeyState(VK_SHIFT) < 0;
        if ((!backwards && message->hwnd == m_body.m_hWnd) ||
            (backwards && message->hwnd == m_method.m_hWnd))
        {
            auto* frame = static_cast<CCollectionFrame*>(GetParentFrame());
            if (backwards) { frame->SetActiveView(frame->Tree()); frame->Tree()->SetFocus(); }
            else static_cast<CResponseView*>(frame->Response())->FocusResponse(false);
            return TRUE;
        }
        if (message->hwnd == m_body.m_hWnd && backwards)
        {
            GetNextDlgTabItem(&m_body, TRUE)->SetFocus();
            return TRUE;
        }
    }
    return CFormView::PreTranslateMessage(message);
}
