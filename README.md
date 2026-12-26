<img width="1280" height="720" alt="2026122617503800" src="https://github.com/user-attachments/assets/7845a11f-b660-432b-b064-9492ab72c54d" />
# SpoilerAlert-NX — Nintendo Switch Native Port

Native C++17 / OpenGL ES 2.0 / `libnx` Nintendo Switch port of **Spoiler Alert** (by MegaFuzz / tinyBuild), ported by **Bonano**.

> **Vietnamese / Tiếng Việt:** Bản port gốc chạy trực tiếp (native) tựa game **Spoiler Alert** lên máy Nintendo Switch (Atmosphère), hỗ trợ đầy đủ cả chế độ Docked TV, Handheld và cảm ứng.

---
<img width="1280" height="720" alt="2026122617505300" src="https://github.com/user-attachments/assets/22d8eba0-ae5f-48ed-8270-8e9ff9e89f9c" />
## Features / Tính năng nổi bật

- **Native GameMaker BC13 VM in C++17**: Runs `data.win` directly on Switch ARM64 with zero emulation overhead.
- **Hardware-Accelerated OpenGL ES 2.0 Renderer**: Crisp 1280×720 rendering, full sprite/tile/background pipeline, smooth camera tracking.
- **Native Switch Controls & Updated In-Game Prompts**: Full Joy-Con / Pro Controller + Handheld Touchscreen support with Switch-accurate button badges (`B`, `A`, `ZR`, `ZL`, `R`, `+`, `-`).
- **Real-Time OGG & WAV Audio (`audout`)**: Background music streaming via `stb_vorbis` + SFX mixing.
- **Optional External Localization (`vi_strings.txt`)**: Built-in UTF-8 bitmap font engine supports external language packs without modifying `data.win`.
- **Both NRO & Standalone Home Menu NSP Support**: Reads assets from `romfs:/data/` (NSP) or `sdmc:/switch/spoiler_alert/` (NRO), keeping saves on `sdmc:/switch/spoiler_alert/save/`.
<img width="1280" height="720" alt="2026122617504800" src="https://github.com/user-attachments/assets/94d0b89a-1a1c-4c48-94c1-df777bd46d83" />
---

## Nintendo Switch Controls / Bảng điều khiển trên Switch

| Button / Nút | Action (EN) | Chức năng (VI) |
| :--- | :--- | :--- |
| **Left / Right Stick or D-Pad** | Move hand cursor | Di chuyển con trỏ tay |
| **B** | Jump / Select / Confirm | Nhảy / Chọn / Xác nhận |
| **A / Y / X** | Select / Confirm popup | Chọn icon / Xác nhận thông báo |
| **ZR** | Shoot / Powerup / Next Level | Bắn / Kỹ năng / Qua màn nhanh |
| **R** or **Minus (-)** | Quick Retry level | Chơi lại màn hiện tại |
| **ZL** | Return to Level Menu | Về menu chọn màn |
| **Plus (+)** | Pause Menu | Tạm dừng game |
| **Touchscreen** | Direct tap (Handheld mode) | Chạm trực tiếp (chế độ cầm tay) |
| **Plus (+) + Minus (-)** | Exit to hbmenu | Thoát game về hbmenu |

---
<img width="1280" height="720" alt="2026122617505800" src="https://github.com/user-attachments/assets/3940ca71-174d-4fbf-ba09-282efca773bd" />

## Installation (English)

> **Note:** No copyrighted game files are included in this repository. You must own **Spoiler Alert** on Steam/PC and supply your own `data.win` and `*.ogg` audio files.

### Method 1: Homebrew Menu (`.nro`)
1. Download `SpoilerAlert_Switch_EN_v1.0.zip` from **Releases**.
2. Copy `SpoilerAlert.nro` to your Switch SD card at:
   `sdmc:/switch/spoiler_alert/SpoilerAlert.nro`
3. Copy `data.win` and all `*.ogg` files from your Steam install (`SteamLibrary/steamapps/common/Spoiler Alert/`) into:
   `sdmc:/switch/spoiler_alert/`
4. Launch **Spoiler Alert** from the Homebrew Menu (Title Override / Full RAM mode recommended: hold `R` while opening any installed title).

### Method 2: Installable Home Menu `.nsp` (Build from Source)
1. Place `hacbrewpack.exe` (v3.05) and your Switch `prod.keys` in your environment (or set `HACBREWPACK` and `PROD_KEYS`).
2. Build the ELF with `python build_switch.py`.
3. Run `python build_nsp.py EN` to package `SpoilerAlert_EN_v1.0.nsp` (Title ID: `01005350414C4000`).
4. Install the `.nsp` via DBI, Tinfoil, or Awoo Installer.

---
<img width="1280" height="720" alt="2026122618084000" src="https://github.com/user-attachments/assets/8cddb4ea-307b-4efa-83f1-ff1fc76d95a8" />

## Hướng dẫn cài đặt (Tiếng Việt)

> **Lưu ý:** Kho mã nguồn GitHub này **không** chứa file bản quyền của game gốc. Bạn cần sở hữu bản **Spoiler Alert** trên Steam/PC để lấy file `data.win` và các file nhạc `*.ogg`.

### Cách 1: Chạy qua Homebrew Menu (`.nro`)
1. Tải bản phát hành `SpoilerAlert_Switch_EN_v1.0.zip` tại mục **Releases**.
2. Chép file `SpoilerAlert.nro` vào thẻ nhớ Switch theo đường dẫn:
   `sdmc:/switch/spoiler_alert/SpoilerAlert.nro`
3. Chép file `data.win` và toàn bộ các file `.ogg` từ thư mục cài game Steam trên PC vào cùng thư mục:
   `sdmc:/switch/spoiler_alert/`
4. Vào **Homebrew Menu** (khuyên dùng chế độ Full RAM: giữ nút `R` khi mở một game bất kỳ trên Home Menu) và mở **Spoiler Alert**.

### Cách 2: Tự build file `.nsp` cài ra Home Menu
1. Cài đặt **devkitPro** (`devkitA64`, `libnx`, `switch-mesa`).
2. Chạy `python build_switch.py` để biên dịch `SpoilerAlert.elf` và `SpoilerAlert.nro`.
3. Đặt biến môi trường `HACBREWPACK` (trỏ tới `hacbrewpack.exe` v3.05) và `PROD_KEYS` (trỏ tới `prod.keys`), sau đó chạy:
   ```bash
   python build_nsp.py EN
   ```
4. Cài file `SpoilerAlert_EN_v1.0.nsp` lên Switch bằng **DBI**, **Tinfoil** hoặc **Awoo Installer**.

---
<img width="1280" height="720" alt="2026122618093500" src="https://github.com/user-attachments/assets/85ce2ff7-6227-4fe8-94bb-470ab2954d0b" />

## Building from Source / Tự biên dịch từ mã nguồn

Requirements / Yêu cầu:
- [devkitPro](https://devkitpro.org/) with `switch-dev` (`devkitA64`, `libnx`, `switch-mesa`, `switch-tools`)
- Python 3.10+

```bash
python build_switch.py
```

Output `.nro` is written to `SD_CARD/switch/spoiler_alert/SpoilerAlert.nro`.

---
<img width="1280" height="720" alt="2026122618163600" src="https://github.com/user-attachments/assets/4b0950ed-1bbc-449d-b93b-eeb89eb04b90" />
## Credits

- **Original Game**: Spoiler Alert © MegaFuzz / tinyBuild
- **Nintendo Switch Port**: **Port by Bonano**
- **Third-Party Libraries**: `stb_image.h`, `stb_vorbis.c` (Sean Barrett — Public Domain / MIT)
