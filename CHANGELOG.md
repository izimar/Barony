# Engine integration changelog

## Unreleased | 2026-12-23

- Added optional Magic Mapping scroll radii to the gameplay manager and content validator.

- Added [Windows setup](SETUP.md), pinned public dependencies, portable MSVC build files, profile checks and repository versions of the local shortcuts. Verified both profiles in a disposable workspace.
- The standard launcher now installs enabled content directly into the development game before Play Game. Added -Vanilla, local edit protection and a native log check. This supersedes menu-based mod activation.
- Added Validate-Content.ps1, Deploy-Content.ps1, Launch-Content.ps1 and Test-Content.ps1 under scripts/ and narrow Git exceptions for them.
- Documented the two repositories, loader audit, test results, rollback and unfinished work.
- Verified a separate content-only XP experiment with the existing FMOD executable. The content experiment required no gameplay source changes.
