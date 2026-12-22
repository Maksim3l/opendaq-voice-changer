#include "file_dialog.h"

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>

bool HasFileDialog()
{
    return true;
}

std::string AskForSoundFile()
{
    wchar_t path[4096] = {};
    OPENFILENAMEW ask{};
    ask.lStructSize = sizeof(ask);
    ask.hwndOwner = GetActiveWindow();
    ask.lpstrFilter = L"Sound files\0*.wav;*.mp3;*.flac;*.m4a;*.aac;*.wma;*.mp4\0All files\0*.*\0";
    ask.lpstrFile = path;
    ask.nMaxFile = 4096;
    ask.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ask))
        return "";
    std::string utf8(WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8.data(), (int)utf8.size(), nullptr, nullptr);
    utf8.pop_back();
    return utf8;
}
#else
bool HasFileDialog()
{
    return false;
}

std::string AskForSoundFile()
{
    return "";
}
#endif
