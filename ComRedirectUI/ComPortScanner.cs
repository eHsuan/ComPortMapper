using System;
using System.Collections.Generic;
using System.IO.Ports;
using System.Linq;
using System.Management;
using System.Text.RegularExpressions;

namespace ComRedirectUI
{
    /// <summary>
    /// 代表系統偵測到的單一序列埠資訊
    /// </summary>
    public sealed class DetectedComPort
    {
        /// <summary>標準埠名，如 "COM25"</summary>
        public string PortName { get; }

        /// <summary>完整顯示名稱，如 "USB Serial Port (COM25)" 或退回模式下的 "COM25"</summary>
        public string DisplayName { get; }

        public DetectedComPort(string portName, string displayName)
        {
            PortName = portName;
            DisplayName = displayName;
        }

        public override string ToString()
        {
            return DisplayName;
        }
    }

    /// <summary>
    /// COM Port 掃描結果封裝
    /// </summary>
    public sealed class ComScanResult
    {
        public IReadOnlyList<DetectedComPort> Ports { get; }
        public bool UsedFallback { get; }
        public string DiagnosticMessage { get; }

        public ComScanResult(IReadOnlyList<DetectedComPort> ports, bool usedFallback, string diagnosticMessage)
        {
            Ports = ports;
            UsedFallback = usedFallback;
            DiagnosticMessage = diagnosticMessage;
        }
    }

    /// <summary>
    /// 負責掃描本機可用 COM Port：優先嘗試 WMI (Win32_PnPEntity) 取得完整硬體裝置名稱；
    /// 若無權限或環境異常導致 WMI 失敗，自動安全退回 SerialPort.GetPortNames()，確保絕不閃退。
    /// </summary>
    public static class ComPortScanner
    {
        private static readonly Regex PnpComNameRegex = new Regex(
            @"\((COM[1-9]\d{0,4})\)",
            RegexOptions.IgnoreCase | RegexOptions.Compiled);

        public static ComScanResult ScanAvailablePorts()
        {
            var portDict = new Dictionary<string, DetectedComPort>(StringComparer.OrdinalIgnoreCase);
            bool wmiFailed = false;
            string wmiErrorDetail = string.Empty;

            // 第一層：優先嘗試透過 WMI Win32_PnPEntity 查詢完整裝置名稱
            try
            {
                using (var searcher = new ManagementObjectSearcher(
                    @"root\CIMV2",
                    "SELECT Name FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'"))
                using (ManagementObjectCollection results = searcher.Get())
                {
                    foreach (ManagementBaseObject obj in results)
                    {
                        try
                        {
                            string fullName = obj["Name"] as string;
                            if (string.IsNullOrWhiteSpace(fullName))
                            {
                                continue;
                            }

                            Match match = PnpComNameRegex.Match(fullName);
                            if (match.Success)
                            {
                                string portName = match.Groups[1].Value.ToUpperInvariant();
                                portDict[portName] = new DetectedComPort(portName, fullName.Trim());
                            }
                        }
                        finally
                        {
                            obj.Dispose();
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                wmiFailed = true;
                wmiErrorDetail = (ex.Message ?? string.Empty).Replace("\r", " ").Replace("\n", " ").Trim();
            }

            // 第二層：無論 WMI 成功與否，皆以 SerialPort.GetPortNames() 作為保底退回與補齊機制
            // （若 WMI 失敗則完全依賴此清單；若 WMI 成功亦可補齊非 PnP 虛擬序列埠）
            try
            {
                string[] basicPorts = SerialPort.GetPortNames();
                if (basicPorts != null)
                {
                    foreach (string rawPort in basicPorts)
                    {
                        if (ComMappingRule.TryNormalizeComName(rawPort, out string normalizedPort))
                        {
                            if (!portDict.ContainsKey(normalizedPort))
                            {
                                portDict[normalizedPort] = new DetectedComPort(normalizedPort, normalizedPort);
                            }
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                if (wmiFailed)
                {
                    return new ComScanResult(
                        Array.Empty<DetectedComPort>(),
                        usedFallback: true,
                        diagnosticMessage: $"WMI 與 SerialPort 列舉皆無法存取：{ex.Message}");
                }
            }

            List<DetectedComPort> sortedPorts = portDict.Values
                .OrderBy(p => ComMappingRule.ExtractPortNumber(p.PortName))
                .ThenBy(p => p.PortName, StringComparer.OrdinalIgnoreCase)
                .ToList();

            string statusMsg = wmiFailed
                ? $"已偵測到 {sortedPorts.Count} 個 COM Port（WMI 無法使用，已自動退回基本清單模式：{wmiErrorDetail}）"
                : $"已偵測到 {sortedPorts.Count} 個可用 COM Port（WMI 完整裝置名稱模式）";

            return new ComScanResult(sortedPorts, wmiFailed, statusMsg);
        }
    }
}
