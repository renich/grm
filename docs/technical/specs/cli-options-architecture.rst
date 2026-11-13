=============================================
Technical Architecture: CLI Options & Logging
=============================================

Overview
--------

This architecture document details the C++23 design for global option parsing, ``ListOptions`` filtering/sorting, subcommand GNU flag parsing, verbosity control, and structured terminal logging in **grm**.

Data Structures
---------------

CliOptions Struct
~~~~~~~~~~~~~~~~~

Defined in ``include/grm/config.hpp``:

.. code-block:: cpp

   namespace grm {

   struct CliOptions {
     std::string phone;
     std::string code;
     std::string profile;
     std::filesystem::path custom_config_path;
     std::vector<std::string> fields;
     log::VerbosityLevel verbosity{log::VerbosityLevel::Normal};
     fmt::OutputFormat format{fmt::OutputFormat::Auto};
     fmt::ColorMode color_mode{fmt::ColorMode::Auto};
     NameFormat name_format{NameFormat::Username};
     bool use_test_dc{false};
     bool help{false};
     bool help_all{false};
     bool pretty{false};
     bool dry_run{false};
     bool version{false};
     bool qr{false};
   };

   } // namespace grm

ListOptions Struct
~~~~~~~~~~~~~~~~~~

Defined in ``include/grm/list_options.hpp``:

.. code-block:: cpp

   namespace grm {

   enum class SortOrder : std::uint8_t { Default, Asc, Desc };

   struct ListOptions {
     int limit{20};
     int64_t since_timestamp{0};
     int64_t until_timestamp{0};
     std::vector<std::string> filter_patterns;
     bool reverse_order{false};
     bool has_media{false};
     bool unread_only{false};
     SortOrder sort_order{SortOrder::Default};
     int64_t topic_id{0};
     std::regex compiled_filter_regex;
     bool has_filter{false};
   };

   } // namespace grm

``ListOptions::parse()`` parses ``-n|--limit``, ``-t|--topic``, ``-S|--since``, ``--until``, ``-f|--filter``, ``--sender``, ``--has-media``, ``--unread``, ``--sort <asc|desc>``, and ``-r|--reverse`` using ``std::from_chars`` for exception-free numeric parsing while stopping option scanning at ``--``.

Subcommand Option Parsers
-------------------------

* **Authentication**: ``grm login [-p|--phone <number>] [-k|--code <code>] [-q|--qr] [--password-file <path>] [--password-stdin]``,
  ``grm auth whoami``
* **Config & Diagnostics**: ``grm config init|path|get|set``, ``grm doctor``
* **Message Dispatch & Mutation**: ``grm msg send`` supports ``--parse-mode html|markdownv2|markdown``,
  ``--media-type <type>``, ``--spoiler``, ``--ttl <sec>``, ``--caption-above``, ``--schedule <ts|online>``, ``--silent``,
  ``--protect``, ``--stdin``, and ``--batch``; ``grm msg edit`` supports ``--caption``, ``--media``, ``--parse-mode``, and
  ``--schedule``.

Logging Utility API
-------------------

Defined in ``include/grm/logger.hpp``:

.. code-block:: cpp

   namespace grm::log {

   void info(std::string_view msg);
   void warn(std::string_view msg);
   void error(std::string_view msg);
   void auth(std::string_view msg);
   void debug(std::string_view msg);

   void set_verbosity(VerbosityLevel level);
   VerbosityLevel get_verbosity();

   } // namespace grm::log
