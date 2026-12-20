#include "mgfx_dialogs.h"
#include "mgfx_utf8_win.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wininet.h>
#include <ole2.h>
#include <oleidl.h>
#include <objidl.h>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "wininet.lib")

namespace mgfx::dialogs {

//------------------------------------------------------------------------------
// Clipboard Operations
//------------------------------------------------------------------------------

std::optional<std::string> getClipboardText() {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        return std::nullopt;
    }

    if (!OpenClipboard(nullptr)) {
        return std::nullopt;
    }

    std::optional<std::string> result;

    HGLOBAL hglb = GetClipboardData(CF_UNICODETEXT);
    if (hglb) {
        const wchar_t* wstr = static_cast<const wchar_t*>(GlobalLock(hglb));
        if (wstr) {
            result = wide_to_utf8(wstr);
            GlobalUnlock(hglb);
        }
    }

    CloseClipboard();
    return result;
}

bool setClipboardText(std::string_view text) {
    if (!OpenClipboard(nullptr)) {
        return false;
    }

    EmptyClipboard();

    if (text.empty()) {
        CloseClipboard();
        return true;
    }

    std::wstring wide = utf8_to_wide(text);
    size_t bytes = (wide.size() + 1) * sizeof(wchar_t);

    HGLOBAL hglb = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hglb) {
        CloseClipboard();
        return false;
    }

    wchar_t* dest = static_cast<wchar_t*>(GlobalLock(hglb));
    if (!dest) {
        GlobalFree(hglb);
        CloseClipboard();
        return false;
    }

    memcpy(dest, wide.c_str(), bytes);
    GlobalUnlock(hglb);

    bool success = SetClipboardData(CF_UNICODETEXT, hglb) != nullptr;
    if (!success) {
        GlobalFree(hglb);
    }

    CloseClipboard();
    return success;
}

bool setClipboardFilePath(const std::filesystem::path& path) {
    // Windows clipboard file path uses CF_HDROP format
    std::wstring widePath = utf8_to_wide(path.string());

    // Calculate size needed: DROPFILES struct + path + double null terminator
    size_t pathBytes = (widePath.size() + 2) * sizeof(wchar_t);
    size_t totalSize = sizeof(DROPFILES) + pathBytes;

    HGLOBAL hglb = GlobalAlloc(GHND, totalSize);
    if (!hglb) return false;

    DROPFILES* df = static_cast<DROPFILES*>(GlobalLock(hglb));
    if (!df) {
        GlobalFree(hglb);
        return false;
    }

    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;

    wchar_t* pathDest = reinterpret_cast<wchar_t*>(
        reinterpret_cast<char*>(df) + sizeof(DROPFILES)
    );
    widePath.copy(pathDest, widePath.size());
    pathDest[widePath.size()] = pathDest[widePath.size() + 1] = L'\0';

    GlobalUnlock(hglb);

    if (!OpenClipboard(nullptr)) {
        GlobalFree(hglb);
        return false;
    }

    EmptyClipboard();
    bool success = SetClipboardData(CF_HDROP, hglb) != nullptr;
    if (!success) {
        GlobalFree(hglb);
    }

    CloseClipboard();
    return success;
}

//------------------------------------------------------------------------------
// URL Operations
//------------------------------------------------------------------------------

bool openURL(std::string_view url) {
    std::wstring wideURL = utf8_to_wide(url);

    HINSTANCE result = ShellExecuteW(
        nullptr, L"open", wideURL.c_str(),
        nullptr, nullptr, SW_SHOWNORMAL
    );

    return reinterpret_cast<INT_PTR>(result) > 32;
}

//------------------------------------------------------------------------------
// DialogContext Implementation
//------------------------------------------------------------------------------

struct DialogContext::Impl {
    HWND hwnd = nullptr;

    explicit Impl(void* w) : hwnd(static_cast<HWND>(w)) {}
};

DialogContext::DialogContext(void* nativeWindow)
    : impl_(std::make_unique<Impl>(nativeWindow)) {}

DialogContext::~DialogContext() = default;

DialogContext::DialogContext(DialogContext&&) noexcept = default;
DialogContext& DialogContext::operator=(DialogContext&&) noexcept = default;

//------------------------------------------------------------------------------
// Message Box
//------------------------------------------------------------------------------

MessageBoxResult DialogContext::showMessageBox(
    std::string_view message,
    std::string_view title,
    MessageBoxType type,
    MessageBoxCallback callback)
{
    std::wstring wideMessage = utf8_to_wide(message);
    std::wstring wideTitle = utf8_to_wide(title);

    int result = MessageBoxW(
        impl_->hwnd,
        wideMessage.c_str(),
        wideTitle.c_str(),
        static_cast<UINT>(type)
    );

    auto mbResult = static_cast<MessageBoxResult>(result);

    if (callback) {
        callback(mbResult);
    }

    return mbResult;
}

//------------------------------------------------------------------------------
// File Dialog Helper
//------------------------------------------------------------------------------

static std::wstring buildFilterString(std::string_view extensions) {
    if (extensions.empty()) {
        return L"All Files\0*.*\0\0";
    }

    // Convert "wav;aif;mp3" to "Supported Files\0*.wav;*.aif;*.mp3\0\0"
    std::wstring filter = L"Supported Files\0";
    std::wstring extPart;

    std::string ext(extensions);
    size_t start = 0;
    size_t pos;

    while ((pos = ext.find(';', start)) != std::string::npos) {
        if (start != 0) extPart += L";";
        extPart += L"*.";
        extPart += utf8_to_wide(ext.substr(start, pos - start));
        start = pos + 1;
    }

    if (start < ext.size()) {
        if (!extPart.empty()) extPart += L";";
        extPart += L"*.";
        extPart += utf8_to_wide(ext.substr(start));
    }

    filter += extPart;
    filter += L'\0';
    filter += L"All Files\0*.*\0\0";

    return filter;
}

//------------------------------------------------------------------------------
// Single File Dialog
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForFile(
    FileDialogMode mode,
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    wchar_t fileNameBuffer[MAX_PATH] = {0};

    std::wstring defaultDir;
    std::wstring defaultFile;

    if (!defaultPath.empty()) {
        if (std::filesystem::is_directory(defaultPath)) {
            defaultDir = utf8_to_wide(defaultPath.string());
        } else {
            defaultDir = utf8_to_wide(defaultPath.parent_path().string());
            defaultFile = utf8_to_wide(defaultPath.filename().string());
            defaultFile.copy(fileNameBuffer, MAX_PATH - 1);
        }
    }

    std::wstring filter = buildFilterString(extensions);

    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = impl_->hwnd;
    ofn.lpstrFile = fileNameBuffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrInitialDir = defaultDir.empty() ? nullptr : defaultDir.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER;

    bool success = false;

    if (mode == FileDialogMode::Save) {
        ofn.Flags |= OFN_OVERWRITEPROMPT;
        success = GetSaveFileNameW(&ofn) == TRUE;
    } else {
        ofn.Flags |= OFN_FILEMUSTEXIST;
        success = GetOpenFileNameW(&ofn) == TRUE;
    }

    if (success) {
        std::filesystem::path result(wide_to_utf8(fileNameBuffer));

        if (callback) {
            callback(result);
        }

        return result;
    }

    if (callback) {
        callback({});
    }

    return std::nullopt;
}

//------------------------------------------------------------------------------
// Multiple Files Dialog
//------------------------------------------------------------------------------

std::vector<std::filesystem::path> DialogContext::promptForFiles(
    std::string_view extensions,
    const std::filesystem::path& defaultPath,
    MultiFileDialogCallback callback)
{
    // Use larger buffer for multi-select
    constexpr size_t BUFFER_SIZE = 32768;
    std::vector<wchar_t> fileNameBuffer(BUFFER_SIZE, 0);

    std::wstring defaultDir;
    if (!defaultPath.empty()) {
        defaultDir = utf8_to_wide(defaultPath.string());
    }

    std::wstring filter = buildFilterString(extensions);

    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = impl_->hwnd;
    ofn.lpstrFile = fileNameBuffer.data();
    ofn.nMaxFile = static_cast<DWORD>(BUFFER_SIZE);
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrInitialDir = defaultDir.empty() ? nullptr : defaultDir.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;

    std::vector<std::filesystem::path> results;

    if (GetOpenFileNameW(&ofn)) {
        // Parse multi-select result
        // Format: directory\0file1\0file2\0...\0\0
        // Or if single file: fullpath\0\0

        const wchar_t* ptr = fileNameBuffer.data();
        std::wstring dir = ptr;
        ptr += dir.size() + 1;

        if (*ptr == L'\0') {
            // Single file selected
            results.emplace_back(wide_to_utf8(dir));
        } else {
            // Multiple files selected
            while (*ptr != L'\0') {
                std::wstring fileName = ptr;
                std::wstring fullPath = dir + L"\\" + fileName;
                results.emplace_back(wide_to_utf8(fullPath));
                ptr += fileName.size() + 1;
            }
        }
    }

    if (callback) {
        callback(results);
    }

    return results;
}

//------------------------------------------------------------------------------
// Directory Dialog
//------------------------------------------------------------------------------

std::optional<std::filesystem::path> DialogContext::promptForDirectory(
    const std::filesystem::path& defaultPath,
    FileDialogCallback callback)
{
    ::OleInitialize(nullptr);

    BROWSEINFOW bi = {0};
    bi.hwndOwner = impl_->hwnd;
    bi.lpszTitle = L"Choose a Directory";
    bi.ulFlags = BIF_USENEWUI | BIF_RETURNONLYFSDIRS;

    LPITEMIDLIST pidl = ::SHBrowseForFolderW(&bi);
    std::optional<std::filesystem::path> result;

    if (pidl) {
        wchar_t buffer[MAX_PATH] = {0};
        if (::SHGetPathFromIDListW(pidl, buffer)) {
            result = std::filesystem::path(wide_to_utf8(buffer));
        }
        CoTaskMemFree(pidl);
    }

    ::OleUninitialize();

    if (callback) {
        callback(result.value_or(std::filesystem::path{}));
    }

    return result;
}

//------------------------------------------------------------------------------
// Color Picker
//------------------------------------------------------------------------------

static UINT_PTR CALLBACK ColorPickerHookProc(HWND hdlg, UINT uiMsg, WPARAM wParam, LPARAM lParam) {
    if (uiMsg == WM_INITDIALOG && lParam) {
        CHOOSECOLORW* cc = reinterpret_cast<CHOOSECOLORW*>(lParam);
        if (cc && cc->lCustData) {
            const wchar_t* title = reinterpret_cast<const wchar_t*>(cc->lCustData);
            SetWindowTextW(hdlg, title);
        }
    }
    return 0;
}

bool DialogContext::showColorPicker(
    Color& color,
    std::string_view title,
    ColorPickerCallback callback)
{
    static COLORREF customColors[16] = {
        RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255),
        RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255),
        RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255),
        RGB(255,255,255), RGB(255,255,255), RGB(255,255,255), RGB(255,255,255)
    };

    std::wstring wideTitle = utf8_to_wide(title);

    CHOOSECOLORW cc = {0};
    cc.lStructSize = sizeof(CHOOSECOLORW);
    cc.hwndOwner = impl_->hwnd;
    cc.rgbResult = RGB(color.r, color.g, color.b);
    cc.lpCustColors = customColors;
    cc.Flags = CC_RGBINIT | CC_ANYCOLOR | CC_FULLOPEN | CC_SOLIDCOLOR;

    if (!title.empty()) {
        cc.lCustData = reinterpret_cast<LPARAM>(wideTitle.c_str());
        cc.lpfnHook = ColorPickerHookProc;
        cc.Flags |= CC_ENABLEHOOK;
    }

    if (ChooseColorW(&cc)) {
        color.r = GetRValue(cc.rgbResult);
        color.g = GetGValue(cc.rgbResult);
        color.b = GetBValue(cc.rgbResult);

        if (callback) {
            callback(color);
        }

        return true;
    }

    return false;
}

void DialogContext::closeColorPicker() {
    // Windows color picker is modal, nothing to close
}

//------------------------------------------------------------------------------
// Drag & Drop - OLE Implementation
//------------------------------------------------------------------------------

// IDropSource implementation for initiating drag operations
class MGFXDropSource : public IDropSource {
public:
    MGFXDropSource() : refCount_(1) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDropSource) {
            *ppv = static_cast<IDropSource*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return InterlockedIncrement(&refCount_);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = InterlockedDecrement(&refCount_);
        if (count == 0) {
            delete this;
        }
        return count;
    }

    // IDropSource
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escapePressed, DWORD keyState) override {
        if (escapePressed) {
            return DRAGDROP_S_CANCEL;
        }
        if (!(keyState & MK_LBUTTON)) {
            return DRAGDROP_S_DROP;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD dwEffect) override {
        (void)dwEffect;
        return DRAGDROP_S_USEDEFAULTCURSORS;
    }

private:
    LONG refCount_;
};

// IDataObject implementation for file drag data
class MGFXDataObject : public IDataObject {
public:
    MGFXDataObject(const std::wstring& filePath) : refCount_(1), filePath_(filePath) {
        // Build DROPFILES structure
        size_t pathBytes = (filePath_.size() + 2) * sizeof(wchar_t);
        dataSize_ = sizeof(DROPFILES) + pathBytes;
        data_ = static_cast<BYTE*>(GlobalAlloc(GPTR, dataSize_));

        if (data_) {
            DROPFILES* df = reinterpret_cast<DROPFILES*>(data_);
            df->pFiles = sizeof(DROPFILES);
            df->fWide = TRUE;
            df->pt = {0, 0};
            df->fNC = FALSE;

            wchar_t* pathDest = reinterpret_cast<wchar_t*>(data_ + sizeof(DROPFILES));
            filePath_.copy(pathDest, filePath_.size());
            pathDest[filePath_.size()] = pathDest[filePath_.size() + 1] = L'\0';
        }
    }

    ~MGFXDataObject() {
        if (data_) {
            GlobalFree(data_);
        }
    }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDataObject) {
            *ppv = static_cast<IDataObject*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return InterlockedIncrement(&refCount_);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = InterlockedDecrement(&refCount_);
        if (count == 0) {
            delete this;
        }
        return count;
    }

    // IDataObject
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* pformatetc, STGMEDIUM* pmedium) override {
        if (!pformatetc || !pmedium || !data_) {
            return E_INVALIDARG;
        }

        if (pformatetc->cfFormat == CF_HDROP &&
            (pformatetc->tymed & TYMED_HGLOBAL)) {

            HGLOBAL hGlobal = GlobalAlloc(GMEM_MOVEABLE, dataSize_);
            if (!hGlobal) {
                return E_OUTOFMEMORY;
            }

            void* dest = GlobalLock(hGlobal);
            if (!dest) {
                GlobalFree(hGlobal);
                return E_OUTOFMEMORY;
            }

            memcpy(dest, data_, dataSize_);
            GlobalUnlock(hGlobal);

            pmedium->tymed = TYMED_HGLOBAL;
            pmedium->hGlobal = hGlobal;
            pmedium->pUnkForRelease = nullptr;

            return S_OK;
        }

        return DV_E_FORMATETC;
    }

    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC* pformatetc, STGMEDIUM* pmedium) override {
        (void)pformatetc;
        (void)pmedium;
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* pformatetc) override {
        if (!pformatetc) {
            return E_INVALIDARG;
        }

        if (pformatetc->cfFormat == CF_HDROP &&
            (pformatetc->tymed & TYMED_HGLOBAL)) {
            return S_OK;
        }

        return DV_E_FORMATETC;
    }

    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC* pformatectIn, FORMATETC* pformatetcOut) override {
        (void)pformatectIn;
        if (pformatetcOut) {
            pformatetcOut->ptd = nullptr;
        }
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE SetData(FORMATETC* pformatetc, STGMEDIUM* pmedium, BOOL fRelease) override {
        (void)pformatetc;
        (void)pmedium;
        (void)fRelease;
        return E_NOTIMPL;
    }

    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD dwDirection, IEnumFORMATETC** ppenumFormatEtc) override {
        if (dwDirection != DATADIR_GET) {
            return E_NOTIMPL;
        }

        // Create a simple format enumerator for CF_HDROP
        FORMATETC fmt = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        return SHCreateStdEnumFmtEtc(1, &fmt, ppenumFormatEtc);
    }

    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC* pformatetc, DWORD advf, IAdviseSink* pAdvSink, DWORD* pdwConnection) override {
        (void)pformatetc;
        (void)advf;
        (void)pAdvSink;
        (void)pdwConnection;
        return OLE_E_ADVISENOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD dwConnection) override {
        (void)dwConnection;
        return OLE_E_ADVISENOTSUPPORTED;
    }

    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA** ppenumAdvise) override {
        (void)ppenumAdvise;
        return OLE_E_ADVISENOTSUPPORTED;
    }

private:
    LONG refCount_;
    std::wstring filePath_;
    BYTE* data_ = nullptr;
    size_t dataSize_ = 0;
};

bool DialogContext::beginFileDrag(
    const std::filesystem::path& path,
    const Rect& iconBounds)
{
    (void)iconBounds;  // Windows OLE drag uses system cursors

    // Initialize OLE if not already done
    HRESULT hr = OleInitialize(nullptr);
    if (FAILED(hr) && hr != S_FALSE) {
        return false;
    }

    // Convert path to wide string
    std::wstring widePath = utf8_to_wide(path.string());

    // Create data object and drop source
    MGFXDataObject* dataObject = new MGFXDataObject(widePath);
    MGFXDropSource* dropSource = new MGFXDropSource();

    // Perform the drag operation
    DWORD dwEffect = 0;
    hr = DoDragDrop(dataObject, dropSource, DROPEFFECT_COPY | DROPEFFECT_MOVE, &dwEffect);

    // Release COM objects
    dataObject->Release();
    dropSource->Release();

    // Don't uninitialize OLE here - it may be used by other parts of the app

    return SUCCEEDED(hr);
}

//------------------------------------------------------------------------------
// Popup Menu Helper - Build HMENU from PopupMenu with flattened ID space
//------------------------------------------------------------------------------

struct MenuIdMapper {
    struct Entry {
        PopupMenu* menu;
        int index;
        int tag;
    };
    std::vector<Entry> entries;

    UINT addItem(PopupMenu* menu, int index, int tag) {
        UINT id = static_cast<UINT>(entries.size()) + 1;  // IDs start at 1
        entries.push_back({menu, index, tag});
        return id;
    }

    Entry* getEntry(UINT id) {
        if (id >= 1 && id <= entries.size()) {
            return &entries[id - 1];
        }
        return nullptr;
    }
};

static std::wstring formatItemText(const MenuItem& item, int index, MenuPrefix prefix) {
    std::wstring text = utf8_to_wide(item.text);

    if (prefix == MenuPrefix::None || item.isSeparator() || item.isTitle()) {
        return text;
    }

    int num = index + 1;
    wchar_t prefixBuf[16];

    switch (prefix) {
        case MenuPrefix::Numbers:
            swprintf(prefixBuf, 16, L"%d ", num);
            break;
        case MenuPrefix::ZeroPad1:
            swprintf(prefixBuf, 16, L"%02d ", num);
            break;
        case MenuPrefix::ZeroPad2:
            swprintf(prefixBuf, 16, L"%03d ", num);
            break;
        default:
            return text;
    }

    return std::wstring(prefixBuf) + text;
}

static HMENU buildHMenu(PopupMenu& menu, MenuIdMapper& mapper) {
    HMENU hMenu = CreatePopupMenu();

    int index = 0;
    for (auto& item : menu.items()) {
        if (item.isSeparator()) {
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
        } else if (item.hasSubmenu()) {
            // Recursive submenu
            HMENU hSubMenu = buildHMenu(*item.submenu, mapper);
            std::wstring text = formatItemText(item, index, menu.prefix());
            UINT flags = MF_POPUP | MF_STRING;
            if (item.isDisabled()) flags |= MF_GRAYED;
            AppendMenuW(hMenu, flags, reinterpret_cast<UINT_PTR>(hSubMenu), text.c_str());
        } else {
            std::wstring text = formatItemText(item, index, menu.prefix());
            UINT flags = MF_STRING;

            if (item.isDisabled() || item.isTitle()) {
                flags |= MF_GRAYED;
            }
            if (item.isChecked()) {
                flags |= MF_CHECKED;
            }

            UINT id = mapper.addItem(&menu, index, item.tag);
            AppendMenuW(hMenu, flags, id, text.c_str());
        }
        ++index;
    }

    return hMenu;
}

//------------------------------------------------------------------------------
// Text Input
//------------------------------------------------------------------------------

std::optional<std::string> DialogContext::promptForText(
    std::string_view title,
    std::string_view message,
    std::string_view defaultValue)
{
    (void)title;
    (void)message;
    (void)defaultValue;
    // TODO: Win32 has no stock text-input dialog; needs a small custom dialog
    // template. Until then behave as if the user cancelled.
    return std::nullopt;
}

//------------------------------------------------------------------------------
// Popup Menu Implementation
//------------------------------------------------------------------------------

MenuSelection DialogContext::showPopupMenu(
    PopupMenu& menu,
    float x,
    float y,
    PopupMenuCallback callback)
{
    MenuIdMapper mapper;
    HMENU hMenu = buildHMenu(menu, mapper);

    // x,y are view-relative LOGICAL coordinates, top-left origin (the mac
    // impl's convention). The HWND's client area is physical pixels and
    // TrackPopupMenu wants screen coordinates: scale by the window's DPI,
    // then convert client -> screen. Without a window, treat as screen coords.
    int screenX = static_cast<int>(x);
    int screenY = static_cast<int>(y);
    if (impl_->hwnd) {
        UINT dpi = GetDpiForWindow(impl_->hwnd);
        float s = dpi > 0 ? static_cast<float>(dpi) / 96.0f : 1.0f;
        POINT pt = { static_cast<LONG>(x * s + 0.5f), static_cast<LONG>(y * s + 0.5f) };
        ClientToScreen(impl_->hwnd, &pt);
        screenX = pt.x;
        screenY = pt.y;
    }

    // TrackPopupMenu returns the command ID
    UINT flags = TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY;

    BOOL selected = TrackPopupMenu(
        hMenu,
        flags,
        screenX, screenY,
        0,
        impl_->hwnd,
        nullptr
    );

    MenuSelection result;

    if (selected > 0) {
        if (auto* entry = mapper.getEntry(selected)) {
            result.menu = entry->menu;
            result.index = entry->index;
            result.tag = entry->tag;

            if (result.menu) {
                result.menu->setChosenItemIdx(result.index);
            }
        }
    }

    DestroyMenu(hMenu);

    if (callback) {
        callback(result);
    }

    return result;
}

MenuSelection DialogContext::showPopupMenuAnchored(
    PopupMenu& menu,
    const Rect& anchor,
    bool preferBelow,
    PopupMenuCallback callback)
{
    // Position at bottom-left or top-left of anchor based on preference
    float x = anchor.x;
    float y = preferBelow ? (anchor.y + anchor.height) : anchor.y;

    return showPopupMenu(menu, x, y, callback);
}

} // namespace mgfx::dialogs
