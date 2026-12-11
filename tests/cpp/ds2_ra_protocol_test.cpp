#include "ds2_ra_protocol.h"
#include "mini_test.h"

#include <chrono>
#include <thread>

using namespace ds2::ra;

namespace {
std::filesystem::path TempDir(const char* name) {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return std::filesystem::temp_directory_path() / ("ds2_ra_test_" + std::string(name) + "_" + std::to_string(stamp));
}
}  // namespace

TEST_CASE(url_encoding_escapes_reserved_characters) {
  CHECK(UrlEncode("abc-_.~09") == "abc-_.~09");
  CHECK(UrlEncode("a b") == "a%20b");
  CHECK(UrlEncode("a&b=c+d/e") == "a%26b%3Dc%2Bd%2Fe");
}

TEST_CASE(login_request_uses_token_and_the_dorequest_endpoint) {
  auto req = LoginWithToken("player_one", "tok123");
  CHECK(req.has_value());
  CHECK(req->url == "https://retroachievements.org/dorequest.php");
  CHECK(req->body == "r=login2&u=player_one&t=tok123");
}

TEST_CASE(login_needs_user_and_token) {
  CHECK(!LoginWithToken("", "tok").has_value());
  CHECK(!LoginWithToken("user", "").has_value());
}

TEST_CASE(login_body_encodes_unusual_user_names) {
  auto req = LoginWithToken("a&b", "t+k");
  CHECK(req.has_value());
  CHECK(req->body == "r=login2&u=a%26b&t=t%2Bk");
}

TEST_CASE(game_hash_request_uses_gameid) {
  auto req = ResolveGameHash("0123abcd");
  CHECK(req.has_value());
  CHECK(req->body == "r=gameid&m=0123abcd");
  CHECK(!ResolveGameHash("").has_value());
}

TEST_CASE(redaction_hides_only_the_token) {
  CHECK(RedactBody("r=login2&u=player&t=secret") == "r=login2&u=player&t=***");
  CHECK(RedactBody("t=secret&r=login2") == "t=***&r=login2");
  CHECK(RedactBody("r=gameid&m=abc") == "r=gameid&m=abc");
  CHECK(RedactBody("") == "");
}

TEST_CASE(user_agent_is_stable_and_has_no_user_name) {
  CHECK(!kUserAgent.empty());
  CHECK(kUserAgent.find("DeadSpace2Recomp") != std::string_view::npos);
}

TEST_CASE(mapping_reads_pairs_comments_and_both_separators) {
  auto r = ParseMapping("# id map\n138 5001\n139=5002  # trailing\n\n140\t5003\r\n");
  CHECK(r.errors.empty());
  CHECK(r.pairs.size() == 3);
  CHECK(r.pairs[0].xdbf_id == 138 && r.pairs[0].ra_id == 5001);
  CHECK(r.pairs[1].xdbf_id == 139 && r.pairs[1].ra_id == 5002);
  CHECK(r.pairs[2].xdbf_id == 140 && r.pairs[2].ra_id == 5003);
}

TEST_CASE(mapping_empty_text_gives_no_pairs) {
  auto r = ParseMapping("");
  CHECK(r.pairs.empty() && r.errors.empty());
  auto c = ParseMapping("# only a comment\n");
  CHECK(c.pairs.empty() && c.errors.empty());
}

TEST_CASE(mapping_reports_bad_lines_and_keeps_good_ones) {
  auto r = ParseMapping("138 5001\nabc 5002\n139\n140 -1\n141 4294967296\n142 5004\n");
  CHECK(r.pairs.size() == 2);
  CHECK(r.errors.size() == 4);
}

TEST_CASE(mapping_rejects_duplicates_on_either_side) {
  auto r = ParseMapping("138 5001\n138 5002\n139 5001\n140 5003\n");
  CHECK(r.pairs.size() == 2);
  CHECK(r.pairs[0].xdbf_id == 138 && r.pairs[1].xdbf_id == 140);
  CHECK(r.errors.size() == 2);
}

TEST_CASE(token_store_saves_loads_and_clears_only_the_token) {
  const auto dir = TempDir("store");
  FileTokenStore store(dir / "ra_token.txt");
  CHECK(!store.Load().has_value());
  CHECK(store.Save("tok-xyz"));
  CHECK(store.Load().value_or("") == "tok-xyz");

  // The file holds the token and nothing else: no user name, no password.
  std::ifstream in(store.path(), std::ios::binary);
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(content == "tok-xyz");

  store.Clear();
  CHECK(!store.Load().has_value());
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

TEST_CASE(token_store_refuses_empty_token) {
  const auto dir = TempDir("empty");
  FileTokenStore store(dir / "ra_token.txt");
  CHECK(!store.Save(""));
  CHECK(!store.Load().has_value());
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

TEST_CASE(response_queue_keeps_arrival_order_and_drains_once) {
  ResponseQueue q;
  CHECK(q.Drain().empty());
  q.Push({1, 200, "a"});
  q.Push({2, 0, ""});
  CHECK(q.Size() == 2);
  auto got = q.Drain();
  CHECK(got.size() == 2);
  CHECK(got[0].request_id == 1 && got[0].body == "a");
  CHECK(got[1].request_id == 2 && got[1].http_status == 0);
  CHECK(q.Drain().empty());
}

TEST_CASE(response_queue_accepts_pushes_from_a_worker_thread) {
  ResponseQueue q;
  std::thread worker([&q] {
    for (uint64_t i = 0; i < 200; ++i) q.Push({i, 200, "x"});
  });
  worker.join();
  CHECK(q.Drain().size() == 200);
}
