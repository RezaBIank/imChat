# imChat

**Language / زبان:** [🇮🇷 فارسی](README.fa.md) · 🇬🇧 English

## Overview

**imChat** is a custom chat interface for **GTA San Andreas Multiplayer (SA-MP)**, built with C++, Dear ImGui, and Direct3D 9. It produces a 32-bit ASI module.

### Compatibility

- **SA-MP 0.3.7 R1**
- **AG:SAL — ArSaCiA Game's dedicated launcher** for its SA-MP environment.

imChat is compatible with **SA-MP 0.3.7 R1** on the **GTA San Andreas 1.0 US executable**, including use with the dedicated **AG:SAL launcher**. Startup now checks the expected GTA memory layout and the SA-MP input structure before installing hooks, and aborts if those checks fail. Since the implementation uses client-specific memory addresses and structures, compatibility can still depend on the exact game and launcher build. The project is independent and unofficial; it is not endorsed or supported by ArSaCiA.

### Features

- Custom chat interface with multiple display modes.
- Message input with Persian and right-to-left text support.
- Unicode Emoji 17-based picker catalogue.
- 4,009 Twemoji 17.0.3 PNG assets.
- Inter for Latin text and Vazirmatn for Persian and Arabic.
- Lucide icon font embedded separately from selectable text fonts.
- Fonts, settings, and emoji images embedded in the output module.

### Build on Windows

Requirements:

- Windows and Visual Studio 2022 or compatible Build Tools.
- **Desktop development with C++** workload.
- MSVC v143 and Windows 10/11 SDK.
- Windows PowerShell.

Open imChat.vcxproj in Visual Studio and build **Release | Win32**, or run:

~~~powershell
msbuild .\imChat.vcxproj /m /t:Rebuild /p:Configuration=Release /p:Platform=Win32
~~~

The project automatically runs scripts/Prepare-ImChatResources.ps1 before compiling the resource file. The script validates the 4,009 catalogue keys against the PNG files and generates imChat.generated.rc, which embeds emoji images, fonts, and imChat.ini. The generated file is not committed.

The output is artifacts/imChat.asi. Only **Win32 / x86** is configured.

You can find the compiled **ASI** file on the [Releases page](https://github.com/RealJoRDeN/imChat/releases).

### Repository layout

- main.cpp — main module implementation.
- emoji_catalog.h — emoji catalogue.
- imgui/ — Dear ImGui source and Win32 / Direct3D 9 backends.
- assets/fonts/ — Inter, Vazirmatn, and Lucide fonts.
- assets/twemoji/72x72/ — bundled emoji PNGs.
- scripts/Prepare-ImChatResources.ps1 — resource validation and generation step.
- licenses/ and THIRD_PARTY_NOTICES.md — third-party license texts and attribution.

### Licensing

**Project-owned imChat code is All Rights Reserved.** No permission is granted to copy, modify, redistribute, sublicense, or create derivative works from project-owned code without prior written permission from the rights holder.

This restriction applies only to project-owned material. Third-party components remain under their respective licenses; see THIRD_PARTY_NOTICES.md and the files in licenses/. In particular, Twemoji graphics are under CC BY 4.0 and require the applicable attribution when redistributed. Dear ImGui, fonts, and icon assets retain their own license terms.

### Disclaimer

imChat is an independent, unofficial project. It is not affiliated with, endorsed by, or supported by Rockstar Games, SA-MP, or ArSaCiA. Game and launcher files are not distributed in this repository.

See THIRD_PARTY_NOTICES.md, SECURITY.md, and PUBLIC_RELEASE_CHECKLIST.md for details.
