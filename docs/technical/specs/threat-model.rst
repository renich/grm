============
Threat Model
============

Requirement Mapping
-------------------
Fulfills ``[FUNC-001]``, ``[FUNC-007]``, ``[FUNC-008]``, ``[FUNC-016]``.

STRIDE Analysis
---------------

* **Spoofing**: Strict TDLib session verification and Telegram OAuth2/QR-code/2FA authentication prevent identity impersonation.
  Non-interactive 2FA avoids CLI argv exposure by accepting ``--password-file`` or ``--password-stdin`` rather than raw
  command-line password flags.
* **Tampering**: GPG-signed Git tags, SHA-256 object format, profile name validation (``[A-Za-z0-9._-]+`` blocking path
  traversal), and strict compiler hardening flags (``-D_FORTIFY_SOURCE=3``, ``-fstack-protector-strong``) protect binary and
  execution integrity.
* **Information Disclosure**: Zero hardcoded secrets in source control. Configuration files are written with mode ``0600`` and
  isolated profile session databases under ``$XDG_DATA_HOME/grm/profiles/<name>/`` are created with mode ``0700``.
* **Denial of Service**: Asynchronous receiver event loops with timeout guards, ``CallbackGuard`` RAII subscriptions, and
  graceful signal handling prevent resource starvation, callback leaks, and hang states.
* **Elevation of Privilege**: Containerized deployments execute strictly under rootless Podman with non-root UID 10001.
