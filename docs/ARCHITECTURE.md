# Kiến Trúc Dự Án Cay (CayIME)

Tài liệu này mô tả kiến trúc tổng thể của dự án **Cay** — bộ gõ tiếng Việt Telex tối giản viết bằng C++17, tập trung vào độ trễ thấp, dung lượng siêu nhỏ và hỗ trợ đa nền tảng (Windows, macOS, Linux/Fcitx5, Android, Hardware Helper).

---

## 1. Tổng Quan Kiến Trúc

```mermaid
flowchart TD
    Core["Core Engine (C++17)<br/>src/core/CayEngine & CayData"]

    subgraph Windows["Windows Platform (src/platform/windows/)"]
        Shared["shared/<br/>KeyboardHookManager & InputInjector"]
        Minimal["minimal/ (cay.exe)<br/>Zero-CRT, Tray-only"]
        Full["full/ (cayy.exe)<br/>Win32 Dialog UI, Macro, Exclude Apps"]
        Classic["classic/ (cay-classic.exe)<br/>Legacy UniKey UI + vnconv"]
        Helper["helper/ (Pico Helper)<br/>Raw HID Coprocessor"]
    end

    subgraph OtherOS["Các Nền Tảng Khác"]
        MacOS["macos/ (cay.app)<br/>Cocoa + CGEventTap"]
        Fcitx5["fcitx5/<br/>Linux Fcitx5 Addon"]
        Android["android/<br/>Android IME (APK)"]
        PKey["pkey/<br/>Firmware / Hardware Key"]
    end

    Core --> Minimal
    Core --> Full
    Core --> Classic
    Core --> MacOS
    Core --> Fcitx5
    Core --> Android

    Shared --> Minimal
    Shared --> Full
    Shared --> Classic
    Shared -.-> Helper
```

---

## 2. Core Engine (`src/core/`)

Lớp lõi độc lập hoàn toàn với hệ điều hành (không phụ thuộc Win32/POSIX):

- **`CayTypes.h`**: Định nghĩa `KeyCode`, `KeyEvent`, kiểu dữ liệu sự kiện phím dùng chung.
- **`CayData.h` / `CayData.cpp`**: Bảng tra cứu tĩnh (static lookup tables) cho nguyên âm, dấu thanh, quy tắc Telex và từ điển kiểm tra hợp lệ.
- **`CayEngine.h` / `CayEngine.cpp`**: Máy trạng thái `Cay::TelexEngine` xử lý:
  - Chuyển đổi Telex thời gian thực (Direct Input, không dùng Preedit).
  - **Smart Bypass & Auto Restore**: Nhận diện từ tiếng Anh (`camelCase`, `snake_case`, cụm không hợp lệ) và tự động khôi phục phím thô.
  - Callback đầu ra: `OnInjectText(backspaceCount, newText, newTextLen)` và `OnMacroLookup(input)`.

---

## 3. Hệ Sinh Thái Windows (`src/platform/windows/`)

Windows là nền tảng có nhiều biến thể nhất, chia thành **5 nhánh (modules)** rõ ràng:

| Nhánh / Module | Target / Đầu ra | Đặc điểm kỹ thuật | Đối tượng sử dụng |
| :--- | :--- | :--- | :--- |
| **`shared/`** | Static sources | `InputHookManager` (`WH_KEYBOARD_LL`, `WH_MOUSE_LL`, `ReinstallHooks`), `InputInjector` (batched `SendInput` + phát hiện UIPI), `Win11Helper.h` (tắt EcoQoS, Dark Mode/Mica, Taskbar 26H2 menu alignment, Tray Icon 32-bit ARGB DPI-aware) & `cay.manifest` (`PerMonitorV2`, ComCtl32 v6). | Dùng chung cho `minimal`, `full`, `classic`, `helper`. |
| **`minimal/`** | `cay.exe` (x64) & `cay-arm.exe` (ARM64) | Pure Native Win32, **Zero-CRT** (`/ENTRY:wWinMain`, `no_crt.cpp`), ~32 KB, System Tray DPI-aware, tự phục hồi sau Explorer restart (`TaskbarCreated`), tương thích Windows 11 26H2. | Lập trình viên tối giản, yêu cầu RAM < 1.5 MB. |
| **`full/`** | `cayy.exe` (x64) & `cayy-arm.exe` (ARM64) | Win32 Native + Resource Dialog (`cayy.rc`), Dark Mode/Mica/Rounded Corners, `ConfigManager` (portable `cayy.dat`), tùy biến phím tắt, danh sách ứng dụng loại trừ (`EVENT_SYSTEM_FOREGROUND`). | Người dùng phổ thông & dev cần Macro/Exclude Apps. |
| **`classic/`** | `cay-classic.exe` (x64) & `cay-classic-arm.exe` (ARM64) | Giao diện UniKey cổ điển (`newkey/`) tích hợp `CayEngine` (`CayIntegration.cpp`) + bộ chuyển mã `vnconv/` & `byteio/`, nhúng manifest `PerMonitorV2` và tắt EcoQoS. | Người dùng quen giao diện và công cụ chuyển mã UniKey. |
| **`helper/`** | `cay-helper` (CMake riêng) | Giao tiếp Raw HID (`SetupAPI`, `VID_CAFE&PID_4003&MI_01`) với phần cứng Pico Keyboard ở chế độ Coprocessor, nhận lệnh inject text/raw key và gửi tín hiệu reset chuột. | Người dùng bàn phím phần cứng hỗ trợ Cay Coprocessor. |

### Luồng Xử Lý Phím Trên Windows

```mermaid
sequenceDiagram
    participant User as Người dùng
    participant OS as Windows Input Subsystem
    participant Hook as InputHookManager (WH_KEYBOARD_LL)
    participant Engine as Cay::TelexEngine
    participant Inject as InputInjector (SendInput)
    participant App as Ứng dụng đích

    User->>OS: Nhấn phím vật lý
    OS->>Hook: KbProc (bỏ qua nếu có MAGIC_EXTRA_INFO / LLKHF_INJECTED)
    Hook->>Engine: OnKeyDown(KeyEvent)
    alt Cần sửa dấu / thay thế từ
        Engine->>Inject: ReplaceText(backspaceCount, newText, len)
        Inject->>OS: SendInput([dummy '~', Backspaces, Unicode chars])
        OS->>App: Cập nhật văn bản trực tiếp (Atomic 1-tick)
        Engine-->>Hook: handled = true (chặn phím gốc)
    else Không can thiệp
        Engine-->>Hook: handled = false
        Hook->>OS: CallNextHookEx
        OS->>App: Nhận phím gốc bình thường
    end
```

---

## 4. Build System & CI/CD

- **Root `CMakeLists.txt`**:
  - Trên Windows (`WIN32`), định nghĩa 3 targets: `cay`, `cayy`, `cay-classic`.
  - Trên macOS (`APPLE`), build Universal Binary (`x86_64;arm64`) ra `cay.app`.
  - Trên Linux, hỗ trợ tùy chọn `-DBUILD_FCITX5=ON`.
- **GitHub Actions (`.github/workflows/release.yml`, `nightly.yml`)**:
  - Tự động build x64 & ARM64 (`cay.exe`, `cayy.exe`, `cay-classic.exe`, `cay-arm.exe`, `cayy-arm.exe`, `cay-classic-arm.exe`), tạo `SHA256SUMS.txt`, cùng `cay-mac.zip` và `cay-android.apk` lên GitHub Releases.
- **Scripts cài đặt (`scripts/`)**:
  - `install-windows.ps1` (Minimal), `install-windows-arm.ps1` (ARM64), `install-windows-full.ps1` (Full), `install-windows-classic.ps1` (Classic), `uninstall-windows.ps1`.
  - Cài đặt vào `%LOCALAPPDATA%\CayIME`, đăng ký `HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\Run` (đường dẫn bọc ngoặc kép) và tạo shortcut Desktop.
