#include "file_dialog.h"
#include <algorithm>
#include <cctype>

PathKind GetPathKind(const std::string& property_name, bool is_output)
{
    std::string name = property_name;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    const auto ends_with = [&](const std::string& end) { return name.size() >= end.size() && name.compare(name.size() - end.size(), end.size(), end) == 0; };
    if (ends_with("folder") || ends_with("directory"))
        return PathKind::Folder;
    if (ends_with("file") || ends_with("filepath") || ends_with("filename") || (is_output && ends_with("path")))
        return is_output ? PathKind::SaveFile : PathKind::OpenFile;
    return PathKind::None;
}

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

bool HasPathDialog()
{
    return true;
}

static std::string ShowPathDialog(PathKind kind, const std::string& current, HWND owner)
{
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::string chosen;
    {
        ComPtr<IFileDialog> dialog;
        const bool is_save = kind == PathKind::SaveFile;
        if (SUCCEEDED(CoCreateInstance(is_save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        {
            DWORD options = 0;
            dialog->GetOptions(&options);
            dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (kind == PathKind::Folder ? FOS_PICKFOLDERS : 0));
            const COMDLG_FILTERSPEC filters[] = {{L"Sound files", L"*.wav;*.mp3;*.flac;*.m4a;*.aac;*.wma;*.mp4"}, {L"All files", L"*.*"}};
            if (kind == PathKind::OpenFile)
                dialog->SetFileTypes(2, filters);
            const COMDLG_FILTERSPEC modules[] = {{L"openDAQ modules", L"*.module.dll"}};
            if (kind == PathKind::Module)
                dialog->SetFileTypes(1, modules);

            // A new file gets the same extension as the current one, also when only its name is typed
            const auto extension = std::filesystem::u8path(current).extension().wstring();
            if (is_save && extension.size() > 1)
                dialog->SetDefaultExtension(extension.c_str() + 1);

            // Start where the current file is
            std::error_code error;
            const auto folder = std::filesystem::u8path(current).parent_path();
            ComPtr<IShellItem> start;
            if (!current.empty() && std::filesystem::is_directory(folder, error) && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&start))))
                dialog->SetFolder(start.Get());

            ComPtr<IShellItem> item;
            PWSTR path = nullptr;
            if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            {
                chosen = std::filesystem::path(path).u8string();
                CoTaskMemFree(path);
            }
        }
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return chosen;
}

struct OpenDialog
{
    std::mutex mutex;
    bool is_done = false;
    std::string path;
    std::function<void(const std::string&)> on_chosen;
};
static std::shared_ptr<OpenDialog> open_dialog;

// The window needs a thread of its own. The audio library puts the main thread in the multithreaded COM apartment,
// where Show() waits without handling window messages, and the dialog in turn waits for its owner to handle them.
void AskForPath(PathKind kind, const std::string& current, std::function<void(const std::string&)> on_chosen)
{
    if (open_dialog)
        return;
    open_dialog = std::make_shared<OpenDialog>();
    open_dialog->on_chosen = std::move(on_chosen);
    std::thread([dialog = open_dialog, kind, current, owner = GetActiveWindow()]
    {
        std::string path;
        try
        {
            path = ShowPathDialog(kind, current, owner);
        }
        catch (const std::exception&)
        {
            // Such as a path that is not valid text. Nothing is chosen then.
        }
        std::scoped_lock lock(dialog->mutex);
        dialog->path = path;
        dialog->is_done = true;
    }).detach();
}

void DeliverPath()
{
    if (!open_dialog)
        return;
    {
        std::scoped_lock lock(open_dialog->mutex);
        if (!open_dialog->is_done)
            return;
    }
    const auto dialog = std::move(open_dialog);
    open_dialog = nullptr;
    if (!dialog->path.empty())
        dialog->on_chosen(dialog->path);
}
#else
bool HasPathDialog()
{
    return false;
}

void AskForPath(PathKind, const std::string&, std::function<void(const std::string&)>)
{
}

void DeliverPath()
{
}
#endif
