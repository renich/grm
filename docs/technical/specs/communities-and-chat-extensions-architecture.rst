=======================================================================
[TECH-014] Communities Suite, Chat Usernames & Avatar Download Pipeline
=======================================================================

Overview
========

This technical specification defines the C++23 module boundaries, TDLib ``1.8.71`` JSON payload contracts, ``updateCommunity``
cache architecture, and avatar download resolution fulfilling ``[FUNC-002]`` and ``[FUNC-019]``.

System TDLib Baseline
=====================

* Target runtime and header baseline is Fedora system ``tdlib`` ``1.8.71`` via ``/usr/include/td/telegram/td_api.h`` and
  ``/usr/lib64/libtdjson.so.1.8.71``.
* Local user-prefix TDLib overrides under ``~/.local`` are removed during development so CMake ``pkg_check_modules`` resolves
  the system package directly.

Modular Translation Unit Boundaries
===================================

* ``include/grm/cmd_chat.hpp`` & ``src/cmd_chat.cpp``: Decoupled ``parse_chat_set_username_args``,
  ``execute_chat_set_username``, and ``execute_chat_info`` handlers executing through ``AdminRuntime`` so unit tests exercise
  live TDLib response parsing deterministically via ``ScopedRpcOverride``.
* ``include/grm/cmd_photo.hpp`` & ``src/cmd_photo.cpp``: Exposes shared ``InputChatPhoto`` flag parsing, daemon ``client_cwd``
  path resolution, and local file validation helpers for reuse across ``user``, ``chat``, and ``community`` photo mutations,
  plus ``parse_chat_get_photo_args`` and ``execute_chat_get_photo``.
* ``include/grm/cmd_community.hpp`` & ``src/cmd_community.cpp``: Self-contained ``get_community_spec()`` and ``grm::cmd_community``
  dispatcher implementing all 12 community subcommands via ``AdminRuntime``.
* ``include/grm/payloads.hpp`` & ``src/payloads.cpp``: Centralized JSON builders for supergroup queries and every TDLib
  ``1.8.71`` Communities RPC, keeping command handlers free of hand-assembled JSON strings.

``updateCommunity`` Cache Architecture
======================================

TDLib ``1.8.71`` does not expose a synchronous ``getCommunity`` RPC; instead, ``community`` objects carrying ``name``,
``status``, ``have_access``, ``date``, ``permissions``, ``photo``, and ``are_chats_collapsed`` arrive asynchronously via
``updateCommunity`` prior to or alongside ``getJoinedCommunities`` responses:

#. ``App::init_tdlib()`` captures incoming ``updateCommunity`` updates inside a mutex-protected map keyed by ``community.id``.
#. ``AdminRuntime`` exposes an optional ``lookup_community`` callback wired to ``App::lookup_cached_community()``.
#. ``grm community ls`` and ``grm community info`` merge cached ``community`` metadata with live ``getCommunityFullInfo``
   responses and degrade cleanly when cached metadata is absent.
#. Because TDLib ``1.8.71`` rejects mutations and secondary community queries with ``400 Community not found`` until the
   community object is loaded in the current session, ``src/cmd_community.cpp`` pre-warms cold sessions via
   ``getJoinedCommunities`` and ``getCommunityFullInfo`` whenever ``lookup_community(community_id)`` misses, while skipping
   redundant warming RPCs in warmed daemon sessions and never issuing RPCs under ``--dry-run``.

TDLib 1.8.71 Payload Contracts
==============================

All fields are verified directly against ``/usr/include/td/telegram/td_api.h`` from ``tdlib-devel-1.8.71``:

#. **Chat Username & Inspection Builders**:

   * ``build_get_supergroup_payload``: ``{"@type": "getSupergroup", "supergroup_id": <int53>}`` returning ``supergroup.usernames``
     with ``active_usernames`` and ``editable_username``.
   * ``build_set_supergroup_username_payload``: ``{"@type": "setSupergroupUsername", "supergroup_id": <int53>, "username": "<str>"}``;
     empty string clears the editable public username.

#. **Communities Builders**:

   * ``build_get_joined_communities_payload``: ``{"@type": "getJoinedCommunities"}`` returning ``communities.community_ids``.
   * ``build_get_community_full_info_payload``: ``{"@type": "getCommunityFullInfo", "community_id": <int53>}``.
   * ``build_get_community_member_chats_payload``: ``{"@type": "getCommunityMemberChats", "community_id": <int53>, "member_id": <MessageSender>}``.
   * ``build_get_suitable_community_chats_payload``: ``{"@type": "getSuitableCommunityChats"}``.
   * ``build_create_community_payload``: ``{"@type": "createCommunity", "name": "<str>", "chat_id": <int53>, "is_chat_hidden": <bool>}``.
   * ``build_set_community_name_payload``: ``{"@type": "setCommunityName", "community_id": <int53>, "name": "<str>"}``.
   * ``build_set_community_photo_payload``: ``{"@type": "setCommunityPhoto", "community_id": <int53>, "photo": <InputChatPhoto|null>}``.
   * ``build_add_community_chat_payload``: ``{"@type": "addCommunityChat", "community_id": <int53>, "chat_id": <int53>, "is_hidden": <bool>}``.
   * ``build_remove_community_chat_payload``: ``{"@type": "removeCommunityChat", "community_id": <int53>, "chat_id": <int53>}``.
   * ``build_get_community_add_chat_requests_payload``: ``{"@type": "getCommunityAddChatRequests", "community_id": <int53>, "offset": "<str>", "limit": <int32>}``.
   * ``build_process_community_add_chat_request_payload``: ``{"@type": "processCommunityAddChatRequest", "community_id": <int53>, "chat_id": <int53>, "approve": <bool>}``.
   * ``build_process_community_add_chat_requests_payload``: ``{"@type": "processCommunityAddChatRequests", "community_id": <int53>, "approve": <bool>}``.
   * ``build_delete_community_payload``: ``{"@type": "deleteCommunity", "community_id": <int53>}``.

Chat Avatar Selection & Download Pipeline
=========================================

* ``grm chat get-photo`` resolves target chats via ``getChat`` or ``searchPublicChat``, then inspects ``getSupergroupFullInfo``,
  ``getBasicGroupFullInfo``, or ``getUserFullInfo`` for full-resolution ``chatPhoto.sizes`` entries.
* Default and ``--big`` modes select the ``photoSize`` entry with the largest pixel area, falling back to ``chat.photo.big`` and
  ``chat.photo.small``; ``--small`` prefers ``chat.photo.small`` and matches dimensions when present.
* File retrieval calls synchronous ``downloadFile`` with priority ``32``, validates the local file path, resolves relative
  ``-o|--output`` targets against ``CliOptions::client_cwd`` in daemon mode, creates missing parent directories, copies to the
  destination, and emits structured metadata via ``Formatter::print_key_value``.

Dry-Run, Validation & ExitCode Contracts
========================================

* All mutating commands in ``chat set-username`` and ``community`` honor ``--dry-run`` without requiring live authentication.
* Invalid arguments, mutually exclusive flags, non-supergroup targets for ``chat set-username``, or non-absolute daemon
  ``client_cwd`` values return ``ExitCode::Usage``.
* Missing active chat photos and TDLib rejections map to ``ExitCode::TdError``.
