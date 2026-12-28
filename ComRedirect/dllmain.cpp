// ComRedirect - 32 位元 (x86) 免系統管理員權限 COM Port API 攔截與子處理序連鎖注入 DLL
// 採用靜態連結 (/MT) 與 MinHook 攔截 kernel32.dll 之 CreateFileW / CreateFileA / CreateProcessW / CreateProcessA

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <MinHook.h>

#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
    // 原始 Win32 API 函式指標型別（32 位元必須明確標示 WINAPI / __stdcall）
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

    using CreateProcessW_t = BOOL(WINAPI*)(
        LPCWSTR lpApplicationName,
        LPWSTR lpCommandLine,
        LPSECURITY_ATTRIBUTES lpProcessAttributes,
        LPSECURITY_ATTRIBUTES lpThreadAttributes,
        BOOL bInheritHandles,
        DWORD dwCreationFlags,
        LPVOID lpEnvironment,
        LPCWSTR lpCurrentDirectory,
        LPSTARTUPINFOW lpStartupInfo,
        LPPROCESS_INFORMATION lpProcessInformation);

    using CreateProcessA_t = BOOL(WINAPI*)(
        LPCSTR lpApplicationName,
        LPSTR lpCommandLine,
        LPSECURITY_ATTRIBUTES lpProcessAttributes,
        LPSECURITY_ATTRIBUTES lpThreadAttributes,
        BOOL bInheritHandles,
        DWORD dwCreationFlags,
        LPVOID lpEnvironment,
        LPCSTR lpCurrentDirectory,
        LPSTARTUPINFOA lpStartupInfo,
        LPPROCESS_INFORMATION lpProcessInformation);

    using WinExec_t = UINT(WINAPI*)(
        LPCSTR lpCmdLine,
        UINT uCmdShow);

    CreateFileW_t g_fpCreateFileW = nullptr;
    CreateFileA_t g_fpCreateFileA = nullptr;
    CreateProcessW_t g_fpCreateProcessW = nullptr;
    CreateProcessA_t g_fpCreateProcessA = nullptr;
    WinExec_t g_fpWinExec = nullptr;

    // DLL 自身模組控制代碼與基準路徑（不依賴目標程式目前工作目錄 CWD）
    HMODULE g_hSelfModule = nullptr;
    std::wstring g_selfDllPath;
    std::wstring g_selfDllDir;
    std::wstring g_iniPath;
    std::wstring g_logsDir;
    std::wstring g_logFilePath;

    // 對應表與子處理序白名單（於 DLL_PROCESS_ATTACH 啟用 Hook 前一次性載入，執行期間唯讀，無競爭風險）
    // Key: 標準化大寫舊 COM 名稱（如 "COM14"）
    // Value: 標準化裝置路徑（如 "\\.\COM25"）
    std::unordered_map<std::wstring, std::wstring> g_comMapW;
    std::unordered_map<std::string, std::string> g_comMapA;
    std::vector<std::wstring> g_childTargetsLower;

    // 多執行緒寫入獨立 Log 檔的保護鎖
    CRITICAL_SECTION g_logCs{};
    bool g_logCsInitialized = false;
    bool g_minHookInitialized = false;

    // 執行緒區域重入保護：
    // 1. g_fileHookDepth：防止 CreateFileA 底層轉呼叫 CreateFileW 重複記錄或連鎖轉向，以及防止寫 Log 遞迴
    // 2. g_inCreateProcessHook：防止 CreateProcessA 底層轉呼叫 CreateProcessW 重複注入子處理序
    thread_local int g_fileHookDepth = 0;
    thread_local bool g_inCreateProcessHook = false;

    class ScopedFileHookGuard
    {
    public:
        ScopedFileHookGuard() noexcept { ++g_fileHookDepth; }
        ~ScopedFileHookGuard() noexcept { --g_fileHookDepth; }
        ScopedFileHookGuard(const ScopedFileHookGuard&) = delete;
        ScopedFileHookGuard& operator=(const ScopedFileHookGuard&) = delete;
    };

    class ScopedCreateProcessGuard
    {
    public:
        ScopedCreateProcessGuard() noexcept { g_inCreateProcessHook = true; }
        ~ScopedCreateProcessGuard() noexcept { g_inCreateProcessHook = false; }
        ScopedCreateProcessGuard(const ScopedCreateProcessGuard&) = delete;
        ScopedCreateProcessGuard& operator=(const ScopedCreateProcessGuard&) = delete;
    };

    // 將寬字串轉為 UTF-8（供寫入 Logs\hook_log_<ExeName>_<PID>.txt 使用）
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

    // 將 ANSI 字串轉為寬字串（供 CreateFileA / CreateProcessA 參數比對與 Log 紀錄使用）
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

    // 將寬字串轉為小寫（供不分大小寫子字串比對使用）
    std::wstring ToLowerWide(const std::wstring& input)
    {
        std::wstring lowered;
        lowered.reserve(input.size());
        for (wchar_t ch : input)
        {
            lowered.push_back(static_cast<wchar_t>(::towlower(ch)));
        }
        return lowered;
    }

    // 取得指定模組完整絕對路徑（傳入 nullptr 時取得目前宿主 .exe 完整路徑）
    std::wstring GetModuleFullPath(HMODULE hModule)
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
                return buffer;
            }
            if (buffer.size() >= 32768)
            {
                return std::wstring();
            }
            buffer.resize(buffer.size() * 2, L'\0');
        }
    }

    // 擷取目錄路徑（結尾含 '\'）
    std::wstring ExtractDirectoryWithSlash(const std::wstring& fullPath)
    {
        const size_t pos = fullPath.find_last_of(L"\\/");
        if (pos == std::wstring::npos)
        {
            return std::wstring();
        }
        return fullPath.substr(0, pos + 1);
    }

    // 擷取目前宿主執行檔名稱（去路徑與 .exe 副檔名，並清理不合法檔名字元）
    std::wstring GetCurrentExeBaseName()
    {
        const std::wstring exeFullPath = GetModuleFullPath(nullptr);
        if (exeFullPath.empty())
        {
            return L"unknown";
        }

        const size_t slashPos = exeFullPath.find_last_of(L"\\/");
        std::wstring fileName = (slashPos == std::wstring::npos) ? exeFullPath : exeFullPath.substr(slashPos + 1);

        if (fileName.size() > 4)
        {
            const std::wstring ext = ToLowerWide(fileName.substr(fileName.size() - 4));
            if (ext == L".exe")
            {
                fileName.resize(fileName.size() - 4);
            }
        }

        for (wchar_t& ch : fileName)
        {
            if (ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' ||
                ch == L'?' || ch == L'"' || ch == L'<' || ch == L'>' || ch == L'|')
            {
                ch = L'_';
            }
        }

        return fileName.empty() ? L"unknown" : fileName;
    }

    // 執行緒安全的除錯 Log 寫入函式（每處理序獨立寫入 Logs\hook_log_<ExeName>_<PID>.txt；完整保留呼叫端 LastError）
    void WriteLog(const wchar_t* level, const std::wstring& message) noexcept
    {
        if (!g_logCsInitialized || g_logFilePath.empty())
        {
            return;
        }

        const DWORD savedLastError = ::GetLastError();
        try
        {
            ScopedFileHookGuard guard;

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
                ::EnterCriticalSection(&g_logCs);

                CreateFileW_t openFn = (g_fpCreateFileW != nullptr) ? g_fpCreateFileW : &::CreateFileW;
                HANDLE hFile = openFn(
                    g_logFilePath.c_str(),
                    FILE_APPEND_DATA,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr,
                    OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);

                if (hFile != INVALID_HANDLE_VALUE)
                {
                    LARGE_INTEGER fileSize{};
                    if (::GetFileSizeEx(hFile, &fileSize) && fileSize.QuadPart == 0)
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

    // 解析以逗號分隔的子處理序關鍵字清單（轉小寫、去空白、忽略空項目）
    void ParseChildProcessTargets(const std::wstring& rawTargets)
    {
        g_childTargetsLower.clear();

        size_t start = 0;
        while (start <= rawTargets.size())
        {
            size_t commaPos = rawTargets.find(L',', start);
            std::wstring token;
            if (commaPos == std::wstring::npos)
            {
                token = rawTargets.substr(start);
                start = rawTargets.size() + 1;
            }
            else
            {
                token = rawTargets.substr(start, commaPos - start);
                start = commaPos + 1;
            }

            token = ToLowerWide(TrimWide(token));
            if (!token.empty())
            {
                g_childTargetsLower.push_back(token);
            }
        }
    }

    // 直接使用純 kernel32 檔案 API 讀取並解析 com_map.ini 的 [Mapping] 與 [ChildProcess] 區段
    // 優點：同時相容 UTF-16 LE (WritePrivateProfileStringW) 與 UTF-8 / ANSI，
    // 且完全不觸碰登錄檔 IniFileMapping 或外部 DLL，徹底避免 DllMain Loader Lock 死結風險
    void LoadConfigFromIni()
    {
        g_comMapW.clear();
        g_comMapA.clear();
        g_childTargetsLower.clear();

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

        enum class IniSection
        {
            None,
            Mapping,
            ChildProcess
        };

        IniSection currentSection = IniSection::None;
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
                if (EqualsIgnoreCaseW(sectionName, L"Mapping"))
                {
                    currentSection = IniSection::Mapping;
                }
                else if (EqualsIgnoreCaseW(sectionName, L"ChildProcess"))
                {
                    currentSection = IniSection::ChildProcess;
                }
                else
                {
                    currentSection = IniSection::None;
                }
                continue;
            }

            if (currentSection == IniSection::None)
            {
                continue;
            }

            const size_t eqPos = line.find(L'=');
            if (eqPos == std::wstring::npos)
            {
                continue;
            }

            const std::wstring rawKey = TrimWide(line.substr(0, eqPos));
            const std::wstring rawVal = TrimWide(line.substr(eqPos + 1));

            if (currentSection == IniSection::Mapping)
            {
                std::wstring canonicalOldW;
                std::wstring canonicalNewW;
                if (!TryExtractCanonicalComW(rawKey.c_str(), canonicalOldW) ||
                    !TryExtractCanonicalComW(rawVal.c_str(), canonicalNewW))
                {
                    WriteLog(L"WARN", L"略過無效的 COM 對應設定行: " + line);
                    continue;
                }

                const std::wstring targetDeviceW = L"\\\\.\\" + canonicalNewW;
                const std::string canonicalOldA = WideToUtf8(canonicalOldW);
                const std::string targetDeviceA = WideToUtf8(targetDeviceW);

                g_comMapW[canonicalOldW] = targetDeviceW;
                g_comMapA[canonicalOldA] = targetDeviceA;

                WriteLog(L"INFO", L"載入對應規則: " + canonicalOldW + L" -> " + targetDeviceW);
            }
            else if (currentSection == IniSection::ChildProcess)
            {
                if (EqualsIgnoreCaseW(rawKey, L"Targets"))
                {
                    ParseChildProcessTargets(rawVal);
                }
            }
        }

        if (g_comMapW.empty())
        {
            WriteLog(L"WARN", L"[Mapping] 區段中沒有任何有效的 COM Port 對應規則");
        }

        if (g_childTargetsLower.empty())
        {
            WriteLog(L"INFO", L"[ChildProcess] 未設定子處理序白名單（Targets 為空），將不進行子處理序連鎖注入");
        }
        else
        {
            std::wstring joined;
            for (size_t i = 0; i < g_childTargetsLower.size(); ++i)
            {
                if (i > 0)
                {
                    joined += L", ";
                }
                joined += g_childTargetsLower[i];
            }
            WriteLog(L"INFO", L"載入子處理序連鎖注入白名單: [" + joined + L"]");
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

    // 判斷即將建立的子處理序是否命中白名單關鍵字（不分大小寫子字串比對）
    bool ShouldInjectChildProcess(const std::wstring& appName, const std::wstring& cmdLine)
    {
        if (g_childTargetsLower.empty())
        {
            return false;
        }

        const std::wstring appLower = ToLowerWide(appName);
        const std::wstring cmdLower = ToLowerWide(cmdLine);

        for (const std::wstring& keyword : g_childTargetsLower)
        {
            if ((!appLower.empty() && appLower.find(keyword) != std::wstring::npos) ||
                (!cmdLower.empty() && cmdLower.find(keyword) != std::wstring::npos))
            {
                return true;
            }
        }
        return false;
    }

    // 將自身 ComRedirect.dll 遠端注入至剛以 CREATE_SUSPENDED 建立的 32 位元子處理序
    // 注意：絕不關閉 hChildProcess，該控制代碼所有權屬於原 CreateProcess 呼叫端
    bool InjectSelfIntoChildProcess(HANDLE hChildProcess, std::wstring& outDetail) noexcept
    {
        try
        {
            if (hChildProcess == nullptr || g_selfDllPath.empty())
            {
                outDetail = L"略過注入（子處理序控制代碼或自身 DLL 路徑無效）";
                return false;
            }

            // 1. 透過 IsWow64Process 確認子處理序與目前處理序位元數一致（僅注入 32 位元子處理序）
            BOOL selfIsWow64 = FALSE;
            BOOL childIsWow64 = FALSE;
            if (!::IsWow64Process(::GetCurrentProcess(), &selfIsWow64) ||
                !::IsWow64Process(hChildProcess, &childIsWow64))
            {
                DWORD err = ::GetLastError();
                outDetail = L"IsWow64Process 檢查失敗 (GetLastError=" + std::to_wstring(err) + L")";
                return false;
            }

            if (selfIsWow64 != childIsWow64)
            {
                outDetail = L"略過注入（子處理序為 64 位元，與 32 位元 DLL 位元數不符）";
                return false;
            }

            // 2. VirtualAllocEx 配置遠端記憶體並寫入自身 ComRedirect.dll 完整絕對路徑
            const SIZE_T pathBytes = (g_selfDllPath.size() + 1) * sizeof(wchar_t);
            LPVOID remoteMem = ::VirtualAllocEx(
                hChildProcess,
                nullptr,
                pathBytes,
                MEM_COMMIT | MEM_RESERVE,
                PAGE_READWRITE);
            if (remoteMem == nullptr)
            {
                DWORD err = ::GetLastError();
                outDetail = L"VirtualAllocEx 失敗 (GetLastError=" + std::to_wstring(err) + L")";
                return false;
            }

            SIZE_T bytesWritten = 0;
            if (!::WriteProcessMemory(hChildProcess, remoteMem, g_selfDllPath.c_str(), pathBytes, &bytesWritten) ||
                bytesWritten != pathBytes)
            {
                DWORD err = ::GetLastError();
                ::VirtualFreeEx(hChildProcess, remoteMem, 0, MEM_RELEASE);
                outDetail = L"WriteProcessMemory 失敗 (GetLastError=" + std::to_wstring(err) + L")";
                return false;
            }

            // 3. 取得 kernel32!LoadLibraryW 位址並建立遠端執行緒載入 DLL
            HMODULE hKernel32 = ::GetModuleHandleW(L"kernel32.dll");
            LPVOID pLoadLibraryW = (hKernel32 != nullptr)
                ? reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "LoadLibraryW"))
                : nullptr;
            if (pLoadLibraryW == nullptr)
            {
                DWORD err = ::GetLastError();
                ::VirtualFreeEx(hChildProcess, remoteMem, 0, MEM_RELEASE);
                outDetail = L"取得 LoadLibraryW 位址失敗 (GetLastError=" + std::to_wstring(err) + L")";
                return false;
            }

            HANDLE hRemoteThread = ::CreateRemoteThread(
                hChildProcess,
                nullptr,
                0,
                reinterpret_cast<LPTHREAD_START_ROUTINE>(pLoadLibraryW),
                remoteMem,
                0,
                nullptr);
            if (hRemoteThread == nullptr)
            {
                DWORD err = ::GetLastError();
                ::VirtualFreeEx(hChildProcess, remoteMem, 0, MEM_RELEASE);
                outDetail = L"CreateRemoteThread 失敗 (GetLastError=" + std::to_wstring(err) + L")";
                return false;
            }

            // 4. 等待子處理序載入 DLL 完成（最多 5 秒避免卡死），隨後釋放遠端記憶體並關閉 hRemoteThread
            DWORD waitRes = ::WaitForSingleObject(hRemoteThread, 5000);
            bool injectedOk = false;
            if (waitRes == WAIT_OBJECT_0)
            {
                DWORD remoteMod = 0;
                if (::GetExitCodeThread(hRemoteThread, &remoteMod))
                {
                    if (remoteMod != 0)
                    {
                        wchar_t hexBuf[64]{};
                        std::swprintf(hexBuf, sizeof(hexBuf) / sizeof(wchar_t), L"注入成功 (HMODULE=0x%08X)", remoteMod);
                        outDetail = hexBuf;
                        injectedOk = true;
                    }
                    else
                    {
                        outDetail = L"注入失敗（子處理序 LoadLibraryW 回傳 0）";
                    }
                }
                else
                {
                    DWORD err = ::GetLastError();
                    outDetail = L"GetExitCodeThread 失敗 (GetLastError=" + std::to_wstring(err) + L")";
                }
            }
            else if (waitRes == WAIT_TIMEOUT)
            {
                outDetail = L"等待子處理序載入 DLL 逾時 (5000ms)";
            }
            else
            {
                DWORD err = ::GetLastError();
                outDetail = L"WaitForSingleObject 失敗 (GetLastError=" + std::to_wstring(err) + L")";
            }

            // 僅在確認遠端執行緒已結束 (WAIT_OBJECT_0) 時才釋放遠端路徑記憶體，避免逾時後造成 Use-After-Free
            if (waitRes == WAIT_OBJECT_0)
            {
                ::VirtualFreeEx(hChildProcess, remoteMem, 0, MEM_RELEASE);
            }
            ::CloseHandle(hRemoteThread);
            return injectedOk;
        }
        catch (...)
        {
            outDetail = L"注入過程發生未預期例外";
            return false;
        }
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
        if (g_fileHookDepth > 0)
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
                ScopedFileHookGuard guard;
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
        if (g_fileHookDepth > 0)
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
                ScopedFileHookGuard guard;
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

    // CreateProcessW 攔截處理函式（子處理序連鎖注入）
    BOOL WINAPI DetourCreateProcessW(
        LPCWSTR lpApplicationName,
        LPWSTR lpCommandLine,
        LPSECURITY_ATTRIBUTES lpProcessAttributes,
        LPSECURITY_ATTRIBUTES lpThreadAttributes,
        BOOL bInheritHandles,
        DWORD dwCreationFlags,
        LPVOID lpEnvironment,
        LPCWSTR lpCurrentDirectory,
        LPSTARTUPINFOW lpStartupInfo,
        LPPROCESS_INFORMATION lpProcessInformation)
    {
        if (g_inCreateProcessHook)
        {
            return g_fpCreateProcessW(
                lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
                bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory,
                lpStartupInfo, lpProcessInformation);
        }

        const std::wstring appNameW = (lpApplicationName != nullptr) ? std::wstring(lpApplicationName) : std::wstring();
        const std::wstring cmdLineW = (lpCommandLine != nullptr) ? std::wstring(lpCommandLine) : std::wstring();

        if (!ShouldInjectChildProcess(appNameW, cmdLineW))
        {
            ScopedCreateProcessGuard guard;
            WriteLog(
                L"PROC-SKIP",
                L"[CreateProcessW] 未命中白名單放行 | App=\"" + appNameW + L"\" | Cmd=\"" + cmdLineW + L"\"");
            return g_fpCreateProcessW(
                lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
                bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory,
                lpStartupInfo, lpProcessInformation);
        }

        ScopedCreateProcessGuard guard;
        const bool alreadySuspended = (dwCreationFlags & CREATE_SUSPENDED) != 0;

        BOOL created = g_fpCreateProcessW(
            lpApplicationName,
            lpCommandLine,
            lpProcessAttributes,
            lpThreadAttributes,
            bInheritHandles,
            dwCreationFlags | CREATE_SUSPENDED,
            lpEnvironment,
            lpCurrentDirectory,
            lpStartupInfo,
            lpProcessInformation);

        const DWORD createErr = ::GetLastError();

        if (created != FALSE && lpProcessInformation != nullptr)
        {
            std::wstring injectDetail;
            InjectSelfIntoChildProcess(lpProcessInformation->hProcess, injectDetail);

            // 無論注入成功或失敗，只要呼叫端原本未帶 CREATE_SUSPENDED，必須放行子處理序主執行緒
            if (!alreadySuspended && lpProcessInformation->hThread != nullptr)
            {
                ::ResumeThread(lpProcessInformation->hThread);
            }

            WriteLog(
                L"PROC",
                L"[CreateProcessW] 攔截子處理序: PID=" + std::to_wstring(lpProcessInformation->dwProcessId) +
                L" | App=\"" + appNameW + L"\" | Cmd=\"" + cmdLineW + L"\" | " + injectDetail);
        }
        else if (created == FALSE)
        {
            WriteLog(
                L"PROC",
                L"[CreateProcessW] 建立目標子處理序失敗: App=\"" + appNameW +
                L"\" | Cmd=\"" + cmdLineW + L"\" | GetLastError=" + std::to_wstring(createErr));
        }

        ::SetLastError(createErr);
        return created;
    }

    // CreateProcessA 攔截處理函式（子處理序連鎖注入）
    BOOL WINAPI DetourCreateProcessA(
        LPCSTR lpApplicationName,
        LPSTR lpCommandLine,
        LPSECURITY_ATTRIBUTES lpProcessAttributes,
        LPSECURITY_ATTRIBUTES lpThreadAttributes,
        BOOL bInheritHandles,
        DWORD dwCreationFlags,
        LPVOID lpEnvironment,
        LPCSTR lpCurrentDirectory,
        LPSTARTUPINFOA lpStartupInfo,
        LPPROCESS_INFORMATION lpProcessInformation)
    {
        if (g_inCreateProcessHook)
        {
            return g_fpCreateProcessA(
                lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
                bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory,
                lpStartupInfo, lpProcessInformation);
        }

        const std::wstring appNameW = AnsiToWide(lpApplicationName);
        const std::wstring cmdLineW = AnsiToWide(lpCommandLine);

        if (!ShouldInjectChildProcess(appNameW, cmdLineW))
        {
            ScopedCreateProcessGuard guard;
            WriteLog(
                L"PROC-SKIP",
                L"[CreateProcessA] 未命中白名單放行 | App=\"" + appNameW + L"\" | Cmd=\"" + cmdLineW + L"\"");
            return g_fpCreateProcessA(
                lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
                bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory,
                lpStartupInfo, lpProcessInformation);
        }

        ScopedCreateProcessGuard guard;
        const bool alreadySuspended = (dwCreationFlags & CREATE_SUSPENDED) != 0;

        BOOL created = g_fpCreateProcessA(
            lpApplicationName,
            lpCommandLine,
            lpProcessAttributes,
            lpThreadAttributes,
            bInheritHandles,
            dwCreationFlags | CREATE_SUSPENDED,
            lpEnvironment,
            lpCurrentDirectory,
            lpStartupInfo,
            lpProcessInformation);

        const DWORD createErr = ::GetLastError();

        if (created != FALSE && lpProcessInformation != nullptr)
        {
            std::wstring injectDetail;
            InjectSelfIntoChildProcess(lpProcessInformation->hProcess, injectDetail);

            // 無論注入成功或失敗，只要呼叫端原本未帶 CREATE_SUSPENDED，必須放行子處理序主執行緒
            if (!alreadySuspended && lpProcessInformation->hThread != nullptr)
            {
                ::ResumeThread(lpProcessInformation->hThread);
            }

            WriteLog(
                L"PROC",
                L"[CreateProcessA] 攔截子處理序: PID=" + std::to_wstring(lpProcessInformation->dwProcessId) +
                L" | App=\"" + appNameW + L"\" | Cmd=\"" + cmdLineW + L"\" | " + injectDetail);
        }
        else if (created == FALSE)
        {
            WriteLog(
                L"PROC",
                L"[CreateProcessA] 建立目標子處理序失敗: App=\"" + appNameW +
                L"\" | Cmd=\"" + cmdLineW + L"\" | GetLastError=" + std::to_wstring(createErr));
        }

        ::SetLastError(createErr);
        return created;
    }

    // WinExec 攔截處理函式（專治 Visual FoxPro 9.0 的 RUN /N 等舊版啟動路徑，避免繞過 CreateProcessA/W）
    UINT WINAPI DetourWinExec(LPCSTR lpCmdLine, UINT uCmdShow)
    {
        if (g_inCreateProcessHook || lpCmdLine == nullptr || lpCmdLine[0] == '\0')
        {
            return g_fpWinExec(lpCmdLine, uCmdShow);
        }

        const std::wstring cmdLineW = AnsiToWide(lpCmdLine);
        if (!ShouldInjectChildProcess(std::wstring(), cmdLineW))
        {
            ScopedCreateProcessGuard guard;
            WriteLog(L"PROC-SKIP", L"[WinExec] 未命中白名單放行 | Cmd=\"" + cmdLineW + L"\"");
            return g_fpWinExec(lpCmdLine, uCmdShow);
        }

        ScopedCreateProcessGuard guard;

        // CreateProcessA 需要可寫入的命令列緩衝區
        const size_t cmdLen = std::strlen(lpCmdLine);
        std::vector<char> mutableCmd(lpCmdLine, lpCmdLine + cmdLen + 1);

        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = static_cast<WORD>(uCmdShow);

        PROCESS_INFORMATION pi{};
        BOOL created = g_fpCreateProcessA(
            nullptr,
            mutableCmd.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_SUSPENDED,
            nullptr,
            nullptr,
            &si,
            &pi);

        const DWORD createErr = ::GetLastError();

        if (created != FALSE)
        {
            std::wstring injectDetail;
            InjectSelfIntoChildProcess(pi.hProcess, injectDetail);

            if (pi.hThread != nullptr)
            {
                ::ResumeThread(pi.hThread);
                ::CloseHandle(pi.hThread);
            }
            if (pi.hProcess != nullptr)
            {
                // WinExec 本身不向呼叫端回傳 hProcess/hThread，此處為本函式自行建立之控制代碼，須關閉以防洩漏
                ::CloseHandle(pi.hProcess);
            }

            WriteLog(
                L"PROC",
                L"[WinExec] 攔截子處理序: PID=" + std::to_wstring(pi.dwProcessId) +
                L" | Cmd=\"" + cmdLineW + L"\" | " + injectDetail);

            ::SetLastError(createErr);
            return 33; // WinExec 成功規範：回傳值必須大於 31
        }

        WriteLog(
            L"PROC",
            L"[WinExec] 建立目標子處理序失敗: Cmd=\"" + cmdLineW +
            L"\" | GetLastError=" + std::to_wstring(createErr));

        ::SetLastError(createErr);
        if (createErr == ERROR_FILE_NOT_FOUND)
        {
            return 2; // ERROR_FILE_NOT_FOUND
        }
        if (createErr == ERROR_PATH_NOT_FOUND)
        {
            return 3; // ERROR_PATH_NOT_FOUND
        }
        if (createErr == ERROR_BAD_EXE_FORMAT)
        {
            return 11; // ERROR_BAD_FORMAT
        }
        return 0;
    }

    void InitializeRedirector(HMODULE hModule) noexcept
    {
        try
        {
            g_hSelfModule = hModule;
            ::InitializeCriticalSection(&g_logCs);
            g_logCsInitialized = true;

            // 1. 以 ComRedirect.dll 自身所在絕對路徑為基準（不依賴目標程式工作目錄 CWD）
            g_selfDllPath = GetModuleFullPath(g_hSelfModule);
            g_selfDllDir = ExtractDirectoryWithSlash(g_selfDllPath);
            if (g_selfDllPath.empty() || g_selfDllDir.empty())
            {
                return;
            }

            g_iniPath = g_selfDllDir + L"com_map.ini";
            g_logsDir = g_selfDllDir + L"Logs";
            ::CreateDirectoryW(g_logsDir.c_str(), nullptr);

            const DWORD currentPid = ::GetCurrentProcessId();
            const std::wstring exeName = GetCurrentExeBaseName();
            g_logFilePath = g_logsDir + L"\\hook_log_" + exeName + L"_" + std::to_wstring(currentPid) + L".txt";

            WriteLog(L"INFO", L"============================================================");
            WriteLog(
                L"INFO",
                L"ComRedirect.dll (x86) 載入成功 | 宿主=" + exeName +
                L" | PID=" + std::to_wstring(currentPid) +
                L" | DLL=" + g_selfDllPath);

            // 2. 載入 com_map.ini 的 [Mapping] 與 [ChildProcess] 設定
            LoadConfigFromIni();

            // 3. 初始化 MinHook 並掛鉤 kernel32.dll 的 CreateFileW/A 與 CreateProcessW/A
            MH_STATUS status = ::MH_Initialize();
            if (status != MH_OK)
            {
                WriteLog(L"ERROR", L"MH_Initialize 失敗，狀態碼=" + std::to_wstring(static_cast<int>(status)));
                return;
            }
            g_minHookInitialized = true;

            HMODULE hKernel32 = ::GetModuleHandleW(L"kernel32.dll");
            if (hKernel32 == nullptr)
            {
                WriteLog(L"ERROR", L"無法取得 kernel32.dll 模組控制代碼");
                return;
            }

            // 優先掛鉤更底層的 KernelBase.dll（Windows 7/10/11 皆內建）：
            // 可同時涵蓋 kernel32 轉跳、shell32!ShellExecute/ShellExecuteEx、WScript.Shell 與 api-ms-win-core-* 路徑
            HMODULE hKernelBase = ::GetModuleHandleW(L"KernelBase.dll");
            HMODULE hCoreModule = hKernel32;
            const wchar_t* coreModuleName = L"kernel32.dll";

            LPVOID pTargetCreateFileW = nullptr;
            LPVOID pTargetCreateFileA = nullptr;
            LPVOID pTargetCreateProcessW = nullptr;
            LPVOID pTargetCreateProcessA = nullptr;

            if (hKernelBase != nullptr)
            {
                LPVOID kbFileW = reinterpret_cast<LPVOID>(::GetProcAddress(hKernelBase, "CreateFileW"));
                LPVOID kbFileA = reinterpret_cast<LPVOID>(::GetProcAddress(hKernelBase, "CreateFileA"));
                LPVOID kbProcW = reinterpret_cast<LPVOID>(::GetProcAddress(hKernelBase, "CreateProcessW"));
                LPVOID kbProcA = reinterpret_cast<LPVOID>(::GetProcAddress(hKernelBase, "CreateProcessA"));
                if (kbFileW != nullptr && kbFileA != nullptr && kbProcW != nullptr && kbProcA != nullptr)
                {
                    hCoreModule = hKernelBase;
                    coreModuleName = L"KernelBase.dll";
                    pTargetCreateFileW = kbFileW;
                    pTargetCreateFileA = kbFileA;
                    pTargetCreateProcessW = kbProcW;
                    pTargetCreateProcessA = kbProcA;
                }
            }

            if (hCoreModule == hKernel32)
            {
                pTargetCreateFileW = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateFileW"));
                pTargetCreateFileA = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateFileA"));
                pTargetCreateProcessW = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateProcessW"));
                pTargetCreateProcessA = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "CreateProcessA"));
            }

            if (pTargetCreateFileW == nullptr || pTargetCreateFileA == nullptr ||
                pTargetCreateProcessW == nullptr || pTargetCreateProcessA == nullptr)
            {
                WriteLog(L"ERROR", L"無法取得 CreateFile/CreateProcess 函式位址");
                return;
            }

            MH_STATUS stFileW = ::MH_CreateHook(
                pTargetCreateFileW,
                reinterpret_cast<LPVOID>(&DetourCreateFileW),
                reinterpret_cast<LPVOID*>(&g_fpCreateFileW));
            MH_STATUS stFileA = ::MH_CreateHook(
                pTargetCreateFileA,
                reinterpret_cast<LPVOID>(&DetourCreateFileA),
                reinterpret_cast<LPVOID*>(&g_fpCreateFileA));
            MH_STATUS stProcW = ::MH_CreateHook(
                pTargetCreateProcessW,
                reinterpret_cast<LPVOID>(&DetourCreateProcessW),
                reinterpret_cast<LPVOID*>(&g_fpCreateProcessW));
            MH_STATUS stProcA = ::MH_CreateHook(
                pTargetCreateProcessA,
                reinterpret_cast<LPVOID>(&DetourCreateProcessA),
                reinterpret_cast<LPVOID*>(&g_fpCreateProcessA));

            if (stFileW != MH_OK || stFileA != MH_OK || stProcW != MH_OK || stProcA != MH_OK)
            {
                WriteLog(
                    L"ERROR",
                    L"MH_CreateHook 失敗 (CreateFileW=" + std::to_wstring(static_cast<int>(stFileW)) +
                    L", CreateFileA=" + std::to_wstring(static_cast<int>(stFileA)) +
                    L", CreateProcessW=" + std::to_wstring(static_cast<int>(stProcW)) +
                    L", CreateProcessA=" + std::to_wstring(static_cast<int>(stProcA)) + L")");
                return;
            }

            ::MH_QueueEnableHook(pTargetCreateFileW);
            ::MH_QueueEnableHook(pTargetCreateFileA);
            ::MH_QueueEnableHook(pTargetCreateProcessW);
            ::MH_QueueEnableHook(pTargetCreateProcessA);

            // 一併掛鉤 kernel32!WinExec（支援 VFP9 RUN /N 等舊版啟動路徑）
            bool winExecHooked = false;
            LPVOID pTargetWinExec = reinterpret_cast<LPVOID>(::GetProcAddress(hKernel32, "WinExec"));
            if (pTargetWinExec != nullptr)
            {
                MH_STATUS stWinExec = ::MH_CreateHook(
                    pTargetWinExec,
                    reinterpret_cast<LPVOID>(&DetourWinExec),
                    reinterpret_cast<LPVOID*>(&g_fpWinExec));
                if (stWinExec == MH_OK)
                {
                    ::MH_QueueEnableHook(pTargetWinExec);
                    winExecHooked = true;
                }
                else
                {
                    WriteLog(L"WARN", L"MH_CreateHook(WinExec) 失敗，狀態碼=" + std::to_wstring(static_cast<int>(stWinExec)));
                }
            }

            MH_STATUS stEnable = ::MH_ApplyQueued();
            if (stEnable != MH_OK)
            {
                WriteLog(L"ERROR", L"MH_ApplyQueued 啟用掛鉤失敗，狀態碼=" + std::to_wstring(static_cast<int>(stEnable)));
                return;
            }

            WriteLog(
                L"INFO",
                std::wstring(L"MinHook 初始化完成，已啟用 ") + coreModuleName +
                L"!CreateFileW/A、CreateProcessW/A" +
                (winExecHooked ? L" 與 kernel32!WinExec 掛鉤" : L" 掛鉤"));
        }
        catch (...)
        {
            // 防止任何 C++ 例外跨越 DllMain 邊界導致目標程式崩潰
        }
    }

    void ShutdownRedirector(LPVOID lpReserved) noexcept
    {
        // 當 lpReserved != nullptr 代表目標處理序正在結束 (ExitProcess)：
        // 嚴禁呼叫 MinHook 反初始化、搶鎖或等待任何執行緒/條件變數，直接返回避免 Loader Lock 死結導致子程式殘留背景
        if (lpReserved != nullptr)
        {
            return;
        }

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
            g_fpCreateProcessW = nullptr;
            g_fpCreateProcessA = nullptr;
            g_fpWinExec = nullptr;

            WriteLog(L"INFO", L"ComRedirect.dll 已安全停用 MinHook 並卸載");
            if (g_logCsInitialized)
            {
                g_logCsInitialized = false;
                ::DeleteCriticalSection(&g_logCs);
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
