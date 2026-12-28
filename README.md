# ImChat -- SA-MP Chat Replacement (0.3.7 R1)

**Language / زبان:** [🇮🇷 فارسی](README.fa.md) · 🇬🇧 English

## Overview

**imChat** is a custom chat replacement for **GTA San Andreas
Multiplayer (SA-MP)**, built with C++, Dear ImGui, and Direct3D 9.

It disables the default SA-MP chat and replaces it with a custom
ImGui-based interface, featuring improved text rendering, Persian
language support, right-to-left (RTL) text handling, and an integrated
emoji picker.

The project produces a 32-bit ASI module.

## Compatibility

-   **SA-MP 0.3.7 R1**
-   **AG:SAL --- ArSaCiA Game's launcher** for its SA-MP environment.

imChat is compatible with **SA-MP 0.3.7 R1** on the **GTA San Andreas
1.0 US executable**, including use with the dedicated **AG:SAL
launcher**.

Startup checks the expected GTA memory layout and SA-MP input structure
before installing hooks, and aborts if those checks fail.

Since the implementation uses client-specific memory addresses and
structures, compatibility may still depend on the exact game and
launcher build.

The project is independent and unofficial; it is not endorsed or
supported by ArSaCiA.

## Features

-   Custom ImGui-based chat interface replacing the default SA-MP chat.
-   Multiple chat display modes.
-   English and Persian text input and display support.
-   Right-to-left (RTL) text handling for Persian and basic Arabic text
    input.
-   Arabic text support is limited and may not render correctly in all
    cases.
-   Unicode Emoji 17-based emoji picker catalogue.
-   4,009 Twemoji 17.0.3 PNG assets.
-   Inter font for Latin text and Vazirmatn for Persian and Arabic
    characters.
-   Lucide icon font embedded separately from selectable text fonts.
-   Fonts, settings, and emoji images embedded in the output module.

## Language Support

  -----------------------------------------------------------------------
  Language                            Support
  ----------------------------------- -----------------------------------
  English                             Supported

  Persian (Farsi)                     Primary support, including RTL text
                                      handling

  Arabic                              Basic RTL handling; rendering and
                                      character support may be limited
  -----------------------------------------------------------------------

**Note:** Persian is the primary supported RTL language. Arabic text can
also be entered and displayed to some extent, but full Arabic language
support, including accurate text shaping and rendering in all cases, is
not guaranteed.

## Build on Windows

### Requirements

-   Windows and Visual Studio 2022 or compatible Build Tools.
-   **Desktop development with C++** workload.
-   MSVC v143 and Windows 10/11 SDK.
-   Windows PowerShell.

### Build Instructions

Open `imChat.vcxproj` in Visual Studio and build using **Release \|
Win32**, or run the following command in PowerShell:

``` powershell
msbuild .\imChat.vcxproj /m /t:Rebuild /p:Configuration=Release /p:Platform=Win32
```

The project automatically runs `scripts/Prepare-ImChatResources.ps1`
before compiling the resource file.

The script validates the 4,009 catalogue keys against the PNG files and
generates `imChat.generated.rc`, which embeds emoji images, fonts, and
`imChat.ini`.

The generated file is not committed.

### Output

The compiled module is located at:

`artifacts/imChat.asi`

Only **Win32 / x86** is configured.

You can find the compiled **ASI** file on the [Releases
page](https://github.com/RealJoRDeN/imChat/releases).

## Repository Layout

-   `main.cpp` --- Main module implementation.
-   `emoji_catalog.h` --- Emoji catalogue.
-   `imgui/` --- Dear ImGui source and Win32 / Direct3D 9 backends.
-   `assets/fonts/` --- Inter, Vazirmatn, and Lucide fonts.
-   `assets/twemoji/72x72/` --- Bundled emoji PNGs.
-   `scripts/Prepare-ImChatResources.ps1` --- Resource validation and
    generation step.
-   `licenses/` and `THIRD_PARTY_NOTICES.md` --- Third-party license
    texts and attribution.

## Licensing

**Project-owned imChat code is All Rights Reserved.**

No permission is granted to copy, modify, redistribute, sublicense, or
create derivative works from project-owned code without prior written
permission from the rights holder.

This restriction applies only to project-owned material. Third-party
components remain under their respective licenses; see
`THIRD_PARTY_NOTICES.md` and the files in `licenses/`.

In particular:

-   Twemoji graphics are licensed under **CC BY 4.0** and require
    applicable attribution when redistributed.
-   Dear ImGui, fonts, and icon assets retain their own respective
    licenses.

## Disclaimer

imChat is an independent, unofficial project. It is not affiliated with,
endorsed by, or supported by Rockstar Games, SA-MP, or ArSaCiA.

Game and launcher files are not distributed in this repository.

For additional information, see:

-   [Third-Party Notices](THIRD_PARTY_NOTICES.md)
-   [Security Policy](SECURITY.md)
-   [Public Release Checklist](PUBLIC_RELEASE_CHECKLIST.md)

------------------------------------------------------------------------

**Made for SA-MP 0.3.7 R1.**
