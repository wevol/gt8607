# AERY GT8607 macOS 驅動

適用於 USB ID 為 `2179:0072` 的 AERY GT8607。Apple Silicon Mac 上已實測可在 Kleki 畫連續線條並感應筆壓。現行安裝、校正檔和使用中的設定都在 `~/project/gt8607`。以下指令請從該目錄執行。

## 插入時自動啟動

登入後，LaunchAgent `local.gt8607.usb` 會監看繪圖板。插入時以筆壓模式載入 `my-shortcuts.txt`，拔出時停止驅動。日誌位於 `~/project/gt8607/usb-driver.log`。

如果又只能點、無法畫線，先查日誌：

```sh
tail -20 ~/project/gt8607/usb-driver.log
```

- `Pen mode` 表示驅動已進入筆壓模式。
- `Grant Accessibility permission` 表示背景驅動的事件輸出被 macOS 擋住。到「系統設定 → 隱私權與安全性 → 輔助使用」，允許目前的 `~/project/gt8607/gt8607`。如果剛換過執行檔而舊項目仍在清單裡，移除舊項目後重新加入。USB 監控會在 30 秒內重試。
- `Input Monitoring is denied` 表示還需要在「輸入監控」允許讀取輸入。背景執行時檢查驅動本身，手動執行時也要確認使用的終端機 App 已獲授權。

需要手動測試時，先確認背景驅動沒有占用繪圖板，再執行：

```sh
cd ~/project/gt8607
./gt8607 --pen --shortcut-script my-shortcuts.txt
```

按 `Ctrl+C` 停止手動執行。只測筆壓和畫線時，可以用 `./gt8607 --pen`。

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

Photopea 的程式模擬開檔快捷鍵先前未成功。若要測直接點擊 Photopea 的 **File → Open**，執行 `./gt8607 --test-photopea-menu`，再於五秒內切到 Chrome 的 Photopea。只有在看到開檔視窗後，才把 `photopea-open` 當成已驗證的綁定。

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
