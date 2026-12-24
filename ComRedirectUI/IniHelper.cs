using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace ComRedirectUI
{
    /// <summary>
    /// 封裝 com_map.ini 設定資料模型
    /// </summary>
    public sealed class AppConfigData
    {
        public string TargetExePath { get; set; } = string.Empty;
        public bool MinimizeOnLaunch { get; set; } = false;
        public string ChildProcessTargets { get; set; } = IniHelper.DefaultChildProcessTargets;
        public List<ComMappingRule> Mappings { get; } = new List<ComMappingRule>();
    }

    /// <summary>
    /// 使用 Windows 原生 Unicode API (WritePrivateProfileStringW / GetPrivateProfileStringW) 搭配 UTF-16 LE BOM
    /// 讀寫 com_map.ini，確保含中文字元的資料夾路徑在 C# 與 C++ 間傳遞不會出現亂碼。
    /// </summary>
    public static class IniHelper
    {
        public const string DefaultChildProcessTargets = "gpd4303s";

        private const string SectionSettings = "Settings";
        private const string SectionChildProcess = "ChildProcess";
        private const string SectionMapping = "Mapping";
        private const string KeyTargetExe = "TargetExe";
        private const string KeyMinimizeOnLaunch = "MinimizeOnLaunch";
        private const string KeyTargets = "Targets";

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool WritePrivateProfileStringW(
            string lpAppName,
            string lpKeyName,
            string lpString,
            string lpFileName);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        private static extern uint GetPrivateProfileStringW(
            string lpAppName,
            string lpKeyName,
            string lpDefault,
            [Out] char[] lpReturnedString,
            uint nSize,
            string lpFileName);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, ExactSpelling = true)]
        private static extern uint GetPrivateProfileSectionW(
            string lpAppName,
            [Out] char[] lpReturnedString,
            uint nSize,
            string lpFileName);

        /// <summary>
        /// Windows API WritePrivateProfileStringW 只有在目標檔案「已存在且開頭具備 UTF-16 LE BOM (0xFF, 0xFE)」時，
        /// 才會以 UTF-16 LE 寫入；否則新建檔案預設會退回系統 ANSI 編碼。
        /// 因此寫入前強制確保檔案具備 UTF-16 LE BOM。
        /// </summary>
        private static void EnsureUtf16LeBomFile(string iniPath)
        {
            string dir = Path.GetDirectoryName(iniPath);
            if (!string.IsNullOrEmpty(dir) && !Directory.Exists(dir))
            {
                Directory.CreateDirectory(dir);
            }

            if (!File.Exists(iniPath))
            {
                File.WriteAllText(iniPath, string.Empty, new UnicodeEncoding(bigEndian: false, byteOrderMark: true));
                return;
            }

            byte[] rawBytes = File.ReadAllBytes(iniPath);
            if (rawBytes.Length >= 2 && rawBytes[0] == 0xFF && rawBytes[1] == 0xFE)
            {
                return;
            }

            // 若舊檔非 UTF-16 LE（例如手動以 UTF-8 建立），自動無損轉為 UTF-16 LE (含 BOM)
            string existingText = Encoding.UTF8.GetString(rawBytes);
            if (existingText.Length > 0 && existingText[0] == '\uFEFF')
            {
                existingText = existingText.Substring(1);
            }
            File.WriteAllText(iniPath, existingText, new UnicodeEncoding(bigEndian: false, byteOrderMark: true));
        }

        public static void SaveConfig(string iniPath, AppConfigData config)
        {
            if (string.IsNullOrWhiteSpace(iniPath))
            {
                throw new ArgumentException("INI 檔案路徑不可為空。", nameof(iniPath));
            }
            if (config == null)
            {
                throw new ArgumentNullException(nameof(config));
            }

            string fullIniPath = Path.GetFullPath(iniPath);
            EnsureUtf16LeBomFile(fullIniPath);

            // 寫入 [Settings]
            WriteKeyOrThrow(SectionSettings, KeyTargetExe, config.TargetExePath ?? string.Empty, fullIniPath);
            WriteKeyOrThrow(SectionSettings, KeyMinimizeOnLaunch, config.MinimizeOnLaunch ? "1" : "0", fullIniPath);

            // 寫入 [ChildProcess] 白名單關鍵字（逗號分隔；留空則不追蹤任何子處理序）
            WriteKeyOrThrow(SectionChildProcess, KeyTargets, (config.ChildProcessTargets ?? string.Empty).Trim(), fullIniPath);

            // 先清空舊的 [Mapping] 區段，避免刪除過的舊規則殘留於檔案中
            if (!WritePrivateProfileStringW(SectionMapping, null, null, fullIniPath))
            {
                int err = Marshal.GetLastWin32Error();
                throw new Win32Exception(err, $"清空 [Mapping] 區段失敗 (Win32 Error={err})。");
            }

            // 逐筆寫入 [Mapping] 規則（如 COM14=COM25）
            foreach (ComMappingRule rule in config.Mappings)
            {
                WriteKeyOrThrow(SectionMapping, rule.OldCom, rule.NewCom, fullIniPath);
            }

            // 強制重新整理 Windows INI 快取至磁碟，確保隨後啟動的目標處理序立即讀到最新內容
            WritePrivateProfileStringW(null, null, null, fullIniPath);
        }

        private static void WriteKeyOrThrow(string section, string key, string value, string fullIniPath)
        {
            if (!WritePrivateProfileStringW(section, key, value, fullIniPath))
            {
                int err = Marshal.GetLastWin32Error();
                throw new Win32Exception(err, $"寫入設定 [{section}] {key} 失敗 (Win32 Error={err})。");
            }
        }

        public static AppConfigData LoadConfig(string iniPath)
        {
            var data = new AppConfigData();
            if (string.IsNullOrWhiteSpace(iniPath) || !File.Exists(iniPath))
            {
                return data;
            }

            string fullIniPath = Path.GetFullPath(iniPath);
            data.TargetExePath = ReadStringValue(SectionSettings, KeyTargetExe, string.Empty, fullIniPath);

            string minFlag = ReadStringValue(SectionSettings, KeyMinimizeOnLaunch, "0", fullIniPath);
            data.MinimizeOnLaunch =
                string.Equals(minFlag, "1", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(minFlag, "true", StringComparison.OrdinalIgnoreCase);

            // 讀取 [ChildProcess] Targets（舊設定檔若無此鍵則帶入預設值 gpd4303s；若已明確設為空值則保留空白）
            data.ChildProcessTargets = ReadStringValue(SectionChildProcess, KeyTargets, DefaultChildProcessTargets, fullIniPath);

            // 讀取整個 [Mapping] 區段（以 '\0' 分隔每行 Key=Value，結尾為雙 '\0'）
            int bufferSize = 4096;
            while (bufferSize <= 65536)
            {
                char[] buffer = new char[bufferSize];
                uint charsRead = GetPrivateProfileSectionW(SectionMapping, buffer, (uint)buffer.Length, fullIniPath);
                if (charsRead == 0)
                {
                    break;
                }

                if (charsRead == buffer.Length - 2)
                {
                    bufferSize *= 2;
                    continue;
                }

                ParseMappingSectionBuffer(buffer, (int)charsRead, data.Mappings);
                break;
            }

            return data;
        }

        private static string ReadStringValue(string section, string key, string defaultValue, string fullIniPath)
        {
            int bufferSize = 1024;
            while (bufferSize <= 32768)
            {
                char[] buffer = new char[bufferSize];
                uint charsRead = GetPrivateProfileStringW(
                    section,
                    key,
                    defaultValue ?? string.Empty,
                    buffer,
                    (uint)buffer.Length,
                    fullIniPath);

                if (charsRead == buffer.Length - 1)
                {
                    bufferSize *= 2;
                    continue;
                }

                return new string(buffer, 0, (int)charsRead).Trim();
            }

            return defaultValue ?? string.Empty;
        }

        private static void ParseMappingSectionBuffer(char[] buffer, int length, List<ComMappingRule> targetList)
        {
            var seenOldComs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            int start = 0;

            for (int i = 0; i <= length; i++)
            {
                if (i == length || buffer[i] == '\0')
                {
                    if (i > start)
                    {
                        string entry = new string(buffer, start, i - start).Trim();
                        if (!entry.StartsWith(";", StringComparison.Ordinal) &&
                            !entry.StartsWith("#", StringComparison.Ordinal))
                        {
                            int eqIndex = entry.IndexOf('=');
                            if (eqIndex > 0)
                            {
                                string rawOld = entry.Substring(0, eqIndex).Trim();
                                string rawNew = entry.Substring(eqIndex + 1).Trim();

                                if (ComMappingRule.TryNormalizeComName(rawOld, out string normOld) &&
                                    ComMappingRule.TryNormalizeComName(rawNew, out string normNew) &&
                                    seenOldComs.Add(normOld))
                                {
                                    targetList.Add(new ComMappingRule(normOld, normNew));
                                }
                            }
                        }
                    }
                    start = i + 1;
                }
            }
        }
    }
}
