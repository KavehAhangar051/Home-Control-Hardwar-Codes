# Achaemenid IoT Node — ESP32 Firmware & Tooling

[![CodSpeed](https://img.shields.io/endpoint?url=https://codspeed.io/badge.json)](https://app.codspeed.io/KavehAhangar051/Home-Control-Hardwar-Codes?utm_source=badge)

فریم‌ور ماژولار، رویدادمحور (Event-Driven) و کم‌تأخیر برای نودهای خانه هوشمند مبتنی بر **ESP32** با معماری Zero-Heap در مسیرهای داغ (Hot Paths)، پشتیبانی هم‌زمان از **MQTT**، **WebSocket امن (WSS)**، سرور **WebSocket محلی**، **Captive Portal + mDNS**، موتور قوانین پیشرفته (**Rule Engine v2**) و نودهای کمکی (**Virtual Segments / Aux Nodes**).

---

## معماری و ساختار مخزن

```text
.
├── firmware/src/                 # نقطه ورود (main.cpp)، حلقه بهینه، رویدادها، تنظیمات و پل‌های کامپایل *_impl.cpp
├── lib/                          # کتابخانه‌های دامنه‌ای پروژه
│   ├── AchaemenidBootManager/    # بوت فوری آفلاین از NVS، Captive Portal، DNS/mDNS و اتصال غیرمسدودکننده Wi-Fi
│   ├── AchaemenidConfigProtocol/ # پروتکل فشرده پیکربندی (ESP_CFG_V2) و کدک باینری قوانین
│   ├── AchaemenidMQTT/           # کلاینت MQTT با پارسرهای باینری و مدیریت اتصال مجدد
│   ├── AchaemenidNetwork/        # مدیریت اتصال ناهمگام Wi-Fi
│   ├── AchaemenidRuleEngine/     # موتور قوانین (کلیک، دوبارکلیک، نگه‌داشتن، چندبازه‌ای آنالوگ و شرط‌ها)
│   ├── AchaemenidWebSocket/      # کلاینت WSS ابری و سرور WebSocket محلی
│   ├── AppEvents/                # تعریف رویدادهای سیستم
│   ├── AuxNodeManager/           # مدیریت نودهای کمکی ESP و پین‌های مجازی
│   ├── ConfigApplier/            # اعمال یکپارچه تنظیمات روی PinManager و AuxNodeManager
│   ├── GpioAdc/                  # خوانش غیرمسدودکننده SAR1 ADC1 با LUT و فیلتر
│   ├── GpioPwm/                  # درایور PWM (سازگار با LEDC Core v2 و Core v3)
│   ├── GpioSwitch/               # کنترل کلیدهای دیجیتال (Active-High / Active-Low)
│   └── PinManager/               # رجیستری پین‌ها، اسکن بیتی GPIO، تایمرهای Auto-Off و خروجی State JSON
├── include/                      # لایه‌های پایه و کتابخانه‌های بهینه‌سازی‌شده (Optimization، Events، Timer، AsyncTCP، WiFi، ...)
├── benchmarks/                   # بنچمارک‌های میزبان (google_benchmark + CodSpeed) برای پارسرها، PinManager و RuleEngine
├── test/                         # ۹ مجموعه تست بومی (۱۴۴ تست در هر دو محیط native و native_core3)
├── .github/workflows/ci.yml      # پایپ‌لاین CI (فرمت، تست‌های بومی، clang-tidy، بیلد Core v2/v3 و وب)
├── docs/                         # مستندات فنی پروتکل‌ها، داشبورد، حافظه و ابزارهای Clang
├── tools/                        # اسکریپت‌های wrapper برای RTK (r / rtk.sh)، PlatformIO (pio.sh) و Clang (cpp.sh)
└── scripts/                      # اسکریپت‌های PlatformIO برای بیلد، خروجی prebuilt و فلش سریع
```

---

## محیط‌های PlatformIO

| محیط | کاربرد | دستور اجرا (با RTK) |
| :--- | :--- | :--- |
| `esp32dev_flash` | فلش سریع باینری آماده بدون کامپایل (پیش‌فرض) | `bun run r -- pio run -e esp32dev_flash -t upload` |
| `esp32dev_core3_flash` | فلش سریع باینری آماده Core v3 | `bun run r -- pio run -e esp32dev_core3_flash -t upload` |
| `esp32dev` | بیلد کامل از سورس روی Arduino-ESP32 Core v2 (`espressif32@^6.10.0`) | `bun run r -- pio run -e esp32dev` |
| `esp32dev_core3` | بیلد کامل از سورس روی Arduino-ESP32 Core v3 (`espressif32@8.0.0`) | `bun run r -- pio run -e esp32dev_core3` |
| `esp32s3` | بیلد کامل از سورس روی **ESP32-S3** (Core v2، `espressif32@^6.10.0`) + PSRAM | `bun run r -- pio run -e esp32s3` |
| `esp32s3_core3` | بیلد کامل از سورس روی **ESP32-S3** (Core v3، `espressif32@8.0.0`) + PSRAM | `bun run r -- pio run -e esp32s3_core3` |
| `esp32s3_flash` | فلش سریع باینری آماده S3 (بدون کامپایل) | `bun run r -- pio run -e esp32s3_flash -t upload` |
| `esp32s3_core3_flash` | فلش سریع باینری آماده S3 (Core v3) | `bun run r -- pio run -e esp32s3_core3_flash -t upload` |

> **مهاجرت از ESP32 Classic به ESP32-S3:** هدف اصلی این سوئیچ، دسترسی به حافظه‌ی بیشتر (PSRAM تا ۸ مگابایت) بود.
> کد فریمور با ماکروی `ESP32` گارد شده که برای کل خانواده (Classic / S3 / C3/...) تعریف می‌شود، پس بیشتر لایه‌ها مشترک‌اند.
> تفاوت‌های سخت‌افزاری در درایورهای زیر به‌صورت خودکار و از طریق `CONFIG_IDF_TARGET_ESP32S3` مدیریت می‌شوند:
> - **GpioPwm:** ماسک پین‌های غیرمجاز (روی S3، GPIO ۲۶..۳۷ متعلق به باس فلش/PSRAM هستند نه ۶..۱۱)، تعداد کانال LEDC (۱۶→۸، یک گروه)، و غیرفعال‌سازی دسترسی مستقیم به ثبت‌های LEDC (روی S3 کرش می‌کرد → استفاده از `ledcWrite()`).
> - **GpioAdc:** نگاشت ADC1 (روی S3 روی GPIO ۱..۱۰ با `CHn == GPIO(n+1)`) و غیرفعال‌سازی دسترسی مستقیم به ثبت‌های SAR1 (ساختار `SENS` روی S3 تغییر کرده → استفاده از `analogRead()`).
>
> برد پیش‌فرض `esp32-s3-devkitc-1` با PSRAM اکتال (`qio_opi`) تنظیم شده است. اگر ماژول شما PSRAM ندارد (N8) یا PSRAM چهارخطی دارد (N8R2)، تنظیم `board_build.arduino.memory_type` و فلگ `BOARD_HAS_PSRAM` را در `platformio.ini` اصلاح کنید (توضیحات کامل در بخش `[common_esp32s3]`).
>
> **محدوده پین محلی:** ثابت پروتکل `LOCAL_GPIO_MAX` همچنان روی `۳۹` (سازگار با فرمت باینری کنونی) باقی مانده است، بنابراین پین‌های `۴۰..۴۸` روی S3 در این مرحله به‌عنوان پین محلی پذیرفته نمی‌شوند. پین‌های `۰..۳۹` (شامل `۳۴..۳۹` که روی S3 دوطرفه هستند) کاملاً پشتیبانی می‌شوند. افزایش محدوده به ۴۸ نیازمند به‌روزرسانی لایه پروتکل (و همگام‌سازی سمت داشبورد) است و در گام بعدی انجام خواهد شد.
| `native` | اجرای تست‌های واحد روی میزبان (شبیه‌سازی Core v2) | `bun run r -- pio test -e native` |
| `native_core3` | اجرای تست‌های واحد روی میزبان (شبیه‌سازی Core v3) | `bun run r -- pio test -e native_core3` |

نصب یا بازسازی محیط PlatformIO در `.agent-state/platformio/`:
```bash
bun run pio:setup
```

---

## ابزارهای Clang و RTK

تمامی دستورات ترمینال از طریق wrapper پروژه (`bun run r -- <cmd>`) روی **RTK (حالت Lite)** اجرا می‌شوند.

```bash
# تولید compile_commands.json سازگار با Xtensa ESP32 (پیش‌فرض: esp32dev | قابل تغییر به esp32dev_core3)
bun run r -- bash ./tools/cpp.sh compiledb esp32dev

# فرمت کدهای C/C++ و بررسی فرمت (بدون دست‌زدن به test/mocks و */original/*)
bun run r -- bash ./tools/cpp.sh format
bun run r -- bash ./tools/cpp.sh format:check

# تایپ‌چک معنایی و بررسی هدرهای اضافه با clangd
bun run r -- bash ./tools/cpp.sh typecheck firmware/src/main.cpp

# تحلیل استاتیک عمیق با clang-tidy (بدون آرگومان = بررسی خودکار تمام TUهای فعال در compile_commands.json)
bun run r -- bash ./tools/cpp.sh tidy
bun run r -- bash ./tools/cpp.sh tidy firmware/src/main.cpp

# تحلیل استاتیک با cppcheck
bun run r -- bash ./tools/cpp.sh lint
```

جزئیات کامل تنظیمات، قوانین فعال و رفع باگ‌های انجام‌شده با Clang در [`docs/CLANG_TOOLING_GUIDE.md`](docs/CLANG_TOOLING_GUIDE.md) مستند شده است.

---

## بنچمارک‌های کارایی (CodSpeed)

پوشه `benchmarks/` بنچمارک‌های `google_benchmark` (نسخه CodSpeed) را برای منطق مستقل از سخت‌افزار فریم‌ور دارد. این بنچمارک‌ها روی میزبان (Host) و با همان سورس‌ها و Mockهای محیط `native` کامپایل می‌شوند:

- پارسر متنی `ESP_CFG_V2` (`parse` و `parseStream`) و کدک‌های باینری قوانین (`0x0B` و `0x14`)
- `ConfigApplier::apply`، خروجی State JSON و مسیر نوشتن پین‌ها در `PinManager`
- `RuleEngine` برای فشردن/رهاکردن کلید و قوانین چندبازه‌ای آنالوگ

ساخت و اجرا (CMake و کامپایلر C++ لازم است):

```bash
bun run bench:build                      # یا: bash ./tools/bench.sh
codspeed run -m simulation -- ./benchmarks/build/firmware_benchmarks
```

بدون CLI مربوط به CodSpeed، با `CODSPEED_MODE=off bash ./tools/bench.sh` یک باینری معمولی `google_benchmark` ساخته می‌شود. ورک‌فلو `.github/workflows/codspeed.yml` همین بنچمارک‌ها را روی هر Pull Request و هر push به `main` اجرا می‌کند و نتیجه را در [CodSpeed](https://app.codspeed.io/KavehAhangar051/Home-Control-Hardwar-Codes) گزارش می‌دهد. این اعداد زمان CPU شبیه‌سازی‌شده روی x86 هستند، نه زمان واقعی روی ESP32؛ برای مقایسه نسبی تغییرات کد به کار می‌روند.

---

## مصرف حافظه، توکن‌های متمرکز و بهینه‌سازی‌های کلیدی (اندازه‌گیری‌شده روی بیلد فعلی)

| محیط | RAM استاتیک (`.data + .bss`) | Flash / `firmware.bin` | IRAM (`.iram0.text`) |
| :--- | :--- | :--- | :--- |
| **`esp32dev` (Core v2)** | `83,436 B` (`25.5%` از `327,680 B`) | `1,146,553 B` (`58.3%`) / `firmware.bin: 1,153,136 B` | `85,103 B` |
| **`esp32dev_core3` (Core v3)** | `88,988 B` (`27.2%` از `327,680 B`) | `1,288,727 B` (`65.5%`) / `firmware.bin: 1,293,264 B` | `91,931 B` |

- **منبع واحد تنظیمات (`include/ProjectConfig.h`):** تمام فلگ‌ها و توکن‌های پرتکرار پروژه (آدرس WSS/MQTT، پورتال Captive، تایمرها، سطح لاگ، اندازه استک‌ها، نگاشت هسته‌های CPU، اندازه بافر SPSC و Object Pool) در این یک فایل با صفر سربار Compile-Time متمرکز شده‌اند و با `-D ACHAEMENID_...=...` نیز قابل override هستند.
- **معماری دوهسته‌ای بدون قفل (`FramedSpscRing` + Core 0 / Core 1):** تسک‌های شبکه و پروتکل (`Wi-Fi`، `LwIP`، `AsyncTCP`/MQTT و `wsConnect` TLS) روی **Core 0 (PRO_CPU)** و حلقه بلادرنگ `loop()` (GPIO/ADC/Timers/RuleEngine) روی **Core 1 (APP_CPU)** اجرا می‌شوند؛ تحویل فرمان‌های MQTT بین دو هسته از طریق حلقه Lock-Free `FramedSpscRing<2048>` با چک ~۲ سیکلی داخل IRAM انجام می‌شود.
- **Object Pooling و Zero-Copy در مسیرهای داغ:** تخصیص‌های تکراری `SegmentUpdateRuleRequestEvent` (~736 B) با `StaticObjectPool` (O(1) با `__builtin_ctz`) حذف شد، کپی‌های ۷۲۴ بایتی `RuleConfig` در `PinManager::getRuleByPin()` به `const RuleConfig&` تبدیل شد، و ارسال/پارس MQTT و WebSocket (کلاینت و سرور) به `const char*` و `publishState()` بدون تخصیص `String` روی Heap بازنویسی شدند.
- **مسیرهای داغ صفر-سربار (IRAM Hot Path) & Zero-Heap SBO:** تمام چک‌های دوره‌ای `loop()` مستقیماً در IRAM اینلاین شده‌اند؛ کالبک‌های `FastFunction<..., 16>` (`32 B` کل)، `-fno-exceptions`/`-fno-rtti` و شتاب‌دهنده سخت‌افزاری `mbedtls_sha1` فعال هستند.

---

## مستندات فنی (`docs/`)

- [`include/ProjectConfig.h`](include/ProjectConfig.h) — فایل متمرکز فلگ‌ها و توکن‌های Compile-Time کل پروژه (Single Source of Truth)
- [`docs/CLANG_TOOLING_GUIDE.md`](docs/CLANG_TOOLING_GUIDE.md) — راهنمای ابزارهای `clang-format`، `clang-tidy`، `clangd` و `compile_commands.json`
- [`docs/RAM_OPTIMIZATION_REVERT_GUIDE.md`](docs/RAM_OPTIMIZATION_REVERT_GUIDE.md) — مستندات بهینه‌سازی RAM، Flash، IRAM و نقاط داغ و روش بازگردانی از طریق `ProjectConfig.h`
- [`docs/ANALOG_INPUT_SPEC.md`](docs/ANALOG_INPUT_SPEC.md) — مشخصات ورودی آنالوگ (ADC1، هیسترزیس و کالیبراسیون)
- [`docs/ANALOG_OUTPUT_SPEC.md`](docs/ANALOG_OUTPUT_SPEC.md) — مشخصات خروجی آنالوگ (PWM / LEDC)
- [`docs/RULE_ENGINE_V2_DASHBOARD_SPEC.md`](docs/RULE_ENGINE_V2_DASHBOARD_SPEC.md) — مشخصات موتور قوانین v2 (چندبازه‌ای، دوبارکلیک و شرط‌ها)
- [`docs/VIRTUAL_SEGMENTS_DASHBOARD_SPEC.md`](docs/VIRTUAL_SEGMENTS_DASHBOARD_SPEC.md) — مشخصات سگمنت‌های مجازی و نودهای کمکی
- [`docs/SEGMENT_ID_SYNC_DASHBOARD_SPEC.md`](docs/SEGMENT_ID_SYNC_DASHBOARD_SPEC.md) — همگام‌سازی شناسه سگمنت‌ها
- [`docs/WIFI_MQTT_DASHBOARD_SPEC.md`](docs/WIFI_MQTT_DASHBOARD_SPEC.md) — مشخصات پیکربندی Wi-Fi، SoftAP، mDNS و MQTT
- [`docs/COMMAND_ACK_UI_DASHBOARD_SPEC.md`](docs/COMMAND_ACK_UI_DASHBOARD_SPEC.md) — مشخصات تأیید فرمان‌ها (ACK) در داشبورد
- [`AGENTS.md`](AGENTS.md) — دستورالعمل‌های استاندارد توسعه و اجرای دستورات
