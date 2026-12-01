<div dir="rtl" align="center">

```
     _             ___  ____
    | | __ _ _ __ / _ \/ ___|
 _  | |/ _` | '__| | | \___ \
| |_| | (_| | |  | |_| |___) |
 \___/ \__,_|_|   \___/|____/
```

**JarOS** — یک سیستم‌عامل مستقل ۶۴ بیتی، نوشته‌شده از صفر.

بوت‌لودر اختصاصی UEFI · کرنل Bare-Metal · شل تعاملی زنده

[![Build JarOS ISO](https://github.com/Daronely/JarOS/actions/workflows/build.yml/badge.svg)](https://github.com/Daronely/JarOS/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-0.2.0%20%22Live%20Ember%22-FFB000)](https://github.com/Daronely/JarOS/releases)

[English](README.md) | فارسی

</div>

<div dir="rtl">

## JarOS چیست؟

JarOS از یک ایزوی CD/DVD روی فریم‌ور UEFI بوت می‌شود، سخت‌افزار واقعی همان
ماشین را شناسایی و اعتبارسنجی می‌کند و شما را وارد یک شل زنده و تعاملی
می‌کند — **بدون هیچ بوت‌لودر، کرنل یا libc ی متعلق به دیگران در مسیر بوت**.
بدون GRUB، بدون Limine، بدون systemd-boot و بدون لینوکس. همه‌چیز از تصویر
El Torito تا آخرین دستور شل، داخل همین مخزن است.

```
فریم‌ور UEFI
    |
    v
بوت‌لودر JarOS   (برنامه PE32+ خودنویس)
    |   شناسایی سخت‌افزار — نقشه حافظه — CPUID — گرافیک — اعتبارسنجی
    v
ExitBootServices
    |
    v
کرنل JarOS       (ELF64 مستقل)
    |   GDT/IDT — استثناها — تایمر — کیبورد PS/2 — کنسول فریم‌بافر
    v
شل زنده JarOS   (تعاملی)
```

## امکانات

- **بوت‌لودر:** رابط کاربری سه‌مرحله‌ای کهربایی‌رو‌مشکی با نوار پیشرفت
  واقعی؛ شناسایی CPU (نام، خانواده، قابلیت‌ها)، حافظه، فریم‌ور، Secure
  Boot، گرافیک و دستگاه بوت؛ بارگذاری و اعتبارسنجی کامل کرنل ELF64؛
  خروج از Boot Services با نقشه حافظه تازه و پرش به کرنل طبق پروتکل مستند
- **کرنل:** GDT و IDT خودنویس، مدیریت استثناها با صفحه‌ی dump رجیسترها،
  تایمر PIT با فرکانس ۱۰۰ هرتز، ساعت RTC، کیبورد PS/2 با وقفه، کنسول
  متنی روی فریم‌بافر با فونت ۸×۱۶ داخلی و مکان‌نمای چشمک‌زن، مدیر حافظه
  روی نقشه UEFI، خاموش/ری‌استارت از طریق EFI Runtime و ACPI
- **شل زنده:** ویرایش خط، تاریخچه دستورات با کلیدهای بالا/پایین، ۱۴ دستور
  واقعی (`help`، `sysinfo`، `cpuinfo`، `meminfo`، `uptime`، `date`،
  `history`، `echo`، `reboot`، `shutdown` و …)

## اجرا در VMware Workstation Pro

1. فایل ایزو را بردارید (از Releases یا آرتیفکت GitHub Actions).
2. یک ماشین مجازی بسازید: نوع Linux 64-bit، فریم‌ور **UEFI**، بدون هارددیسک،
   ایزو داخل CD-ROM.
3. روشن کنید — صفحه خوش‌آمد JarOS را می‌بینید و بعد از شناسایی و اعتبارسنجی
   سخت‌افزار وارد `jaros@live:~$` می‌شوید. `help` را تایپ کنید.

راهنمای کامل: [docs/VMWARE.md](docs/VMWARE.md)

## ساخت از سورس

```bash
sudo apt install clang lld gcc nasm mtools dosfstools xorriso \
                 python3-pil qemu-system-x86 ovmf
make iso      # ساخت JarOS-0.2.0-x86_64.iso
make check    # اعتبارسنجی ساختار ایزو
make test     # تست کامل بوت و شل با QEMU/OVMF
```

## دامده‌ی نسخه 0.2.0 (عمداً)

این نسخه مینیمال اما واقعی است: بدون دسکتاپ، شبکه و فایل‌سیستم — با این حال
معماری برای افزودن همه آن‌ها آماده است. هرچه پیاده شده واقعی است: مقادیر از
سخت‌افزار خوانده می‌شوند، `uptime` وقفه‌های واقعی تایمر را می‌شمارد و
`reboot` ماشین را واقعاً ری‌استارت می‌کند.

## مجوز

MIT — [LICENSE](LICENSE)

</div>
