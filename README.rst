.. image:: assets/banner.svg
   :alt: grm — Fast Native Telegram CLI Client
   :align: center
   :width: 100%

|

.. image:: https://gitlab.com/renich/grm/badges/master/pipeline.svg
   :target: https://gitlab.com/renich/grm/-/pipelines
   :alt: Pipeline Status
.. image:: https://img.shields.io/gitlab/v/release/renich/grm?logo=gitlab&label=release
   :target: https://gitlab.com/renich/grm/-/releases
   :alt: GitLab Release
.. image:: https://img.shields.io/badge/C%2B%2B-23-00599C?style=flat&logo=c%2B%2B&logoColor=white
   :target: https://en.cppreference.com/w/cpp/23
   :alt: C++23 Native
.. image:: https://img.shields.io/badge/TDLib-1.8.71-2CA5E0?style=flat&logo=telegram&logoColor=white
   :target: https://core.telegram.org/tdlib
   :alt: TDLib Engine
.. image:: https://img.shields.io/badge/Podman-Quadlet-892CA0?style=flat&logo=podman&logoColor=white
   :target: containers/grm.container
   :alt: Rootless Podman Quadlet
.. image:: https://img.shields.io/badge/License-GPLv3%20%2F%20GFDL-blue.svg?logo=gnu
   :target: LICENSE
   :alt: License
.. image:: https://img.shields.io/badge/Donate-Liberapay-f6c915.svg?logo=liberapay&logoColor=black
   :target: https://liberapay.com/renich
   :alt: Donate using Liberapay

==================================
grm — Group & Telegram Manager CLI
==================================

**grm** is a high-performance, native **C++23** command-line tool for managing Telegram accounts, supergroups, message history, forum topics, file attachments, and data extractions. Powered directly by Telegram's official C++ engine **TDLib** (``libtdjson``).

:Pipeline Status: `GitLab CI Pipelines <https://gitlab.com/renich/grm/-/pipelines>`_
:License: `GPL-3.0-or-later <https://gitlab.com/renich/grm/-/blob/master/LICENSE>`_
:Language: C++23 (ISO/IEC 14882:2023)
:Engine: Telegram TDLib 1.8.71 (``libtdjson``)
:Primary Repository: `GitLab (gitlab.com/renich/grm) <https://gitlab.com/renich/grm>`_
:GitHub Mirror: `GitHub (github.com/renich/grm) <https://github.com/renich/grm>`_

Why grm?
--------

* **Dual Human/AI UX Engine**: Optimized both for interactive terminal use (ANSI TTY tables, color schemes) and automated AI agent workflows (JSON/JSONL/CSV output, ``--fields`` projection, ``--dry-run`` previews, and deterministic exit codes ``0``–``6``).
* **Native TDLib Engine**: Direct C++ bindings to ``libtdjson`` for zero-hallucination, full MTProto protocol fidelity.
* **Multi-Profile & Configuration Diagnostics**: Isolated multi-account TDLib profiles via ``--profile``/``GRM_PROFILE``, ``grm config``, and ``grm doctor``.
* **Persistent Daemon & Live Watch**: Per-profile ``AF_UNIX`` NDJSON daemon (``grm daemon``), transparent IPC auto-routing (``--daemon``/``--no-daemon``), and injection-safe event streaming (``grm watch`` and ``grm msg tail``).
* **Universal Cross-Domain Search Suite**: Bounded-pool parallel search and progressive streaming across chats, supergroups, channels, users, messages, and files (``grm search``).
* **Administration Suites**: Complete member moderation, admin rights, tags, and audit logs (``grm member``), invite links and join requests (``grm invite``), contacts, blocklist, and Saved Messages tags (``grm user``), and active session management (``grm session``).
* **Chat Folder Management**: Organize and filter chats by custom categories, invite links, and Telegram chat list folders (``grm folder``).
* **Telegram Communities & Chat Extensions**: Manage Telegram Communities, member chats, logos, and add-chat requests via ``grm community``, update public handles with ``grm chat set-username``, and inspect or download active chat avatars with ``grm chat get-photo``.
* **Supergroup & Forum Topic First**: Complete lifecycle management for Telegram Supergroups, Forum Topics, custom emoji icons, and thread messages.
* **Message & Media Forwarding Engine**: Full-fidelity message and album forwarding across chats and forum topics with copy mode and caption removal.
* **File Upload & Download Engine**: Streamlined upload and download for documents, photos, videos, audio, voice/video notes, animations, and stickers with MIME detection and progress tracking.
* **Shell Tab Auto-Completion**: Context-aware Bash, Zsh, and Fish tab completion covering commands, subcommands, flags, and choices.
* **Telegram Rich Text & Emoji Customization**: Configurable text parsing (``--parse-mode``), inline message replies (``--reply-to``), reactions, drafts, and custom Supergroup topic emoji icons.
* **FreeDesktop & XDG Compliant**: Strictly honors FreeDesktop standards for user binaries, man pages, shell completions, and session state.

FreeDesktop & XDG Configuration Standards
-----------------------------------------

**grm** strictly honors the **FreeDesktop XDG Base Directory Specification** and **FHS 3.0**:

===================================================== ====================================================================
File/Directory                                        Purpose
===================================================== ====================================================================
``~/.config/grm/config.json``                         Primary configuration file (``api_id``, ``api_hash``, defaults)
``~/.local/share/grm/profiles/<profile>/``            Persistent per-profile TDLib session database, keys, and cache
``~/.local/bin/grm``                                  User binary installation path (non-root)
``~/.local/share/man/man1/grm.1``                     User manual page installation path
``~/.local/share/bash-completion/completions/grm``    User Bash tab autocompletion script
``~/.local/share/zsh/site-functions/_grm``            User Zsh tab autocompletion script
``~/.local/share/fish/vendor_completions.d/grm.fish`` User Fish tab autocompletion script
===================================================== ====================================================================

Dependencies
------------

User/Build Dependencies
~~~~~~~~~~~~~~~~~~~~~~~

To build and run **grm**, end users need the following C++ libraries and build toolchain:

======================= ================== =========================================================
Dependency              Minimum Version    Purpose
======================= ================== =========================================================
``tdlib-devel``         ``>= 1.8.20``      Telegram C++ JSON interface library (``libtdjson``)
``json-c-devel``        ``>= 0.15``        C JSON parser and object serialization engine
``cmake``               ``>= 3.25``        Cross-platform build system generator
``ninja-build``         ``>= 1.10``        Fast build execution engine
``gcc-c++/clang``       ``C++23``          C++23 compiler suite (ISO/IEC 14882:2023)
``python3-docutils``    ``>= 0.18``        reStructuredText man page compiler (``rst2man``)
======================= ================== =========================================================

.. note::

   **Fedora Package Compatibility & Local Bootstrap**:
   Fedora 44 currently ships ``tdlib-1.8.0``. To build **grm** with full Telegram Stories and Emoji Status capabilities, run ``make tdlib-bootstrap`` to compile and install the latest TDLib release into ``~/.local``. **grm**'s build system prioritizes ``~/.local`` and will automatically and seamlessly fall back to Fedora's system package once the official RPM updates.

Installing User Dependencies (Fedora Linux/RHEL)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code-block:: bash

   sudo dnf -y install \
       tdlib-devel \
       json-c-devel \
       cmake \
       ninja-build \
       gcc-c++ \
       python3-docutils \
       git

   # If system tdlib is < 1.8.20:
   make tdlib-bootstrap

Developer & Quality Toolchain Dependencies
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Contributors running static analysis (``make lint``), code formatting (``make format``), or doc validation (``make doc-check``) also require:

===================== ================== =========================================================
Dependency            Minimum Version    Purpose
===================== ================== =========================================================
``clang-tools-extra`` ``>= 16.0``        Static analysis (``clang-tidy``) and formatter
``rstcheck``          ``>= 6.0``         reStructuredText syntax validator
===================== ================== =========================================================

Installing Developer Dependencies (Fedora Linux/RHEL)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code-block:: bash

   sudo dnf -y install \
       clang-tools-extra \
       rstcheck

Quick Start
-----------

Building from Source
~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

   # Clone repository
   git clone https://gitlab.com/renich/grm.git
   cd grm

   # Build debug binary (default)
   make

   # Build optimized release binary
   make release

   # Run automated test suite
   make check

   # (Optional for developers) Run linters & static analysis
   make lint

Installing Locally (Non-Root User/No Sudo Required)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Per **FHS 3.0** and the **XDG Base Directory Specification**, install **grm** into your user profile without root privileges:

.. code-block:: bash

   # Installs binary to ~/.local/bin/grm, man page to ~/.local/share/man/man1/grm.1, and completion
   make install-local   # or: make install-user

   # Ensure ~/.local/bin is in your PATH (e.g. in ~/.bashrc or ~/.bash_profile):
   export PATH="$HOME/.local/bin:$PATH"

Setting Up Shell Auto-Completion
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If installed via ``make install-user``, Bash autocompletion is placed in ``~/.local/share/bash-completion/completions/grm``.

To enable completion for your current shell session:

.. code-block:: bash

   source "$HOME/.local/share/bash-completion/completions/grm"

To enable completion permanently, ensure your ``~/.bashrc`` loads user completions or add the source line above.

Installing System-Wide (Requires Sudo)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

To install **grm** system-wide for all users:

.. code-block:: bash

   # Installs binary to /usr/local/bin/grm and man page to /usr/local/share/man/man1/grm.1
   sudo make install

   # Or specify a custom PREFIX:
   make release && sudo make install PREFIX=/usr

First-Time Authentication
~~~~~~~~~~~~~~~~~~~~~~~~~

Before executing chat or message commands, authenticate **grm** with your Telegram account:

.. code-block:: bash

   # Interactive authentication flow (prompts for phone, verification code, and 2FA password)
   grm login

   # Or pass your phone number directly:
   grm login --phone +523312345678

Usage Highlights
----------------

.. code-block:: bash

   # Initialize config and inspect diagnostics
   grm config init --api-id 123456 --api-hash "YOUR_API_HASH"
   grm doctor

   # Authenticate Telegram account (with optional profile isolation)
   grm --profile ops login --qr
   grm auth whoami

   # List active chats filtered by custom folder or unread status
   grm chat ls --folder 1 --unread

   # Search supergroups and channels globally across Telegram
   grm search supergroups "devops"

   # Search message history with sender and regex filters
   grm msg search -q "error" --sender "@admin" -1003750297693

   # Create a supergroup forum topic with a custom emoji icon
   grm topic create -e 5368560552786271734 -1003750297693 "DevOps Operations"

   # Send inline reply with native Telegram Markdown formatting (or preview via --dry-run)
   grm --dry-run msg send -r 42 -t 2 -1003750297693 "Deployment **successful** to production!"

   # React to a message, manage synchronized drafts, and export history (JSONL/HTML/TXT with media)
   grm msg react -1003750297693 42 "👍"
   grm msg draft -t 2 -1003750297693 "WIP deployment notes"
   grm msg export -f html -o history.html --with-media ./media -t 2 -1003750297693

   # Start per-profile daemon and stream live normalized events
   grm daemon start
   grm watch -t message,edit -n 10 -F jsonl

   # Manage members, invite links, contacts/saved tags, communities, and active sessions
   grm member ls --filter admins -1003750297693
   grm invite create --name "Ops Invite" --expire 7d -1003750297693
   grm community ls -F json
   grm chat set-username -1003750297693 ops_channel
   grm chat get-photo -o /tmp/avatar.jpg -1003750297693
   grm user saved-search --tag "🔥" -n 10
   grm session ls

   # Upload media with spoiler/TTL or bulk download photos from a forum topic
   grm file upload -m --spoiler -t 2 -C "Preview" -1003750297693 shot.png
   grm file get -A -o ~/Downloads -t 2 --type photo -1003750297693

   # Publish a Telegram Story with clickable URL and pin to profile
   grm story post --photo assets/logo.png --caption "Release live 🚀 https://gitlab.com/renich/grm" --pinned --period 24h

   # Search, set, and inspect 3D animated emoji status badge
   grm status ls 💻
   grm status set --emoji 5431376038628171216 --duration 8h
   grm status current

   # Log out from Telegram and clear session credentials
   grm auth logout

Documentation & Specs
---------------------

For full manual pages, architecture specifications, and roadmaps:

* `User Guide & Options <docs/user/grm.rst>`_
* `Man Page (man grm) <docs/man/grm.1.rst>`_
* `Functional Specification <docs/functional/spec.rst>`_
* `Technical Architecture Specification <docs/technical/spec.rst>`_
* `Project Roadmap <docs/project/roadmap.rst>`_
* `Contributing Guidelines <CONTRIBUTING.rst>`_

License
-------

* **Software**: Distributed under the terms of the `GNU General Public License v3.0 or later (GPL-3.0-or-later) <LICENSE>`_.
* **Documentation**: Distributed under the terms of the `GNU Free Documentation License v1.3 or later (GFDL-1.3-or-later) <LICENSE-DOCS>`_.

Support & Donations
-------------------

If you find this project useful and wish to support its ongoing development, please consider donating:

.. image:: https://liberapay.com/assets/widgets/donate.svg
   :target: https://liberapay.com/renich
   :alt: Donate using Liberapay
