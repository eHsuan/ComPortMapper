using System;
using System.Text.RegularExpressions;

namespace ComRedirectUI
{
    /// <summary>
    /// 代表單筆 COM Port 轉向對應規則（例如 COM14 -> COM25）
    /// </summary>
    public sealed class ComMappingRule
    {
        private static readonly Regex StrictComRegex = new Regex(
            @"^(?:\\\\\.\\)?COM([1-9]\d{0,4})$",
            RegexOptions.IgnoreCase | RegexOptions.Compiled);

        private static readonly Regex EmbeddedComRegex = new Regex(
            @"\((COM[1-9]\d{0,4})\)",
            RegexOptions.IgnoreCase | RegexOptions.Compiled);

        public string OldCom { get; set; }
        public string NewCom { get; set; }

        public ComMappingRule()
        {
        }

        public ComMappingRule(string oldCom, string newCom)
        {
            OldCom = oldCom;
            NewCom = newCom;
        }

        /// <summary>
        /// 嘗試將使用者輸入或下拉選單顯示字串（如 "com14"、"\\.\COM25" 或 "USB Serial Port (COM25)"）
        /// 正規化為標準大寫格式 "COMxx"。若格式不合法則回傳 false。
        /// </summary>
        public static bool TryNormalizeComName(string rawInput, out string normalizedCom)
        {
            normalizedCom = string.Empty;
            if (string.IsNullOrWhiteSpace(rawInput))
            {
                return false;
            }

            string trimmed = rawInput.Trim();

            Match directMatch = StrictComRegex.Match(trimmed);
            if (directMatch.Success)
            {
                normalizedCom = "COM" + directMatch.Groups[1].Value;
                return true;
            }

            // 相容從完整裝置名稱選取的字串，例如 "USB Serial Port (COM25)"
            Match embeddedMatch = EmbeddedComRegex.Match(trimmed);
            if (embeddedMatch.Success)
            {
                normalizedCom = embeddedMatch.Groups[1].Value.ToUpperInvariant();
                return true;
            }

            return false;
        }

        /// <summary>
        /// 擷取 COM 編號數值供自然排序使用（如 "COM25" -> 25）
        /// </summary>
        public static int ExtractPortNumber(string comName)
        {
            if (TryNormalizeComName(comName, out string normalized) &&
                int.TryParse(normalized.Substring(3), out int portNumber))
            {
                return portNumber;
            }
            return int.MaxValue;
        }
    }
}
