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

bool HasPathDialog()
{
    return true;
}

std::string AskForPath(PathKind kind, const std::string& current)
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

            // Start where the current file is
            std::error_code error;
            const auto folder = std::filesystem::u8path(current).parent_path();
            ComPtr<IShellItem> start;
            if (!current.empty() && std::filesystem::is_directory(folder, error) && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&start))))
                dialog->SetFolder(start.Get());

            ComPtr<IShellItem> item;
            PWSTR path = nullptr;
            if (SUCCEEDED(dialog->Show(GetActiveWindow())) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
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
#else
bool HasPathDialog()
{
    return false;
}

std::string AskForPath(PathKind, const std::string&)
{
    return "";
}
#endif
