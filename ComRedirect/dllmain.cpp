// ComRedirect - 32 位元 (x86) 免系統管理員權限 COM Port API 攔截與轉向 DLL
// 採用靜態連結 (/MT) 與 MinHook 攔截 kernel32.dll 之 CreateFileW / CreateFileA

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <MinHook.h>

#include <cstdio>
#include <cwctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    // 原始 Win32 CreateFile 函式指標型別（32 位元必須明確標示 WINAPI / __stdcall）
    using CreateFileW_t = HANDLE(WINAPI*)(
        LPCWSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile);

    using CreateFileA_t = HANDLE(WINAPI*)(
        LPCSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile);

    CreateFileW_t g_fpCreateFileW = nullptr;
    CreateFileA_t g_fpCreateFileA = nullptr;

    // DLL 所在目錄下的設定檔與除錯紀錄目錄絕對路徑（logs\dd.log 每月循環覆蓋）
    std::wstring g_iniPath;
    std::wstring g_logsDir;

    // 對應表（於 DLL_PROCESS_ATTACH 啟用 Hook 前一次性載入，執行期間唯讀，無競爭風險）
    // Key: 標準化大寫舊 COM 名稱（如 "COM14"）
    // Value: 標準化裝置路徑（如 "\\.\COM25"）
    std::unordered_map<std::wstring, std::wstring> g_comMapW;
    std::unordered_map<std::string, std::string> g_comMapA;

    // 多執行緒寫入 logs\dd.log 的保護鎖與當日已驗證快取（於 g_logCs 鎖內存取）
    CRITICAL_SECTION g_logCs{};
    bool g_logCsInitialized = false;
    bool g_minHookInitialized = false;
    WORD g_lastVerifiedLogYear = 0;
    WORD g_lastVerifiedLogMonth = 0;
    WORD g_lastVerifiedLogDay = 0;

    // 執行緒區域重入保護計數器：
    // 1. 防止 CreateFileA 底層轉呼叫 CreateFileW 時重複記錄 Log 或發生連鎖轉向 (如 COM14 -> COM15 -> COM16)
    // 2. 防止寫入 logs\dd.log 時觸發自身 Hook 遞迴
    thread_local int g_hookDepth = 0;

    class ScopedHookGuard
    {
    public:
        ScopedHookGuard() noexcept { ++g_hookDepth; }
        ~ScopedHookGuard() noexcept { --g_hookDepth; }
        ScopedHookGuard(const ScopedHookGuard&) = delete;
        ScopedHookGuard& operator=(const ScopedHookGuard&) = delete;
    };

    // 將寬字串轉為 UTF-8（供寫入 logs\dd.log 使用）
    std::string WideToUtf8(const std::wstring& wide)
    {
        if (wide.empty())
        {
            return std::string();
        }
        int needed = ::WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (needed <= 0)
        {
            return std::string();
        }
        std::string utf8(static_cast<size_t>(needed), '\0');
        ::WideCharToMultiByte(
            CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &utf8[0], needed, nullptr, nullptr);
        return utf8;
    }

    // 將 ANSI 字串轉為寬字串（僅用於將 CreateFileA 參數安全寫入 Log）
    std::wstring AnsiToWide(const char* ansi)
    {
        if (ansi == nullptr || ansi[0] == '\0')
        {
            return std::wstring();
        }
        int needed = ::MultiByteToWideChar(CP_ACP, 0, ansi, -1, nullptr, 0);
        if (needed <= 1)
        {
            return std::wstring();
        }
        std::wstring wide(static_cast<size_t>(needed), L'\0');
        int converted = ::MultiByteToWideChar(CP_ACP, 0, ansi, -1, &wide[0], needed);
        if (converted <= 1)
        {
            return std::wstring();
        }
        wide.resize(static_cast<size_t>(converted - 1));
        return wide;
    }

    // 執行緒安全的除錯 Log 寫入函式（儲存於 logs\dd.log，每月循環覆蓋；任何寫檔錯誤皆靜默略過，且完整保留呼叫端的 LastError）
    void WriteLog(const wchar_t* level, const std::wstring& message) noexcept
    {
        if (!g_logCsInitialized || g_logsDir.empty())
        {
            return;
        }

        const DWORD savedLastError = ::GetLastError();
        try
        {
            ScopedHookGuard guard;

            SYSTEMTIME st{};
            ::GetLocalTime(&st);

            wchar_t timePrefix[64]{};
            std::swprintf(
                timePrefix,
                sizeof(timePrefix) / sizeof(wchar_t),
                L"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%ls] ",
                st.wYear, st.wMonth, st.wDay,
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                level != nullptr ? level : L"INFO");

            std::wstring fullLine = timePrefix;
            fullLine += message;
            fullLine += L"\r\n";

            const std::string utf8Bytes = WideToUtf8(fullLine);
            if (!utf8Bytes.empty())
            {
                wchar_t dayFileName[16]{};
                std::swprintf(dayFileName, sizeof(dayFileName) / sizeof(wchar_t), L"%02u.log", st.wDay);
                const std::wstring dailyLogPath = g_logsDir + L"\\" + dayFileName;

                ::EnterCriticalSection(&g_logCs);

                // 同日附加、跨月（或跨年）既有 dd.log 自動清空覆蓋
                bool needOverwrite = false;
                if (g_lastVerifiedLogYear != st.wYear ||
                    g_lastVerifiedLogMonth != st.wMonth ||
                    g_lastVerifiedLogDay != st.wDay)
                {
                    ::CreateDirectoryW(g_logsDir.c_str(), nullptr);

                    WIN32_FILE_ATTRIBUTE_DATA fad{};
                    if (::GetFileAttributesExW(dailyLogPath.c_str(), GetFileExInfoStandard, &fad) &&
                        (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
                    {
                        FILETIME localFt{};
                        SYSTEMTIME fileSt{};
                        if (::FileTimeToLocalFileTime(&fad.ftLastWriteTime, &localFt) &&
                            ::FileTimeToSystemTime(&localFt, &fileSt))
                        {
                            if (fileSt.wYear != st.wYear ||
                                fileSt.wMonth != st.wMonth ||
                                fileSt.wDay != st.wDay)
                            {
                                needOverwrite = true;
                            }
                        }
                    }
                }

                // 優先透過未掛鉤之原始函式指標開檔
                CreateFileW_t openFn = (g_fpCreateFileW != nullptr) ? g_fpCreateFileW : &::CreateFileW;
                HANDLE hFile = openFn(
                    dailyLogPath.c_str(),
                    needOverwrite ? GENERIC_WRITE : FILE_APPEND_DATA,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr,
                    needOverwrite ? CREATE_ALWAYS : OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);

                if (hFile != INVALID_HANDLE_VALUE)
                {
                    g_lastVerifiedLogYear = st.wYear;
                    g_lastVerifiedLogMonth = st.wMonth;
                    g_lastVerifiedLogDay = st.wDay;

                    // 若為新建空白或剛清空覆蓋的檔案，寫入 UTF-8 BOM 方便記事本正確辨識中文
                    LARGE_INTEGER fileSize{};
                    if (needOverwrite || (::GetFileSizeEx(hFile, &fileSize) && fileSize.QuadPart == 0))
                    {
                        static const unsigned char kUtf8Bom[3] = { 0xEF, 0xBB, 0xBF };
                        DWORD bomWritten = 0;
                        ::WriteFile(hFile, kUtf8Bom, sizeof(kUtf8Bom), &bomWritten, nullptr);
                    }

                    DWORD bytesWritten = 0;
                    ::WriteFile(
                        hFile,
                        utf8Bytes.data(),
                        static_cast<DWORD>(utf8Bytes.size()),
                        &bytesWritten,
                        nullptr);
                    ::CloseHandle(hFile);
                }

                ::LeaveCriticalSection(&g_logCs);
            }
        }
        catch (...)
        {
            // 絕不讓 Log 例外影響目標設備程式運作
        }
        ::SetLastError(savedLastError);
    }

    // 透過 GetModuleFileNameW(hModule, ...) 取得 DLL 自身所在資料夾（結尾含 '\'）
    std::wstring GetDllDirectoryPath(HMODULE hModule)
    {
        std::wstring buffer(MAX_PATH, L'\0');
        while (true)
        {
            DWORD len = ::GetModuleFileNameW(hModule, &buffer[0], static_cast<DWORD>(buffer.size()));
            if (len == 0)
            {
                return std::wstring();
            }
            if (len < buffer.size() - 1)
            {
                buffer.resize(len);
                break;
            }
            if (buffer.size() >= 32768)
            {
                return std::wstring();
            }
            buffer.resize(buffer.size() * 2, L'\0');
        }

        const size_t pos = buffer.find_last_of(L"\\/");
        if (pos == std::wstring::npos)
        {
            return std::wstring();
        }
        return buffer.substr(0, pos + 1);
    }

    // 嚴格驗證並擷取 COM Port 標準名稱（寬字元版）
    // 僅接受 "COM<正整數>" 或 "\\.\COM<正整數>"（不分大小寫），拒絕 "COM14.txt" 或一般檔案路徑
    bool TryExtractCanonicalComW(LPCWSTR lpFileName, std::wstring& outCanonicalCom)
    {
        if (lpFileName == nullptr || lpFileName[0] == L'\0')
        {
            return false;
        }

        const wchar_t* p = lpFileName;
        if (p[0] == L'\\' && p[1] == L'\\' && p[2] == L'.' && p[3] == L'\\')
        {
            p += 4;
        }

        if ((p[0] != L'C' && p[0] != L'c') ||
            (p[1] != L'O' && p[1] != L'o') ||
            (p[2] != L'M' && p[2] != L'm'))
        {
            return false;
        }
        p += 3;

        // 必須緊接至少 1 位數字（不可為前導 0、不可含副檔名或其他字元）
        if (*p < L'1' || *p > L'9')
        {
            return false;
        }

        const wchar_t* digitsStart = p;
        size_t digitCount = 0;
        while (*p >= L'0' && *p <= L'9')
        {
            ++p;
            ++digitCount;
            if (digitCount > 5)
            {
                return false;
            }
        }

        if (*p != L'\0')
        {
            return false;
        }

        outCanonicalCom.assign(L"COM");
        outCanonicalCom.append(digitsStart, digitCount);
        return true;
    }

    // 嚴格驗證並擷取 COM Port 標準名稱（窄字元版）
    bool TryExtractCanonicalComA(LPCSTR lpFileName, std::string& outCanonicalCom)
    {
        if (lpFileName == nullptr || lpFileName[0] == '\0')
        {
            return false;
        }

        const char* p = lpFileName;
        if (p[0] == '\\' && p[1] == '\\' && p[2] == '.' && p[3] == '\\')
        {
            p += 4;
        }

        if ((p[0] != 'C' && p[0] != 'c') ||
            (p[1] != 'O' && p[1] != 'o') ||
            (p[2] != 'M' && p[2] != 'm'))
        {
            return false;
        }
        p += 3;

        if (*p < '1' || *p > '9')
        {
            return false;
        }

        const char* digitsStart = p;
        size_t digitCount = 0;
        while (*p >= '0' && *p <= '9')
        {
            ++p;
            ++digitCount;
            if (digitCount > 5)
            {
                return false;
            }
        }

        if (*p != '\0')
        {
            return false;
        }

        outCanonicalCom.assign("COM");
        outCanonicalCom.append(digitsStart, digitCount);
        return true;
    }

    // 去除字串前後空白與引號
    std::wstring TrimWide(const std::wstring& str)
    {
        size_t first = 0;
        while (first < str.size() && (str[first] == L' ' || str[first] == L'\t' || str[first] == L'\r' || str[first] == L'\n'))
        {
            ++first;
        }
        size_t last = str.size();
        while (last > first && (str[last - 1] == L' ' || str[last - 1] == L'\t' || str[last - 1] == L'\r' || str[last - 1] == L'\n'))
        {
            --last;
        }
        std::wstring trimmed = str.substr(first, last - first);
        if (trimmed.size() >= 2 && trimmed.front() == L'"' && trimmed.back() == L'"')
        {
            trimmed = trimmed.substr(1, trimmed.size() - 2);
        }
        return trimmed;
    }

    bool EqualsIgnoreCaseW(const std::wstring& a, const wchar_t* b)
    {
        return ::_wcsicmp(a.c_str(), b) == 0;
    }

    // 直接使用純 kernel32 檔案 API 讀取並解析 com_map.ini 的 [Mapping] 區段
    // 優點：同時相容 UTF-16 LE (WritePrivateProfileStringW 寫入格式) 與 UTF-8 / ANSI，
    // 且完全不觸碰登錄檔 IniFileMapping 或外部 DLL，徹底避免 DllMain Loader Lock 死結風險
    void LoadComMappingsFromIni()
    {
        g_comMapW.clear();
        g_comMapA.clear();

        HANDLE hFile = ::CreateFileW(
            g_iniPath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);

        if (hFile == INVALID_HANDLE_VALUE)
        {
            DWORD err = ::GetLastError();
            WriteLog(L"WARN", L"無法開啟設定檔: " + g_iniPath + L" (GetLastError=" + std::to_wstring(err) + L")");
            return;
        }

        LARGE_INTEGER fileSize{};
        if (!::GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 4 * 1024 * 1024)
        {
            ::CloseHandle(hFile);
            WriteLog(L"WARN", L"設定檔為空或大小異常: " + g_iniPath);
            return;
        }

        std::vector<unsigned char> rawBytes(static_cast<size_t>(fileSize.QuadPart));
        DWORD bytesRead = 0;
        BOOL readOk = ::ReadFile(hFile, rawBytes.data(), static_cast<DWORD>(rawBytes.size()), &bytesRead, nullptr);
        ::CloseHandle(hFile);

        if (!readOk || bytesRead == 0)
        {
            WriteLog(L"WARN", L"讀取設定檔內容失敗: " + g_iniPath);
            return;
        }
        rawBytes.resize(bytesRead);

        // 自動偵測 BOM 並解碼為寬字串
        std::wstring content;
        if (rawBytes.size() >= 2 && rawBytes[0] == 0xFF && rawBytes[1] == 0xFE)
        {
            // UTF-16 LE BOM
            const size_t wcharCount = (rawBytes.size() - 2) / sizeof(wchar_t);
            content.resize(wcharCount);
            if (wcharCount > 0)
            {
                std::memcpy(&content[0], rawBytes.data() + 2, wcharCount * sizeof(wchar_t));
            }
        }
        else
        {
            size_t offset = 0;
            UINT codePage = CP_UTF8;
            DWORD flags = MB_ERR_INVALID_CHARS;
            if (rawBytes.size() >= 3 && rawBytes[0] == 0xEF && rawBytes[1] == 0xBB && rawBytes[2] == 0xBF)
            {
                offset = 3;
                flags = 0;
            }

            const char* srcPtr = reinterpret_cast<const char*>(rawBytes.data() + offset);
            const int srcLen = static_cast<int>(rawBytes.size() - offset);
            if (srcLen > 0)
            {
                int wideLen = ::MultiByteToWideChar(codePage, flags, srcPtr, srcLen, nullptr, 0);
                if (wideLen <= 0)
                {
                    codePage = CP_ACP;
                    flags = 0;
                    wideLen = ::MultiByteToWideChar(codePage, flags, srcPtr, srcLen, nullptr, 0);
                }
                if (wideLen > 0)
                {
                    content.resize(static_cast<size_t>(wideLen));
                    ::MultiByteToWideChar(codePage, flags, srcPtr, srcLen, &content[0], wideLen);
                }
            }
        }

        WriteLog(L"INFO", L"成功讀取設定檔: " + g_iniPath);

        bool inMappingSection = false;
        size_t lineStart = 0;
        while (lineStart <= content.size())
        {
            size_t lineEnd = content.find_first_of(L"\r\n", lineStart);
            std::wstring line;
            if (lineEnd == std::wstring::npos)
            {
                line = content.substr(lineStart);
                lineStart = content.size() + 1;
            }
            else
            {
                line = content.substr(lineStart, lineEnd - lineStart);
                lineStart = lineEnd + 1;
                if (lineStart < content.size() && content[lineEnd] == L'\r' && content[lineStart] == L'\n')
                {
                    ++lineStart;
                }
            }

            // 移除可能嵌入的 '\0' 並修剪空白
            const size_t nullPos = line.find(L'\0');
            if (nullPos != std::wstring::npos)
            {
                line.resize(nullPos);
            }
            line = TrimWide(line);

            if (line.empty() || line[0] == L';' || line[0] == L'#')
            {
                continue;
            }

            if (line.front() == L'[' && line.back() == L']')
            {
                std::wstring sectionName = TrimWide(line.substr(1, line.size() - 2));
                inMappingSection = EqualsIgnoreCaseW(sectionName, L"Mapping");
                continue;
            }

            if (!inMappingSection)
            {
                continue;
            }

            const size_t eqPos = line.find(L'=');
            if (eqPos == std::wstring::npos)
            {
                continue;
            }

            const std::wstring rawOld = TrimWide(line.substr(0, eqPos));
            const std::wstring rawNew = TrimWide(line.substr(eqPos + 1));

            std::wstring canonicalOldW;
            std::wstring canonicalNewW;
            if (!TryExtractCanonicalComW(rawOld.c_str(), canonicalOldW) ||
                !TryExtractCanonicalComW(rawNew.c_str(), canonicalNewW))
            {
                WriteLog(L"WARN", L"略過無效的 COM 對應設定行: " + line);
                continue;
            }

            // 統一轉換為標準裝置格式 "\\.\COMxx"，確保 COM10 以上能正常開啟
            const std::wstring targetDeviceW = L"\\\\.\\" + canonicalNewW;
            const std::string canonicalOldA = WideToUtf8(canonicalOldW);
            const std::string targetDeviceA = WideToUtf8(targetDeviceW);

            g_comMapW[canonicalOldW] = targetDeviceW;
            g_comMapA[canonicalOldA] = targetDeviceA;

            WriteLog(L"INFO", L"載入對應規則: " + canonicalOldW + L" -> " + targetDeviceW);
        }

        if (g_comMapW.empty())
        {
            WriteLog(L"WARN", L"[Mapping] 區段中沒有任何有效的 COM Port 對應規則");
        }
    }

    // 格式化 CreateFile 回傳結果供寫入 Log
    std::wstring FormatHandleResult(HANDLE hResult, DWORD lastErr)
    {
        wchar_t buf[128]{};
        if (hResult != INVALID_HANDLE_VALUE)
        {
            std::swprintf(
                buf,
                sizeof(buf) / sizeof(wchar_t),
                L"成功 (Handle=0x%08X)",
                static_cast<unsigned int>(reinterpret_cast<ULONG_PTR>(hResult)));
        }
        else
        {
            std::swprintf(
                buf,
                sizeof(buf) / sizeof(wchar_t),
                L"失敗 (INVALID_HANDLE_VALUE, GetLastError=%lu)",
                static_cast<unsigned long>(lastErr));
        }
        return std::wstring(buf);
    }

    // CreateFileW 攔截處理函式
    HANDLE WINAPI DetourCreateFileW(
        LPCWSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile)
    {
        // 若此執行緒已處於上層 Hook（如 CreateFileA 轉呼叫 CreateFileW），直接放行避免重複記錄與連鎖轉向
        if (g_hookDepth > 0)
        {
            return g_fpCreateFileW(
                lpFileName,
                dwDesiredAccess,
                dwShareMode,
                lpSecurityAttributes,
                dwCreationDisposition,
                dwFlagsAndAttributes,
                hTemplateFile);
        }

        std::wstring canonicalCom;
        if (TryExtractCanonicalComW(lpFileName, canonicalCom))
        {
            const auto it = g_comMapW.find(canonicalCom);
            if (it != g_comMapW.end())
            {
                ScopedHookGuard guard;
                const std::wstring& redirectedPath = it->second;

                HANDLE hResult = g_fpCreateFileW(
                    redirectedPath.c_str(),
                    dwDesiredAccess,
                    dwShareMode,
                    lpSecurityAttributes,
                    dwCreationDisposition,
                    dwFlagsAndAttributes,
                    hTemplateFile);

                const DWORD lastErr = ::GetLastError();

                WriteLog(
                    L"HOOK",
                    L"[CreateFileW] 攔截 COM 開啟請求: 原始=\"" + std::wstring(lpFileName) +
                    L"\" => 轉向=\"" + redirectedPath +
                    L"\" | 結果=" + FormatHandleResult(hResult, lastErr));

                ::SetLastError(lastErr);
                return hResult;
            }
        }

        return g_fpCreateFileW(
            lpFileName,
            dwDesiredAccess,
            dwShareMode,
            lpSecurityAttributes,
            dwCreationDisposition,
            dwFlagsAndAttributes,
            hTemplateFile);
    }

    // CreateFileA 攔截處理函式
    HANDLE WINAPI DetourCreateFileA(
        LPCSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile)
    {
        if (g_hookDepth > 0)
        {
            return g_fpCreateFileA(
                lpFileName,
                dwDesiredAccess,
                dwShareMode,
                lpSecurityAttributes,
                dwCreationDisposition,
                dwFlagsAndAttributes,
                hTemplateFile);
        }

        std::string canonicalCom;
        if (TryExtractCanonicalComA(lpFileName, canonicalCom))
        {
            const auto it = g_comMapA.find(canonicalCom);
            if (it != g_comMapA.end())
            {
                ScopedHookGuard guard;
                const std::string& redirectedPathA = it->second;

                HANDLE hResult = g_fpCreateFileA(
                    redirectedPathA.c_str(),
                    dwDesiredAccess,
                    dwShareMode,
                    lpSecurityAttributes,
                    dwCreationDisposition,
                    dwFlagsAndAttributes,
                    hTemplateFile);

                const DWORD lastErr = ::GetLastError();

                const std::wstring origWide = AnsiToWide(lpFileName);
                const std::wstring targetWide = AnsiToWide(redirectedPathA.c_str());
                WriteLog(
                    L"HOOK",
                    L"[CreateFileA] 攔截 COM 開啟請求: 原始=\"" + origWide +
                    L"\" => 轉向=\"" + targetWide +
                    L"\" | 結果=" + FormatHandleResult(hResult, lastErr));

                ::SetLastError(lastErr);
                return hResult;
            }
        }

        return g_fpCreateFileA(
            lpFileName,
            dwDesiredAccess,
            dwShareMode,
            lpSecurityAttributes,
            dwCreationDisposition,
            dwFlagsAndAttributes,
            hTemplateFile);
    }

    void InitializeRedirector(HMODULE hModule) noexcept
    {
        try
        {
            ::InitializeCriticalSection(&g_logCs);
            g_logCsInitialized = true;

            const std::wstring dllDir = GetDllDirectoryPath(hModule);
            if (dllDir.empty())
            {
                return;
            }

            g_iniPath = dllDir + L"com_map.ini";
            g_logsDir = dllDir + L"logs";

            WriteLog(
                L"INFO",
                L"============================================================");
            WriteLog(
                L"INFO",
                L"ComRedirect.dll (x86) 載入成功 | 目標處理序 PID=" + std::to_wstring(::GetCurrentProcessId()));

            // 1. 先載入 com_map.ini 對應規則
            LoadComMappingsFromIni();

            // 2. 初始化 MinHook 並掛鉤 kernel32.dll 的 CreateFileW 與 CreateFileA
            MH_STATUS status = ::MH_Initialize();
            if (status != MH_OK)
            {
                WriteLog(
                    L"ERROR",
                    L"MH_Initialize 失敗，狀態碼=" + std::to_wstring(static_cast<int>(status)));
                return;
            }
            g_minHookInitialized = true;

            // kernel32.dll 必定已載入於所有 Win32 處理序中，使用 GetModuleHandleW 不會觸發 Loader Lock
            HMODULE hKernel32 = ::GetModuleHandleW(L"kernel32.dll");
            if (hKernel32 == nullptr)
            {
                WriteLog(L"ERROR", L"無法取得 kernel32.dll 模組控制代碼");
                return;
            }

            LPVOID pTargetCreateFileW = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateFileW"));
            LPVOID pTargetCreateFileA = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateFileA"));

            if (pTargetCreateFileW == nullptr || pTargetCreateFileA == nullptr)
            {
                WriteLog(L"ERROR", L"無法取得 CreateFileW 或 CreateFileA 函式位址");
                return;
            }

            MH_STATUS stW = ::MH_CreateHook(
                pTargetCreateFileW,
                reinterpret_cast<LPVOID>(&DetourCreateFileW),
                reinterpret_cast<LPVOID*>(&g_fpCreateFileW));
            if (stW != MH_OK)
            {
                WriteLog(L"ERROR", L"MH_CreateHook(CreateFileW) 失敗，狀態碼=" + std::to_wstring(static_cast<int>(stW)));
                return;
            }

            MH_STATUS stA = ::MH_CreateHook(
                pTargetCreateFileA,
                reinterpret_cast<LPVOID>(&DetourCreateFileA),
                reinterpret_cast<LPVOID*>(&g_fpCreateFileA));
            if (stA != MH_OK)
            {
                WriteLog(L"ERROR", L"MH_CreateHook(CreateFileA) 失敗，狀態碼=" + std::to_wstring(static_cast<int>(stA)));
                return;
            }

            ::MH_QueueEnableHook(pTargetCreateFileW);
            ::MH_QueueEnableHook(pTargetCreateFileA);
            MH_STATUS stEnable = ::MH_ApplyQueued();
            if (stEnable != MH_OK)
            {
                WriteLog(L"ERROR", L"MH_ApplyQueued 啟用掛鉤失敗，狀態碼=" + std::to_wstring(static_cast<int>(stEnable)));
                return;
            }

            WriteLog(L"INFO", L"MinHook 初始化完成，kernel32!CreateFileW 與 kernel32!CreateFileA 掛鉤已啟用");
        }
        catch (...)
        {
            // 防止任何 C++ 例外跨越 DllMain 邊界導致目標程式崩潰
        }
    }

    void ShutdownRedirector(LPVOID lpReserved) noexcept
    {
        try
        {
            if (g_minHookInitialized)
            {
                ::MH_DisableHook(MH_ALL_HOOKS);
                ::MH_Uninitialize();
                g_minHookInitialized = false;
            }
            g_fpCreateFileW = nullptr;
            g_fpCreateFileA = nullptr;

            // 僅在動態卸載 (FreeLibrary, lpReserved == nullptr) 時寫入卸載紀錄並釋放 CRITICAL_SECTION；
            // 若為處理序結束 (ExitProcess, lpReserved != nullptr)，避免存取可能因背景執行緒強制結束而殘留的鎖
            if (lpReserved == nullptr)
            {
                WriteLog(L"INFO", L"ComRedirect.dll 已安全停用 MinHook 並卸載");
                if (g_logCsInitialized)
                {
                    g_logCsInitialized = false;
                    ::DeleteCriticalSection(&g_logCs);
                }
            }
        }
        catch (...)
        {
        }
    }
} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        ::DisableThreadLibraryCalls(hModule);
        InitializeRedirector(hModule);
        break;

    case DLL_PROCESS_DETACH:
        ShutdownRedirector(lpReserved);
        break;

    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    }
    return TRUE;
}
