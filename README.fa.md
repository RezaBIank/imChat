<div dir="rtl" align="right">

# ImChat – جایگزین چت SA-MP (0.3.7 R1)

**زبان / Language:** 🇮🇷 فارسی · [🇬🇧 English](README.md)

## معرفی

**imChat** یک سیستم چت جایگزین برای **GTA San Andreas Multiplayer (SA-MP)** است که با استفاده از <span dir="ltr">C++</span>، <span dir="ltr">Dear ImGui</span> و <span dir="ltr">Direct3D 9</span> توسعه داده شده است.

این پروژه چت پیش‌فرض <span dir="ltr">SA-MP</span> را غیرفعال می‌کند و یک رابط چت سفارشی مبتنی بر <span dir="ltr">ImGui</span> را جایگزین آن می‌کند. این رابط امکاناتی مانند نمایش بهتر متن، پشتیبانی از زبان فارسی، نمایش متن راست‌به‌چپ (<span dir="ltr">RTL</span>) و انتخاب‌گر ایموجی را فراهم می‌کند.

خروجی پروژه یک ماژول <span dir="ltr">ASI</span> با معماری ۳۲ بیتی است.

## سازگاری

- <span dir="ltr">**SA-MP 0.3.7 R1**</span>
- <span dir="ltr">**AG:SAL — ArSaCiA Game's launcher**</span> برای محیط <span dir="ltr">SA-MP</span>.

<span dir="ltr">imChat</span> با <span dir="ltr">SA-MP 0.3.7 R1</span> روی نسخه <span dir="ltr">GTA San Andreas 1.0 US</span> سازگار است و امکان استفاده از آن با لانچر اختصاصی <span dir="ltr">AG:SAL</span> نیز وجود دارد.

هنگام اجرا، ساختار حافظه مورد انتظار <span dir="ltr">GTA</span> و ساختار ورودی <span dir="ltr">SA-MP</span> بررسی می‌شوند. اگر این بررسی‌ها موفقیت‌آمیز نباشند، فرایند نصب <span dir="ltr">Hook</span>ها متوقف می‌شود.

از آنجا که پیاده‌سازی پروژه به آدرس‌های حافظه و ساختارهای مختص کلاینت وابسته است، سازگاری ممکن است به نسخه دقیق بازی و لانچر بستگی داشته باشد.

این پروژه مستقل و غیررسمی است و مورد تأیید یا پشتیبانی <span dir="ltr">ArSaCiA</span> نیست.

## قابلیت‌ها

- رابط چت سفارشی مبتنی بر <span dir="ltr">ImGui</span> برای جایگزینی چت پیش‌فرض <span dir="ltr">SA-MP</span>.
- چند حالت مختلف برای نمایش چت.
- پشتیبانی از ورود و نمایش متن انگلیسی و فارسی.
- پشتیبانی از نمایش راست‌به‌چپ (<span dir="ltr">RTL</span>) برای متن فارسی و امکان ورود متن عربی در سطح پایه.
- پشتیبانی از زبان عربی محدود است و ممکن است متن در همه شرایط به‌درستی نمایش داده نشود.
- انتخاب‌گر ایموجی بر اساس استاندارد <span dir="ltr">Unicode Emoji 17</span>.
- شامل ۴٬۰۰۹ تصویر <span dir="ltr">PNG</span> از <span dir="ltr">Twemoji 17.0.3</span>.
- استفاده از فونت <span dir="ltr">Inter</span> برای متن لاتین و <span dir="ltr">Vazirmatn</span> برای حروف فارسی و عربی.
- فونت آیکون <span dir="ltr">Lucide</span> به‌صورت جداگانه از فونت‌های متنی جاسازی شده است.
- فونت‌ها، تنظیمات و تصاویر ایموجی در فایل خروجی ماژول قرار می‌گیرند.

## پشتیبانی زبان‌ها

| زبان    | وضعیت پشتیبانی                                                     |
|---------|--------------------------------------------------------------------|
| انگلیسی | پشتیبانی می‌شود                                                     |
| فارسی   | زبان اصلیِ پشتیبانی‌شده، همراه با نمایش راست‌به‌چپ                     |
| عربی    | پشتیبانی پایه از راست‌به‌چپ؛ نمایش و شکل‌دهی حروف ممکن است محدود باشد |

**توجه:** فارسی زبان اصلیِ پشتیبانی‌شده در حالت راست‌به‌چپ است. امکان وارد کردن و نمایش متن عربی نیز تا حدی وجود دارد؛ اما اتصال صحیح حروف و نمایش دقیق متن عربی در همه شرایط تضمین نمی‌شود.

## ساخت پروژه در ویندوز

### پیش‌نیازها

- ویندوز و <span dir="ltr">Visual Studio 2022</span> یا <span dir="ltr">Build Tools</span> سازگار با آن.
- ورک‌لود <span dir="ltr">Desktop development with C++</span>.
- کامپایلر <span dir="ltr">MSVC v143</span> و <span dir="ltr">Windows 10/11 SDK</span>.
- <span dir="ltr">Windows PowerShell</span>.

### مراحل ساخت

فایل <code dir="ltr">imChat.vcxproj</code> را در <span dir="ltr">Visual Studio</span> باز کنید و پروژه را با تنظیمات <span dir="ltr">Release \| Win32</span> بسازید؛ یا دستور زیر را در <span dir="ltr">PowerShell</span> اجرا کنید:

</div>

``` powershell
msbuild .\imChat.vcxproj /m /t:Rebuild /p:Configuration=Release /p:Platform=Win32
```

<div dir="rtl" align="right">

پروژه پیش از کامپایل فایل منابع، اسکریپت <code dir="ltr">scripts/Prepare-ImChatResources.ps1</code> را به‌صورت خودکار اجرا می‌کند.

این اسکریپت تطابق ۴٬۰۰۹ کلید کاتالوگ ایموجی با فایل‌های <span dir="ltr">PNG</span> را بررسی می‌کند و فایل <code dir="ltr">imChat.generated.rc</code> را می‌سازد. این فایل تصاویر ایموجی، فونت‌ها و <code dir="ltr">imChat.ini</code> را در خروجی جاسازی می‌کند.

فایل تولیدشده در مخزن <span dir="ltr">Git</span> ثبت نمی‌شود.

### فایل خروجی

ماژول کامپایل‌شده در مسیر زیر قرار می‌گیرد:

</div>

``` text
artifacts/imChat.asi
```

<div dir="rtl" align="right">

در حال حاضر فقط پیکربندی <span dir="ltr">Win32 / x86</span> وجود دارد.

فایل کامپایل‌شده <span dir="ltr">ASI</span> را می‌توانید از [صفحه Releases](https://github.com/RealJoRDeN/imChat/releases) دریافت کنید.

## ساختار مخزن

- <code dir="ltr">main.cpp</code> — پیاده‌سازی اصلی ماژول.
- <code dir="ltr">emoji_catalog.h</code> — کاتالوگ ایموجی‌ها.
- <code dir="ltr">imgui/</code> — سورس <span dir="ltr">Dear ImGui</span> و <span dir="ltr">Backend</span>های مربوط به <span dir="ltr">Win32</span> و <span dir="ltr">Direct3D 9</span>.
- <code dir="ltr">assets/fonts/</code> — فونت‌های <span dir="ltr">Inter</span>، <span dir="ltr">Vazirmatn</span> و <span dir="ltr">Lucide</span>.
- <code dir="ltr">assets/twemoji/72x72/</code> — تصاویر <span dir="ltr">PNG</span> ایموجی‌ها.
- <code dir="ltr">scripts/Prepare-ImChatResources.ps1</code> — اسکریپت بررسی و تولید منابع.
- <code dir="ltr">licenses/</code> و <code dir="ltr">THIRD_PARTY_NOTICES.md</code> — متن مجوزها و اطلاعات مربوط به اجزای شخص ثالث.

## مجوز

**کدهای متعلق به پروژه <span dir="ltr">imChat</span> تحت شرایط <span dir="ltr">All Rights Reserved</span> قرار دارند.**

بدون دریافت اجازه کتبی قبلی از صاحب حقوق، هیچ مجوزی برای کپی، تغییر، بازتوزیع، اعطای مجوز فرعی یا ساخت آثار مشتق‌شده از کدهای متعلق به پروژه داده نمی‌شود.

این محدودیت فقط شامل محتوای متعلق به خود پروژه است. اجزای شخص ثالث همچنان تحت مجوزهای مربوط به خودشان قرار دارند. برای جزئیات به <code dir="ltr">THIRD_PARTY_NOTICES.md</code> و فایل‌های موجود در پوشه <code dir="ltr">licenses/</code> مراجعه کنید.

به‌طور مشخص:

- تصاویر <span dir="ltr">Twemoji</span> تحت مجوز <span dir="ltr">CC BY 4.0</span> منتشر شده‌اند و هنگام بازتوزیع باید انتساب مناسب ارائه شود.
- <span dir="ltr">Dear ImGui</span>، فونت‌ها و فایل‌های آیکون، مجوزهای مستقل خود را دارند.

## سلب مسئولیت

<span dir="ltr">imChat</span> پروژه‌ای مستقل و غیررسمی است. این پروژه وابسته به <span dir="ltr">Rockstar Games</span>، <span dir="ltr">SA-MP</span> یا <span dir="ltr">ArSaCiA</span> نیست و از طرف آن‌ها تأیید یا پشتیبانی نمی‌شود.

فایل‌های بازی و لانچر در این مخزن توزیع نمی‌شوند.

برای اطلاعات بیشتر، فایل‌های زیر را مطالعه کنید:

- [اطلاعیه اجزای شخص ثالث](THIRD_PARTY_NOTICES.md)
- [سیاست امنیتی](SECURITY.md)
- [چک‌لیست انتشار عمومی](PUBLIC_RELEASE_CHECKLIST.md)

------------------------------------------------------------------------

**ساخته‌شده برای <span dir="ltr">SA-MP 0.3.7 R1</span>.**

</div>
