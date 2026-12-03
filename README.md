# AERY GT8607 macOS 驅動

適用於 USB ID 為 `2179:0072` 的 AERY GT8607。Apple Silicon Mac 上已實測可在 Kleki 畫連續線條並感應筆壓。現行安裝、校正檔和使用中的設定都在 `~/project/gt8607`。以下指令請從該目錄執行。

## 插入時自動啟動

登入後，LaunchAgent `local.gt8607.usb` 會啟動 `gt8607-usb-watch`。監控程式接收 macOS USB 插拔通知，插入時啟動正式驅動 `gt8607`，以筆壓模式載入 `my-shortcuts.txt`，拔出時停止驅動。

本機日誌已確認拔除後停止、再插入後回到 `Pen mode`。這項檢查確認了啟停，尚未量測插入到第一筆可畫的時間。日誌位於 `~/project/gt8607/usb-driver.log`。

如果又只能點、無法畫線，先查日誌：

```sh
tail -20 ~/project/gt8607/usb-driver.log
```

- `Pen mode` 表示驅動已進入筆壓模式。
- `Grant Accessibility permission` 表示背景驅動的事件輸出被 macOS 擋住。到「系統設定 → 隱私權與安全性 → 輔助使用」，允許目前的 `~/project/gt8607/gt8607`。如果剛換過執行檔而舊項目仍在清單裡，移除舊項目後重新加入。USB 監控會在 30 秒內重試。
- `Input Monitoring is denied` 表示還需要在「輸入監控」允許讀取輸入。背景執行時檢查驅動本身，手動執行時也要確認使用的終端機 App 已獲授權。

## 測試新版與裝置獨占

`gt8607-test` 是手動測試版。已有測試執行檔和 `my-shortcuts.txt` 時，執行：

```sh
cd ~/project/gt8607
./test-driver.sh
```

腳本會暫停本專案的 USB 監控，啟動測試版，並在測試結束或按 `Ctrl+C` 後恢復監控。若直接啟動第二份驅動並收到 `IOHIDManagerOpen: 0xe00002c5`，表示繪圖板已被另一個程序獨占。若未設定背景監控，只測畫線和筆壓可執行 `./gt8607 --pen`。

## 上排 13 格快捷鍵

`my-shortcuts.txt` 已有 13 格的校正資料。上排從左到右編號，這塊板的 **Open 是第 6 格**。變更功能時只需要編輯綁定，保留 `position` 各行。例如：

```text
6: open --> option + O
```

箭頭左邊的名稱供閱讀，右邊是動作。可使用 `command`、`option`、`control`、`shift` 加上一個鍵，或用 `disabled` 停用該格。修改完拔插繪圖板，讓背景驅動重新載入設定。

### 依前景 App 切換

設定檔已附 Chrome 和 Finder 的註解範例，移除要使用的各行開頭的 `#` 即可啟用。

```text
[com.google.Chrome]
6: open --> photopea-open

[com.apple.finder]
6: open --> command + O
7: unused --> disabled
```

未在前景 App 區段指定的格會沿用預設，`[default]` 可切回預設區段。可用 `./gt8607 --front-app` 查識別碼，執行後在五秒內切到目標 App。

Photopea 的程式模擬開檔快捷鍵先前未成功。若要測直接點擊 Photopea 的 **File → Open**，執行新版的 `./gt8607-test --test-photopea-menu`，再於五秒內切到 Chrome 的 Photopea。只有在看到開檔視窗後，才把 `photopea-open` 當成已驗證的綁定。

### 13 個圖示功能待測

以下由上排左到右編號。13 格座標已校正。請記錄圖示名稱、預期功能，以及目標 App 裡的實際結果。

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

## 診斷與重新校正

- `./gt8607 --diagnose` 擷取 15 秒的輸入報告。
- `./gt8607 --capture-key Open` 擷取指定圖示的點按資料。
- `./gt8607 --calibrate-hotkeys > new-positions.txt` 依提示從左到右點完 13 格。成功後，把新檔中的 `position` 各行換入 `my-shortcuts.txt`，保留原有快捷鍵綁定。

上述指令請在背景驅動未占用繪圖板時執行。

## 從原始碼編譯

在 `~/project/gt8607` 內，用以下指令建立測試執行檔：

```sh
clang -Wall -Wextra -Werror gt8607.c front-app.m \
  -framework AppKit -framework ApplicationServices -framework IOKit -o gt8607-test
```

## 新安裝

若尚未設定 USB 登入監控，可先用手動模式測試。編譯後把 `gt8607-test` 命名為
`gt8607`。第一次設定上排快捷鍵時先校正，再合併座標與範例：

```sh
./gt8607 --calibrate-hotkeys > positions.txt
cat shortcuts.example.txt positions.txt > my-shortcuts.txt
./gt8607 --pen --shortcut-script my-shortcuts.txt
```

### 執行 macOS App 的選單項目

在 App 專屬區段用 `menu:` 綁定原生選單，路徑以 `>` 分隔。例如英文介面：

```text
[com.apple.Preview]
6: open --> menu: File > Open…

[org.krita]
6: open --> command + O
7: undo --> command + Z
```

請照該 App 當前介面逐字填入選單名稱（包括省略號）。可指定二到四層。
驅動只在所選 App 仍在前景時執行找到的項目。找不到、項目停用或 App 未公開
輔助使用動作時，會在日誌說明。瀏覽器網頁裡自行繪製的選單需用該網頁支援的
快捷鍵或專用動作，例如 Photopea 的 `photopea-open`。

## 驗證

執行 `./tests/run.sh`。測試使用固定種子的生成資料，涵蓋全部 0–2047 筆壓值、
截短封包、落筆／拖曳／抬筆、拔除時釋放筆尖、13 格校正與無效座標、
依 App 選擇設定、焦點變更時取消快捷鍵、選單路徑與 Photopea 網址辨識，
以及背景閒置、USB ID 比對、測試版結束後恢復監控和 USB 通知監控的狀態轉換。測試攔截送出的事件，不會操作目前的視窗。

實機紀錄已確認本機的 USB 自動啟停，以及 Kleki 的連續線條與筆壓。各 App 是否接受選單與快捷鍵事件仍需個別驗證。最新精簡後的原始碼已通過測試，背景監控仍使用既有執行檔。

### 編譯 USB 監控

登入監控使用 IOKit 插拔通知，插入後不必等待每秒的 USB 掃描，拔除時會通知
繪圖驅動結束。監控程式本身使用另一個執行檔，因此可單獨更新。重新編譯監控：

```sh
clang -O2 -Wall -Wextra -Werror gt8607.c front-app.m \
  -framework AppKit -framework ApplicationServices -framework IOKit -o gt8607-usb-watch
```
