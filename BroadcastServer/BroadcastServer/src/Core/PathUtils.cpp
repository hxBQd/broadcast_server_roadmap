#include "Core/PathUtils.hpp"
#include <windows.h>
#include <vector>

namespace paths {

    // получаем путь до exe файла (возня с русскими папками, 
    // правильный перевод из wstring в string и т. д. 
    // возвращает '.' в случае ошибки - и это fallback на CWD
    std::string getExecutableDir() {
        std::vector<wchar_t> buffer(MAX_PATH);
        DWORD len = 0;

        // GetModuleFileNameW может не поместиться в буфер (очень длинный путь) —
        // в этом случае она возвращает len == buffer.size() и не гарантирует
        // null-terminated строку. Растим буфер, пока не получим len < size.
        while (true) {
            len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (len == 0) {
                return ".\\"; // не удалось узнать путь — fallback на CWD, как было раньше
            }
            if (len < buffer.size()) {
                break;
            }
            buffer.resize(buffer.size() * 2);
        }

        std::wstring wpath(buffer.data(), len);
        size_t slashPos = wpath.find_last_of(L"\\/");
        std::wstring wdir = (slashPos == std::wstring::npos) ? L".\\" : wpath.substr(0, slashPos + 1);

        // Простое (без учёта суррогатных пар не-BMP символов, здесь не нужны)
        // преобразование в UTF-8 для использования в std::string/std::ofstream.
        int size = WideCharToMultiByte(CP_UTF8, 0, wdir.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (size <= 0) return ".";
        std::string dir(size - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wdir.c_str(), -1, dir.data(), size, nullptr, nullptr);
        return dir;
    }

    std::string resolveNextToExecutable(const std::string& filename) {
        return getExecutableDir() + filename;
    }

} // namespace paths

