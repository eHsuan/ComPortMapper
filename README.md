# ComPortMapper

**免系統管理員權限 (Non-Admin) 的 32 位元 COM Port API 攔截與轉向工具**

`ComPortMapper` 專為工業控制與產線測試機台環境打造，用於解決老舊 **32 位元 (`x86`) 設備應用程式**在程式碼中寫死僅能開啟 `COM1` ～ `COM16`（無法選取 USB 轉序列埠常見的 `COM17` 以上埠號），且**現場機台電腦沒有系統管理員權限**（無法進裝置管理員修改埠號、無法安裝任何 Runtime 或寫入系統登錄檔）的實務痛點。

---

## 核心特色

- **100% 免系統管理員權限、免安裝即可執行**：
  - 啟動器明確宣告 `asInvoker` 權限，不觸發 UAC 提示、不寫入 `Program Files` 或 `HKLM` 登錄檔，放置於桌面或 D 槽等一般使用者資料夾即可直接運作。
- **零外部執行環境相依**：
  - **UI 與注入啟動器 (`ComRedirectUI`)**：採用 `.NET 8` (`net8.0-windows`) 搭配 `win-x86` **自包含單一檔發佈 (`Self-Contained`)**，設備電腦不需預先安裝 `.NET 8 Runtime`，且關閉 `%TEMP%` 原生自我解壓（`IncludeNativeLibrariesForSelfExtract=false`），避免遭機台防毒或白名單軟體誤攔。
  - **原生攔截核心 (`ComRedirect.dll`)**：C++ `Win32` 專案採用 **`/MT` 多執行緒靜態連結** 並直接內建編譯 [MinHook v1.3.3](https://github.com/TsudaKageyu/minhook) 純 C 原始碼，僅相依於 Windows 系統核心 `KERNEL32.dll`，完全不需安裝 VC++ Redistributable。
- **精準且安全的 API 攔截機制**：
  - 同時掛鉤 `kernel32.dll` 的 `CreateFileA` 與 `CreateFileW`，不分大小寫相容 `"COM14"` 與 `"\\.\COM14"` 兩種開啟格式，命中規則後統一轉換為標準裝置路徑 `"\\.\COMxx"`（確保 `COM10` 以上埠號皆能正常開啟），且嚴格排除 `"COM14.txt"` 等一般檔案。
  - 內建 `thread_local` 執行緒重入保護計數器，妥善處理 `CreateFileA` 底層轉呼叫 `CreateFileW` 的情況，防止重複寫入 Log 或發生連鎖誤轉（如 `COM14 -> COM15 -> COM25`），並完整保留原始 `GetLastError()` 錯誤碼。
- **雙層容錯 COM Port 掃描**：
  - 優先透過 WMI (`Win32_PnPEntity`) 顯示完整硬體裝置名稱（如 `USB Serial Port (COM25)`）；若機台權限受限或 WMI 服務停用，自動無縫退回 `SerialPort.GetPortNames()`，絕不閃退。
- **UTF-16 LE 設定檔與每月循環 Log (`logs/dd.log`)**：
  - `com_map.ini` 強制採用 UTF-16 LE BOM 搭配 `WritePrivateProfileStringW` 存取，支援含中文字元的資料夾路徑不亂碼。
  - 攔截紀錄自動按日儲存於 `logs/01.log` ～ `logs/31.log`，具備 `CRITICAL_SECTION` 多執行緒保護與 **「同日附加、跨月自動清空覆蓋、24 小時跨午夜自動換日」** 機制，長期運行不佔滿磁碟空間。

---

## 系統架構與運作流程

`ComPortMapper` 採用 **「C# `.NET 8` 設定與遠端注入啟動器 + C++ `Win32` 原生 API 攔截 DLL」** 混合架構：

```mermaid
sequenceDiagram
    actor User as 現場操作人員
    participant UI as "ComRedirectUI.exe (.NET 8 x86)"
    participant INI as "com_map.ini (UTF-16 LE)"
    participant App as "目標 32 位元設備程式 (x86)"
    participant DLL as "ComRedirect.dll (C++ /MT + MinHook)"
    participant OS as "Windows kernel32 CreateFileA/W"

    User->>UI: 選取設備 .exe 並設定對應 (如 COM14 => COM25)
    UI->>INI: 儲存目標路徑與 [Mapping] 對應表
    UI->>App: CreateProcessW (CREATE_SUSPENDED 暫停主執行緒)
    UI->>App: VirtualAllocEx + WriteProcessMemory + CreateRemoteThread(LoadLibraryW)
    App->>DLL: 載入 ComRedirect.dll (DllMain / DLL_PROCESS_ATTACH)
    DLL->>INI: 由 DLL 自身目錄讀取 [Mapping] 規則
    DLL->>OS: 透過 MinHook 掛鉤 CreateFileA 與 CreateFileW
    UI->>App: ResumeThread 喚醒目標程式正式執行
    App->>DLL: 嘗試開啟 "COM14"
    DLL->>OS: 轉向呼叫原始 CreateFile("\\.\COM25")
    OS-->>DLL: 回傳序列埠 Handle 與 LastError
    DLL->>DLL: 寫入 logs/dd.log 並還原 LastError
    DLL-->>App: 回傳實體 COM25 控制代碼
```

---

## 專案目錄結構

```text
ComPortMapper/
├── ComPortMapper.sln                 # Visual Studio 2022 解決方案（鎖定 x86 / Win32 32 位元組態）
├── ComPortMapper.ico                 # 應用程式與主視窗共用圖示
├── ComRedirectUI/                    # [專案 1] C# .NET 8 (win-x86) 設定介面與注入啟動器
│   ├── ComRedirectUI.csproj          # SDK-Style 專案檔（含發佈時自動複製 ComRedirect.dll 目標）
│   ├── app.manifest                  # 宣告 asInvoker 免系統管理員權限
│   ├── MainForm.cs / Designer.cs     # 主視窗介面、防呆檢查與 Log 檢視功能
│   ├── ComPortScanner.cs             # WMI + SerialPort 雙層容錯序列埠掃描器
│   ├── ComMappingRule.cs             # COM 埠號正規化與解析規則
│   ├── IniHelper.cs                  # UTF-16 LE BOM com_map.ini 讀寫模組
│   ├── ProcessInjector.cs            # CREATE_SUSPENDED + LoadLibraryW 遠端注入模組
│   └── Properties/
│       ├── AssemblyInfo.cs           # 組件資訊與版本號定義
│       └── PublishProfiles/
│           └── Portable-win-x86.pubxml # VS 2022 一鍵免安裝自包含發佈設定檔
└── ComRedirect/                      # [專案 2] C++ Win32 原生攔截 DLL (/MT 靜態連結)
    ├── ComRedirect.vcxproj           # VC++ 專案檔（鎖定 Win32、Release /MT、關閉 pch）
    ├── dllmain.cpp                   # MinHook 掛鉤、COM 字串嚴格解析與 logs/dd.log 循環紀錄器
    └── minhook/                      # 內建 MinHook v1.3.3 官方純 C 原始碼
```

---

## 開發環境與建置發佈教學 (Visual Studio 2022)

### 1. 開發機環境需求
安裝 **Visual Studio 2022** 並於 Visual Studio Installer 勾選以下兩個工作負載：
1. **.NET 桌面開發**（含 `.NET 8.0` SDK）
2. **使用 C++ 的桌面開發**（含 MSVC v143 x64/x86 建置工具與 Windows 10/11 SDK）

### 2. 本地開發與偵錯
1. 開啟 `ComPortMapper.sln`，確認上方組態工具列為 **`Release | x86`**（或 `Debug | x86`）。
2. 按下 `Ctrl + Shift + B` 建置解決方案（已設定專案建置相依性，會自動先編譯 `ComRedirect.dll` 再編譯 `ComRedirectUI.exe`，統一輸出至 `bin\Release\` 或 `bin\Debug\`）。

### 3. 一鍵打包免安裝部署資料夾
1. 在 Visual Studio 2022「方案總管」對 **`ComRedirectUI`** 按右鍵 → 點選 **「發佈 (Publish)...」**。
2. 確認選用內建的 **`Portable-win-x86`** 設定檔，點擊右上角 **「發佈」** 按鈕。
3. 發佈完成後，專案會自動將 `ComRedirect.dll` 一併複製至 **`bin\Publish\win-x86\`** 目錄。

也可透過指令列直接建置與發佈：
```powershell
# 1. 建置 C++ 32 位元攔截 DLL (Release | Win32, /MT)
msbuild ComRedirect\ComRedirect.vcxproj /t:Rebuild /p:Configuration=Release /p:Platform=Win32

# 2. 發佈 .NET 8 win-x86 自包含單一檔部署包（自動附帶 ComRedirect.dll）
dotnet publish ComRedirectUI\ComRedirectUI.csproj -c Release -p:Platform=x86 -p:PublishProfile=Portable-win-x86
```

---

## 現場機台部署與使用步驟

### 1. 複製部署檔案
將開發機發佈產出的 **`bin\Publish\win-x86\`** 資料夾內容（包含 `ComRedirectUI.exe`、`ComRedirect.dll` 等檔案）整包複製到目標設備電腦（支援 **Windows 10 1607 / 2016 LTSB 以上全版本** 與 **Windows 11**）的一般使用者資料夾（例如 `D:\ComPortMapper\`）。

### 2. 設定與啟動設備程式
1. 執行 **`ComRedirectUI.exe`**。
2. **選擇目標程式**：點擊「瀏覽...」選取目標 32 位元 (`x86`) 設備程式的 `.exe` 檔案。
3. **確認硬體埠號**：點擊「重新整理 COM Port」檢視目前系統偵測到的實際硬體埠號（在清單項目上點兩下可直接帶入下方的「新 COM」欄位）。
4. **建立轉向規則**：設定「舊 COM（設備程式內部要開啟的埠號，如 `COM14`）」對應至「新 COM（實際硬體埠號，如 `COM25`）」，點擊「新增對應」（亦可直接於表格雙擊儲存格修改）。
5. **啟動並注入**：可依需求勾選「啟動成功後自動最小化本視窗」，點擊 **「啟動設備程式」**，系統將自動儲存 `com_map.ini` 並以暫停注入模式啟動目標設備程式。

### `com_map.ini` 設定檔格式範例
程式會自動於同目錄下產生 UTF-16 LE 編碼之 `com_map.ini`（下次開啟時自動載入）：
```ini
[Settings]
TargetExe=D:\Equipment\LegacyDeviceApp.exe
MinimizeOnLaunch=1

[Mapping]
COM14=COM25
COM3=COM18
```

---

## 除錯紀錄 (`logs/dd.log`) 驗證與問題排查

啟動設備程式後，可點擊介面上的 **「開啟 Log 檔」** 按鈕，直接檢視同目錄下 `logs\` 資料夾內的當日紀錄檔（例如每月 21 日會儲存於 `logs\21.log`，同一天內多次執行會自動附加，下個月 21 日則會自動清空覆蓋舊檔）。

### 正常轉向成功之 Log 範例
```text
[2026-12-21 08:54:22.987] [INFO] ============================================================
[2026-12-21 08:54:22.987] [INFO] ComRedirect.dll (x86) 載入成功 | 目標處理序 PID=11756
[2026-12-21 08:54:23.000] [INFO] 成功讀取設定檔: D:\ComPortMapper\com_map.ini
[2026-12-21 08:54:23.006] [INFO] 載入對應規則: COM14 -> \\.\COM25
[2026-12-21 08:54:23.012] [INFO] MinHook 初始化完成，kernel32!CreateFileW 與 kernel32!CreateFileA 掛鉤已啟用
[2026-12-21 08:54:25.120] [HOOK] [CreateFileA] 攔截 COM 開啟請求: 原始="COM14" => 轉向="\\.\COM25" | 結果=成功 (Handle=0x000002BC)
```

### 常見錯誤碼排查
- **`結果=失敗 (INVALID_HANDLE_VALUE, GetLastError=2)`**（`ERROR_FILE_NOT_FOUND`）：
  - 代表 API 轉向已成功生效，但系統目前找不到轉向後的硬體序列埠（如 `COM25`）。請檢查 USB 轉序列埠線是否鬆脫，或按「重新整理 COM Port」確認實際硬體埠號是否變動。
- **`結果=失敗 (INVALID_HANDLE_VALUE, GetLastError=5)`**（`ERROR_ACCESS_DENIED`）：
  - 代表轉向已成功生效，但目標硬體序列埠（如 `COM25`）正被另一個程式（例如序列埠監控工具或未關閉的舊設備處理序）佔用中，關閉佔用程式後再連線即可。
- **啟動時提示「目標程式為 64 位元 (x64) 應用程式」**：
  - 本工具專為 32 位元 (`x86`) 設備程式設計，請確認所選取的 `.exe` 為實際的 32 位元主程式（而非 64 位元外層啟動器）。

---

## 第三方授權聲明

本專案之 `ComRedirect` 內建使用開源函式庫 **[MinHook](https://github.com/TsudaKageyu/minhook)**（作者：Tsuda Kageyu，採用 BSD 2-Clause License 授權，授權條款詳見 `ComRedirect/minhook/LICENSE.txt`）。
