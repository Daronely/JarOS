<div dir="rtl" align="center">

<div dir="ltr">

<img src="docs/assets/logo.png" alt="JarOS — یک سیستم‌عامل کوچک، داخل یک شیشهٔ مربای باز" width="720">

</div>

**JarOS** — یک سیستم‌عامل کوچک، داخل یک شیشهٔ مربای باز.

بوت‌لودر اختصاصی UEFI و BIOS · کرنل bare-metal برای x86-64 · شل زنده و تعاملی —
**بدون هیچ بوت‌لودر، کرنل یا libc بیگانه در مسیر بوت.**

[![Build JarOS ISO](https://github.com/Daronely/JarOS/actions/workflows/build.yml/badge.svg)](https://github.com/Daronely/JarOS/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-0.4.2%20%22Live%20Ember%22-FFB000)](https://github.com/Daronely/JarOS/releases)
[![Firmware](https://img.shields.io/badge/boot-UEFI%20%2B%20BIOS%20(CSM)-76B900)](docs/BUILD.md)
[![Tests](https://img.shields.io/badge/QEMU%20tests-44%2F44%20PASS-33C355)](docs/TESTING.md)
[![BIOS tests](https://img.shields.io/badge/SeaBIOS-32%2F32%20PASS-33C355)](docs/TESTING.md)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.24743692.svg)](https://doi.org/10.5281/zenodo.24743692)
[![ORCID](https://img.shields.io/badge/ORCID-0009--0009--0533--6666-A6CE39)](https://orcid.org/0009-0009-0533-6666)

<div dir="ltr">

[![Download ISO](https://img.shields.io/badge/⬇_Download-JarOS--0.4.2--x86__64.iso-FFB000?style=for-the-badge)](https://github.com/Daronely/JarOS/releases/download/latest/JarOS-0.4.2-x86_64.iso)
[![Paper](https://img.shields.io/badge/Paper-The_Universe_in_a_Jar-9C6ADE?style=for-the-badge)](docs/papers/JarOS_Paper_FA.pdf)

</div>

[English](README.md) | فارسی | [وب‌سایت](https://jx3.ir/)

</div>

---

<div dir="rtl">

## JarOS چیست؟

**راهنمای سریع:** [ساخت](docs/BUILD.md) · [معماری](docs/ARCHITECTURE.md) ·
[آزمون‌ها](docs/TESTING.md) · [تغییرات نسخه](CHANGELOG.md) ·
[راهنمای عامل بعدی](AI_PROMPT.md)

> **سیستم‌عامل آزمایشی است؛ ابتدا در ماشین مجازی یک‌بارمصرف اجرا کنید.**
> دستور `install` و نوشتن ISO روی USB می‌تواند اطلاعات قبلی را پاک کند.
> نصب‌کننده فقط دیسک IDE/ATA با سکتور منطقی ۵۱۲ بایت را پشتیبانی می‌کند؛
> پشتیبانی NVMe/AHCI هنوز پیاده‌سازی نشده است.

### تازه‌های نسخهٔ 0.4.2

- سطح دستورهای پایهٔ x86-64 صریح شده است؛ پیش‌فرض x86-64-v3 کامپایلر CI
  دیگر دستورهای ناسازگار تولید نمی‌کند و برای این مورد آزمون اضافه شده است.
- اعتبارسنجی مشترک و مقاوم در برابر سرریز برای ELF در هر دو مسیر بوت.
- بررسی محدودهٔ کش نصب‌کننده و هندسهٔ واقعی FAT16 پیش از نوشتن دیسک.
- جلوگیری از سرریز تخصیص حافظه و رد نقشه‌های حافظهٔ نامعتبر.
- اصلاح بازیابی سگمنت، CPUID، خواندن FAT و هم‌پوشانی بافرهای BIOS.
- بوت BIOS واقعاً به شل می‌رسد: عرض آدرس، جدول‌های صفحهٔ ۶۴بیتی، GDT،
  انتخاب حالت VBE و نام‌های دقیق 8.3 اصلاح شده‌اند.
- آزمون‌های بازگشت با Sanitizer و بازسازی خودکار پس از تغییر هدرها.
- خواندن نسخهٔ ساخت، شناسهٔ ISO و نام خروجی‌های CI از هدر مشترک.

برای هر تحویل، نسخه را افزایش دهید، مستندات را هماهنگ کنید و فایل
`AI_PROMPT.md` را برای نفر بعدی کامل‌تر کنید. هیچ توکن یا رمز دسترسی را
در مخزن ثبت نکنید. قبولی آزمون‌ها به معنای نبود همهٔ باگ‌ها نیست.

JarOS یک **سیستم‌عامل مستقل x86-64، نوشته‌شده از صفر** با C و NASM است.
روی فریم‌ور UEFI **و** BIOS قدیمی بوت می‌شود، سخت‌افزار واقعی همان ماشین را
شناسایی و اعتبارسنجی می‌کند و شما را وارد یک شل زنده و تعاملی می‌کند. بدون
GRUB، بدون Limine، بدون systemd-boot و بدون لینوکس — همه‌چیز از تصویر El
Torito تا آخرین دستور شل، داخل همین مخزن است. بخوانیدش، تغییرش دهید، مالکش
باشید — خط به خط.

<div dir="ltr">

```
UEFI / BIOS firmware
    |
    v
JarOS Bootloader  (PE32+ EFI app + 16-bit BIOS stages, this repo)
    |  hardware detection - memory map - CPUID - graphics - validation
    v
JarOS Kernel      (bare-metal ELF64 at 2 MiB, this repo)
    |  GDT/IDT - exceptions - PIT - PS/2 - framebuffer console
    v
JarOS Live Shell  (interactive, this repo)
```

</div>

> **چرا JarOS ساخته شد؟** — لینوکس و ویندوز دهه‌ها وزن انباشته به شما
> می‌دهند: میلیون‌ها خط کد که هرگز نمی‌توانید کامل بخوانید و لایه‌هایی که
> هرگز نمی‌توانید کامل کنترل کنید. JarOS شرط مخالف را می‌بندد: یک
> سیستم‌عامل کوچک و حرفه‌ای که سرتاسرش را می‌فهمید و هر خطش را خودتان
> کنترل می‌کنید.

## تصاویر

| بوت — شناسایی واقعی سخت‌افزار | شل زنده — `jaros@live:~$` |
|:---:|:---:|
| <img src="docs/assets/boot.png" width="420" alt="رابط بوت کهربایی JarOS با بررسی‌های واقعی سخت‌افزار"> | <img src="docs/assets/shell.png" width="420" alt="شل زندهٔ JarOS با لوگوی شیشهٔ مربای باز"> |

| `install` — یک نصب‌کنندهٔ واقعی | لوگوی شیشهٔ باز |
|:---:|:---:|
| <img src="docs/assets/install.png" width="420" alt="دستور install در حال نوشتن MBR و FAT16 روی هارددیسک"> | <img src="docs/assets/logo.png" width="420" alt="لوگوی JarOS: یک شیشهٔ مربای باز با نوشتهٔ JarOS کنارش"> |

## امتحانش کنید (۳ گام)

۱. **ایزو را بردارید** — فایل `JarOS-0.4.2-x86_64.iso` را از
   [آخرین Release](https://github.com/Daronely/JarOS/releases) بگیرید —
   بعد از **هر** push روی `main` یک ایزوی تازه به Release اضافه می‌شود،
   پس همیشه به‌روز است.

۲. **یک ماشین مجازی بسازید** — VMware Workstation Pro: نوع
   *Linux / Other Linux 5.x kernel 64-bit*، فریم‌ور **UEFI** (بدون Secure
   Boot)، ایزو داخل درایو CD، و **یک هارددیسک با کنترلر IDE** —
   (VM Settings → Add → Hard Disk → Bus: **IDE**؛ ۱ تا ۲ گیگابایت کافی
   است). نصب‌کنندهٔ JarOS (`install`) روی همین دیسک می‌نویسد.

۳. **روشن کنید** ← رابط بوت کهربایی با مراحل واقعی `[ OK ]` ←
   `jaros@live:~$`. دستور `help` را بزنید؛ بعد `install` و تأیید با
   `yes` — JarOS بوت‌لودر و کرنل خودش را روی هارددیسک می‌نویسد. CD را
   قطع کنید و دوباره روشن کنید: ماشین **خودش، از دیسک خودش** بوت می‌شود.

<details>
<summary><b>بدون VMware؟ در QEMU اجرایش کنید</b> — همان تنظیمی که تست خودکار استفاده می‌کند</summary>

<div dir="ltr">

```bash
sudo apt install qemu-system-x86 ovmf            # Debian / Ubuntu
truncate -s 128M jaros.img                       # دیسک خالی برای نصب
cp /usr/share/OVMF/OVMF_VARS_4M.fd VARS.fd      # OVMF در VARS می‌نویسد
qemu-system-x86_64 -machine pc -m 512 -vga std \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,file=VARS.fd \
    -drive file=jaros.img,format=raw,if=ide,index=0,media=disk \
    -cdrom JarOS-0.4.2-x86_64.iso
```

</div>
</details>

<details>
<summary><b>نوشتن ایزو روی فلش USB</b> — روی UEFI و BIOS هر دو بوت می‌شود</summary>

ایزو یک MBR ایزوهایبرید دست‌ساز دارد: با `dd` روی فلش بریزید و روی هر دو
نسل فریم‌ور بوت می‌شود.

<div dir="ltr">

```bash
sudo dd if=JarOS-0.4.2-x86_64.iso of=/dev/sdX bs=4M status=progress && sync
```

</div>
</details>

> **دستور `install` پیام «no ATA hard disks detected on this machine»
> می‌دهد؟** درایور ATA نصب‌کننده فعلاً فقط دیسک‌های باس قدیمی IDE را
> می‌بیند؛ دیسک‌های NVMe/SATA/SCSI هنوز برایش دیده نمی‌شوند. در VMware
> باس هارددیسک را روی **IDE** بگذارید (نه NVMe/SATA/SCSI)؛ در QEMU دیسک
> را با `if=ide` وصل کنید (همان‌طور که در بلوک بالا آمده). بعد دوباره
> `install` را بزنید.

> **VMware پیام «Cannot connect the virtual device sata0:1» می‌دهد؟**
> جواب **No** بدهید و بعد درایو CD/DVD خراب را درست کنید:
> VM Settings → CD/DVD → *Use ISO image file* (یا درایو را حذف و دوباره
> اضافه کنید). راه‌حل کامل در
> [جدول رفع اشکال](docs/VMWARE.md#troubleshooting).

راهنمای کامل VMware: [docs/VMWARE.md](docs/VMWARE.md)

## ساخت از سورس

<div dir="ltr">

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
git clone https://github.com/Daronely/JarOS && cd JarOS
make iso     # -> JarOS-0.4.2-x86_64.iso
```

</div>

| هدف | چه کاری می‌کند |
|---|---|
| `make iso` | ساخت بوت‌لودر + کرنل + مراحل BIOS و بسته‌بندی ایزوی دو-بوته |
| `make check` | اعتبارسنجی ساختار ایزو (El Torito ×2، FAT16، PE32+، ELF64) |
| `make test` | بوت زیر QEMU + OVMF و سنجش کل شل — **۴۴ بررسی**، شامل نصب و بوت سرد از دیسک، با اسکرین‌شات و لاگ سریال در `test/` |
| `make test-unit` | ۷۱ بررسی C با ASan/UBSan، سه آزمون کاتالوگ و یک بررسی سطح دستورهای CPU |
| `make test-bios` | بوت SeaBIOS، بررسی جدول صفحه و چهار فایل، اجرای شل و خاموش‌شدن واقعی ACPI |
| `make font` | بازتولید فونت بیت‌مپی ۵-اندازهٔ داخلی از یک TTF سیستمی |

جزئیات بیشتر: [docs/BUILD.md](docs/BUILD.md).

## داخل شیشه چیست؟

| لایه | چه چیزی واقعی است |
|---|---|
| **بوت‌لودر** (`boot/`) | برنامهٔ PE32+ خودنویس (بدون EDK2 و gnu-efi) با رابط بوت سه‌مرحله‌ای و نوار پیشرفت واقعی؛ اعتبارسنجی کامل ELF64 — به‌علاوه مسیر بوت BIOS نوشته‌شده از صفر (۰.۴.۰): مرحلهٔ ۱۶-بیتی real mode، خواننده‌های CHS و LBA، unreal mode ← long mode، پردازندهٔ C شصت‌وچهار-بیتی |
| **کرنل** (`kernel/`) | ELF64 آزاد در ۲ مگابایت: GDT/IDT، مدیریت استثنا با دامپ رجیسترها، PIC/PIT/RTC، کیبورد PS/2 با وقفه، کنسول فریم‌بافر با ۵ اندازهٔ فونت و گلیف‌های جدول‌کشی، درایور ATA/ATAPI و نوشتن FAT16، مدیریت توان EFI و ACPI |
| **شل زنده** (`shell/`) | `jaros@live:~$` با ویرایش خط و تاریخچهٔ دستورها؛ ۱۹ دستور واقعی از جمله `install` که MBR و فایل‌سیستم FAT16 واقعی می‌نویسد و فریم‌ور واقعی خودش بوتش می‌کند |

### ۱۹ دستور شل

`help` · `about` · `version` · `sysinfo` · `cpuinfo` · `meminfo` · `bootinfo`
· `diskinfo` · `uptime` · `date` · `echo` · `history` · `clear` · `reboot`
· `shutdown` · `hiss` (خاموش‌کردن) · `br` / `sr` (فونت بزرگ‌تر/کوچک‌تر) ·
`install`

هر مقداری که چاپ می‌کنند، موقع اجرا از خود سخت‌افزار خوانده می‌شود — هیچ
رشتهٔ از-پیش‌نوشته‌شده‌ای در کار نیست.

## واقعاً تست شده

هارنس خودکار (`tools/run_qemu_test.py`) ایزو را با OVMF بوت می‌کند،
کلیدهای واقعی PS/2 را از طریق QMP می‌فرستد و روی لاگ سریال ادعا می‌سازد:

- ✅ ۴۴/۴۴ بررسی اجرایی UEFI و ۳۲/۳۲ بررسی BIOS؛ اعتبارسنجی ساختار جداگانه پاس شده است.
- ✅ `install` واقعاً MBR و FAT16 می‌نویسد ← ماشین **بدون ایزو، از دیسک خودش بوت می‌شود**
- ✅ `reboot` واقعاً ری‌استارت می‌کند، `shutdown` و `hiss` واقعاً خاموش می‌کنند (ACPI S5)
- ✅ برای هر مرحله اسکرین‌شات و لاگ سریال گرفته می‌شود (`test/` بعد از `make test`)

## مقاله — «کیهان داخل یک شیشه»

JarOS با یک مقالهٔ منتشرشده همراه است —
«The Jar Hypothesis: An Exploration of Reality, Existence, and the Universe
Within a Jar» نوشتهٔ امیرعلی قددوسی (Amirali Ghoddousi)، ۲۰۲۶. مقاله یک
پرسش عامیانه را جدی می‌گیرد: *اگر یک تیله داخل شیشهٔ شیشه‌ای بیندازیم و
درش را ببندیم، مگر یک کیهان نساخته‌ایم؟* — و چهار اصل ابطال‌پذیر از آن
استخراج می‌کند (شیشه = جداسازی، درِ شیشه = رابط سیستم‌کال باریک، تیله =
واحد اجرا، طبقه = زمان‌بند)، هرکدام با تناظر یک‌به‌یک با مکانیزم‌های
کرنل. فلسفه به تست پذیرش تبدیل می‌شود: جداسازی، کامل‌بودن رابط،
قابل‌شمردن، متناهی‌بودن.

- متن کامل در Zenodo: [10.5281/zenodo.24743692](https://zenodo.org/records/24743692) (CC BY 4.0)
- نویسنده: [ORCID 0009-0009-0533-6666](https://orcid.org/0009-0009-0533-6666)
- فایل‌های PDF داخل همین مخزن: [انگلیسی](docs/papers/JarOS_Paper_EN.pdf) · [فارسی](docs/papers/JarOS_Paper_FA.pdf)

## مستندات

| سند | محتوا |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | معماری، جریان بوت، تصمیم‌های طراحی، نقشهٔ راه |
| [docs/BOOT_PROTOCOL.md](docs/BOOT_PROTOCOL.md) | قرارداد بوت‌لودر ↔ کرنل |
| [docs/BUILD.md](docs/BUILD.md) | سیستم ساخت، ساختار ایزو، ابزارها |
| [docs/SHELL.md](docs/SHELL.md) | مرجع دستورها |
| [docs/VMWARE.md](docs/VMWARE.md) | راهنمای VMware + رفع اشکال |
| [docs/TESTING.md](docs/TESTING.md) | تست خودکار چه چیزهایی را می‌سنجد |

## سوال‌های پرتکرار

**این یک توزیع لینوکس است؟** نه. هیچ لینوکسی در آن نیست — نه در مسیر بوت،
نه در userland، حتی یک libc هم نه. کرنل یک ELF64 آزاد است که با
`-nostdlib -fno-builtin` ساخته می‌شود.

**می‌توانم سیستم اصلی‌ام باشد؟** هنوز نه — نسخهٔ 0.4.2 عمداً یک سیستم
زنده است: بوت کنید، بگردید، روی دیسک نصب کنید. شبکه، SMP و userland
ماندگار در نقشهٔ راه هستند (بخش ۷ مقاله هر مایل‌استون را به اصلش گره
زده است).

**چرا هارددیسک فقط IDE است؟** نصب‌کنندهٔ 0.4.2 از درایور ATA PIO قدیمی
می‌نویسد. مسیرهای NVMe/AHCI مایل‌استون M2 نقشهٔ راه‌اند؛ مسیر نصب از
سمت فریم‌ور UEFI هنوز پیاده‌سازی نشده است.

**روی سخت‌افزار واقعی بوت می‌شود؟** روی OVMF (پیاده‌سازی مرجع UEFI) و
SeaBIOS تست شده است. رفتارهای عجیب ماشین‌های واقعی دقیقاً همان
گزارش‌هایی است که کمک می‌کند — لاگ سریال را ضمیمه کنید. بوت‌لودر UEFI
و کرنل روی COM1 لاگ می‌شوند؛ مراحل real-mode در BIOS پیش از شروع
بخش C، پیام‌ها را روی خروجی متنی VGA نشان می‌دهند.

## دامنهٔ نسخهٔ 0.4.2 (عمداً)

مینیمال اما واقعی: بدون دسکتاپ، شبکه و محیط گرافیکی — معماری برای
افزودن همهٔ آن‌ها جای تمیز گذاشته است. هرچه پیاده شده واقعی است: مقادیر
از سخت‌افزار خوانده می‌شوند، `uptime` وقفه‌های واقعی تایمر را می‌شمارد،
`reboot` واقعاً ری‌استارت می‌کند و `install` یک MBR و FAT16 واقعی
می‌نویسد.

## مجوز

MIT — [LICENSE](LICENSE). فونت داخلی از DejaVu Sans Mono رندر شده
(توزیع آزاد؛ ببینید [tools/mkfont.py](tools/mkfont.py)).

---

<div dir="rtl" align="center">

**JarOS** · یک شیشهٔ باز، یک سیستم‌عامل، یک کیهان کوچک.

[⬇ دانلود ایزو](https://github.com/Daronely/JarOS/releases/download/latest/JarOS-0.4.2-x86_64.iso) ·
[📄 خواندن مقاله](https://zenodo.org/records/24743692) ·
[🌐 وب‌سایت](https://jx3.ir/)

</div>
