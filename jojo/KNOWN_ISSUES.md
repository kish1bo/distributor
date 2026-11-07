# GitHub issue drafts for JOJO 0.4.0-rc1

These are proposed issue reports, not issues already filed. Copy each title and
description into GitHub Issues and adjust priority to match the release plan.
Do not describe JOJO as production-ready while the security items remain open.

## 1. Replace demo password storage and login flow

**Suggested title:** `[Security] Replace weak password storage and visible password input`

**Problem:** Passwords use `std::hash<std::string>`, accounts ship with known
demo credentials, and `passwd` accepts passwords as command-line arguments.
The values can be exposed in console history, logs, process capture, or copied
configuration.

**Acceptance criteria:**

- Use a maintained password KDF with per-user salts and versioned records.
- Read secrets without echo and do not put password arguments in logs/history.
- Require an explicit first-run administrator credential setup.
- Provide safe migration/reset behavior for existing account files.

## 2. Authenticate and sign module repository content

**Suggested title:** `[Security] Add signed module indexes and package verification`

**Problem:** The Python repository server is an unauthenticated development
server, and JOJO executes commands from unsigned `.pkg` script modules with the
current account's permissions. A compromised index or package can issue
destructive commands as that account.

**Acceptance criteria:**

- Define and verify signatures for repository indexes and every package.
- Pin trusted keys and reject unsigned packages by default.
- Add package hashes, version constraints, and rollback protection.
- Clearly separate privileged installation from module function execution.

## 3. Propagate command failures to scripts and command chains

**Suggested title:** `[Bug] Return handler failures to &&, ||, assert, and module scripts`

**Problem:** Command handlers currently return `void`. The command dispatcher
can report success after a handler prints an error (for example, a failed
file read). As a result, `||`, `assert command`, and module scripts cannot
reliably distinguish a successful operation from a rejected or failed one.

**Acceptance criteria:**

- Make command handlers return a typed success/error result.
- Propagate filesystem, package, process, and module errors to callers.
- Add tests for success and failure behavior with `&&`, `||`, and `assert`.

## 4. Harden process-control and external-command handling

**Suggested title:** `[Bug] Validate process-control inputs and report Windows API errors`

**Problem:** Process control relies on Windows APIs and external utilities;
some numeric inputs can throw during parsing and several operations report
generic errors. This makes failure behavior inconsistent and difficult to
diagnose.

**Acceptance criteria:**

- Validate PIDs, paths, and argument counts before invoking Windows APIs.
- Return actionable Windows error codes and ensure every opened handle is
  closed on every path.
- Add tests for invalid, inaccessible, and already-terminated processes.

## 5. Add repeatable CI and release checks

**Suggested title:** `[CI] Add automated Windows GCC build and module lifecycle tests`

**Problem:** The current release workflow is a manual local GCC build. There
is no automated suite guarding the installer, module startup, repository
index, permissions, scripts, or generated release layout.

**Acceptance criteria:**

- Build the static Windows executable in CI with warnings enabled.
- Test the Python index and package endpoints.
- Smoke-test module install, restart/autoload, function invocation, and
  uninstall using a local temporary repository.
- Publish a checksum and versioned release artifact.

## 6. Clarify the operating-system scope

**Suggested title:** `[Documentation] Define the supported OS prototype feature set`

**Problem:** JOJO is a Windows console application with a virtual filesystem;
it is not bootable and does not provide hardware isolation, a scheduler,
memory protection, or native POSIX permissions. Calling it a complete OS can
set incorrect expectations.

**Acceptance criteria:**

- Document supported Windows versions, GCC toolchain, and tested features.
- Label the product as a console OS prototype in download/release pages.
- Track true bootable-kernel work separately if that becomes a project goal.
