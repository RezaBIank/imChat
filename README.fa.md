<h1 dir="rtl" align="right">imChat — مستندات فارسی</h1>

<p dir="rtl" align="right"><strong>زبان / Language:</strong> 🇮🇷 فارسی · <a href="README.md">🇬🇧 English</a></p>

<hr />

<h2 dir="rtl" align="right">معرفی</h2>
<p dir="rtl" align="right"><strong>imChat</strong> یک رابط چت سفارشی برای بازی <strong>GTA San Andreas Multiplayer (SA-MP)</strong> است. این پروژه با زبان ++C و کتابخانه‌های Dear ImGui و Direct3D 9 توسعه داده شده و خروجی آن یک افزونهٔ ۳۲ بیتی با پسوند <code dir="ltr">.asi</code> است.</p>

<h2 dir="rtl" align="right">سازگاری</h2>
<ul dir="rtl" align="right">
  <li><strong>SA-MP نسخهٔ 0.3.7 R1</strong></li>
  <li><strong>لانچر اختصاصی AG:SAL آرساکیا گیم</strong></li>
  <li>فایل اجرایی مورد انتظار بازی: <strong>GTA San Andreas 1.0 US</strong></li>
</ul>
<p dir="rtl" align="right">این نسخه برای اجرا در محیط SA-MP 0.3.7 R1 و از طریق لانچر اختصاصی AG:SAL در نظر گرفته شده است. چون کد به ساختار حافظه و آدرس‌های مشخصی از کلاینت بازی وابسته است، تغییر نسخهٔ فایل اجرایی یا لانچر ممکن است بر عملکرد آن اثر بگذارد.</p>
<p dir="rtl" align="right">برنامه پیش از نصب Hookها، برخی مشخصه‌های مورد انتظار بازی و ساختار ورودی SA-MP را بررسی می‌کند و در صورت نامعتبر بودن آن‌ها ادامه نمی‌دهد.</p>

<h2 dir="rtl" align="right">امکانات</h2>
<ul dir="rtl" align="right">
  <li>رابط چت سفارشی با چند حالت نمایش.</li>
  <li>پشتیبانی از نوشتن پیام فارسی و متن راست‌به‌چپ.</li>
  <li>انتخاب‌گر ایموجی بر پایهٔ کاتالوگ Unicode Emoji 17.</li>
  <li>شامل ۴۰۰۹ تصویر PNG از مجموعهٔ Twemoji نسخهٔ 17.0.3.</li>
  <li>فونت Inter برای متن لاتین و Vazirmatn برای فارسی و عربی.</li>
  <li>فونت آیکون Lucide.</li>
  <li>تعبیهٔ فونت‌ها، تنظیمات و تصاویر ایموجی در فایل خروجی.</li>
</ul>

<h2 dir="rtl" align="right">پیش‌نیازهای ساخت</h2>
<ul dir="rtl" align="right">
  <li>ویندوز.</li>
  <li>Visual Studio 2022 یا Build Tools سازگار.</li>
  <li>مؤلفهٔ <strong>Desktop development with C++</strong>.</li>
  <li>کامپایلر MSVC v143 و Windows 10/11 SDK.</li>
  <li>Windows PowerShell.</li>
</ul>

<h2 dir="rtl" align="right">روش ساخت</h2>
<ol dir="rtl" align="right">
  <li>فایل <code dir="ltr">imChat.vcxproj</code> را در Visual Studio باز کنید.</li>
  <li>پیکربندی <strong>Release | Win32</strong> را انتخاب کنید.</li>
  <li>پروژه را Build کنید.</li>
</ol>
<p dir="rtl" align="right">همچنین می‌توانید دستور زیر را در پوشهٔ اصلی مخزن، از طریق PowerShell یا Developer Command Prompt اجرا کنید:</p>

```powershell
msbuild .\imChat.vcxproj /m /t:Rebuild /p:Configuration=Release /p:Platform=Win32
```

<p dir="rtl" align="right">پیش از کامپایل منابع، پروژه اسکریپت آماده‌سازی را به‌صورت خودکار اجرا می‌کند. این اسکریپت تعداد و تطابق کلیدهای کاتالوگ ایموجی با تصاویر را بررسی کرده و فایل منابع موردنیاز را تولید می‌کند. تصاویر، فونت‌ها و فایل تنظیمات در فایل نهایی تعبیه می‌شوند.</p>
<p dir="rtl" align="right"><strong>مسیر فایل خروجی:</strong></p>

```text
artifacts/imChat.asi
```

<p dir="rtl" align="right">در حال حاضر فقط نسخهٔ <strong>۳۲ بیتی (Win32 / x86)</strong> پروژه پیکربندی شده است.</p>

<p dir="rtl" align="right">نسخهٔ کامپایل‌شدهٔ فایل <code dir="ltr">ASI</code> را می‌توانید در <a href="https://github.com/RealJoRDeN/imChat/releases">بخش انتشارها (Releases)</a> پیدا کنید.</p>

<h2 dir="rtl" align="right">ساختار مخزن</h2>
<ul dir="rtl" align="right">
  <li><code dir="ltr">main.cpp</code> — کد اصلی پروژه.</li>
  <li><code dir="ltr">emoji_catalog.h</code> — فهرست ایموجی‌ها.</li>
  <li><code dir="ltr">imgui/</code> — کدهای Dear ImGui و رابط‌های Win32 و Direct3D 9.</li>
  <li><code dir="ltr">assets/fonts/</code> — فونت‌ها.</li>
  <li><code dir="ltr">assets/twemoji/72x72/</code> — تصاویر ایموجی.</li>
  <li><code dir="ltr">scripts/Prepare-ImChatResources.ps1</code> — اسکریپت بررسی و آماده‌سازی منابع.</li>
  <li><code dir="ltr">licenses/</code> — مجوزهای اجزای شخص ثالث.</li>
</ul>

<h2 dir="rtl" align="right">مجوز و حقوق استفاده</h2>
<p dir="rtl" align="right"><strong>تمام حقوق کد و محتوای اختصاصی پروژهٔ imChat محفوظ است (All Rights Reserved).</strong></p>
<p dir="rtl" align="right">کپی، تغییر، بازتوزیع، اعطای مجوز فرعی یا ساخت اثر مشتق‌شده از محتوای اختصاصی پروژه، بدون اجازهٔ کتبی قبلی دارندهٔ حقوق مجاز نیست.</p>
<p dir="rtl" align="right">این محدودیت شامل اجزای متعلق به اشخاص یا پروژه‌های دیگر نمی‌شود. هرکدام از این اجزا تحت مجوز مستقل خود باقی می‌مانند. برای اطلاعات بیشتر، فایل <code dir="ltr">THIRD_PARTY_NOTICES.md</code> و پوشهٔ <code dir="ltr">licenses/</code> را ببینید. برای نمونه، تصاویر Twemoji تحت مجوز CC BY 4.0 منتشر شده‌اند و هنگام بازتوزیع باید انتساب مناسب آن‌ها رعایت شود.</p>

<h2 dir="rtl" align="right">سلب مسئولیت</h2>
<p dir="rtl" align="right">imChat پروژه‌ای مستقل و غیررسمی است و وابستگی، تأیید یا پشتیبانی رسمی از سوی Rockstar Games، SA-MP یا آرساکیا گیم را ادعا نمی‌کند. فایل‌های بازی و لانچر در این مخزن توزیع نمی‌شوند.</p>
<p dir="rtl" align="right">برای جزئیات بیشتر، فایل‌های <code dir="ltr">THIRD_PARTY_NOTICES.md</code>، <code dir="ltr">SECURITY.md</code> و <code dir="ltr">PUBLIC_RELEASE_CHECKLIST.md</code> را مطالعه کنید.</p>

<hr />
<p dir="rtl" align="right"><strong>رفتن به نسخهٔ انگلیسی:</strong> <a href="README.md">README.md</a></p>
