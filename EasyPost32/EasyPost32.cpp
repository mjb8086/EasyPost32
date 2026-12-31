// Application lifetime and collection document registration.
#include "framework.h"
#include "EasyPost32.h"
#include "CollectionWindow.h"
#include "CollectionDialogs.h"
#include "RequestEditor.h"
#include "Core/Interop.h"
#include "BodyEditor.h"
#include "AboutDialog.h"
#include "OptionsDialog.h"
#include <afxdlgs.h>
#include <afxadv.h>

BEGIN_MESSAGE_MAP(CEasyPost32App, CWinApp)
    ON_COMMAND(ID_FILE_NEW, &CWinApp::OnFileNew)
    ON_COMMAND(ID_FILE_OPEN, &CWinApp::OnFileOpen)
    ON_COMMAND_RANGE(ID_IMPORT_POSTMAN, ID_IMPORT_OPENAPI, &CEasyPost32App::OnImport)
    ON_COMMAND(ID_EXPORT_POSTMAN, &CEasyPost32App::OnExportPostman)
    ON_UPDATE_COMMAND_UI(ID_EXPORT_POSTMAN, &CEasyPost32App::OnUpdateExport)
    ON_COMMAND(ID_APP_ABOUT, &CEasyPost32App::OnAppAbout)
    ON_COMMAND(ID_APP_OPTIONS, &CEasyPost32App::OnOptions)
    ON_COMMAND(ID_RECORD_HISTORY, &CEasyPost32App::OnRecordHistory)
    ON_UPDATE_COMMAND_UI(ID_RECORD_HISTORY, &CEasyPost32App::OnUpdateRecordHistory)
    ON_COMMAND_RANGE(ID_FILE_MRU_FILE1, ID_FILE_MRU_FILE16, &CEasyPost32App::OnOpenRecentCollection)
    ON_UPDATE_COMMAND_UI(ID_FILE_MRU_FILE1, &CEasyPost32App::OnUpdateRecentCollections)
END_MESSAGE_MAP()

CEasyPost32App theApp;

void CEasyPost32App::OnOptions() { COptionsDialog dialog; dialog.DoModal(); }
void CEasyPost32App::ApplyOptions(const easypost::AppOptions& options)
{
    easypost::SaveOptions(m_optionsFile, options);
    m_options = options;
}

void CEasyPost32App::SetSessionInternetExplorerIcon(bool enabled)
{
    if (!m_pMainWnd || !m_pMainWnd->GetSafeHwnd()) return;
    const auto dpi = GetDpiForWindow(m_pMainWnd->GetSafeHwnd());
    const auto resource = MAKEINTRESOURCE(enabled ? IDI_INTERNET_EXPLORER : IDR_MAINFRAME);
    // LR_SHARED icons belong to the resource module and are reused across toggles.
    const auto largeIcon = static_cast<HICON>(LoadImage(AfxGetResourceHandle(), resource, IMAGE_ICON,
        GetSystemMetricsForDpi(SM_CXICON, dpi), GetSystemMetricsForDpi(SM_CYICON, dpi), LR_SHARED));
    const auto smallIcon = static_cast<HICON>(LoadImage(AfxGetResourceHandle(), resource, IMAGE_ICON,
        GetSystemMetricsForDpi(SM_CXSMICON, dpi), GetSystemMetricsForDpi(SM_CYSMICON, dpi), LR_SHARED));
    if (!largeIcon || !smallIcon) return;
    m_pMainWnd->SetIcon(largeIcon, TRUE);
    m_pMainWnd->SetIcon(smallIcon, FALSE);
    m_ieIcon = enabled;
}

void CEasyPost32App::AddToRecentFileList(LPCTSTR path)
{
    if (m_pRecentFileList) m_pRecentFileList->Add(path);
}
void CEasyPost32App::OnUpdateRecentCollections(CCmdUI* command)
{
    // The File menu updates the popup header; rebuild entries only inside Recent.
    if (command->m_pSubMenu) command->Enable(TRUE);
    else if (m_pRecentFileList) m_pRecentFileList->UpdateMenu(command);
    else command->Enable(FALSE);
}
void CEasyPost32App::OnOpenRecentCollection(UINT command)
{
    const int index = static_cast<int>(command - ID_FILE_MRU_FILE1);
    if (!m_pRecentFileList || index >= m_pRecentFileList->GetSize()) return;
    const CString path = (*m_pRecentFileList)[index];
    if (!path.IsEmpty() && !OpenDocumentFile(path)) m_pRecentFileList->Remove(index);
}

void CEasyPost32App::OnRecordHistory() { SetHistoryRecording(!m_historyRecording); }
void CEasyPost32App::OnUpdateRecordHistory(CCmdUI* command)
{
    command->Enable(TRUE);
    command->SetCheck(m_historyRecording);
}
void CEasyPost32App::SetHistoryRecording(bool enabled)
{
    if (m_historyRecording == enabled) return;
    m_historyRecording = enabled;
    auto templates = GetFirstDocTemplatePosition();
    while (templates)
    {
        auto* docTemplate = GetNextDocTemplate(templates);
        auto documents = docTemplate->GetFirstDocPosition();
        while (documents)
            static_cast<CCollectionDoc*>(docTemplate->GetNextDoc(documents))->HistoryRecordingChanged();
    }
}

int CEasyPost32App::ExitInstance()
{
    httpJobs.Shutdown();
    return CWinApp::ExitInstance();
}

namespace
{
// Keep MFC's native numbered menu, with UTF-8 local storage and no shell history.
class CLocalRecentFiles : public CRecentFileList
{
public:
    CLocalRecentFiles() : CRecentFileList(0, L"", L"", static_cast<int>(easypost::RecentFileLimit), 80)
    {
        std::vector<wchar_t> directory(32768);
        const auto length = GetEnvironmentVariable(L"LOCALAPPDATA", directory.data(), static_cast<DWORD>(directory.size()));
        if (length && length < directory.size())
            m_file = std::filesystem::path(directory.data()) / L"EasyPost32" / L"recent-files.json";
        ReadList();
    }
    void Add(LPCTSTR path) override
    {
        int index = 0;
        while (index < GetSize() - 1 && (*this)[index].CompareNoCase(path) != 0) ++index;
        for (; index > 0; --index) (*this)[index] = (*this)[index - 1];
        (*this)[0] = path;
        WriteList();
    }
    void Remove(int index) override { CRecentFileList::Remove(index); WriteList(); }
    void ReadList() override
    {
        if (m_file.empty()) return;
        try
        {
            const auto files = easypost::LoadRecentFiles(m_file);
            for (size_t index = 0; index < files.size(); ++index) (*this)[static_cast<int>(index)] = FromUtf8(files[index]);
        }
        catch (const std::exception&) { /* Optional preferences must not prevent startup. */ }
    }
    void WriteList() override
    {
        if (m_file.empty()) return;
        try
        {
            std::vector<std::string> files;
            for (int index = 0; index < GetSize() && !(*this)[index].IsEmpty(); ++index) files.push_back(ToUtf8((*this)[index]));
            easypost::SaveRecentFiles(m_file, files);
        }
        catch (const std::exception&) { /* Keep the session list if local storage is unavailable. */ }
    }
private:
    std::filesystem::path m_file;
};

class CCollectionDocManager : public CDocManager
{
    CDocument* OpenDocumentFile(LPCTSTR path) override { return OpenDocumentFile(path, TRUE); }
    CDocument* OpenDocumentFile(LPCTSTR path, BOOL addToRecent) override
    {
        auto* document = CDocManager::OpenDocumentFile(path, FALSE);
        if (document && addToRecent && !document->GetPathName().IsEmpty())
            AfxGetApp()->AddToRecentFileList(document->GetPathName());
        return document;
    }
    BOOL DoPromptFileName(CString& fileName, UINT title, DWORD flags, BOOL open, CDocTemplate*) override;
};
BOOL CCollectionDocManager::DoPromptFileName(CString& fileName, UINT title, DWORD flags, BOOL open, CDocTemplate*)
{
    // Use the classic native Explorer file chooser, consistent with the MDI UI.
    CFileDialog dialog(open, L"dp32.json", fileName, flags | OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_DONTADDTORECENT,
        L"EasyPost32 collections (*.dp32.json)|*.dp32.json|All files (*.*)|*.*||", AfxGetMainWnd(), 0, FALSE);
    CString caption;
    caption.LoadString(title);
    if (!caption.IsEmpty()) dialog.m_ofn.lpstrTitle = caption.GetString();
    if (dialog.DoModal() != IDOK) return FALSE;
    fileName = dialog.GetPathName();
    return TRUE;
}
}

BOOL CEasyPost32App::InitInstance()
{
    INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_WIN95_CLASSES | ICC_LINK_CLASS };
    if (!InitCommonControlsEx(&controls) || !CWinApp::InitInstance())
        return FALSE;

    if (!CBodyEditor::LoadLibraries())
    {
        AfxMessageBox(L"The body editor could not be loaded. Keep Scintilla.dll and Lexilla.dll beside EasyPost32.exe.");
        return FALSE;
    }

    m_pRecentFileList = new CLocalRecentFiles;
    bool optionsFailed = false;
    std::vector<wchar_t> directory(32768);
    const auto length = GetEnvironmentVariable(L"LOCALAPPDATA", directory.data(), static_cast<DWORD>(directory.size()));
    if (length && length < directory.size())
    {
        m_optionsFile = std::filesystem::path(directory.data()) / L"EasyPost32" / L"options.json";
        try { m_options = easypost::LoadOptions(m_optionsFile); }
        catch (const std::exception&) { optionsFailed = true; }
    }
    // No shell registration, online setup or startup requests.
    m_pDocManager = new CCollectionDocManager;
    auto* collectionTemplate = new CMultiDocTemplate(
        IDR_COLLECTION, RUNTIME_CLASS(CCollectionDoc),
        RUNTIME_CLASS(CCollectionFrame), RUNTIME_CLASS(CCollectionView));
    AddDocTemplate(collectionTemplate);

    auto* frame = new CMainFrame;
    m_pMainWnd = frame;
    if (!frame->LoadFrame(IDR_MAINFRAME))
    {
        m_pMainWnd = nullptr;
        return FALSE;
    }

    SetSessionInternetExplorerIcon(false); // A saved IE user agent never changes startup appearance.
    frame->ShowWindow(m_nCmdShow);
    frame->UpdateWindow();
    OnFileNew();
    if (optionsFailed)
        static_cast<CCollectionDoc*>(frame->MDIGetActive()->GetActiveDocument())->SetStatusNotice(
            "Options could not be loaded; using defaults. Open Tools > Options to save new settings.");
    return TRUE;
}

void CEasyPost32App::OnAppAbout()
{
    CAboutDialog about;
    about.DoModal();
}

void CEasyPost32App::OnImport(UINT command)
{
    CFileDialog file(TRUE, L"json", nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT,
        L"JSON files (*.json)|*.json|All files (*.*)|*.*||", m_pMainWnd, 0, FALSE);
    file.m_ofn.lpstrTitle = command == ID_IMPORT_POSTMAN ? L"Import Postman v2.1 JSON" : L"Import OpenAPI 3.0/3.1 JSON";
    if (file.DoModal() != IDOK) return;
    try
    {
        const auto source = easypost::ReadTextFile(file.GetPathName().GetString());
        auto candidate = command == ID_IMPORT_POSTMAN ? easypost::ImportPostman(source) : easypost::ImportOpenApi(source);
        CCompatibilityDialog report(L"Import compatibility report", candidate.compatibilityNotes);
        if (report.DoModal() != IDOK) return;
        auto position = GetFirstDocTemplatePosition();
        auto* docTemplate = GetNextDocTemplate(position);
        auto* document = static_cast<CCollectionDoc*>(docTemplate->OpenDocumentFile(nullptr));
        if (document) document->AdoptImport(std::move(candidate));
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); }
}
void CEasyPost32App::OnUpdateExport(CCmdUI* command)
{
    auto* frame = static_cast<CMDIFrameWnd*>(m_pMainWnd);
    command->Enable(frame && frame->MDIGetActive() != nullptr);
}
void CEasyPost32App::OnExportPostman()
{
    auto* child = static_cast<CMDIFrameWnd*>(m_pMainWnd)->MDIGetActive();
    if (!child) return;
    auto* document = static_cast<CCollectionDoc*>(child->GetActiveDocument());
    if (!document) return;
    try
    {
        const auto output = easypost::ExportPostman(document->Collection());
        // Review all inherited/source loss notes BEFORE choosing or writing a destination.
        CCompatibilityDialog report(L"Export compatibility report", output.notes);
        if (report.DoModal() != IDOK) return;
        CFileDialog file(FALSE, L"json", L"collection.postman_collection.json",
            OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT,
            L"Postman v2.1 JSON (*.json)|*.json||", m_pMainWnd, 0, FALSE);
        file.m_ofn.lpstrTitle = L"Export Postman v2.1 JSON";
        if (file.DoModal() == IDOK) easypost::WriteTextAtomic(file.GetPathName().GetString(), output.text);
    }
    catch (const std::exception& error) { AfxMessageBox(FromUtf8(error.what())); }
}
