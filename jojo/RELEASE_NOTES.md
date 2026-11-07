# JOJO 0.4.0-rc1

First release candidate for local testing. This is a Windows console OS
prototype, not a bootable operating system or production-ready security
boundary.

## Included

- GCC static Windows build generated at `build/jojo.exe`.
- Runtime `.pkg` script modules scanned from `modules/installed` at boot.
- Module command functions run through the JOJO script engine without adding
  one C++ include per package.
- Root/admin-gated package install and uninstall to a separate installed
  modules directory.
- Python standard-library repository server with generated `index.json` and
  package download endpoints.
- Configurable local HTTP or GitHub raw module index.
- Application data stored separately from C++ source and repository files.
- Updated Ukrainian user and scripting documentation.

## Quick release-candidate check

1. Install GCC/MinGW-w64 and Python 3.9 or later.
2. Run `build.bat`, then start `build/jojo.exe`.
3. Start `python package_server.py` in a second terminal.
4. Log in as the administrator, run
   `repo set http://127.0.0.1:8080/index.json`, then `list`.
5. Run `install hello`, then test the installed `greet JOJO` command.
6. Log in as root/admin and run `uninstall hello`; verify `modules` no longer
   lists the module.

## Known release limitations

- This is Windows-only and is not bootable or sandboxed.
- Seed credentials are public demo values; password storage and input require
  a security redesign.
- Package indexes and scripts are unsigned. Install only from repositories
  you trust.
- The Python repository server has no authentication or built-in TLS. Keep it
  local or place it behind a properly configured HTTPS service.
- Command handlers do not yet propagate operation failures consistently into
  script conditions and `&&`/`||`.
- No automated CI suite currently gates a public release.

See [KNOWN_ISSUES.md](./KNOWN_ISSUES.md) for issue drafts and acceptance
criteria.
