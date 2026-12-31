#include "framework.h"
#include "Resource.h"
#include "CollectionWindow.h"
#include "RequestEditor.h"
#include "ResponseView.h"
#include "Core/BodyText.h"
#include <algorithm>

namespace
{
const char* ErrorName(easypost::TransportErrorKind kind)
{
    using enum easypost::TransportErrorKind;
    switch (kind)
    {
    case InvalidRequest: return "invalid request";
    case Initialization: return "initialization";
    case Connection: return "connection";
    case Timeout: return "timeout";
    case Tls: return "TLS";
    case RedirectLimit: return "redirect limit";
    case RedirectBlocked: return "redirect blocked";
    case ResponseTooLarge: return "response too large";
    case HeadersTooLarge: return "headers too large";
    case Cancelled: return "cancelled";
    default: return "transfer";
    }
}
}

IMPLEMENT_DYNCREATE(CResponseView, CFormView)
CResponseView::CResponseView() : CFormView(IDD_RESPONSE_VIEW) {}
BEGIN_MESSAGE_MAP(CResponseView, CFormView)
    ON_WM_SIZE()
    ON_CBN_SELCHANGE(IDC_RESPONSE_MODE, &CResponseView::OnModeChanged)
    ON_BN_CLICKED(IDC_RESPONSE_GOTO, &CResponseView::OnGoToLine)
END_MESSAGE_MAP()

void CResponseView::DoDataExchange(CDataExchange* exchange)
{
    CFormView::DoDataExchange(exchange);
    DDX_Control(exchange, IDC_RESPONSE_HEADERS, m_headers);
    DDX_Control(exchange, IDC_RESPONSE_BODY, m_body);
    DDX_Control(exchange, IDC_RESPONSE_MODE, m_mode);
    DDX_Control(exchange, IDC_RESPONSE_GOTO_LINE, m_goToLine);
}

void CResponseView::OnInitialUpdate()
{
    CFormView::OnInitialUpdate();
    m_sourceFont.CreatePointFont(100, L"Consolas");
    m_headers.SetFont(&m_sourceFont);
    m_body.Initialize(true);
    m_goToLine.SetLimitText(20);
    m_goToLine.SetCueBanner(L"go to", TRUE);
    m_mode.AddString(L"Raw");
    m_mode.AddString(L"Pretty");
    m_mode.SetCurSel(0);
    m_headers.SetLimitText(0);
    OnUpdate(nullptr, 0, nullptr);
    LayoutResponse();
}

void CResponseView::OnUpdate(CView*, LPARAM, CObject*)
{
    if (!m_body.GetSafeHwnd()) return;
    const auto& run = static_cast<CCollectionDoc*>(GetDocument())->CurrentRun();
    if (m_initialized && run.job == m_displayedJob && run.recorded == m_displayedRecorded && run.preparationError == m_displayedError &&
        run.Pending() == m_pending && run.cancelling == m_cancelling) return;
    m_initialized = true;
    m_displayedJob = run.job;
    m_displayedRecorded = run.recorded;
    m_displayedError = run.preparationError;
    m_pending = run.Pending();
    m_cancelling = run.cancelling;
    std::string summary = "Ready. Send a request to view its response.";
    std::string headers, body;
    m_bodyType = easypost::BodyType::Plain;
    m_prettyReady = false;
    m_prettyBody.clear();
    m_hasTextResponse = false;
    if (!run.preparationError.empty()) summary = "Request not sent: " + run.preparationError;
    else if (run.Pending()) summary = run.cancelling ? "Cancelling request..." : "Sending request...";
    else if (run.job || run.recorded)
    {
        const auto& response = run.recorded ? run.recorded->response : run.job->Response();
        m_hasTextResponse = response.bodyIsText;
        const std::string httpStatus = response.status ?
            "HTTP " + std::to_string(response.status) + " " + response.statusText : "No HTTP response";
        summary = response.error ?
            "Transport error (" + std::string(ErrorName(response.error->kind)) + "): " + response.error->message +
                "\r\n" + httpStatus + "; captured content may be incomplete." : httpStatus;
        summary += "\r\n" + std::to_string(response.elapsed.count()) + " ms | received " +
            std::to_string(response.downloadedBytes) + " bytes | sent " +
            std::to_string(response.uploadedBytes) + " bytes | redirects " + std::to_string(response.redirects);
        if (!response.tlsVerificationEnabled) summary += "\r\nWARNING: TLS verification was DISABLED for this Send.";
        headers = response.rawHeaders;
        body = response.bodyIsText ? response.body :
            "[Binary or non-UTF-8 response: " + std::to_string(response.body.size()) +
            " captured bytes. Text display suppressed.]";
        std::string contentType;
        bool found = false;
        for (const auto& header : response.headers)
            if (easypost::HeaderNameEquals(header.first, "Content-Type"))
            {
                if (found) { contentType.clear(); break; }
                contentType = header.second;
                found = true;
            }
        if (response.bodyIsText) m_bodyType = easypost::MediaBodyType(contentType);
        if (run.recorded) summary = "Recorded response (" + run.recordedTimestamp + ")\r\n" + summary;
    }
    m_summaryText = std::move(summary);
    m_headers.SetWindowText(FromUtf8(headers));
    m_rawBody = std::move(body);
    m_mode.EnableWindow(m_bodyType == easypost::BodyType::Json);
    m_goToLine.EnableWindow(m_hasTextResponse);
    GetDlgItem(IDC_RESPONSE_GOTO)->EnableWindow(m_hasTextResponse);
    DisplayBody();
}

void CResponseView::DisplayBody(bool reportFormatError)
{
    // A temporary Raw fallback must not overwrite the user's formatting choice.
    bool pretty = m_preferPretty && m_bodyType == easypost::BodyType::Json;
    if (pretty && !m_prettyReady)
    {
        try { m_prettyBody = easypost::FormatJson(m_rawBody); m_prettyReady = true; }
        catch (const std::exception& error)
        {
            pretty = false;
            auto* document = static_cast<CCollectionDoc*>(GetDocument());
            if (reportFormatError || document->CurrentRun().statusNotice.empty())
                document->SetStatusNotice(std::string("Pretty unavailable: ") + error.what());
        }
    }
    m_mode.SetCurSel(pretty ? 1 : 0);
    SetDlgItemText(IDC_RESPONSE_SUMMARY, FromUtf8(m_summaryText));
    m_body.SetText(pretty ? m_prettyBody : m_rawBody);
    m_body.SetBodyType(m_bodyType);
}
void CResponseView::OnModeChanged()
{
    if (m_bodyType == easypost::BodyType::Json) m_preferPretty = m_mode.GetCurSel() == 1;
    DisplayBody(true);
}

void CResponseView::OnGoToLine()
{
    if (!m_hasTextResponse) return;
    CString text;
    m_goToLine.GetWindowText(text);
    text.Trim();
    auto* document = static_cast<CCollectionDoc*>(GetDocument());
    if (!m_body.GoToLine(ToUtf8(text)))
    {
        CString notice;
        notice.Format(L"Enter a line number from 1 to %zu.", static_cast<size_t>(m_body.SendMessage(SCI_GETLINECOUNT)));
        document->SetStatusNotice(ToUtf8(notice));
        m_goToLine.SetFocus();
        m_goToLine.SetSel(0, -1);
        return;
    }
    m_body.SetFocus();
    document->SetStatusNotice({});
}

void CResponseView::OnSize(UINT type, int width, int height)
{
    CFormView::OnSize(type, width, height);
    LayoutResponse();
}

void CResponseView::LayoutResponse()
{
    if (!m_body.GetSafeHwnd() || m_layoutActive) return;
    m_layoutActive = true;
    const int dpi = static_cast<int>(GetDpiForWindow(m_hWnd));
    auto scale = [dpi](int value) { return MulDiv(value, dpi, 96); };
    CRect rect;
    GetClientRect(rect);
    const int width = (std::max)(rect.Width(), scale(460));
    const int height = (std::max)(rect.Height(), scale(180));
    SetScrollSizes(MM_TEXT, CSize(width, height));
    const auto scroll = GetScrollPosition();
    auto place = [this, scroll](int id, int x, int y, int w, int h)
        { GetDlgItem(id)->MoveWindow(x - scroll.x, y - scroll.y, w, h); };
    const int margin = scale(10), gap = scale(8), label = scale(20), top = scale(112);
    const int headerWidth = (width - 2 * margin - gap) / 3;
    const int bodyX = margin + headerWidth + gap;
    const int modeWidth = scale(84), lineWidth = scale(64), goWidth = scale(62), row = scale(28);
    const int modeX = width - margin - modeWidth;
    const int goX = modeX - gap - goWidth, lineX = goX - gap - lineWidth;
    const bool wrapTools = lineX - gap - bodyX < scale(170);
    const int toolsY = wrapTools ? top : top - scale(30);
    const int editorY = wrapTools ? top + row + scale(4) : top;
    place(IDC_RESPONSE_SUMMARY, margin, margin, width - 2 * margin, scale(66));
    place(IDC_RESPONSE_HEADERS_LABEL, margin, editorY - label, headerWidth, label);
    place(IDC_RESPONSE_BODY_LABEL, bodyX, top - scale(26), (wrapTools ? width - margin : lineX - gap) - bodyX, label);
    place(IDC_RESPONSE_GOTO_LINE, lineX, toolsY, lineWidth, row);
    place(IDC_RESPONSE_GOTO, goX, toolsY, goWidth, row);
    place(IDC_RESPONSE_MODE, modeX, toolsY, modeWidth, scale(100));
    place(IDC_RESPONSE_HEADERS, margin, editorY, headerWidth, height - editorY - margin);
    place(IDC_RESPONSE_BODY, bodyX, editorY, width - margin - bodyX, height - editorY - margin);
    m_layoutActive = false;
}

void CResponseView::FocusResponse(bool last)
{
    GetParentFrame()->SetActiveView(this);
    if (last) m_body.SetFocus(); else m_headers.SetFocus();
}

BOOL CResponseView::PreTranslateMessage(MSG* message)
{
    if (message->message == WM_KEYDOWN)
    {
        auto* document = static_cast<CCollectionDoc*>(GetDocument());
        if (message->wParam == VK_RETURN && message->hwnd == m_goToLine.m_hWnd && GetKeyState(VK_CONTROL) >= 0)
        { OnGoToLine(); return TRUE; }
        if (message->wParam == VK_RETURN && GetKeyState(VK_CONTROL) < 0) { document->Send(); return TRUE; }
        if (message->wParam == VK_ESCAPE && document->CurrentRun().Pending()) { document->Cancel(); return TRUE; }
    }
    if (message->message == WM_KEYDOWN && message->wParam == VK_TAB && GetKeyState(VK_CONTROL) >= 0)
    {
        const bool backwards = GetKeyState(VK_SHIFT) < 0;
        if ((backwards && message->hwnd == m_headers.m_hWnd) || (!backwards && message->hwnd == m_body.m_hWnd))
        {
            auto* frame = static_cast<CCollectionFrame*>(GetParentFrame());
            if (backwards) static_cast<CRequestEditor*>(frame->Editor())->FocusEditor(true);
            else { frame->SetActiveView(frame->Tree()); frame->Tree()->SetFocus(); }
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
