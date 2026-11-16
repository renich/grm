#include "grm/app.hpp"
#include "grm/cmd_daemon.hpp"
#include "grm/cmd_watch.hpp"
#include "grm/config.hpp"
#include "grm/daemon.hpp"
#include "grm/json_utils.hpp"

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

static void test_assert(bool cond, const char *msg, int line) {
  if (!cond) {
    std::cerr << "Assertion failed at line " << line << ": " << msg << "\n";
    std::abort();
  }
}

#define TEST_ASSERT(cond) test_assert((cond), #cond, __LINE__)

namespace {

struct EnvGuard {
  std::string name;
  bool had_value{false};
  std::string saved;

  explicit EnvGuard(std::string env_name) : name(std::move(env_name)) {
    if (const char *val = std::getenv(name.c_str()); val != nullptr) {
      had_value = true;
      saved = val;
    }
  }
  ~EnvGuard() {
    if (had_value) {
      ::setenv(name.c_str(), saved.c_str(), 1);
    } else {
      ::unsetenv(name.c_str());
    }
  }
  EnvGuard(const EnvGuard &) = delete;
  EnvGuard &operator=(const EnvGuard &) = delete;
  EnvGuard(EnvGuard &&) = delete;
  EnvGuard &operator=(EnvGuard &&) = delete;
};

[[nodiscard]] std::filesystem::path
make_short_temp_dir(const std::string &tag) {
  const auto dir = std::filesystem::path("/tmp") /
                   ("grm_dw_" + tag + "_" + std::to_string(::getpid()));
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}

} // namespace

void test_socket_path_resolution() {
  const auto temp_dir = make_short_temp_dir("sockpath");
  EnvGuard g_rt("XDG_RUNTIME_DIR");
  EnvGuard g_state("XDG_STATE_HOME");
  EnvGuard g_home("HOME");

  // 1. Primary XDG_RUNTIME_DIR
  const auto rt_dir = temp_dir / "rt";
  std::filesystem::create_directories(rt_dir);
  ::setenv("XDG_RUNTIME_DIR", rt_dir.c_str(), 1);
  auto p1 = grm::resolve_daemon_socket_path("work");
  TEST_ASSERT(p1.has_value());
  TEST_ASSERT(*p1 == rt_dir / "grm-work.sock");

  // 2. Fallback XDG_STATE_HOME with 0700 parent dir
  ::unsetenv("XDG_RUNTIME_DIR");
  const auto state_dir = temp_dir / "state";
  ::setenv("XDG_STATE_HOME", state_dir.c_str(), 1);
  auto p2 = grm::resolve_daemon_socket_path("work");
  TEST_ASSERT(p2.has_value());
  TEST_ASSERT(*p2 == state_dir / "grm" / "profiles" / "work" / "grm.sock");
  TEST_ASSERT(std::filesystem::exists(p2->parent_path()));
  const auto perms = std::filesystem::status(p2->parent_path()).permissions();
  TEST_ASSERT((perms & (std::filesystem::perms::group_all |
                        std::filesystem::perms::others_all)) ==
              std::filesystem::perms::none);

  // 3. Fallback HOME/.local/state
  ::unsetenv("XDG_STATE_HOME");
  ::setenv("HOME", temp_dir.c_str(), 1);
  auto p3 = grm::resolve_daemon_socket_path("default");
  TEST_ASSERT(p3.has_value());
  TEST_ASSERT(*p3 == temp_dir / ".local" / "state" / "grm" / "profiles" /
                         "default" / "grm.sock");

  // 4. Invalid profile rejected
  auto bad = grm::resolve_daemon_socket_path("../escape");
  TEST_ASSERT(!bad.has_value());

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_socket_path_resolution\n";
}

void test_daemon_protocol_codecs() {
  {
    auto d =
        grm::DaemonProtocol::decode_line(grm::DaemonProtocol::encode_ping());
    TEST_ASSERT(d.has_value());
    TEST_ASSERT(d->type == grm::DaemonFrameType::Ping);
  }
  {
    auto d = grm::DaemonProtocol::decode_line(
        grm::DaemonProtocol::encode_pong(4210, "work", 3));
    TEST_ASSERT(d.has_value());
    TEST_ASSERT(d->type == grm::DaemonFrameType::Pong);
    TEST_ASSERT(d->pid == 4210);
    TEST_ASSERT(d->profile == "work");
    TEST_ASSERT(d->active_watches == 3);
  }
  {
    grm::DaemonStatus st{
        .pid = 777,
        .uid = 1000,
        .profile = "ops",
        .socket_path = "/tmp/ops.sock",
        .active_watches = 2,
        .uptime_seconds = 95,
        .ping_latency_ms = 0.25,
    };
    auto d = grm::DaemonProtocol::decode_line(
        grm::DaemonProtocol::encode_status_response(st));
    TEST_ASSERT(d.has_value());
    TEST_ASSERT(d->type == grm::DaemonFrameType::Status);
    TEST_ASSERT(d->pid == 777);
    TEST_ASSERT(d->uid == 1000);
    TEST_ASSERT(d->profile == "ops");
    TEST_ASSERT(d->socket_path == "/tmp/ops.sock");
    TEST_ASSERT(d->active_watches == 2);
    TEST_ASSERT(d->uptime_seconds == 95);
  }
  {
    grm::DaemonRequest req;
    req.argv = {"msg", "ls", "-100123", "quote\"here"};
    req.format = grm::fmt::OutputFormat::JsonL;
    req.color_mode = grm::fmt::ColorMode::Never;
    req.name_format = grm::NameFormat::Fullname;
    req.verbosity = grm::log::VerbosityLevel::Verbose;
    req.fields = {"id", "text"};
    req.pretty = true;
    req.dry_run = true;
    req.is_tty = false;

    auto d = grm::DaemonProtocol::decode_line(
        grm::DaemonProtocol::encode_request(req));
    TEST_ASSERT(d.has_value());
    TEST_ASSERT(d->type == grm::DaemonFrameType::Request);
    TEST_ASSERT(d->request.argv.size() == 4);
    TEST_ASSERT(d->request.argv[3] == "quote\"here");
    TEST_ASSERT(d->request.format == grm::fmt::OutputFormat::JsonL);
    TEST_ASSERT(d->request.color_mode == grm::fmt::ColorMode::Never);
    TEST_ASSERT(d->request.name_format == grm::NameFormat::Fullname);
    TEST_ASSERT(d->request.verbosity == grm::log::VerbosityLevel::Verbose);
    TEST_ASSERT(d->request.fields.size() == 2);
    TEST_ASSERT(d->request.pretty);
    TEST_ASSERT(d->request.dry_run);
  }
  {
    auto d_out = grm::DaemonProtocol::decode_line(
        grm::DaemonProtocol::encode_stdout("line1\n\"line2\"\n"));
    TEST_ASSERT(d_out.has_value() &&
                d_out->type == grm::DaemonFrameType::Stdout);
    TEST_ASSERT(d_out->data == "line1\n\"line2\"\n");

    auto d_err = grm::DaemonProtocol::decode_line(
        grm::DaemonProtocol::encode_stderr("warn: test\n"));
    TEST_ASSERT(d_err.has_value() &&
                d_err->type == grm::DaemonFrameType::Stderr);
    TEST_ASSERT(d_err->data == "warn: test\n");

    auto d_exit =
        grm::DaemonProtocol::decode_line(grm::DaemonProtocol::encode_exit(6));
    TEST_ASSERT(d_exit.has_value() &&
                d_exit->type == grm::DaemonFrameType::Exit);
    TEST_ASSERT(d_exit->exit_code == 6);
  }
  {
    TEST_ASSERT(!grm::DaemonProtocol::decode_line("").has_value());
    TEST_ASSERT(!grm::DaemonProtocol::decode_line("{bad").has_value());
    TEST_ASSERT(
        !grm::DaemonProtocol::decode_line(R"({"type":"bogus"})").has_value());
  }
  std::cout << "[PASS] test_daemon_protocol_codecs\n";
}

void test_stale_socket_and_ipc_loopback() {
  const auto temp_dir = make_short_temp_dir("ipc");
  const auto sock_path = temp_dir / "grm-test.sock";

  // Create a stale socket file that refuses connections
  {
    const int sfd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT(sfd >= 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const std::string s = sock_path.string();
    std::ranges::copy(s, &addr.sun_path[0]);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    TEST_ASSERT(::bind(sfd, reinterpret_cast<const sockaddr *>(&addr),
                       sizeof(addr)) == 0);
    ::close(sfd);
    TEST_ASSERT(std::filesystem::exists(sock_path));
  }

  grm::DaemonServerCallbacks cbs{
      .handle_rpc = [](const grm::DaemonRequest &req, std::ostream &out,
                       std::ostream &err) -> int {
        out << "out:" << (req.argv.empty() ? "" : req.argv[0]) << '\n';
        err << "err:trace\n";
        return req.argv.size() >= 2 && req.argv[1] == "fail" ? 2 : 0;
      },
      .handle_watch =
          [](const grm::DaemonRequest & /*req*/,
             const std::function<bool(std::string_view)> &emit_out,
             const std::function<bool(std::string_view)> & /*emit_err*/,
             const std::function<bool()> &is_cancelled) -> int {
        (void)emit_out("{\"event_type\":\"message\",\"text\":\"hello\"}\n");
        while (!is_cancelled()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        return 0;
      },
      .redirect_std_streams = false,
  };

  grm::DaemonServer server(sock_path, "testprof", cbs);
  auto start_res = server.start();
  TEST_ASSERT(start_res.has_value());

  // Verify 0600 socket permissions
  const auto perms = std::filesystem::status(sock_path).permissions();
  TEST_ASSERT((perms & (std::filesystem::perms::group_all |
                        std::filesystem::perms::others_all)) ==
              std::filesystem::perms::none);

  // Starting a duplicate server on the active socket must fail
  grm::DaemonServer dup_server(sock_path, "testprof", cbs);
  auto dup_res = dup_server.start();
  TEST_ASSERT(!dup_res.has_value());
  TEST_ASSERT(dup_res.error().contains("already running"));

  grm::DaemonClient client(sock_path);

  // Ping & Status
  auto pong = client.ping(1000);
  TEST_ASSERT(pong.has_value());
  TEST_ASSERT(pong->pid == static_cast<int64_t>(::getpid()));
  TEST_ASSERT(pong->profile == "testprof");
  TEST_ASSERT(pong->active_watches == 0);

  auto st = client.status(1000);
  TEST_ASSERT(st.has_value());
  TEST_ASSERT(st->uid == static_cast<uint32_t>(::geteuid()));
  TEST_ASSERT(st->profile == "testprof");
  TEST_ASSERT(st->ping_latency_ms >= 0.0);

  // Streaming RPC stdout / stderr / exit
  {
    std::ostringstream out_ss;
    std::ostringstream err_ss;
    grm::DaemonRequest req;
    req.argv = {"chat", "ls"};
    auto rc = client.execute(req, out_ss, err_ss);
    TEST_ASSERT(rc.has_value() && *rc == 0);
    TEST_ASSERT(out_ss.str() == "out:chat\n");
    TEST_ASSERT(err_ss.str() == "err:trace\n");
  }
  {
    std::ostringstream out_ss;
    std::ostringstream err_ss;
    grm::DaemonRequest req;
    req.argv = {"msg", "fail"};
    auto rc = client.execute(req, out_ss, err_ss);
    TEST_ASSERT(rc.has_value() && *rc == 2);
  }

  // Concurrent watch stream + poll() disconnect cancellation
  {
    const int wfd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT(wfd >= 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::ranges::copy(sock_path.string(), &addr.sun_path[0]);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    TEST_ASSERT(::connect(wfd, reinterpret_cast<const sockaddr *>(&addr),
                          sizeof(addr)) == 0);

    grm::DaemonRequest wreq;
    wreq.argv = {"watch"};
    const std::string wire = grm::DaemonProtocol::encode_request(wreq) + "\n";
    TEST_ASSERT(::send(wfd, wire.data(), wire.size(), 0) ==
                static_cast<ssize_t>(wire.size()));

    // Wait for active_watches to increment and first stdout frame
    std::string recv_buf;
    std::array<char, 512> tmp{};
    const ssize_t n = ::recv(wfd, tmp.data(), tmp.size(), 0);
    TEST_ASSERT(n > 0);
    recv_buf.append(tmp.data(), static_cast<size_t>(n));
    TEST_ASSERT(recv_buf.contains("hello"));
    TEST_ASSERT(server.active_watches() == 1);

    // Normal RPC runs concurrently without blocking on active watch
    std::ostringstream rpc_out;
    std::ostringstream rpc_err;
    grm::DaemonRequest rpc_req;
    rpc_req.argv = {"status", "current"};
    auto rpc_rc = client.execute(rpc_req, rpc_out, rpc_err);
    TEST_ASSERT(rpc_rc.has_value() && *rpc_rc == 0);
    TEST_ASSERT(rpc_out.str() == "out:status\n");

    // Disconnect watch client -> server poll() detects EOF and decrements
    ::close(wfd);
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (server.active_watches() > 0 &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    TEST_ASSERT(server.active_watches() == 0);
  }

  // Shutdown via client
  auto shut = client.shutdown(2000);
  TEST_ASSERT(shut.has_value());
  server.wait();
  TEST_ASSERT(!server.is_running());
  TEST_ASSERT(!std::filesystem::exists(sock_path));

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_stale_socket_and_ipc_loopback\n";
}

void test_watch_normalization_all_nine_updates() {
  struct Case {
    std::string json;
    std::string expected_type;
    int64_t expected_chat;
    int64_t expected_msg;
    int64_t expected_sender;
    std::string expected_text_substr;
  };

  const std::vector<Case> cases = {
      {
          R"({"@type":"updateNewMessage","message":{"id":101,"chat_id":-10055,"date":1700000100,"sender_id":{"@type":"messageSenderUser","user_id":42},"content":{"@type":"messageText","text":{"text":"hello world"}}}})",
          "message",
          -10055,
          101,
          42,
          "hello world",
      },
      {
          R"({"@type":"updateMessageContent","chat_id":-10055,"message_id":102,"new_content":{"@type":"messageText","text":{"text":"edited body"}}})",
          "edit",
          -10055,
          102,
          0,
          "edited body",
      },
      {
          R"({"@type":"updateMessageEdited","chat_id":-10055,"message_id":103,"edit_date":1700000200})",
          "edit",
          -10055,
          103,
          0,
          "[edited]",
      },
      {
          R"({"@type":"updateDeleteMessages","chat_id":-10055,"message_ids":[104,105],"is_permanent":true,"from_cache":false})",
          "delete",
          -10055,
          104,
          0,
          "deleted 2 message(s) (permanent)",
      },
      {
          R"({"@type":"updateMessageInteractionInfo","chat_id":-10055,"message_id":106,"interaction_info":{"view_count":12,"forward_count":1,"reactions":{"reactions":[{"type":{"@type":"reactionTypeEmoji","emoji":"👍"},"total_count":3}]}}})",
          "reaction",
          -10055,
          106,
          0,
          "👍:3",
      },
      {
          R"({"@type":"updateChatLastMessage","chat_id":-10055,"last_message":{"id":107,"date":1700000300,"sender_id":{"@type":"messageSenderChat","chat_id":-10055},"content":{"@type":"messagePhoto","caption":{"text":"pic"}}}})",
          "chat",
          -10055,
          107,
          -10055,
          "pic",
      },
      {
          R"({"@type":"updateChatReadInbox","chat_id":-10055,"last_read_inbox_message_id":108,"unread_count":4})",
          "chat",
          -10055,
          108,
          0,
          "unread_count=4",
      },
      {
          R"({"@type":"updateStory","story":{"id":501,"poster_chat_id":-10088,"poster_id":{"@type":"messageSenderUser","user_id":77},"date":1700000400,"caption":{"text":"story cap"}}})",
          "story",
          -10088,
          501,
          77,
          "story cap",
      },
      {
          R"({"@type":"updateConnectionState","state":{"@type":"connectionStateReady"}})",
          "chat",
          0,
          0,
          0,
          "connectionStateReady",
      },
  };

  for (const auto &c : cases) {
    auto parsed = grm::JsonValue::parse(c.json);
    if (!parsed) {
      TEST_ASSERT(false);
      continue;
    }
    auto ev = grm::normalize_watch_update(*parsed);
    if (!ev) {
      TEST_ASSERT(false);
      continue;
    }
    TEST_ASSERT(ev->event_type == c.expected_type);
    TEST_ASSERT(ev->chat_id == c.expected_chat);
    TEST_ASSERT(ev->message_id == c.expected_msg);
    TEST_ASSERT(ev->sender_id == c.expected_sender);
    TEST_ASSERT(ev->text.contains(c.expected_text_substr));

    const std::string line =
        grm::format_watch_event(*ev, grm::fmt::OutputFormat::JsonL, false);
    auto reparsed = grm::JsonValue::parse(line);
    if (!reparsed) {
      TEST_ASSERT(false);
      continue;
    }
    TEST_ASSERT(reparsed->get_string("event_type") == c.expected_type);
  }

  auto ignored = grm::JsonValue::parse(
      R"({"@type":"updateOption","name":"version","value":{"@type":"optionValueString","value":"1.8.70"}})");
  TEST_ASSERT(ignored.has_value());
  TEST_ASSERT(!grm::normalize_watch_update(*ignored).has_value());

  std::cout << "[PASS] test_watch_normalization_all_nine_updates\n";
}

void test_watch_args_and_exec_hook_safety() {
  {
    grm::WatchOptions opts;
    std::string err;
    TEST_ASSERT(grm::parse_watch_args({"-c", "-100123", "-t", "message,edit",
                                       "--exec", "tee '/tmp/a b.json'", "-n",
                                       "5", "--timeout", "12.5"},
                                      opts, err));
    TEST_ASSERT(opts.chat_id == -100123);
    TEST_ASSERT(opts.matches_type("message"));
    TEST_ASSERT(opts.matches_type("edit"));
    TEST_ASSERT(!opts.matches_type("delete"));
    TEST_ASSERT(opts.limit == 5);
    TEST_ASSERT(opts.timeout_seconds == 12.5);
  }
  {
    grm::WatchOptions opts;
    std::string err;
    TEST_ASSERT(!grm::parse_watch_args({"-t", "bogus"}, opts, err));
    TEST_ASSERT(!grm::parse_watch_args({"-n", "0"}, opts, err));
    TEST_ASSERT(!grm::parse_watch_args({"--unknown"}, opts, err));
  }

  // split_exec_command
  {
    auto sp = grm::split_exec_command(
        R"cmd(python3 -c "print('hi')" --flag='a b')cmd");
    TEST_ASSERT(sp.has_value());
    TEST_ASSERT(sp->size() == 4);
    TEST_ASSERT((*sp)[0] == "python3");
    TEST_ASSERT((*sp)[2] == "print('hi')");
    TEST_ASSERT((*sp)[3] == "--flag=a b");

    TEST_ASSERT(!grm::split_exec_command("echo \"unterminated").has_value());
    TEST_ASSERT(!grm::split_exec_command("   ").has_value());
  }

  // dispatch_exec_hook: stdin JSON + GRM_* env vars + zero shell injection
  const auto temp_dir = make_short_temp_dir("exec");
  const auto stdin_out = temp_dir / "stdin.json";
  const auto pwn_marker = temp_dir / "pwned";

  grm::WatchEvent ev;
  ev.event_type = "message";
  ev.tdlib_update = "updateNewMessage";
  ev.chat_id = -10042;
  ev.message_id = 777;
  ev.sender_id = 99;
  ev.timestamp = 1700000500;
  ev.text = std::string("$(touch ") + pwn_marker.string() + "); touch " +
            pwn_marker.string();

  // 1. tee writes JSON stdin cleanly without shell interpolation of ev.text
  auto tee_res = grm::dispatch_exec_hook({"tee", stdin_out.string()}, ev);
  TEST_ASSERT(tee_res.has_value() && *tee_res == 0);
  TEST_ASSERT(!std::filesystem::exists(pwn_marker));

  std::ifstream in(stdin_out);
  std::string captured((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
  auto parsed = grm::JsonValue::parse(captured);
  TEST_ASSERT(parsed.has_value());
  TEST_ASSERT(parsed->get_string("event_type") == "message");
  TEST_ASSERT(parsed->get_int("chat_id") == -10042);
  TEST_ASSERT(parsed->get_string("text") == ev.text);

  // 2. awk verifies sanitized GRM_* env vars directly
  auto awk_res = grm::dispatch_exec_hook(
      {
          "awk",
          "BEGIN { exit (ENVIRON[\"GRM_EVENT_TYPE\"] == \"message\" && "
          "ENVIRON[\"GRM_CHAT_ID\"] == \"-10042\" && "
          "ENVIRON[\"GRM_MESSAGE_ID\"] == \"777\" && "
          "ENVIRON[\"GRM_SENDER_ID\"] == \"99\") ? 0 : 1 }",
      },
      ev);
  TEST_ASSERT(awk_res.has_value() && *awk_res == 0);

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_watch_args_and_exec_hook_safety\n";
}

void test_systemd_unit_and_config_daemon_auto_start() {
  auto unit = grm::render_systemd_unit("prod", "/usr/bin/grm");
  TEST_ASSERT(unit.has_value());
  TEST_ASSERT(unit->contains("Type=simple"));
  TEST_ASSERT(
      unit->contains("ExecStart=/usr/bin/grm --profile prod daemon run"));
  TEST_ASSERT(unit->contains("NoNewPrivileges=true"));
  TEST_ASSERT(unit->contains("PrivateTmp=true"));
  TEST_ASSERT(!grm::render_systemd_unit("../bad").has_value());

  const auto temp_dir = make_short_temp_dir("cfg");
  grm::Config cfg;
  cfg.profile = "ci";
  cfg.config_dir = temp_dir / "cfg";
  cfg.config_path = cfg.config_dir / "config.json";
  cfg.db_dir = temp_dir / "data" / "profiles" / "ci";
  std::filesystem::create_directories(cfg.db_dir);
  TEST_ASSERT(!cfg.daemon_auto_start);

  {
    grm::CliOptions opts;
    opts.format = grm::fmt::OutputFormat::Json;
    grm::App app(cfg, opts);
    auto r_init = app.run(
        {"config", "init", "--api-id", "12345", "--api-hash", "secret123"});
    TEST_ASSERT(r_init.has_value() && *r_init == 0);

    auto r_set = app.run({"config", "set", "daemon_auto_start", "true"});
    TEST_ASSERT(r_set.has_value() && *r_set == 0);

    auto reloaded = grm::Config::load(cfg.config_path, "ci");
    TEST_ASSERT(reloaded.has_value());
    TEST_ASSERT(reloaded->daemon_auto_start);

    grm::App app2(*reloaded, opts);
    std::ostringstream oss;
    auto *old_buf = std::cout.rdbuf(oss.rdbuf());
    auto r_get = app2.run({"config", "get", "daemon_auto_start"});
    std::cout.rdbuf(old_buf);
    TEST_ASSERT(r_get.has_value() && *r_get == 0);
    TEST_ASSERT(oss.str().contains("\"value\":true"));

    auto r_bad = app2.run({"config", "set", "daemon_auto_start", "maybe"});
    TEST_ASSERT(!r_bad.has_value());
    TEST_ASSERT(app2.last_exit_code() == grm::ExitCode::Usage);
  }

  std::filesystem::remove_all(temp_dir);
  std::cout << "[PASS] test_systemd_unit_and_config_daemon_auto_start\n";
}

void test_watch_command_cancellation_and_daemon_cli() {
  grm::Config cfg;
  cfg.profile = "watchtest";
  grm::TdClient client(cfg);
  grm::CliOptions opts;
  opts.format = grm::fmt::OutputFormat::JsonL;

  // 1. poll_cancelled triggers clean exit
  {
    int checks = 0;
    grm::ExitCode ec = grm::ExitCode::Error;
    auto res = grm::run_watch_command(
        client, opts, {"-t", "message"},
        grm::WatchCallbacks{
            .on_output = [](std::string_view) { return true; },
            .on_error = {},
            .poll_cancelled = [&] { return ++checks >= 2; },
        },
        ec);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(ec == grm::ExitCode::Ok);
  }

  // 2. --timeout triggers clean exit
  {
    grm::ExitCode ec = grm::ExitCode::Error;
    auto res = grm::run_watch_command(
        client, opts, {"--timeout", "0.05"},
        grm::WatchCallbacks{
            .on_output = [](std::string_view) { return true; },
            .on_error = {},
            .poll_cancelled = {},
        },
        ec);
    TEST_ASSERT(res.has_value() && *res == 0);
    TEST_ASSERT(ec == grm::ExitCode::Ok);
  }

  // 3. Invalid --exec syntax fails with ExitCode::Usage
  {
    grm::ExitCode ec = grm::ExitCode::Ok;
    const grm::WatchCallbacks empty_cb;
    auto res = grm::run_watch_command(
        client, opts, {"--exec", "echo \"unterminated"}, empty_cb, ec);
    TEST_ASSERT(!res.has_value());
    TEST_ASSERT(ec == grm::ExitCode::Usage);
  }

  // 4. run_daemon_command status when unreachable + systemd output
  {
    const auto temp_dir = make_short_temp_dir("dcli");
    EnvGuard g_rt("XDG_RUNTIME_DIR");
    ::setenv("XDG_RUNTIME_DIR", temp_dir.c_str(), 1);

    grm::ExitCode ec = grm::ExitCode::Ok;
    std::ostringstream oss;
    auto *old_buf = std::cout.rdbuf(oss.rdbuf());
    const grm::DaemonCallbacks empty_daemon_cb;
    auto st_res =
        grm::run_daemon_command(cfg, opts, {"status"}, empty_daemon_cb, ec);
    std::cout.rdbuf(old_buf);
    TEST_ASSERT(st_res.has_value() && *st_res == 1);
    TEST_ASSERT(oss.str().contains("\"reachable\":false"));

    std::ostringstream sys_oss;
    auto *old_buf2 = std::cout.rdbuf(sys_oss.rdbuf());
    auto sys_res =
        grm::run_daemon_command(cfg, opts, {"systemd"}, empty_daemon_cb, ec);
    std::cout.rdbuf(old_buf2);
    TEST_ASSERT(sys_res.has_value() && *sys_res == 0);
    TEST_ASSERT(sys_oss.str().contains("watchtest"));

    std::filesystem::remove_all(temp_dir);
  }

  std::cout << "[PASS] test_watch_command_cancellation_and_daemon_cli\n";
}

int main() {
  std::cout << "Running Daemon & Watch unit tests...\n";
  test_socket_path_resolution();
  test_daemon_protocol_codecs();
  test_stale_socket_and_ipc_loopback();
  test_watch_normalization_all_nine_updates();
  test_watch_args_and_exec_hook_safety();
  test_systemd_unit_and_config_daemon_auto_start();
  test_watch_command_cancellation_and_daemon_cli();
  std::cout << "All Daemon & Watch tests passed successfully.\n";
  return 0;
}
