using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace ComRedirectUI
{
    /// <summary>
    /// 啟動與遠端 DLL 注入結果
    /// </summary>
    public sealed class InjectionResult
    {
        public bool Success { get; }
        public uint ProcessId { get; }
        public int Win32ErrorCode { get; }
        public string ErrorMessage { get; }

        private InjectionResult(bool success, uint processId, int win32ErrorCode, string errorMessage)
        {
            Success = success;
            ProcessId = processId;
            Win32ErrorCode = win32ErrorCode;
            ErrorMessage = errorMessage;
        }

        public static InjectionResult Ok(uint processId)
        {
            return new InjectionResult(true, processId, 0, string.Empty);
        }

        public static InjectionResult Fail(string stepMessage, int win32ErrorCode = 0)
        {
            string fullMsg = win32ErrorCode != 0
                ? $"{stepMessage}\r\nWin32 錯誤代碼 (GetLastWin32Error)：{win32ErrorCode} (0x{win32ErrorCode:X8})"
                : stepMessage;
            return new InjectionResult(false, 0, win32ErrorCode, fullMsg);
        }
    }

    /// <summary>
    /// 透過 Win32 API 以 CREATE_SUSPENDED 模式建立 32 位元目標處理序，
    /// 於目標主執行緒執行前透過 LoadLibraryW 注入 ComRedirect.dll，完成後喚醒主執行緒。
    /// 全程僅操作當前使用者啟動之處理序，完全不需系統管理員權限。
    /// </summary>
    public static class ProcessInjector
    {
        private const uint CREATE_SUSPENDED = 0x00000004;
        private const uint MEM_COMMIT = 0x00001000;
        private const uint MEM_RESERVE = 0x00002000;
        private const uint MEM_RELEASE = 0x00008000;
        private const uint PAGE_READWRITE = 0x04;
        private const uint WAIT_OBJECT_0 = 0x00000000;
        private const uint WAIT_TIMEOUT = 0x00000102;
        private const uint WAIT_FAILED = 0xFFFFFFFF;
        private const uint LoadLibraryTimeoutMs = 15000;

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct STARTUPINFOW
        {
            public int cb;
            public string lpReserved;
            public string lpDesktop;
            public string lpTitle;
            public int dwX;
            public int dwY;
            public int dwXSize;
            public int dwYSize;
            public int dwXCountChars;
            public int dwYCountChars;
            public int dwFillAttribute;
            public int dwFlags;
            public short wShowWindow;
            public short cbReserved2;
            public IntPtr lpReserved2;
            public IntPtr hStdInput;
            public IntPtr hStdOutput;
            public IntPtr hStdError;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct PROCESS_INFORMATION
        {
            public IntPtr hProcess;
            public IntPtr hThread;
            public uint dwProcessId;
            public uint dwThreadId;
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CreateProcessW(
            string lpApplicationName,
            StringBuilder lpCommandLine,
            IntPtr lpProcessAttributes,
            IntPtr lpThreadAttributes,
            [MarshalAs(UnmanagedType.Bool)] bool bInheritHandles,
            uint dwCreationFlags,
            IntPtr lpEnvironment,
            string lpCurrentDirectory,
            ref STARTUPINFOW lpStartupInfo,
            out PROCESS_INFORMATION lpProcessInformation);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        private static extern IntPtr VirtualAllocEx(
            IntPtr hProcess,
            IntPtr lpAddress,
            UIntPtr dwSize,
            uint flAllocationType,
            uint flProtect);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool VirtualFreeEx(
            IntPtr hProcess,
            IntPtr lpAddress,
            UIntPtr dwSize,
            uint dwFreeType);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool WriteProcessMemory(
            IntPtr hProcess,
            IntPtr lpBaseAddress,
            byte[] lpBuffer,
            UIntPtr nSize,
            out UIntPtr lpNumberOfBytesWritten);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        private static extern IntPtr GetModuleHandleW(string lpModuleName);

        [DllImport("kernel32.dll", CharSet = CharSet.Ansi, SetLastError = true, ExactSpelling = true)]
        private static extern IntPtr GetProcAddress(IntPtr hModule, string lpProcName);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        private static extern IntPtr CreateRemoteThread(
            IntPtr hProcess,
            IntPtr lpThreadAttributes,
            UIntPtr dwStackSize,
            IntPtr lpStartAddress,
            IntPtr lpParameter,
            uint dwCreationFlags,
            out uint lpThreadId);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        private static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool GetExitCodeThread(IntPtr hThread, out uint lpExitCode);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        private static extern uint ResumeThread(IntPtr hThread);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool TerminateProcess(IntPtr hProcess, uint uExitCode);

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CloseHandle(IntPtr hObject);

        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern IntPtr GetCurrentProcess();

        [DllImport("kernel32.dll", SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWow64Process(
            IntPtr hProcess,
            [MarshalAs(UnmanagedType.Bool)] out bool wow64Process);

        /// <summary>
        /// 以暫停狀態啟動目標 32 位元設備程式，注入 ComRedirect.dll 後恢復執行。
        /// </summary>
        public static InjectionResult LaunchAndInject(string targetExePath, string dllPath)
        {
            if (IntPtr.Size != 4)
            {
                return InjectionResult.Fail("啟動器本身未以 32 位元 (x86) 模式執行，無法對 32 位元目標程式進行注入。");
            }

            if (string.IsNullOrWhiteSpace(targetExePath) || !File.Exists(targetExePath))
            {
                return InjectionResult.Fail($"找不到目標設備程式檔案：\r\n{targetExePath}");
            }

            if (string.IsNullOrWhiteSpace(dllPath) || !File.Exists(dllPath))
            {
                return InjectionResult.Fail($"找不到同目錄下的攔截核心 ComRedirect.dll：\r\n{dllPath}\r\n請確認 ComRedirectUI.exe 與 ComRedirect.dll 位於同一個資料夾。");
            }

            string fullExePath = Path.GetFullPath(targetExePath);
            string fullDllPath = Path.GetFullPath(dllPath);
            string workingDir = Path.GetDirectoryName(fullExePath);

            var startupInfo = new STARTUPINFOW
            {
                cb = Marshal.SizeOf(typeof(STARTUPINFOW))
            };

            // CreateProcessW 會原地修改命令列緩衝區，必須傳入可寫入的 StringBuilder
            var commandLine = new StringBuilder("\"" + fullExePath + "\"");

            if (!CreateProcessW(
                fullExePath,
                commandLine,
                IntPtr.Zero,
                IntPtr.Zero,
                false,
                CREATE_SUSPENDED,
                IntPtr.Zero,
                workingDir,
                ref startupInfo,
                out PROCESS_INFORMATION processInfo))
            {
                int err = Marshal.GetLastWin32Error();
                return InjectionResult.Fail($"無法建立目標設備程式處理序 (CreateProcessW 失敗)。\r\n目標路徑：{fullExePath}", err);
            }

            IntPtr remoteMemory = IntPtr.Zero;
            IntPtr hRemoteThread = IntPtr.Zero;
            bool shouldTerminateOnFailure = true;

            try
            {
                // 檢查目標處理序是否與本啟動器同為 32 位元 (x86) 處理序
                if (IsWow64Process(GetCurrentProcess(), out bool selfIsWow64) &&
                    IsWow64Process(processInfo.hProcess, out bool targetIsWow64) &&
                    selfIsWow64 != targetIsWow64)
                {
                    return InjectionResult.Fail(
                        "目標程式為 64 位元 (x64) 應用程式！\r\n本工具專為 32 位元 (x86) 設備程式設計，請確認選擇的 .exe 是否正確。");
                }

                // 準備 ComRedirect.dll 的完整 UTF-16 LE 路徑位元組（含結尾 '\0'）
                byte[] dllPathBytes = Encoding.Unicode.GetBytes(fullDllPath + "\0");
                UIntPtr allocSize = (UIntPtr)dllPathBytes.Length;

                // 1. VirtualAllocEx：在目標處理序配置記憶體
                remoteMemory = VirtualAllocEx(
                    processInfo.hProcess,
                    IntPtr.Zero,
                    allocSize,
                    MEM_COMMIT | MEM_RESERVE,
                    PAGE_READWRITE);

                if (remoteMemory == IntPtr.Zero)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("在目標處理序配置記憶體失敗 (VirtualAllocEx 失敗)。", err);
                }

                // 2. WriteProcessMemory：寫入 ComRedirect.dll 完整路徑
                if (!WriteProcessMemory(
                    processInfo.hProcess,
                    remoteMemory,
                    dllPathBytes,
                    allocSize,
                    out UIntPtr bytesWritten) ||
                    bytesWritten.ToUInt64() != (ulong)dllPathBytes.Length)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("將 DLL 路徑寫入目標處理序記憶體失敗 (WriteProcessMemory 失敗)。", err);
                }

                // 3. 取得 32 位元 kernel32.dll 中 LoadLibraryW 的位址
                IntPtr hKernel32 = GetModuleHandleW("kernel32.dll");
                if (hKernel32 == IntPtr.Zero)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("取得 kernel32.dll 模組控制代碼失敗 (GetModuleHandleW 失敗)。", err);
                }

                IntPtr pLoadLibraryW = GetProcAddress(hKernel32, "LoadLibraryW");
                if (pLoadLibraryW == IntPtr.Zero)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("取得 LoadLibraryW 函式位址失敗 (GetProcAddress 失敗)。", err);
                }

                // 4. CreateRemoteThread：在目標處理序執行 LoadLibraryW(fullDllPath)
                hRemoteThread = CreateRemoteThread(
                    processInfo.hProcess,
                    IntPtr.Zero,
                    UIntPtr.Zero,
                    pLoadLibraryW,
                    remoteMemory,
                    0,
                    out _);

                if (hRemoteThread == IntPtr.Zero)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("建立遠端載入執行緒失敗 (CreateRemoteThread 失敗)，可能遭防毒軟體攔截。", err);
                }

                // 5. 等待 ComRedirect.dll 載入與 DllMain 初始化完成
                uint waitResult = WaitForSingleObject(hRemoteThread, LoadLibraryTimeoutMs);
                if (waitResult == WAIT_FAILED)
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("等待 DLL 載入完成時發生錯誤 (WaitForSingleObject 失敗)。", err);
                }
                if (waitResult == WAIT_TIMEOUT)
                {
                    return InjectionResult.Fail($"等待目標處理序載入 ComRedirect.dll 逾時 ({LoadLibraryTimeoutMs / 1000} 秒)。");
                }
                if (waitResult != WAIT_OBJECT_0)
                {
                    return InjectionResult.Fail($"等待遠端執行緒結束回傳非預期狀態碼：0x{waitResult:X8}。");
                }

                if (!GetExitCodeThread(hRemoteThread, out uint remoteModuleHandle))
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("讀取遠端載入執行緒回傳值失敗 (GetExitCodeThread 失敗)。", err);
                }

                if (remoteModuleHandle == 0)
                {
                    return InjectionResult.Fail(
                        "目標處理序執行 LoadLibraryW 載入 ComRedirect.dll 失敗 (回傳模組位址為 0)。\r\n" +
                        "請檢查 ComRedirect.dll 是否為 32 位元 (/MT) 版本且未被防毒軟體封鎖。");
                }

                // 釋放目標處理序中的暫存字串記憶體（此時 LoadLibraryW 已執行完畢）
                VirtualFreeEx(processInfo.hProcess, remoteMemory, UIntPtr.Zero, MEM_RELEASE);
                remoteMemory = IntPtr.Zero;

                // 6. ResumeThread：喚醒目標設備程式的主執行緒正式開始執行
                uint suspendCount = ResumeThread(processInfo.hThread);
                if (suspendCount == unchecked((uint)-1))
                {
                    int err = Marshal.GetLastWin32Error();
                    return InjectionResult.Fail("喚醒目標設備程式主執行緒失敗 (ResumeThread 失敗)。", err);
                }

                shouldTerminateOnFailure = false;
                return InjectionResult.Ok(processInfo.dwProcessId);
            }
            finally
            {
                if (hRemoteThread != IntPtr.Zero)
                {
                    CloseHandle(hRemoteThread);
                }

                if (remoteMemory != IntPtr.Zero && !shouldTerminateOnFailure)
                {
                    VirtualFreeEx(processInfo.hProcess, remoteMemory, UIntPtr.Zero, MEM_RELEASE);
                }

                if (shouldTerminateOnFailure && processInfo.hProcess != IntPtr.Zero)
                {
                    // 若注入失敗，自動終止仍處於暫停狀態的殘留處理序，避免背景留下殭屍處理序
                    TerminateProcess(processInfo.hProcess, 1);
                }

                if (processInfo.hThread != IntPtr.Zero)
                {
                    CloseHandle(processInfo.hThread);
                }

                if (processInfo.hProcess != IntPtr.Zero)
                {
                    CloseHandle(processInfo.hProcess);
                }
            }
        }
    }
}
