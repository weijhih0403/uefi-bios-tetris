# UEFI BIOS Tetris（EDK II + QEMU）

用 **EDK II** 套件 `TetrisPkg` 建出 `Tetris.efi`，在 **QEMU + OVMF** 上以真實 UEFI 環境遊玩的俄羅斯方塊。

## 需求

| 工具 | 說明 |
|------|------|
| Visual Studio 2022 Build Tools | C++ 工作負載（`VCTools`） |
| Windows SDK | 建置 BaseTools 需要 |
| Python 3 | EDK II BaseTools |
| NASM | 需在 PATH |
| QEMU | `qemu-system-x86_64` |
| OVMF | 專案內 `vendor/OVMF.fd` |
| edk2 | 自行 clone 到 `edk2/`（見下方） |

## 目錄

```
TetrisPkg/                  EDK II 套件
  TetrisPkg.dec
  TetrisPkg.dsc
  Application/Tetris/
    Tetris.inf
    Tetris.c
edk2/                       自行 clone（不在本 repo）
esp/EFI/BOOT/BOOTX64.EFI    建置後複製至此供 QEMU 開機
vendor/OVMF.fd              UEFI 韌體
scripts/build.ps1           EDK II 建置
scripts/run.ps1             QEMU 執行
```

## 準備 edk2

```powershell
git clone --depth 1 --branch edk2-stable202411 https://github.com/tianocore/edk2.git edk2
git -C edk2 submodule update --init --depth 1 MdePkg/Library/MipiSysTLib/mipisyst
```

建議建立 ASCII 路徑接點（EDK II／cmd 對中文路徑不穩）：

```powershell
cmd /c mklink /J C:\uefi-tetris "%USERPROFILE%\Desktop\BIOS小遊戲"
```

建置 BaseTools 的 `GenFw`（X64 host）時，若與新版 Windows SDK 衝突，需在 `edk2/BaseTools/Source/C/GenFw/*.c` 於 `#include <windows.h>` 前加上：

```c
#define RUNTIME_FUNCTION  _WINNT_DUP_RUNTIME_FUNCTION
#include <windows.h>
#undef RUNTIME_FUNCTION
```

並以 `HOST_ARCH=X64` 編譯 `Common` 與 `GenFw`，輸出到 `edk2\BaseTools\Bin\Win64\GenFw.exe`。

## 建置

```powershell
.\scripts\build.ps1
```

會呼叫 `edksetup.bat`、以 `VS2022` 工具鏈建置 `TetrisPkg/TetrisPkg.dsc`，並把 `Tetris.efi` 複製成 `esp/EFI/BOOT/BOOTX64.EFI`。

## 執行

```powershell
.\scripts\run.ps1
```

1. 點一下 QEMU 視窗（取得鍵盤焦點）
2. 標題畫面按 **Enter** 開始
3. 操作：
   - `←` `→` / `A` `D`：左右
   - `↑` / `W`：旋轉
   - `↓` / `S`：軟降
   - `Space`：硬降
   - `P`：暫停
   - `R`：重來
   - `Q`：離開

## 手動 EDK II 指令（進階）

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set WORKSPACE=C:\uefi-tetris
set EDK_TOOLS_PATH=%WORKSPACE%\edk2\BaseTools
set PACKAGES_PATH=%WORKSPACE%\edk2;%WORKSPACE%
call %WORKSPACE%\edk2\edksetup.bat
build -a X64 -t VS2022 -b RELEASE -p TetrisPkg\TetrisPkg.dsc
```

產物約在：`Build\TetrisPkg\RELEASE_VS2022\X64\Tetris.efi`

## 疑難排除

- **找不到 VS2022**：安裝 Build Tools 並勾選 VCTools／Windows SDK。
- **nasm not found**：把 NASM 加到 PATH 後重開終端。
- **QEMU 無反應／沒鍵盤**：先用滑鼠點進 QEMU 視窗。
- **OVMF 開機進 Shell 而非遊戲**：確認 `esp/EFI/BOOT/BOOTX64.EFI` 存在且為最新建置。
