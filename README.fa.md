<div dir="rtl" align="center">

<div dir="ltr">

<img src="docs/assets/logo.png" alt="JarOS — یک سیستم‌عامل کوچک، داخل یک شیشهٔ مربای باز" width="720">

</div>

**JarOS** — یک سیستم‌عامل کوچک، داخل یک شیشهٔ مربای باز.

بوت‌لودر اختصاصی UEFI و BIOS · کرنل bare-metal برای x86-64 · شل زنده و تعاملی —
**بدون هیچ بوت‌لودر، کرنل یا libc بیگانه در مسیر بوت.**

[![Build JarOS ISO](https://github.com/Daronely/JarOS/actions/workflows/build.yml/badge.svg)](https://github.com/Daronely/JarOS/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-0.4.0%20%22Live%20Ember%22-FFB000)](https://github.com/Daronely/JarOS/releases)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.24743692.svg)](https://doi.org/10.5281/zenodo.24743692)
[![ORCID](https://img.shields.io/badge/ORCID-0009--0009--0533--6666-A6CE39)](https://orcid.org/0009-0009-0533-6666)

[English](README.md) | فارسی

</div>

---

<div dir="rtl">

## JarOS چیست؟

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

| `install` — یک نصب‌کنندهٔ واقعی | |
|:---:|:---:|
| <img src="docs/assets/install.png" width="420" alt="دستور install در حال نوشتن MBR و FAT16 روی هارددیسک"> | |

## امتحانش کنید (۳ گام)

۱. **ایزو را بردارید** — فایل `JarOS-0.4.0-x86_64.iso` را از
   [آخرین Release](https://github.com/Daronely/JarOS/releases) بگیرید —
   بعد از **هر** push روی `main` یک ایزوی تازه به Release اضافه می‌شود،
   پس همیشه به‌روز است. (یا آرتیفکت `JarOS-0.4.0-x86_64-ISO` از هر
   اجرای [Actions](https://github.com/Daronely/JarOS/actions).)

۲. **یک ماشین مجازی بسازید** — VMware Workstation Pro: نوع
   *Linux / Other Linux 5.x kernel 64-bit*، فریم‌ور **UEFI** (بدون Secure
   Boot)، ایزو داخل درایو CD، و **یک هارددیسک با کنترلر IDE** —
   (VM Settings → Add → Hard Disk → Bus: **IDE**؛ ۱ تا ۲ گیگابایت کافی
   است). نصب‌کنندهٔ JarOS (`install`) روی همین دیسک می‌نویسد.

۳. **روشن کنید** ← رابط بوت کهربایی با مراحل واقعی `[ OK ]` ←
   `jaros@live:~$`. دستور `help` را بزنید؛ بعد `install` و تأیید با
   `yes` — JarOS بوت‌لودر و کرنل خودش را روی هارددیسک می‌نویسد. CD را
   قطع کنید و دوباره روشن کنید: ماشین خودش از هارد بوت می‌شود.

بدون VMware؟ در QEMU اجرایش کنید — همان تنظیمی که تست خودکار استفاده
می‌کند:

<div dir="ltr">

```bash
sudo apt install qemu-system-x86 ovmf            # Debian / Ubuntu
truncate -s 128M jaros.img                       # دیسک خالی برای نصب
cp /usr/share/OVMF/OVMF_VARS_4M.fd VARS.fd      # OVMF در VARS می‌نویسد
qemu-system-x86_64 -machine pc -m 512 -vga std \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,file=VARS.fd \
    -drive file=jaros.img,format=raw,if=ide,index=0,media=disk \
    -cdrom JarOS-0.4.0-x86_64.iso
```

</div>

> **دستور `install` پیام «no ATA hard disks detected on this machine»
> می‌دهد؟** درایور ATA نصب‌کننده فعلاً فقط دیسک‌های باس قدیمی IDE را
> می‌بیند؛ دیسک‌های NVMe/SATA/SCSI هنوز برایش دیده نمی‌شوند. در VMware
> باس هارددیسک را روی **IDE** بگذارید (نه NVMe/SATA/SCSI)؛ در QEMU دیسک
> را با `if=ide` وصل کنید (همان‌طور که در بلوک بالا آمده). بعد دوباره
> `install` را بزنید.

راهنمای کامل VMware همراه با رفع اشکال: [docs/VMWARE.md](docs/VMWARE.md)

## ساخت از سورس

<div dir="ltr">

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
git clone https://github.com/Daronely/JarOS && cd JarOS
make iso     # -> JarOS-0.4.0-x86_64.iso
```

</div>

دستور `make check` ساختار ایزو را اعتبارسنجی می‌کند؛ `make test` ایزو را
زیر QEMU + OVMF بوت می‌کند و کل شل را می‌سنجد — ۴۴ بررسی، شامل نصب کامل
و بوت سرد از دیسک نصب‌شده. جزئیات بیشتر: [docs/BUILD.md](docs/BUILD.md).

## داخل شیشه چیست؟

| لایه | چه چیزی واقعی است |
|---|---|
| **بوت‌لودر** (`boot/`) | برنامهٔ PE32+ خودنویس (بدون EDK2 و gnu-efi) با رابط بوت سه‌مرحله‌ای و نوار پیشرفت واقعی؛ اعتبارسنجی کامل ELF64 — به‌علاوه مسیر بوت BIOS نوشته‌شده از صفر (۰.۴.۰) |
| **کرنل** (`kernel/`) | ELF64 آزاد در ۲ مگابایت: GDT/IDT، مدیریت استثنا، PIC/PIT/RTC، کیبورد PS/2 با وقفه، کنسول فریم‌بافر با ۵ اندازهٔ فونت، درایور ATA/ATAPI، مدیریت توان |
| **شل زنده** (`shell/`) | `jaros@live:~$` با ویرایش خط و تاریخچهٔ دستورها؛ ۱۹ دستور واقعی از جمله `install` که MBR و فایل‌سیستم FAT16 واقعی می‌نویسد و فریم‌ور واقعی خودش بوتش می‌کند |

## مقاله

JarOS با یک مقالهٔ منتشرشده همراه است —
«The Jar Hypothesis: An Exploration of Reality, Existence, and the Universe
Within a Jar» نوشتهٔ امیرعلی قددوسی (Amirali Ghoddousi)، ۲۰۲۶:

- متن کامل در Zenodo: [10.5281/zenodo.24743692](https://zenodo.org/records/24743692) (CC BY 4.0)
- نویسنده: [ORCID 0009-0009-0533-6666](https://orcid.org/0009-0009-0533-6666)
- فایل‌های PDF داخل همین مخزن: [انگلیسی](docs/papers/JarOS_Paper_EN.pdf) · [فارسی](docs/papers/JarOS_Paper_FA.pdf)

## مستندات

| سند | محتوا |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | معماری، جریان بوت، تصمیم‌های طراحی |
| [docs/BOOT_PROTOCOL.md](docs/BOOT_PROTOCOL.md) | قرارداد بوت‌لودر ↔ کرنل |
| [docs/BUILD.md](docs/BUILD.md) | سیستم ساخت، ساختار ایزو، ابزارها |
| [docs/SHELL.md](docs/SHELL.md) | مرجع دستورها |
| [docs/VMWARE.md](docs/VMWARE.md) | راهنمای VMware Workstation Pro |
| [docs/TESTING.md](docs/TESTING.md) | تست خودکار چه چیزهایی را می‌سنجد |

## دامنهٔ نسخهٔ 0.4.0 (عمداً)

مینیمال اما واقعی: بدون دسکتاپ، شبکه و محیط گرافیکی — معماری برای
افزودن همهٔ آن‌ها جای تمیز گذاشته است (نقشهٔ راه در
[ARCHITECTURE.md](docs/ARCHITECTURE.md)). هرچه پیاده شده واقعی است: مقادیر
از سخت‌افزار خوانده می‌شوند، `uptime` وقفه‌های واقعی تایمر را می‌شمارد،
`reboot` واقعاً ری‌استارت می‌کند و `install` یک MBR و FAT16 واقعی
می‌نویسد.

## مجوز

MIT — [LICENSE](LICENSE). فونت داخلی از DejaVu Sans Mono رندر شده
(توزیع آزاد؛ ببینید [tools/mkfont.py](tools/mkfont.py)).

</div>
