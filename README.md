# ASCII Glass Aquarium

![Platform](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20(24H2%2B)-0078D4?style=flat-square)
![Language](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square)
![Renderer](https://img.shields.io/badge/render-Direct2D%20%2F%20DirectWrite-5C2D91?style=flat-square)
![Performance](https://img.shields.io/badge/RAM-%3C%2045%20MB%20%40%2060%20FPS-2EA043?style=flat-square)
![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)

> **Hình nền động bể cá ASCII tối giản chuẩn phần cứng cho Windows 10/11** — 100% ký tự ASCII thuần túy, 1 file `.exe` duy nhất, không dùng ảnh PNG, không dùng Electron/WebView, không file âm thanh ngoài, siêu nhẹ dưới **70 MB RAM** và mượt chuẩn **60 FPS**.

<!-- Thay bằng ảnh chụp màn hình hoặc GIF demo của bạn (ví dụ: lưu tại docs/demo.gif) -->
<p align="center">
  <img src="docs/demo.gif" alt="ASCII Glass Aquarium Demo" width="840" />
</p>

---

## Tính năng nổi bật

- **Hình nền động Windows 10/11 (`WorkerW` / `Progman`):**
  - Hiển thị mượt phía sau biểu tượng Desktop, tương thích ổn định cả **Windows 11 24H2+**.
  - Chuột mượt 0 ms lag nhờ kiến trúc Raw Input bất đồng bộ + hook chỉ bắt click khi tương tác hộp thức ăn.
  - Tự động **Ngủ đông (Auto-Pause)** khi mở game hoặc ứng dụng toàn màn hình, và tự chuyển chế độ **Tiết kiệm pin** khi rút sạc laptop.
- **7 loài sinh vật ASCII có AI riêng & hệ thống Care XP:**
  - `><(((o>` **Cá Neon Cổ Điển**, `><(((^>` **Cá Cam Vui Vẻ**, `><>` **Cá Con Bơi Đàn (Boids)**, `(o _ o)` **Cua Đáy Bể**, `( °° )` **Sứa Phát Sáng**, `=((#))>°` **Rùa Biển Mini**, và **Cá Voi Mini** 3 dòng.
  - Chế độ nhịp độ **Siêu Chill** (mặc định: tốc độ êm dịu, sinh vật biết dừng lơ lửng nghỉ ngơi `RESTING` định kỳ) và **Bình thường**.
  - Sứa và Cá Voi để lại **vệt phù du sáng dịu** (`·`, `°`) mờ tan tự nhiên phía sau khi bơi qua bể.
- **6 Sự kiện ngẫu nhiên (Rare Ambient Events — mỗi 3–5 phút):**
  1. **Tàu Ngầm Mini Thám Hiểm** kèm chùm đèn pha hình nón dịu nhẹ & bọt chân vịt.
  2. **Cá Nóc Hay Giật Mình** — gõ kính hoặc quẹt chuột nhanh gần nó sẽ phồng tròn `*puff!*`.
  3. **Cá Đèn Lồng Mini** kèm quầng sáng đèn râu vàng ấm ở tầng sâu.
  4. **Cơn Mưa Dịu Trên Mặt Nước** tạo gợn sóng ASCII + pha tiếng mưa rơi êm dịu (có nút bật **Mưa liên tục trên mặt nước**).
  5. **Thuyền Giấy Trôi Mặt Nước** nhấp nhô theo sóng, cá tầng trên tò mò bơi lên ngó.
  6. **Dải Phù Du Phát Sáng** trôi mềm theo sóng sin ngang giữa bể.
- **Tương tác trực tiếp trên Desktop:**
  - **Hộp thức ăn `FISH FOOD`** ở góc phải đáy bể: click trái để nhấc hộp & rải cám cho cá đớp (`*chomp*`, tăng Care XP), click phải để cất hộp gọn gàng (tự chặn menu chuột phải Windows khi đang cầm hộp).
  - **Gõ kính** (double-click lên khoảng trống) để tạo vòng sóng và làm cá giật mình nhẹ.
  - **Gõ phím tạo bọt khí** (tuyệt đối an toàn riêng tư, không đọc hay lưu ký tự).
- **4 Phông nền & 6 Theme màu (gồm `Đêm Thơ Mộng` / `Moonlit Tide`):**
  - **4 Phông nền:** *Kính OLED Xám Xanh*, *Đen Tuyền Terminal*, *Giấy E-Ink Sáng Mờ*, và *Giữ Hình Nền Windows Hiện Tại*.
  - **6 Theme màu:** `OLED Cyan`, `Amber Retro`, `Deep Emerald`, `Midnight Sakura`, `Mono Glass`, và **`Đêm Thơ Mộng` (`Moonlit Tide`)** với nền chuyển sắc đêm sâu (`#121A2E → #070B14`), bảng màu pastel dịu mắt, **Ánh trăng khuyết phản chiếu mặt nước** và **Cánh hoa rơi trôi chìm chậm**.
  - **Chi tiết bể nước thật:** mặt nước lăn tăn + bọt vỡ `*`, tia nắng/ánh trăng tự đổi theo giờ thực (Ban ngày / Hoàng hôn / Ban đêm), địa hình đáy bể 2 lớp rong biển + đá + san hô + sao biển + cục sủi oxy `[===]`, nhãn đồng hồ & nhiệt kế OLED mini `[ HH:MM | 24.5°C ]`.
  - **Bảng điều khiển song ngữ Việt–Anh** đồng bộ Dark Mode toàn phần (kể cả thanh cuộn), thu gọn về khay hệ thống (System Tray).
- **Âm thanh tổng hợp 100% trong RAM (Procedural WinMM Audio):**
  - Tiếng máy lọc nước / sủi oxy rì rào ấm áp (low-pass brown noise liền mạch không tiếng tách), tiếng mưa mặt nước dịu, và hiệu ứng đớp cám / bọt khí / gõ kính / cá nóc phồng — tự ngắt êm khi bể ngủ đông hoặc tạm dừng.
- **Siêu nhẹ & chuẩn 30 / 45 / 60 FPS thực tế:**
  - Sử dụng High-Resolution Waitable Timer + `MsgWaitForMultipleObjects` kết hợp cache backdrop tĩnh Direct2D/WIC → thực đo chỉ khoảng **38–40 MB RAM**, **2–4% CPU**, ổn định **60 FPS** trên màn hình `1920×1200`.

---

## Tải về & Sử dụng (Releases)

1. Mở mục **[Releases](../../releases)** và tải file **`AsciiAquarium.exe`** ở bản phát hành mới nhất (`v1.0.0`).
2. Chạy trực tiếp `AsciiAquarium.exe` — không cần cài đặt hay thư viện phụ thuộc (Single-EXE portable).
3. Nhấn biểu tượng ở **khay hệ thống (System Tray)** để mở Bảng điều khiển tùy chỉnh Theme, sinh vật, FPS (30/45/60), âm lượng nền và các hiệu ứng.
4. Cấu hình được tự động lưu tại `%APPDATA%\AsciiAquarium\config_save.json`.

---

## Hướng dẫn tự biên dịch từ mã nguồn

### Yêu cầu
- Windows 10 hoặc Windows 11 (x64)
- Một trong hai bộ biên dịch C++17:
  - **MinGW-w64 (`g++`)** — ví dụ WinLibs UCRT (`winget install BrechtSanders.WinLibs.POSIX.UCRT`), **hoặc**
  - **MSVC (`cl.exe`)** trong *Developer Command Prompt for VS*

### Cách 1: Dùng `build.bat` (nhanh nhất)
```powershell
git clone https://github.com/zmabu00a-sudo/ascii-glass-aquarium.git
cd ascii-glass-aquarium
.\build.bat
```
File thực thi độc lập `AsciiAquarium.exe` sẽ được tạo ngay tại thư mục gốc dự án.

### Cách 2: Dùng CMake (3.18+)
```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

---

## Cấu trúc dự án

```text
AsciiAquarium/
├── assets/          # Icon ứng dụng & tài nguyên Win32 (.ico, .rc, resource.h)
├── src/
│   ├── audio/       # Tổng hợp âm thanh nền & hiệu ứng trong RAM (WinMM)
│   ├── core/        # AppConfig, song ngữ Việt–Anh, giám sát RAM/CPU/FPS/Pin
│   ├── input/       # Raw Input bất đồng bộ & click-only mouse hook
│   ├── render/      # Direct2D / DirectWrite / WIC cached backdrop & ThemePalette
│   ├── sim/         # Vật lý bể cá, AI 7 sinh vật, 6 sự kiện, cánh hoa, hộp cám
│   ├── storage/     # Lưu/đọc cấu hình JSON không thư viện ngoài
│   ├── ui/          # Bảng điều khiển Dark Mode & System Tray
│   ├── wallpaper/   # Nhúng WorkerW / Progman (Win10/11 24H2+) & Auto-Pause
│   └── main.cpp     # Vòng lặp High-Resolution Waitable Timer (30/45/60 FPS)
├── build.bat        # Script biên dịch 1-click (MinGW-w64 / MSVC)
├── CMakeLists.txt   # Cấu hình CMake
└── LICENSE          # Giấy phép MIT
```

---

## Giấy phép

Phát hành theo giấy phép **MIT** — xem chi tiết tại [LICENSE](LICENSE).
