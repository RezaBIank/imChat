# Restore main.cpp

During the automated fix, `main.cpp` was accidentally overwritten (tool argument size limit). The real fix is ready as `main.cpp.patch`.

## Cause of the font/emoji bug

MSVC `rc.exe` stores quoted RCDATA names **with the quote characters** in the PE resource name (e.g. `"IMCHAT_FONT_ARIAL"`). Runtime `FindResourceA` looked up unquoted names, so fonts/emoji never loaded.

## Restore + apply fix (run locally)

```bash
git fetch origin
git checkout 2c11322c0df0453ae1e195ee6df3f7b2e0b3faa7 -- main.cpp
git apply main.cpp.patch
git add main.cpp
git commit -m "Fix FindResource for MSVC quoted RCDATA names"
git push origin main
```

Then re-run the CI workflow (or tag a release) and test the new ASI.

After a successful push you can delete `main.cpp.patch` and this file.
