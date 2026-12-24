namespace ComRedirectUI
{
    partial class MainForm
    {
        private System.ComponentModel.IContainer components = null;

        private System.Windows.Forms.GroupBox grpTarget;
        private System.Windows.Forms.Label lblTargetExe;
        private System.Windows.Forms.TextBox txtTargetExe;
        private System.Windows.Forms.Button btnBrowseExe;
        private System.Windows.Forms.Label lblChildTargets;
        private System.Windows.Forms.TextBox txtChildTargets;
        private System.Windows.Forms.Label lblChildTargetsHint;

        private System.Windows.Forms.GroupBox grpScan;
        private System.Windows.Forms.ListBox lstDetectedPorts;
        private System.Windows.Forms.Button btnRefreshPorts;
        private System.Windows.Forms.Label lblScanStatus;

        private System.Windows.Forms.GroupBox grpMappings;
        private System.Windows.Forms.FlowLayoutPanel flpMappingBar;
        private System.Windows.Forms.Label lblOldCom;
        private System.Windows.Forms.ComboBox cboOldCom;
        private System.Windows.Forms.Label lblArrow;
        private System.Windows.Forms.Label lblNewCom;
        private System.Windows.Forms.ComboBox cboNewCom;
        private System.Windows.Forms.Button btnAddMapping;
        private System.Windows.Forms.Button btnAddBlankRow;
        private System.Windows.Forms.Button btnDeleteMapping;
        private System.Windows.Forms.DataGridView dgvMappings;
        private System.Windows.Forms.DataGridViewTextBoxColumn colOldCom;
        private System.Windows.Forms.DataGridViewTextBoxColumn colNewCom;

        private System.Windows.Forms.CheckBox chkMinimizeOnLaunch;
        private System.Windows.Forms.Button btnSaveConfig;
        private System.Windows.Forms.Button btnOpenLog;
        private System.Windows.Forms.Button btnLaunch;
        private System.Windows.Forms.StatusStrip statusStripMain;
        private System.Windows.Forms.ToolStripStatusLabel tsslStatus;

        protected override void Dispose(bool disposing)
        {
            if (disposing && (components != null))
            {
                components.Dispose();
            }
            base.Dispose(disposing);
        }

        #region Windows Form Designer generated code

        private void InitializeComponent()
        {
            System.Windows.Forms.DataGridViewCellStyle headerStyle = new System.Windows.Forms.DataGridViewCellStyle();
            this.grpTarget = new System.Windows.Forms.GroupBox();
            this.lblTargetExe = new System.Windows.Forms.Label();
            this.txtTargetExe = new System.Windows.Forms.TextBox();
            this.btnBrowseExe = new System.Windows.Forms.Button();
            this.lblChildTargets = new System.Windows.Forms.Label();
            this.txtChildTargets = new System.Windows.Forms.TextBox();
            this.lblChildTargetsHint = new System.Windows.Forms.Label();
            this.grpScan = new System.Windows.Forms.GroupBox();
            this.lstDetectedPorts = new System.Windows.Forms.ListBox();
            this.btnRefreshPorts = new System.Windows.Forms.Button();
            this.lblScanStatus = new System.Windows.Forms.Label();
            this.grpMappings = new System.Windows.Forms.GroupBox();
            this.flpMappingBar = new System.Windows.Forms.FlowLayoutPanel();
            this.lblOldCom = new System.Windows.Forms.Label();
            this.cboOldCom = new System.Windows.Forms.ComboBox();
            this.lblArrow = new System.Windows.Forms.Label();
            this.lblNewCom = new System.Windows.Forms.Label();
            this.cboNewCom = new System.Windows.Forms.ComboBox();
            this.btnAddMapping = new System.Windows.Forms.Button();
            this.btnAddBlankRow = new System.Windows.Forms.Button();
            this.btnDeleteMapping = new System.Windows.Forms.Button();
            this.dgvMappings = new System.Windows.Forms.DataGridView();
            this.colOldCom = new System.Windows.Forms.DataGridViewTextBoxColumn();
            this.colNewCom = new System.Windows.Forms.DataGridViewTextBoxColumn();
            this.chkMinimizeOnLaunch = new System.Windows.Forms.CheckBox();
            this.btnSaveConfig = new System.Windows.Forms.Button();
            this.btnOpenLog = new System.Windows.Forms.Button();
            this.btnLaunch = new System.Windows.Forms.Button();
            this.statusStripMain = new System.Windows.Forms.StatusStrip();
            this.tsslStatus = new System.Windows.Forms.ToolStripStatusLabel();
            this.grpTarget.SuspendLayout();
            this.grpScan.SuspendLayout();
            this.grpMappings.SuspendLayout();
            this.flpMappingBar.SuspendLayout();
            ((System.ComponentModel.ISupportInitialize)(this.dgvMappings)).BeginInit();
            this.statusStripMain.SuspendLayout();
            this.SuspendLayout();
            // 
            // grpTarget
            // 
            this.grpTarget.Anchor = ((System.Windows.Forms.AnchorStyles)(((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.grpTarget.Controls.Add(this.lblTargetExe);
            this.grpTarget.Controls.Add(this.txtTargetExe);
            this.grpTarget.Controls.Add(this.btnBrowseExe);
            this.grpTarget.Controls.Add(this.lblChildTargets);
            this.grpTarget.Controls.Add(this.txtChildTargets);
            this.grpTarget.Controls.Add(this.lblChildTargetsHint);
            this.grpTarget.Location = new System.Drawing.Point(14, 12);
            this.grpTarget.Name = "grpTarget";
            this.grpTarget.Size = new System.Drawing.Size(792, 106);
            this.grpTarget.TabIndex = 0;
            this.grpTarget.TabStop = false;
            this.grpTarget.Text = "1. 目標 32 位元 (x86) 設備程式";
            // 
            // lblTargetExe
            // 
            this.lblTargetExe.AutoSize = true;
            this.lblTargetExe.Location = new System.Drawing.Point(14, 30);
            this.lblTargetExe.Name = "lblTargetExe";
            this.lblTargetExe.Size = new System.Drawing.Size(80, 16);
            this.lblTargetExe.TabIndex = 0;
            this.lblTargetExe.Text = "執行檔路徑：";
            // 
            // txtTargetExe
            // 
            this.txtTargetExe.Anchor = ((System.Windows.Forms.AnchorStyles)(((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.txtTargetExe.Location = new System.Drawing.Point(106, 27);
            this.txtTargetExe.Name = "txtTargetExe";
            this.txtTargetExe.Size = new System.Drawing.Size(576, 24);
            this.txtTargetExe.TabIndex = 1;
            // 
            // btnBrowseExe
            // 
            this.btnBrowseExe.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Right)));
            this.btnBrowseExe.Location = new System.Drawing.Point(690, 24);
            this.btnBrowseExe.Name = "btnBrowseExe";
            this.btnBrowseExe.Size = new System.Drawing.Size(88, 30);
            this.btnBrowseExe.TabIndex = 2;
            this.btnBrowseExe.Text = "瀏覽...";
            this.btnBrowseExe.UseVisualStyleBackColor = true;
            this.btnBrowseExe.Click += new System.EventHandler(this.btnBrowseExe_Click);
            // 
            // lblChildTargets
            // 
            this.lblChildTargets.AutoSize = true;
            this.lblChildTargets.Location = new System.Drawing.Point(14, 68);
            this.lblChildTargets.Name = "lblChildTargets";
            this.lblChildTargets.Size = new System.Drawing.Size(80, 16);
            this.lblChildTargets.TabIndex = 3;
            this.lblChildTargets.Text = "子程式追蹤：";
            // 
            // txtChildTargets
            // 
            this.txtChildTargets.Location = new System.Drawing.Point(106, 65);
            this.txtChildTargets.Name = "txtChildTargets";
            this.txtChildTargets.Size = new System.Drawing.Size(270, 24);
            this.txtChildTargets.TabIndex = 4;
            this.txtChildTargets.Text = "gpd4303s";
            // 
            // lblChildTargetsHint
            // 
            this.lblChildTargetsHint.AutoSize = true;
            this.lblChildTargetsHint.ForeColor = System.Drawing.Color.DimGray;
            this.lblChildTargetsHint.Location = new System.Drawing.Point(386, 68);
            this.lblChildTargetsHint.Name = "lblChildTargetsHint";
            this.lblChildTargetsHint.Size = new System.Drawing.Size(344, 16);
            this.lblChildTargetsHint.TabIndex = 5;
            this.lblChildTargetsHint.Text = "逗號分隔關鍵字（如 gpd4303s,putty）；留空則不追蹤子處理序";
            // 
            // grpScan
            // 
            this.grpScan.Anchor = ((System.Windows.Forms.AnchorStyles)(((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.grpScan.Controls.Add(this.lstDetectedPorts);
            this.grpScan.Controls.Add(this.btnRefreshPorts);
            this.grpScan.Controls.Add(this.lblScanStatus);
            this.grpScan.Location = new System.Drawing.Point(14, 126);
            this.grpScan.Name = "grpScan";
            this.grpScan.Size = new System.Drawing.Size(792, 134);
            this.grpScan.TabIndex = 1;
            this.grpScan.TabStop = false;
            this.grpScan.Text = "2. 目前電腦偵測到的可用 COM Port（點兩下項目可自動帶入下方「新 COM」）";
            // 
            // lstDetectedPorts
            // 
            this.lstDetectedPorts.Anchor = ((System.Windows.Forms.AnchorStyles)(((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.lstDetectedPorts.FormattingEnabled = true;
            this.lstDetectedPorts.ItemHeight = 16;
            this.lstDetectedPorts.Location = new System.Drawing.Point(16, 24);
            this.lstDetectedPorts.Name = "lstDetectedPorts";
            this.lstDetectedPorts.Size = new System.Drawing.Size(610, 84);
            this.lstDetectedPorts.TabIndex = 0;
            this.lstDetectedPorts.DoubleClick += new System.EventHandler(this.lstDetectedPorts_DoubleClick);
            // 
            // btnRefreshPorts
            // 
            this.btnRefreshPorts.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Right)));
            this.btnRefreshPorts.Location = new System.Drawing.Point(636, 24);
            this.btnRefreshPorts.Name = "btnRefreshPorts";
            this.btnRefreshPorts.Size = new System.Drawing.Size(142, 36);
            this.btnRefreshPorts.TabIndex = 1;
            this.btnRefreshPorts.Text = "重新整理 COM Port";
            this.btnRefreshPorts.UseVisualStyleBackColor = true;
            this.btnRefreshPorts.Click += new System.EventHandler(this.btnRefreshPorts_Click);
            // 
            // lblScanStatus
            // 
            this.lblScanStatus.AutoSize = true;
            this.lblScanStatus.ForeColor = System.Drawing.Color.DimGray;
            this.lblScanStatus.Location = new System.Drawing.Point(16, 112);
            this.lblScanStatus.Name = "lblScanStatus";
            this.lblScanStatus.Size = new System.Drawing.Size(101, 16);
            this.lblScanStatus.TabIndex = 2;
            this.lblScanStatus.Text = "尚未掃描序列埠";
            // 
            // grpMappings
            // 
            this.grpMappings.Anchor = ((System.Windows.Forms.AnchorStyles)((((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Bottom)
            | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.grpMappings.Controls.Add(this.flpMappingBar);
            this.grpMappings.Controls.Add(this.dgvMappings);
            this.grpMappings.Location = new System.Drawing.Point(14, 268);
            this.grpMappings.Name = "grpMappings";
            this.grpMappings.Size = new System.Drawing.Size(792, 266);
            this.grpMappings.TabIndex = 2;
            this.grpMappings.TabStop = false;
            this.grpMappings.Text = "3. COM Port 轉向對應設定表（可直接於下方表格雙擊修改，舊 COM 不可重複或空白）";
            // 
            // flpMappingBar
            // 
            this.flpMappingBar.Anchor = ((System.Windows.Forms.AnchorStyles)(((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.flpMappingBar.Controls.Add(this.lblOldCom);
            this.flpMappingBar.Controls.Add(this.cboOldCom);
            this.flpMappingBar.Controls.Add(this.lblArrow);
            this.flpMappingBar.Controls.Add(this.lblNewCom);
            this.flpMappingBar.Controls.Add(this.cboNewCom);
            this.flpMappingBar.Controls.Add(this.btnAddMapping);
            this.flpMappingBar.Controls.Add(this.btnAddBlankRow);
            this.flpMappingBar.Controls.Add(this.btnDeleteMapping);
            this.flpMappingBar.Location = new System.Drawing.Point(14, 24);
            this.flpMappingBar.Name = "flpMappingBar";
            this.flpMappingBar.Size = new System.Drawing.Size(764, 34);
            this.flpMappingBar.TabIndex = 0;
            this.flpMappingBar.WrapContents = false;
            // 
            // lblOldCom
            // 
            this.lblOldCom.AutoSize = true;
            this.lblOldCom.Location = new System.Drawing.Point(0, 7);
            this.lblOldCom.Margin = new System.Windows.Forms.Padding(0, 7, 4, 0);
            this.lblOldCom.Name = "lblOldCom";
            this.lblOldCom.Size = new System.Drawing.Size(60, 16);
            this.lblOldCom.TabIndex = 0;
            this.lblOldCom.Text = "舊 COM：";
            // 
            // cboOldCom
            // 
            this.cboOldCom.FormattingEnabled = true;
            this.cboOldCom.Location = new System.Drawing.Point(64, 3);
            this.cboOldCom.Margin = new System.Windows.Forms.Padding(0, 3, 8, 0);
            this.cboOldCom.Name = "cboOldCom";
            this.cboOldCom.Size = new System.Drawing.Size(88, 24);
            this.cboOldCom.TabIndex = 1;
            // 
            // lblArrow
            // 
            this.lblArrow.AutoSize = true;
            this.lblArrow.Location = new System.Drawing.Point(160, 7);
            this.lblArrow.Margin = new System.Windows.Forms.Padding(0, 7, 8, 0);
            this.lblArrow.Name = "lblArrow";
            this.lblArrow.Size = new System.Drawing.Size(24, 16);
            this.lblArrow.TabIndex = 2;
            this.lblArrow.Text = "=>";
            // 
            // lblNewCom
            // 
            this.lblNewCom.AutoSize = true;
            this.lblNewCom.Location = new System.Drawing.Point(192, 7);
            this.lblNewCom.Margin = new System.Windows.Forms.Padding(0, 7, 4, 0);
            this.lblNewCom.Name = "lblNewCom";
            this.lblNewCom.Size = new System.Drawing.Size(60, 16);
            this.lblNewCom.TabIndex = 3;
            this.lblNewCom.Text = "新 COM：";
            // 
            // cboNewCom
            // 
            this.cboNewCom.FormattingEnabled = true;
            this.cboNewCom.Location = new System.Drawing.Point(256, 3);
            this.cboNewCom.Margin = new System.Windows.Forms.Padding(0, 3, 10, 0);
            this.cboNewCom.Name = "cboNewCom";
            this.cboNewCom.Size = new System.Drawing.Size(184, 24);
            this.cboNewCom.TabIndex = 4;
            // 
            // btnAddMapping
            // 
            this.btnAddMapping.Location = new System.Drawing.Point(450, 1);
            this.btnAddMapping.Margin = new System.Windows.Forms.Padding(0, 1, 6, 0);
            this.btnAddMapping.Name = "btnAddMapping";
            this.btnAddMapping.Size = new System.Drawing.Size(86, 28);
            this.btnAddMapping.TabIndex = 5;
            this.btnAddMapping.Text = "新增對應";
            this.btnAddMapping.UseVisualStyleBackColor = true;
            this.btnAddMapping.Click += new System.EventHandler(this.btnAddMapping_Click);
            // 
            // btnAddBlankRow
            // 
            this.btnAddBlankRow.Location = new System.Drawing.Point(542, 1);
            this.btnAddBlankRow.Margin = new System.Windows.Forms.Padding(0, 1, 6, 0);
            this.btnAddBlankRow.Name = "btnAddBlankRow";
            this.btnAddBlankRow.Size = new System.Drawing.Size(92, 28);
            this.btnAddBlankRow.TabIndex = 6;
            this.btnAddBlankRow.Text = "新增空白列";
            this.btnAddBlankRow.UseVisualStyleBackColor = true;
            this.btnAddBlankRow.Click += new System.EventHandler(this.btnAddBlankRow_Click);
            // 
            // btnDeleteMapping
            // 
            this.btnDeleteMapping.Location = new System.Drawing.Point(640, 1);
            this.btnDeleteMapping.Margin = new System.Windows.Forms.Padding(0, 1, 0, 0);
            this.btnDeleteMapping.Name = "btnDeleteMapping";
            this.btnDeleteMapping.Size = new System.Drawing.Size(90, 28);
            this.btnDeleteMapping.TabIndex = 7;
            this.btnDeleteMapping.Text = "刪除選取列";
            this.btnDeleteMapping.UseVisualStyleBackColor = true;
            this.btnDeleteMapping.Click += new System.EventHandler(this.btnDeleteMapping_Click);
            // 
            // dgvMappings
            // 
            this.dgvMappings.AllowUserToAddRows = false;
            this.dgvMappings.AllowUserToResizeRows = false;
            this.dgvMappings.Anchor = ((System.Windows.Forms.AnchorStyles)((((System.Windows.Forms.AnchorStyles.Top | System.Windows.Forms.AnchorStyles.Bottom)
            | System.Windows.Forms.AnchorStyles.Left)
            | System.Windows.Forms.AnchorStyles.Right)));
            this.dgvMappings.AutoSizeColumnsMode = System.Windows.Forms.DataGridViewAutoSizeColumnsMode.Fill;
            this.dgvMappings.BackgroundColor = System.Drawing.SystemColors.Window;
            headerStyle.Alignment = System.Windows.Forms.DataGridViewContentAlignment.MiddleLeft;
            headerStyle.BackColor = System.Drawing.SystemColors.Control;
            headerStyle.Font = new System.Drawing.Font("Microsoft JhengHei UI", 9F, System.Drawing.FontStyle.Regular, System.Drawing.GraphicsUnit.Point, ((byte)(136)));
            headerStyle.ForeColor = System.Drawing.SystemColors.WindowText;
            headerStyle.SelectionBackColor = System.Drawing.SystemColors.Highlight;
            headerStyle.SelectionForeColor = System.Drawing.SystemColors.HighlightText;
            headerStyle.WrapMode = System.Windows.Forms.DataGridViewTriState.True;
            this.dgvMappings.ColumnHeadersDefaultCellStyle = headerStyle;
            this.dgvMappings.ColumnHeadersHeight = 30;
            this.dgvMappings.Columns.AddRange(new System.Windows.Forms.DataGridViewColumn[] {
            this.colOldCom,
            this.colNewCom});
            this.dgvMappings.Location = new System.Drawing.Point(16, 64);
            this.dgvMappings.MultiSelect = true;
            this.dgvMappings.Name = "dgvMappings";
            this.dgvMappings.RowHeadersWidth = 28;
            this.dgvMappings.RowTemplate.Height = 26;
            this.dgvMappings.SelectionMode = System.Windows.Forms.DataGridViewSelectionMode.FullRowSelect;
            this.dgvMappings.Size = new System.Drawing.Size(762, 188);
            this.dgvMappings.TabIndex = 8;
            this.dgvMappings.CellEndEdit += new System.Windows.Forms.DataGridViewCellEventHandler(this.dgvMappings_CellEndEdit);
            // 
            // colOldCom
            // 
            this.colOldCom.HeaderText = "舊 COM（設備程式要開的，例如 COM14）";
            this.colOldCom.Name = "colOldCom";
            // 
            // colNewCom
            // 
            this.colNewCom.HeaderText = "新 COM（實際硬體拿到的，例如 COM25）";
            this.colNewCom.Name = "colNewCom";
            // 
            // chkMinimizeOnLaunch
            // 
            this.chkMinimizeOnLaunch.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Bottom | System.Windows.Forms.AnchorStyles.Left)));
            this.chkMinimizeOnLaunch.AutoSize = true;
            this.chkMinimizeOnLaunch.Location = new System.Drawing.Point(18, 552);
            this.chkMinimizeOnLaunch.Name = "chkMinimizeOnLaunch";
            this.chkMinimizeOnLaunch.Size = new System.Drawing.Size(198, 20);
            this.chkMinimizeOnLaunch.TabIndex = 3;
            this.chkMinimizeOnLaunch.Text = "啟動成功後自動最小化本視窗";
            this.chkMinimizeOnLaunch.UseVisualStyleBackColor = true;
            // 
            // btnSaveConfig
            // 
            this.btnSaveConfig.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Bottom | System.Windows.Forms.AnchorStyles.Right)));
            this.btnSaveConfig.Location = new System.Drawing.Point(398, 543);
            this.btnSaveConfig.Name = "btnSaveConfig";
            this.btnSaveConfig.Size = new System.Drawing.Size(108, 38);
            this.btnSaveConfig.TabIndex = 4;
            this.btnSaveConfig.Text = "儲存設定";
            this.btnSaveConfig.UseVisualStyleBackColor = true;
            this.btnSaveConfig.Click += new System.EventHandler(this.btnSaveConfig_Click);
            // 
            // btnOpenLog
            // 
            this.btnOpenLog.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Bottom | System.Windows.Forms.AnchorStyles.Right)));
            this.btnOpenLog.Location = new System.Drawing.Point(514, 543);
            this.btnOpenLog.Name = "btnOpenLog";
            this.btnOpenLog.Size = new System.Drawing.Size(114, 38);
            this.btnOpenLog.TabIndex = 5;
            this.btnOpenLog.Text = "開啟 Logs";
            this.btnOpenLog.UseVisualStyleBackColor = true;
            this.btnOpenLog.Click += new System.EventHandler(this.btnOpenLog_Click);
            // 
            // btnLaunch
            // 
            this.btnLaunch.Anchor = ((System.Windows.Forms.AnchorStyles)((System.Windows.Forms.AnchorStyles.Bottom | System.Windows.Forms.AnchorStyles.Right)));
            this.btnLaunch.BackColor = System.Drawing.Color.FromArgb(((int)(((byte)(0)))), ((int)(((byte)(120)))), ((int)(((byte)(215)))));
            this.btnLaunch.FlatStyle = System.Windows.Forms.FlatStyle.Flat;
            this.btnLaunch.Font = new System.Drawing.Font("Microsoft JhengHei UI", 10F, System.Drawing.FontStyle.Bold, System.Drawing.GraphicsUnit.Point, ((byte)(136)));
            this.btnLaunch.ForeColor = System.Drawing.Color.White;
            this.btnLaunch.Location = new System.Drawing.Point(636, 543);
            this.btnLaunch.Name = "btnLaunch";
            this.btnLaunch.Size = new System.Drawing.Size(170, 38);
            this.btnLaunch.TabIndex = 6;
            this.btnLaunch.Text = "啟動設備程式";
            this.btnLaunch.UseVisualStyleBackColor = false;
            this.btnLaunch.Click += new System.EventHandler(this.btnLaunch_Click);
            // 
            // statusStripMain
            // 
            this.statusStripMain.Items.AddRange(new System.Windows.Forms.ToolStripItem[] {
            this.tsslStatus});
            this.statusStripMain.Location = new System.Drawing.Point(0, 591);
            this.statusStripMain.Name = "statusStripMain";
            this.statusStripMain.Size = new System.Drawing.Size(820, 22);
            this.statusStripMain.TabIndex = 7;
            this.statusStripMain.Text = "狀態列";
            // 
            // tsslStatus
            // 
            this.tsslStatus.Name = "tsslStatus";
            this.tsslStatus.Size = new System.Drawing.Size(44, 17);
            this.tsslStatus.Text = "就緒。";
            // 
            // MainForm
            // 
            this.AutoScaleDimensions = new System.Drawing.SizeF(7F, 16F);
            this.AutoScaleMode = System.Windows.Forms.AutoScaleMode.Font;
            this.ClientSize = new System.Drawing.Size(820, 613);
            this.Controls.Add(this.grpTarget);
            this.Controls.Add(this.grpScan);
            this.Controls.Add(this.grpMappings);
            this.Controls.Add(this.chkMinimizeOnLaunch);
            this.Controls.Add(this.btnSaveConfig);
            this.Controls.Add(this.btnOpenLog);
            this.Controls.Add(this.btnLaunch);
            this.Controls.Add(this.statusStripMain);
            this.Font = new System.Drawing.Font("Microsoft JhengHei UI", 9F, System.Drawing.FontStyle.Regular, System.Drawing.GraphicsUnit.Point, ((byte)(136)));
            this.MinimumSize = new System.Drawing.Size(820, 580);
            this.Name = "MainForm";
            this.StartPosition = System.Windows.Forms.FormStartPosition.CenterScreen;
            this.Text = "ComPortMapper";
            this.Load += new System.EventHandler(this.MainForm_Load);
            this.grpTarget.ResumeLayout(false);
            this.grpTarget.PerformLayout();
            this.grpScan.ResumeLayout(false);
            this.grpScan.PerformLayout();
            this.grpMappings.ResumeLayout(false);
            this.flpMappingBar.ResumeLayout(false);
            this.flpMappingBar.PerformLayout();
            ((System.ComponentModel.ISupportInitialize)(this.dgvMappings)).EndInit();
            this.statusStripMain.ResumeLayout(false);
            this.statusStripMain.PerformLayout();
            this.ResumeLayout(false);
            this.PerformLayout();
        }

        #endregion
    }
}
