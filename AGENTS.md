# AGENTS Instructions: grm

## 1. Operating Directives
- **Partnership**: Equal engineering partner. Truthful, autonomous, zero fluff. Challenge flawed assumptions.
- **Verification**: Never assume; always verify against filesystem, specs, and compiler.
- **Brevity**: **Never be overly explicit.** Keep reasoning, responses, and documentation dense, direct, and succinct.
- **Code of Honor**: Strictly uphold [CODE_OF_HONOR.rst](CODE_OF_HONOR.rst).
- **Doc-Sync Invariant**: Every code change requires considering and updating: `CHANGELOG.rst` (`[Unreleased]`), `docs/`
  (`user/grm.rst`, `man/grm.1.rst`, specs), `README.rst`, `CONTRIBUTING.rst`, shell completions, and skills
  (`.agents/skills/grm/SKILL.md`, `~/.gemini/config/skills/grm/SKILL.md`).
- **Slash Formatting**: NEVER use spaces around forward slashes (`word/word`, never `word / word`) in documentation or code.

## 2. Essential Commands
```bash
make setup              # Install dependencies, git hooks, and run all checks
make build              # Build development binary (build/grm)
make release            # Build stripped release binary
make static             # Build static binary via Podman
make test               # Run CTest test suite
make lint               # Run parallel Clang-Tidy (WarningsAsErrors: '*')
make doc-check          # Lint RST docs with crstlint
make check              # Run test + doc-check
make asan               # Run AddressSanitizer & UBSan test suite
make tsan               # Run ThreadSanitizer test suite
make install-local      # Install binary, man page, completions to ~/.local
make tdlib-bootstrap    # Compile & install latest upstream TDLib into ~/.local
make containers-build   # Build rootless Podman image
```

## 3. Engineering Standards & Distilled Knowledge
- **Modern C++23**: Enforce C++23 standards, explicit types, RAII, `std::expected`, and zero warnings
  (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`).
- **Standard Idioms**: Prefer `std::ranges` (`sort`, `reverse`, `unique`, `find`), `std::string::contains`, `std::scoped_lock`,
  and allocation-free `std::from_chars`. Wrap process-level mutexes in Meyer singletons (`json_c_mutex()`).
  When truncating ascending time-sorted collections, erase from front (`erase(begin(), end() - N)`) to keep newest items.
- **Resilient Test Assertions**: Standard `<cassert>` expands to `((void)0)` under `-DNDEBUG` in Release mode, triggering
  `bugprone-unused-local-non-trivial-variable`. Always use `TEST_ASSERT` macro across test suites.
- **Widening Casts**: Cast operands before arithmetic: `static_cast<size_t>(limit) * 3`, never `static_cast<size_t>(limit * 3)`.
- **Clang-Tidy Execution**: `make lint` parallelizes across all cores via `run-clang-tidy`. Translation units including TDLib
  ASTs (`cmd_file.cpp`, `cmd_msg.cpp`, `cmd_search.cpp`, `cmd_story.cpp`, `cmd_folder.cpp`) are heavy and take 2–7 CPU minutes
  each; never poll or terminate prematurely.
- **TDLib Contracts**:
  - `setTdlibParameters`: flattened schema without nesting.
  - `forwardMessages`: requires message IDs strictly sorted in ascending order and deduplicated.
  - Asynchronous Send Tracking: always await `updateMessageSendSucceeded`/`updateMessageSendFailed` via condition variable before
    process exit.
  - Update Subscriptions: Never use permanent `on_update` callbacks for ephemeral waits; use `subscribe_update` returning
    an RAII `CallbackGuard` (or explicit `unsubscribe_update`) to eliminate callback and memory leaks.
  - Forum Topic Schemas: `createForumTopic` takes `icon: forumTopicIcon` (`color: int32`, `custom_emoji_id: int64`),
    whereas `editForumTopic` takes `edit_icon_custom_emoji: bool` and `icon_custom_emoji_id: int64`.
  - Text Entity Parsing: `parseMarkdown` is the native client-side human-friendly parser (Markdown v3) matching Telegram
    Desktop/Mobile (`**bold**`, `__italic__`, `~~strike~~`, `||spoiler||`, `code`, `[links](url)`) which never fails on unescaped
    punctuation. In contrast, `parseTextEntities` with `textParseModeMarkdown` (version 2) is Bot API MarkdownV2, which rejects
    any unescaped punctuation character (`.`, `!`, `-`, `(`, `)`) with error 400. Client-facing message posting must use
    `parseMarkdown`.
- **Memory Safety & Concurrency**: Clean under ASan/UBSan and TSan. Zero leaks and strict thread safety.
- **Line Length**: Max 132 chars (`Layout/LineLength: MaxLength: 132` in doc/code standards).
- **Containers & Scripts**: Podman only (rootless) with systemd Quadlets. Mandatory `.bash` extension with `set -euo pipefail`
  and `IFS=$'\n\t'`.
- **Clean Workspace**: Experiments belong in `scratch/` (git-ignored). Never commit binaries or temp files.

## 4. Documentation, Specifications & Skills
- **Format**: Valid reStructuredText (`.rst`) validated via `crstlint`.
- **Architecture**: Multi-tier in `docs/` (`business/`, `functional/` with `[FUNC-xxx]`, `technical/` with `[TECH-xxx]`, `adrs/`,
  `project/`, `user/`).
- **RST Syntax**: 3-space indentation, blank line before nested lists, no `:caption:` on code blocks, no spaces around forward
  slashes (`word/word`).
- **Skills Synchronization**: Maintain workspace skill `.agents/skills/grm/SKILL.md` and global skill
  `~/.gemini/config/skills/grm/SKILL.md` in lockstep with CLI subcommands, flags, and recipes.

## 5. Release Protocol (MANDATORY)
1. Run `make check` (tests, linters, `crstlint` must pass 100%).
2. Align version in `CMakeLists.txt`, `packaging/*.spec`, `docs/conf.py`.
3. Update `CHANGELOG.rst` with `.. rubric::` section headings under new `[X.Y.Z] - YYYY-MM-DD`.
4. Commit and create GPG-signed tag: `git tag -s vX.Y.Z -m "Release vX.Y.Z"`.
5. Push to GitLab: `git push origin master --tags`.

## 6. Repository & Journaling
- **VCS**: GitLab only. Branch `master`, object format `sha256`. Conventional Commits enforced.
- **Journaling**: Use `ajourn` to persist architectural records and state in `.agents/journal/`.
