# Security Policy

## Supported Versions

Only the latest release on `main` receives security, crash, and protocol fixes.

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities (such as remote memory corruption, arbitrary Lua execution from untrusted packets, or path traversal in launchers/updaters).

Instead, please report them privately using **GitHub Security Advisories** (`Security` → `Advisories` → `Report a vulnerability` on `coreydwillis/brain-tumbler`).

Include:
- Affected version (such as `v1.7.0`) and OS (Linux / macOS / Windows)
- Steps to reproduce or a minimal packet/config sample
- Any relevant logs (`brain-tumbler.log`, `brain-tumbler-multiplayer.log`, `game.log`)
