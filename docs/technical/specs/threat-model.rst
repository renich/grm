============
Threat Model
============

Requirement Mapping
-------------------
Fulfills ``[FUNC-001]``, ``[FUNC-007]``, ``[FUNC-008]``, ``[FUNC-016]``, ``[FUNC-017]``, ``[FUNC-018]``.

STRIDE Analysis
---------------

* **Spoofing**: Strict TDLib session verification and Telegram OAuth2/QR-code/2FA authentication prevent identity impersonation.
  Non-interactive 2FA (``login`` and ``member transfer-owner``) avoids CLI ``argv`` exposure by accepting ``--password-file``
  or ``--password-stdin`` rather than raw command-line password flags. On local daemon IPC, ``DaemonServer`` enforces kernel
  peer credential verification via ``SO_PEERCRED`` (``cred.uid == geteuid()``), rejecting connections from any other UID.
* **Tampering**: GPG-signed Git tags, SHA-256 object format, profile name validation (``[A-Za-z0-9._-]+`` blocking path
  traversal), strict compiler hardening flags (``-D_FORTIFY_SOURCE=3``, ``-fstack-protector-strong``), and direct subprocess
  spawning in ``watch --exec`` (zero ``/bin/sh -c`` shell interpolation; untrusted message text delivered solely via ``stdin``
  and sanitized IDs in ``GRM_EVENT_TYPE``/``GRM_CHAT_ID``/``GRM_MESSAGE_ID``/``GRM_SENDER_ID``) protect binary and execution
  integrity.
* **Information Disclosure**: Zero hardcoded secrets in source control. Configuration files are written with mode ``0600``,
  isolated profile session databases under ``$XDG_DATA_HOME/grm/profiles/<name>/`` are created with mode ``0700``, and daemon
  ``AF_UNIX`` sockets under ``$XDG_RUNTIME_DIR/grm-<profile>.sock`` (or ``$XDG_STATE_HOME/grm/profiles/<name>/grm.sock`` in
  ``0700`` parent directories) are bound with ``0600`` permissions.
* **Denial of Service**: Asynchronous receiver event loops with timeout guards, ``CallbackGuard`` RAII subscriptions, ``poll``
  disconnect cancellation on abandoned daemon streams, bounded worker pools in ``grm search``, and graceful ``SIGINT``/``SIGTERM``
  signal handling prevent resource starvation, callback leaks, and hang states.
* **Elevation of Privilege**: Containerized deployments execute strictly under rootless Podman with non-root UID 10001; the
  generated ``systemd`` daemon unit enforces ``NoNewPrivileges=true`` and ``PrivateTmp=true``.
