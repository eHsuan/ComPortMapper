using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Windows.Forms;

namespace ComRedirectUI
{
    public partial class MainForm : Form
    {
        private readonly string _baseDir;
        private readonly string _iniPath;
        private readonly string _dllPath;
        private readonly string _logsDir;
        private Icon _appIcon;

        public MainForm()
        {
            InitializeComponent();
            ApplyWindowTitleWithVersion();
            ApplyWindowIcon();

            _baseDir = AppContext.BaseDirectory;
            _iniPath = Path.Combine(_baseDir, "com_map.ini");
            _dllPath = Path.Combine(_baseDir, "ComRedirect.dll");
            _logsDir = Path.Combine(_baseDir, "logs");
        }

        private void ApplyWindowIcon()
        {
            try
            {
                using (Stream iconStream = typeof(MainForm).Assembly.GetManifestResourceStream("ComRedirectUI.ComPortMapper.ico"))
                {
                    if (iconStream != null)
                    {
                        _appIcon = new Icon(iconStream);
                        Icon = _appIcon;
                    }
                }
            }
            catch
            {
                // 圖示載入失敗時保留預設圖示，不影響主程式運作
            }
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            base.OnFormClosed(e);
            if (_appIcon != null)
            {
                _appIcon.Dispose();
                _appIcon = null;
            }
        }

        private void ApplyWindowTitleWithVersion()
        {
            Assembly asm = typeof(MainForm).Assembly;
            string productName = asm.GetCustomAttribute<AssemblyProductAttribute>()?.Product;
            if (string.IsNullOrWhiteSpace(productName))
            {
                productName = "ComPortMapper";
            }

            string version = asm.GetCustomAttribute<AssemblyInformationalVersionAttribute>()?.InformationalVersion;
            if (!string.IsNullOrWhiteSpace(version))
            {
                int plusIdx = version.IndexOf('+');
                if (plusIdx > 0)
                {
                    version = version.Substring(0, plusIdx);
                }
            }
            else
            {
                version = asm.GetCustomAttribute<AssemblyFileVersionAttribute>()?.Version
                          ?? asm.GetName().Version?.ToString()
                          ?? "1.0.0";
            }

            Text = $"{productName} v{version}";
        }

        private void MainForm_Load(object sender, EventArgs e)
        {
            PopulateOldComPresets();
            RefreshDetectedComPorts();
            LoadConfigurationFromIni();
        }

        private void PopulateOldComPresets()
        {
            cboOldCom.Items.Clear();
            for (int i = 1; i <= 16; i++)
            {
                cboOldCom.Items.Add("COM" + i);
            }
            cboOldCom.SelectedIndex = 0;
        }

        private void RefreshDetectedComPorts()
        {
            string previousNewSelection = cboNewCom.Text;

            ComScanResult scanResult = ComPortScanner.ScanAvailablePorts();
            lstDetectedPorts.Items.Clear();
            cboNewCom.Items.Clear();

            foreach (DetectedComPort port in scanResult.Ports)
            {
                lstDetectedPorts.Items.Add(port);
                cboNewCom.Items.Add(port);
            }

            lblScanStatus.Text = scanResult.DiagnosticMessage;
            tsslStatus.Text = scanResult.DiagnosticMessage;

            if (!string.IsNullOrWhiteSpace(previousNewSelection))
            {
                cboNewCom.Text = previousNewSelection;
            }
            else if (cboNewCom.Items.Count > 0)
            {
                cboNewCom.SelectedIndex = 0;
            }
        }

        private void LoadConfigurationFromIni()
        {
            try
            {
                if (!File.Exists(_iniPath))
                {
                    tsslStatus.Text = "尚未建立 com_map.ini，請設定目標設備程式與 COM Port 對應規則。";
                    return;
                }

                AppConfigData config = IniHelper.LoadConfig(_iniPath);
                txtTargetExe.Text = config.TargetExePath;
                chkMinimizeOnLaunch.Checked = config.MinimizeOnLaunch;

                dgvMappings.Rows.Clear();
                foreach (ComMappingRule rule in config.Mappings)
                {
                    dgvMappings.Rows.Add(rule.OldCom, rule.NewCom);
                }

                tsslStatus.Text = $"已自動載入上次設定（共 {config.Mappings.Count} 組 COM 對應規則）。";
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    this,
                    $"讀取設定檔 com_map.ini 時發生錯誤：\r\n{ex.Message}",
                    "讀取設定失敗",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Warning);
            }
        }

        private void btnBrowseExe_Click(object sender, EventArgs e)
        {
            using (var dialog = new OpenFileDialog())
            {
                dialog.Title = "選擇目標 32 位元 (x86) 設備程式";
                dialog.Filter = "應用程式 (*.exe)|*.exe|所有檔案 (*.*)|*.*";
                dialog.CheckFileExists = true;

                if (!string.IsNullOrWhiteSpace(txtTargetExe.Text))
                {
                    try
                    {
                        string currentDir = Path.GetDirectoryName(txtTargetExe.Text.Trim());
                        if (!string.IsNullOrEmpty(currentDir) && Directory.Exists(currentDir))
                        {
                            dialog.InitialDirectory = currentDir;
                        }
                    }
                    catch
                    {
                        // 忽略無效歷史路徑
                    }
                }

                if (dialog.ShowDialog(this) == DialogResult.OK)
                {
                    txtTargetExe.Text = dialog.FileName;
                }
            }
        }

        private void btnRefreshPorts_Click(object sender, EventArgs e)
        {
            RefreshDetectedComPorts();
        }

        private void lstDetectedPorts_DoubleClick(object sender, EventArgs e)
        {
            if (lstDetectedPorts.SelectedItem is DetectedComPort selectedPort)
            {
                cboNewCom.Text = selectedPort.PortName;
                tsslStatus.Text = $"已將「新 COM」帶入為 {selectedPort.PortName}。";
            }
        }

        private void btnAddMapping_Click(object sender, EventArgs e)
        {
            dgvMappings.EndEdit();

            if (!ComMappingRule.TryNormalizeComName(cboOldCom.Text, out string normOld))
            {
                MessageBox.Show(
                    this,
                    "請輸入或選擇有效的「舊 COM」埠號（例如 COM14），不可為空白或無效格式。",
                    "防呆檢查",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Warning);
                cboOldCom.Focus();
                return;
            }

            if (!ComMappingRule.TryNormalizeComName(cboNewCom.Text, out string normNew))
            {
                MessageBox.Show(
                    this,
                    "請輸入或選擇有效的「新 COM」埠號（例如 COM25），不可為空白或無效格式。",
                    "防呆檢查",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Warning);
                cboNewCom.Focus();
                return;
            }

            // 檢查表格中是否已存在相同的舊 COM
            for (int i = 0; i < dgvMappings.Rows.Count; i++)
            {
                string existingOldRaw = Convert.ToString(dgvMappings.Rows[i].Cells[colOldCom.Index].Value);
                if (ComMappingRule.TryNormalizeComName(existingOldRaw, out string existingOld) &&
                    string.Equals(existingOld, normOld, StringComparison.OrdinalIgnoreCase))
                {
                    dgvMappings.ClearSelection();
                    dgvMappings.Rows[i].Selected = true;
                    dgvMappings.CurrentCell = dgvMappings.Rows[i].Cells[colOldCom.Index];

                    MessageBox.Show(
                        this,
                        $"對應表中第 {i + 1} 列已經設定過舊 COM「{normOld}」！\r\n不可重複設定相同的舊 COM，若要變更請直接修改該列。",
                        "重複設定防呆",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return;
                }
            }

            int rowIndex = dgvMappings.Rows.Add(normOld, normNew);
            dgvMappings.ClearSelection();
            dgvMappings.Rows[rowIndex].Selected = true;
            tsslStatus.Text = $"已新增對應規則：{normOld} => {normNew}";
        }

        private void btnAddBlankRow_Click(object sender, EventArgs e)
        {
            dgvMappings.EndEdit();
            int rowIndex = dgvMappings.Rows.Add(string.Empty, string.Empty);
            dgvMappings.ClearSelection();
            dgvMappings.CurrentCell = dgvMappings.Rows[rowIndex].Cells[colOldCom.Index];
            dgvMappings.BeginEdit(true);
        }

        private void btnDeleteMapping_Click(object sender, EventArgs e)
        {
            dgvMappings.EndEdit();

            if (dgvMappings.SelectedRows.Count == 0 && dgvMappings.CurrentRow != null)
            {
                dgvMappings.Rows.Remove(dgvMappings.CurrentRow);
                tsslStatus.Text = "已刪除選取的對應規則。";
                return;
            }

            if (dgvMappings.SelectedRows.Count == 0)
            {
                MessageBox.Show(
                    this,
                    "請先在表格中選取要刪除的對應列。",
                    "提示",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Information);
                return;
            }

            var rowsToRemove = new List<DataGridViewRow>();
            foreach (DataGridViewRow row in dgvMappings.SelectedRows)
            {
                if (!row.IsNewRow)
                {
                    rowsToRemove.Add(row);
                }
            }

            foreach (DataGridViewRow row in rowsToRemove)
            {
                dgvMappings.Rows.Remove(row);
            }

            tsslStatus.Text = $"已刪除 {rowsToRemove.Count} 組對應規則。";
        }

        private void dgvMappings_CellEndEdit(object sender, DataGridViewCellEventArgs e)
        {
            if (e.RowIndex < 0 || e.ColumnIndex < 0)
            {
                return;
            }

            DataGridViewCell cell = dgvMappings.Rows[e.RowIndex].Cells[e.ColumnIndex];
            string rawText = Convert.ToString(cell.Value);
            if (ComMappingRule.TryNormalizeComName(rawText, out string normalized))
            {
                cell.Value = normalized;
            }
        }

        /// <summary>
        /// 執行完整對應表防呆檢查：禁止空白值、驗證合法 COM 編號格式、禁止重複的舊 COM。
        /// </summary>
        private bool TryValidateAndCollectMappings(out List<ComMappingRule> validRules)
        {
            dgvMappings.EndEdit();
            validRules = new List<ComMappingRule>();
            var seenOldComs = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);

            for (int i = 0; i < dgvMappings.Rows.Count; i++)
            {
                DataGridViewRow row = dgvMappings.Rows[i];
                if (row.IsNewRow)
                {
                    continue;
                }

                string rawOld = Convert.ToString(row.Cells[colOldCom.Index].Value)?.Trim() ?? string.Empty;
                string rawNew = Convert.ToString(row.Cells[colNewCom.Index].Value)?.Trim() ?? string.Empty;

                if (string.IsNullOrEmpty(rawOld))
                {
                    FocusGridCell(i, colOldCom.Index);
                    MessageBox.Show(
                        this,
                        $"對應表第 {i + 1} 列的「舊 COM」不可為空白！\r\n請輸入有效的 COM 埠號（如 COM14）或刪除該空白列。",
                        "防呆檢查未通過",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return false;
                }

                if (string.IsNullOrEmpty(rawNew))
                {
                    FocusGridCell(i, colNewCom.Index);
                    MessageBox.Show(
                        this,
                        $"對應表第 {i + 1} 列的「新 COM」不可為空白！\r\n請輸入有效的 COM 埠號（如 COM25）或刪除該空白列。",
                        "防呆檢查未通過",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return false;
                }

                if (!ComMappingRule.TryNormalizeComName(rawOld, out string normOld))
                {
                    FocusGridCell(i, colOldCom.Index);
                    MessageBox.Show(
                        this,
                        $"對應表第 {i + 1} 列的舊 COM「{rawOld}」格式不正確！\r\n請輸入如 COM1 ~ COM16 的標準格式。",
                        "格式錯誤",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return false;
                }

                if (!ComMappingRule.TryNormalizeComName(rawNew, out string normNew))
                {
                    FocusGridCell(i, colNewCom.Index);
                    MessageBox.Show(
                        this,
                        $"對應表第 {i + 1} 列的新 COM「{rawNew}」格式不正確！\r\n請輸入如 COM25 的標準格式。",
                        "格式錯誤",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return false;
                }

                if (seenOldComs.TryGetValue(normOld, out int firstRowIndex))
                {
                    FocusGridCell(i, colOldCom.Index);
                    MessageBox.Show(
                        this,
                        $"對應表第 {i + 1} 列與第 {firstRowIndex + 1} 列重複設定了相同的舊 COM「{normOld}」！\r\n每個舊 COM 只能對應到一個新 COM，請修正或刪除重複列。",
                        "重複設定防呆",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Warning);
                    return false;
                }

                // 同步回填正規化後的大寫字串至表格顯示
                row.Cells[colOldCom.Index].Value = normOld;
                row.Cells[colNewCom.Index].Value = normNew;

                seenOldComs[normOld] = i;
                validRules.Add(new ComMappingRule(normOld, normNew));
            }

            return true;
        }

        private void FocusGridCell(int rowIndex, int columnIndex)
        {
            dgvMappings.ClearSelection();
            dgvMappings.Rows[rowIndex].Selected = true;
            dgvMappings.CurrentCell = dgvMappings.Rows[rowIndex].Cells[columnIndex];
            dgvMappings.Focus();
        }

        private bool SaveCurrentSettingsToIni(out AppConfigData savedConfig)
        {
            savedConfig = null;
            if (!TryValidateAndCollectMappings(out List<ComMappingRule> validRules))
            {
                return false;
            }

            var config = new AppConfigData
            {
                TargetExePath = txtTargetExe.Text.Trim(),
                MinimizeOnLaunch = chkMinimizeOnLaunch.Checked
            };
            config.Mappings.AddRange(validRules);

            try
            {
                IniHelper.SaveConfig(_iniPath, config);
                savedConfig = config;
                tsslStatus.Text = $"設定已儲存至 com_map.ini（共 {validRules.Count} 組對應規則）。";
                return true;
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    this,
                    $"儲存設定檔 com_map.ini 失敗：\r\n{ex.Message}",
                    "儲存失敗",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error);
                return false;
            }
        }

        private void btnSaveConfig_Click(object sender, EventArgs e)
        {
            if (SaveCurrentSettingsToIni(out _))
            {
                MessageBox.Show(
                    this,
                    $"設定已成功儲存至：\r\n{_iniPath}",
                    "儲存完成",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Information);
            }
        }

        private void btnOpenLog_Click(object sender, EventArgs e)
        {
            string todayLogPath = Path.Combine(_logsDir, DateTime.Now.ToString("dd") + ".log");
            if (File.Exists(todayLogPath))
            {
                try
                {
                    Process.Start(new ProcessStartInfo
                    {
                        FileName = "notepad.exe",
                        Arguments = "\"" + todayLogPath + "\"",
                        UseShellExecute = true
                    });
                }
                catch (Exception ex)
                {
                    MessageBox.Show(
                        this,
                        $"無法開啟記事本檢視今日 Log 檔：\r\n{ex.Message}",
                        "開啟失敗",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Error);
                }
                return;
            }

            // 若今日尚無紀錄但 logs 資料夾內已有其他日期的循環紀錄檔，開啟 logs 資料夾方便檢視
            if (Directory.Exists(_logsDir) && Directory.GetFiles(_logsDir, "*.log").Length > 0)
            {
                MessageBox.Show(
                    this,
                    $"今日 ({DateTime.Now:MM/dd}) 尚未產生新的紀錄檔：\r\n{todayLogPath}\r\n\r\n即將為您開啟 logs 資料夾以檢視既有歷史紀錄。",
                    "開啟 logs 資料夾",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Information);
                try
                {
                    Process.Start(new ProcessStartInfo
                    {
                        FileName = "explorer.exe",
                        Arguments = "\"" + _logsDir + "\"",
                        UseShellExecute = true
                    });
                }
                catch (Exception ex)
                {
                    MessageBox.Show(
                        this,
                        $"無法開啟 logs 資料夾：\r\n{ex.Message}",
                        "開啟失敗",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Error);
                }
                return;
            }

            MessageBox.Show(
                this,
                $"目前尚未產生今日的除錯紀錄檔：\r\n{todayLogPath}\r\n\r\n請先點擊「啟動設備程式」，ComRedirect.dll 載入後即會自動建立此檔案。",
                "尚無 Log 檔案",
                MessageBoxButtons.OK,
                MessageBoxIcon.Information);
        }

        private void btnLaunch_Click(object sender, EventArgs e)
        {
            string targetExe = txtTargetExe.Text.Trim();
            if (string.IsNullOrEmpty(targetExe))
            {
                MessageBox.Show(
                    this,
                    "請先選擇目標 32 位元設備程式 (.exe)！",
                    "尚未選擇設備程式",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Warning);
                btnBrowseExe.Focus();
                return;
            }

            if (!File.Exists(targetExe))
            {
                MessageBox.Show(
                    this,
                    $"找不到指定的目標設備程式檔案，請確認路徑是否正確：\r\n{targetExe}",
                    "檔案不存在",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error);
                txtTargetExe.Focus();
                return;
            }

            // 1. 先通過防呆檢查並自動儲存 com_map.ini
            if (!SaveCurrentSettingsToIni(out _))
            {
                return;
            }

            // 2. 執行 CREATE_SUSPENDED 啟動與遠端注入 ComRedirect.dll
            btnLaunch.Enabled = false;
            Cursor = Cursors.WaitCursor;
            try
            {
                InjectionResult result = ProcessInjector.LaunchAndInject(targetExe, _dllPath);
                if (!result.Success)
                {
                    tsslStatus.Text = "啟動或注入設備程式失敗。";
                    MessageBox.Show(
                        this,
                        $"啟動或注入 ComRedirect.dll 時發生錯誤：\r\n\r\n{result.ErrorMessage}",
                        "啟動失敗",
                        MessageBoxButtons.OK,
                        MessageBoxIcon.Error);
                    return;
                }

                tsslStatus.Text = $"設備程式已成功啟動並完成 COM 攔截注入！(PID={result.ProcessId})";

                if (chkMinimizeOnLaunch.Checked)
                {
                    WindowState = FormWindowState.Minimized;
                }
            }
            finally
            {
                Cursor = Cursors.Default;
                btnLaunch.Enabled = true;
            }
        }
    }
}
