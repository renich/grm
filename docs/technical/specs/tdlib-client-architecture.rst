====================================================
Technical Sub-Spec: TDLib Client Architecture & RAII
====================================================

Module Specification
====================

* **[TECH-001]**: C++23 TDLib Client Wrapper (``grm::TdClient``)
* **[TECH-002]**: C++23 RAII JSON Wrapper (``grm::JsonValue``)
* **[TECH-003]**: Application Controller (``grm::App``)

[TECH-001] TDLib Client Wrapper (grm::TdClient)
-----------------------------------------------

* **Fulfills Requirements**: ``[FUNC-001]``, ``[FUNC-002]``, ``[FUNC-016]``
* **Header**: ``include/grm/td_client.hpp``
* **Implementation**: ``src/td_client.cpp``

The ``TdClient`` class wraps TDLib's C JSON API (``td_create_client_id``, ``td_send``, ``td_receive``):

* **Lifecycle**: Manages background worker thread ``receiver_thread_`` executing ``receiver_loop()``.
* **Request Routing**: Generates atomic request identifiers (``req_1``, ``req_2``, ...) attached to the ``@extra`` field of sent
  JSON objects. Incoming responses matching ``@extra`` set corresponding ``std::promise<JsonValue>`` objects.
* **Ephemeral Subscriptions**: ``subscribe_update()`` returns an RAII ``CallbackGuard`` for transient waits such as
  ``updateMessageSendSucceeded``/``updateMessageSendFailed`` without leaking callbacks.
* **Synchronous Wait**: ``send_request(type, payload, timeout)`` waits on the resulting ``std::future<JsonValue>`` and returns
  ``std::expected<JsonValue, std::string>``.
* **TDLib 1.8.70 Auth & Parameters**: ``setTdlibParameters`` omits removed ``enable_storage_optimizer`` and ``ignore_file_names``
  fields, and the auth state machine omits deprecated ``authorizationStateWaitEncryptionKey``/``checkDatabaseEncryptionKey``.

[TECH-002] RAII JSON Wrapper (grm::JsonValue)
---------------------------------------------

* **Fulfills Requirements**: ``[FUNC-003]``
* **Header**: ``include/grm/json_utils.hpp``
* **Implementation**: ``src/json_utils.cpp``

Wraps C library ``json-c`` pointers with modern C++ memory management:

* **RAII Ownership**: Calls ``json_object_get`` on copy/increment and ``json_object_put`` on destruction, preventing memory
  leaks; process-level access to ``json-c`` is serialized where required via Meyer singleton ``json_c_mutex()``.
* **Type-Safe Getters**: Provides ``get_string()``, ``get_int()``, ``get_double()``, ``get_bool()``, ``get_object()``, and
  ``get_array()`` returning ``std::optional``/typed values.

[TECH-003] Application Controller (grm::App)
--------------------------------------------

* **Fulfills Requirements**: ``[FUNC-001]``, ``[FUNC-002]``, ``[FUNC-003]``, ``[FUNC-016]``
* **Header**: ``include/grm/app.hpp``
* **Implementation**: ``src/app.cpp`` and ``src/cmd_*.cpp``

Executes CLI subcommand routing and semantic exit-code tracking:

* **Exit Code Tracking**: ``App::fail(ExitCode, std::string)``, ``last_exit_code()``, and ``classify_error()`` map execution
  outcomes to semantic codes ``0``..``6``.
* **Auth & Config**: ``cmd_login()`` (supporting ``--password-file``/``--password-stdin``), ``cmd_auth_whoami()`` (``getMe``),
  ``cmd_config()``, and ``cmd_doctor()``.
* **Chat Lifecycle**: ``cmd_chat_ls()``, ``cmd_chat_create()`` (basic/supergroup/forum/channel + ``setSupergroupUsername``),
  ``cmd_chat_info()`` (``getBasicGroupFullInfo``/``getSupergroupFullInfo``), ``cmd_chat_leave()`` (``leaveChat``),
  ``cmd_chat_delete()`` (``--revoke``), ``cmd_chat_archive()``/``unarchive()`` (``addChatToList``),
  ``cmd_chat_mute()``/``unmute()`` (``setChatNotificationSettings``), ``cmd_chat_unread()`` (``toggleChatIsMarkedAsUnread``).
* **Rich Messaging**: ``cmd_msg_send()`` (``--stdin``/``--batch``/``--parse-mode``/``Uploader`` media & albums/scheduling),
  ``cmd_msg_edit()`` (text/caption/media/scheduling), ``cmd_msg_react()``/``reactions()``, ``cmd_msg_scheduled()``,
  ``cmd_msg_read()`` (``viewMessages`` + ``closeChat``), ``cmd_msg_draft()`` (``setChatDraftMessage``), and ``cmd_msg_link()``
  (``getMessageLink``).
