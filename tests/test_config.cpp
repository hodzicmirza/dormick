// Tests for reading the server configuration.

#include "check.h"
#include "config.h"

using namespace dormick;

TEST(valid_channel_file) {
  std::vector<ChannelConfig> ch;
  std::string err;
  const char* text =
      "# comment\n"
      "\n"
      "1 | General chat |        | 20\n"
      "2 | Games\n"
      "5 | Private meeting | pass123 | 4\n";
  REQUIRE(parseChannels(text, ch, err));
  REQUIRE(ch.size() == 3);
  CHECK_EQ(static_cast<int>(ch[0].id), 1);
  CHECK_EQ(ch[0].name, "General chat");
  CHECK(ch[0].password.empty());
  CHECK_EQ(static_cast<int>(ch[0].maxUsers), 20);
  CHECK_EQ(ch[1].name, "Games");
  CHECK_EQ(static_cast<int>(ch[1].maxUsers), 10);  // default
  CHECK_EQ(ch[2].password, "pass123");
  CHECK_EQ(static_cast<int>(ch[2].maxUsers), 4);
}

TEST(invalid_files) {
  std::vector<ChannelConfig> ch;
  std::string err;
  CHECK(!parseChannels("", ch, err));
  CHECK(!parseChannels("0 | Zero", ch, err));          // id must be >= 1
  CHECK(!parseChannels("256 | TooBig", ch, err));
  CHECK(!parseChannels("x | Letter", ch, err));
  CHECK(!parseChannels("1 | A\n1 | B", ch, err));       // duplicate id
  CHECK(!parseChannels("1 |  | | 3", ch, err));         // empty name
  CHECK(!parseChannels("1 | A | | 0", ch, err));        // max 0
  CHECK(!parseChannels("1", ch, err));                  // missing name
  std::cout << "  example error: " << err << std::endl;
  CHECK(err.find("line 1") != std::string::npos);
}

TEST(command_line_arguments) {
  ServerConfig cfg;
  std::string err;
  const char* args[] = {"dormick_server", "--port", "4000", "--bind", "0.0.0.0", "--name", "My server", "--max", "5"};
  REQUIRE(parseArgs(9, const_cast<char**>(args), cfg, err));
  CHECK_EQ(cfg.port, 4000);
  CHECK_EQ(cfg.bindAddress, "0.0.0.0");
  CHECK_EQ(cfg.serverName, "My server");
  CHECK_EQ(cfg.maxUsers, 5u);
  CHECK(!cfg.channels.empty());  // default channels

  ServerConfig c2;
  const char* bad[] = {"dormick_server", "--port", "99999"};
  CHECK(!parseArgs(3, const_cast<char**>(bad), c2, err));
  CHECK(!err.empty());

  const char* help[] = {"dormick_server", "--help"};
  CHECK(!parseArgs(2, const_cast<char**>(help), c2, err));
  CHECK(err.empty());

  ServerConfig c3;
  const char* to[] = {"dormick_server", "--timeout", "60"};
  REQUIRE(parseArgs(3, const_cast<char**>(to), c3, err));
  CHECK_EQ(c3.idleTimeoutSec, 60);
  const char* toBad[] = {"dormick_server", "--timeout", "1"};
  CHECK(!parseArgs(3, const_cast<char**>(toBad), c3, err));

  const char* unknown[] = {"dormick_server", "--something"};
  CHECK(!parseArgs(2, const_cast<char**>(unknown), c2, err));
}

int main() { return testing::runAllTests(); }
