# AERY GT8607 macOS 驅動

AERY GT8607（USB ID `2179:0072`）的非官方 macOS 使用者空間驅動。功能包含筆尖畫線、筆壓、上排 13 格快捷鍵，以及依前景 App 切換設定。

已在 Apple Silicon、macOS 26.4 上實測 Kleki 連續畫線與筆壓、USB 插拔後自動啟停。其他型號、macOS 版本和 App 的相容性仍待驗證。

## 編譯與手動啟動

所有編譯和執行步驟都可在一般終端機完成。從原始碼編譯需要 Apple 的命令列開發工具，因為 `clang` 需要 macOS SDK。完整的 Xcode App 不需要安裝。若工具尚未安裝，在終端機執行 `xcode-select --install`。 [Apple 安裝說明](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools)

在任意工作目錄 clone 專案，再從儲存庫根目錄執行：

```sh
git clone https://github.com/wevol/gt8607.git
cd gt8607
clang -O2 -Wall -Wextra -Werror gt8607.c front-app.m \
  -framework AppKit -framework ApplicationServices -framework IOKit -o gt8607
./gt8607 --pen
```

在「系統設定 → 隱私權與安全性」中，依提示授予執行指令的終端機 App「輔助使用」及「輸入監控」權限。看到 `Pen mode` 後，在 15 秒內用筆讓繪圖板送出第一筆輸入，再到繪圖 App 試畫。按 `Ctrl+C` 停止。

## 校正快捷鍵

先停止手動驅動，或暫停正在使用繪圖板的背景驅動。校正時從左到右點上排 13 格，每點一格就抬筆。校正成功後再建立個人設定檔：

```sh
./gt8607 --calibrate-hotkeys > positions.txt &&
  cat shortcuts.example.txt positions.txt > my-shortcuts.txt
./gt8607 --pen --shortcut-script my-shortcuts.txt
```

第一次建立設定適用上述合併指令。已有自訂綁定時，只更新 `my-shortcuts.txt` 裡的 `position` 各行。

## 上排 13 格快捷鍵

完成校正後，`my-shortcuts.txt` 會保存 13 格的座標。上排從左到右編號，實測的 GT8607 面板上 **Open 是第 6 格**。變更功能時只需要編輯綁定，保留 `position` 各行。例如：

```text
6: open --> option + O
```

箭頭左邊的名稱供閱讀，右邊是動作。可使用 `command`、`option`、`control`、`shift` 加上一個鍵，或用 `disabled` 停用該格。修改完拔插繪圖板，讓背景驅動重新載入設定。

### 依前景 App 切換

在設定檔加入以 App bundle ID 為標題的區段。例如：

```text
[com.google.Chrome]
6: open --> photopea-open

[com.apple.finder]
6: open --> command + O
7: unused --> disabled
```

未在前景 App 區段指定的格會沿用預設，`[default]` 可切回預設區段。可用 `./gt8607 --front-app` 查識別碼，執行後在五秒內切到目標 App。

Photopea 的程式模擬開檔快捷鍵先前未成功。若要測直接點擊 Photopea 的 **File → Open**，執行 `./gt8607 --test-photopea-menu`，再於五秒內切到 Chrome 的 Photopea。只有在看到開檔視窗後，才把 `photopea-open` 當成已驗證的綁定。

### 13 個圖示功能待測

以下是目前實測面板的記錄，由上排左到右編號。回報時請附上圖示名稱、預期功能、App 和實際結果。

| 格號 | 圖示／功能 | 測試狀態 |
| --- | --- | --- |
| 1 | 待辨識 | 待測 |
| 2 | 待辨識 | 待測 |
| 3 | 待辨識 | 待測 |
| 4 | 待辨識 | 待測 |
| 5 | 待辨識 | 待測 |
| 6 | Open（開檔） | 已辨識第 6 格並記錄送出快捷鍵，Photopea 開檔待驗證 |
| 7 | 待辨識 | 待測 |
| 8 | 待辨識 | 待測 |
| 9 | 待辨識 | 待測 |
| 10 | 待辨識 | 待測 |
| 11 | 待辨識 | 待測 |
| 12 | 待辨識 | 待測 |
| 13 | 待辨識 | 待測 |

## 登入後自動監看 USB

手動模式及快捷鍵校正完成後，可以選擇安裝使用者層級的 LaunchAgent。監控收到 USB 插拔通知後啟停 `gt8607`，並載入儲存庫根目錄的 `my-shortcuts.txt`。先停止手動驅動，然後執行一次以下指令：

```sh
(
  set -eu
  repo_dir=$(pwd -P)
  agent_dir="$HOME/Library/LaunchAgents"
  plist="$agent_dir/local.gt8607.usb.plist"
  test -x "$repo_dir/gt8607"
  test -r "$repo_dir/my-shortcuts.txt"
  test ! -e "$plist" || { echo "LaunchAgent 已存在，請先卸載舊設定。" >&2; exit 1; }
  cp "$repo_dir/gt8607" "$repo_dir/gt8607-usb-watch"
  mkdir -p "$agent_dir"
  temp_plist=$(mktemp)
  trap 'rm -f "$temp_plist"' EXIT
  plutil -create xml1 "$temp_plist"
  plutil -insert Label -string local.gt8607.usb "$temp_plist"
  plutil -insert ProgramArguments -array "$temp_plist"
  plutil -insert ProgramArguments.0 -string "$repo_dir/watch-usb.sh" "$temp_plist"
  plutil -insert RunAtLoad -bool YES "$temp_plist"
  plutil -insert KeepAlive -bool YES "$temp_plist"
  plutil -insert ThrottleInterval -integer 10 "$temp_plist"
  plutil -insert StandardOutPath -string "$repo_dir/usb-driver.log" "$temp_plist"
  plutil -insert StandardErrorPath -string "$repo_dir/usb-driver.log" "$temp_plist"
  plutil -lint "$temp_plist"
  install -m 644 "$temp_plist" "$plist"
  launchctl bootstrap "gui/$(id -u)" "$plist"
)
```

背景驅動需要自己的 macOS 權限。若日誌顯示 `Grant Accessibility permission`，請在「輔助使用」允許 clone 目錄下的 `gt8607`。若顯示 `Input Monitoring is denied`，也請檢查「輸入監控」。監控會在 30 秒內重試。

用 `tail -20 usb-driver.log` 查看日誌。看到 `Pen mode` 表示驅動已進入筆壓模式。移動儲存庫目錄後，請卸載並重建 LaunchAgent，讓它使用新路徑。

卸載：

```sh
launchctl bootout "gui/$(id -u)/local.gt8607.usb"
rm "$HOME/Library/LaunchAgents/local.gt8607.usb.plist"
```

## 診斷與測試

- `./gt8607 --diagnose` 擷取 15 秒的輸入報告。
- `./gt8607 --capture-key Open` 記錄指定圖示的點按資料。
- `./tests/run.sh` 執行筆壓、快捷鍵、校正、USB 辨識及啟停等自動測試。測試攔截合成事件，不會操作目前的視窗。

`IOHIDManagerOpen: 0xe00002c5` 表示有另一個程序獨占繪圖板。若要測新版，編譯為 `gt8607-test`，再用 `./test-driver.sh`。它會暫停本專案的 LaunchAgent，測試結束後恢復原狀：

```sh
clang -O2 -Wall -Wextra -Werror gt8607.c front-app.m \
  -framework AppKit -framework ApplicationServices -framework IOKit -o gt8607-test
./test-driver.sh
```

請在 [Issues](https://github.com/wevol/gt8607/issues) 回報裝置型號、USB ID、macOS 版本、目標 App 和重現步驟。貼日誌前請移除本機路徑或其他個人資訊。

## 授權

本專案採用 [MIT 授權](LICENSE)。
