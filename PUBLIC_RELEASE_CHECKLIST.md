# Public release checklist

This repository has build automation and third-party notices. Complete the remaining runtime, ownership, and distribution checks before an unconditional public release.

- [x] Commit the complete 4,009-file Twemoji PNG set.
- [x] Include third-party license texts and attribution notes.
- [x] Add a reproducible Win32 resource-generation script.
- [x] Run resource generation automatically from the Visual Studio project before resource compilation.
- [x] Add Windows x86 CI and tag-triggered release workflows.
- [x] Document SA-MP 0.3.7 R1 and the dedicated AG:SAL launcher as compatibility targets.
- [x] Mark project-owned imChat code as All Rights Reserved; keep third-party components under their own licenses.
- [ ] Verify ownership/permission for every project-owned file and confirm no proprietary game, launcher, or server files are included.
- [ ] Run CI and inspect the produced ASI in the intended SA-MP 0.3.7 R1 / AG:SAL environment.
- [ ] Perform runtime checks for chat rendering, Persian input, emoji insertion, cursor/input handling, and device reset.
- [x] Pin the ASI module for the game-process lifetime so registered hooks cannot outlive their code; unload by closing the game.
- [ ] Confirm the exact AG:SAL launcher build used for the compatibility test.
- [ ] Review the final README, release notes, and distribution package.
- [ ] Only then change repository visibility to Public and publish a versioned release.
