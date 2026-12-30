#ifdef _WIN32

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#elif _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#define COBJMACROS
#include <windows.h>
#include <shobjidl.h>

#include "folder_dialog_windows.h"

#include <stdlib.h>

#define RESULT_MAX 1024

// defined here, so no extra library is needed for them
static const CLSID CLSID_FILE_OPEN_DIALOG =
    { 0xdc1c5a9c, 0xe88a, 0x4dde, { 0xa5, 0xa1, 0x60, 0xf8, 0x2a, 0x20, 0xae, 0xf7 } };
static const IID IID_FILE_OPEN_DIALOG =
    { 0xd57c7288, 0xd4ad, 0x4768, { 0xbe, 0x02, 0x9d, 0x96, 0x95, 0x32, 0xd9, 0x60 } };
static const IID IID_SHELL_ITEM =
    { 0x43826d1e, 0xe718, 0x42ee, { 0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe } };

static wchar_t *to_wide(const char *utf8)
{
    if (!utf8 || !*utf8) {
        return 0;
    }
    int length = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, 0, 0);
    if (length <= 0) {
        return 0;
    }
    wchar_t *wide = malloc(length * sizeof(wchar_t));
    if (wide) {
        MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, length);
    }
    return wide;
}

static void start_in(IFileOpenDialog *dialog, const char *default_path)
{
    wchar_t *path = to_wide(default_path);
    if (!path) {
        return;
    }
    IShellItem *folder = 0;
    if (SUCCEEDED(SHCreateItemFromParsingName(path, 0, &IID_SHELL_ITEM, (void **) &folder)) && folder) {
        IFileOpenDialog_SetFolder(dialog, folder);
        IShellItem_Release(folder);
    }
    free(path);
}

static const char *chosen_folder(IFileOpenDialog *dialog)
{
    static char result[RESULT_MAX];
    IShellItem *item = 0;
    if (FAILED(IFileOpenDialog_GetResult(dialog, &item)) || !item) {
        return 0;
    }
    const char *folder = 0;
    wchar_t *path = 0;
    if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) && path) {
        if (WideCharToMultiByte(CP_UTF8, 0, path, -1, result, RESULT_MAX, 0, 0) > 0) {
            folder = result;
        }
        CoTaskMemFree(path);
    }
    IShellItem_Release(item);
    return folder;
}

const char *platform_folder_dialog_windows(const char *title, const char *default_path, int *shown)
{
    *shown = 0;
    HRESULT init = CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog *dialog = 0;
    if (FAILED(CoCreateInstance(&CLSID_FILE_OPEN_DIALOG, 0, CLSCTX_INPROC_SERVER, &IID_FILE_OPEN_DIALOG,
        (void **) &dialog)) || !dialog) {
        if (SUCCEEDED(init)) {
            CoUninitialize();
        }
        return 0;
    }
    *shown = 1;
    DWORD options = 0;
    IFileOpenDialog_GetOptions(dialog, &options);
    // folders only, and only those with a path on disk: the game reads them with ordinary file functions
    IFileOpenDialog_SetOptions(dialog, options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    wchar_t *wide_title = to_wide(title);
    if (wide_title) {
        IFileOpenDialog_SetTitle(dialog, wide_title);
        free(wide_title);
    }
    start_in(dialog, default_path);

    const char *folder = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(dialog, GetForegroundWindow()))) {
        folder = chosen_folder(dialog);
    }
    IFileOpenDialog_Release(dialog);
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
    return folder;
}

#else

// ISO C does not allow an empty file
typedef int platform_folder_dialog_windows_unused;

#endif // _WIN32
