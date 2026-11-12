# Contributing

Thanks for considering a contribution.

## Before opening a pull request

- Keep changes focused and explain the user-visible impact.
- Do not commit GTA San Andreas, SA-MP, launcher, server, or other proprietary game files.
- Preserve upstream license and attribution notices for third-party assets.
- Do not replace or modify bundled third-party assets without updating their notices.
- Run `scripts/Prepare-ImChatResources.ps1` before submitting asset/catalogue changes.
- Include the result of a Win32 Release build when changing C++ or resource code.

## Emoji assets

The catalogue and PNG resource names must match exactly. The resource preparation script checks all 4,009 catalogue keys against all 4,009 PNG files before generating the resource script.

## Licensing

Project-owned imChat code is **All Rights Reserved**. Contributions do not change that status or grant third parties a general license to reuse project-owned code. By submitting a contribution, you confirm that you have the right to submit it and agree that the project may include it under the project's applicable rights and notices. Third-party components remain under their own licenses.
