#pragma once

// Native Windows file picker (Win32 dialog), header-only.
// Link with: -lcomdlg32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

class ObjFilePicker {
public:
    // Opens a dialog to pick a single .obj file.
    // owner: HWND of the parent window (nullptr if none).
    // Returns std::nullopt if the user cancels.
    static std::optional<std::filesystem::path> openObj(HWND owner = nullptr) {
        return open(L"Wavefront OBJ (*.obj)", L"*.obj", owner);
    }

    // Same thing, but lets the user pick several .obj files.
    static std::vector<std::filesystem::path> openObjs(HWND owner = nullptr) {
        return openMultiple(L"Wavefront OBJ (*.obj)", L"*.obj", owner);
    }

    // Generic version: description = L"Wavefront OBJ (*.obj)", pattern = L"*.obj"
    // (several patterns allowed: L"*.obj;*.fbx")
    static std::optional<std::filesystem::path> open(const std::wstring& description,
                                                     const std::wstring& pattern,
                                                     HWND owner = nullptr) {
        std::wstring filter = buildFilter(description, pattern);
        std::vector<wchar_t> buffer(32768, L'\0');

        if (!showDialog(filter, buffer, owner, false))
            return std::nullopt;  // cancelled or error

        return std::filesystem::path(buffer.data());
    }

    static std::vector<std::filesystem::path> openMultiple(const std::wstring& description,
                                                           const std::wstring& pattern,
                                                           HWND owner = nullptr) {
        std::wstring filter = buildFilter(description, pattern);
        std::vector<wchar_t> buffer(65536, L'\0');
        std::vector<std::filesystem::path> result;

        if (!showDialog(filter, buffer, owner, true))
            return result;

        // Multiple selection: "folder\0file1\0file2\0\0"
        // Single selection:   "C:\full\path\file.obj\0\0"
        const wchar_t* p = buffer.data();
        std::wstring first = p;
        p += first.size() + 1;

        if (*p == L'\0') {
            result.emplace_back(first);  // only one file
        } else {
            std::filesystem::path folder(first);
            while (*p != L'\0') {
                std::wstring name = p;
                result.push_back(folder / name);
                p += name.size() + 1;
            }
        }
        return result;
    }

private:
    // Win32 filter format: "Description\0Pattern\0Description\0Pattern\0\0"
    static std::wstring buildFilter(const std::wstring& description, const std::wstring& pattern) {
        std::wstring filter;
        filter += description;        filter += L'\0';
        filter += pattern;            filter += L'\0';
        filter += L"All files (*.*)"; filter += L'\0';
        filter += L"*.*";             filter += L'\0';
        return filter;  // the final '\0' comes from c_str()
    }

    static bool showDialog(const std::wstring& filter, std::vector<wchar_t>& buffer,
                           HWND owner, bool multiple) {
        OPENFILENAMEW ofn{};
        ofn.lStructSize  = sizeof(ofn);
        ofn.hwndOwner    = owner;
        ofn.lpstrFilter  = filter.c_str();
        ofn.nFilterIndex = 1;
        ofn.lpstrFile    = buffer.data();
        ofn.nMaxFile     = static_cast<DWORD>(buffer.size());
        ofn.lpstrDefExt  = L"obj";
        ofn.Flags        = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (multiple)
            ofn.Flags |= OFN_ALLOWMULTISELECT | OFN_EXPLORER;

        return GetOpenFileNameW(&ofn) != 0;
    }
};
