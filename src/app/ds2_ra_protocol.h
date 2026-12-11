// RetroAchievements web API: request bodies, token storage, game-id mapping and the response queue.
//
// Pure code with no SDK and no UI dependency, so it builds and tests on the host. It is not wired to
// the settings screen. Endpoints and parameter names were checked against rcheevos (MIT) in
// src/api/rc_api_common.c, rc_api_user.c and rc_api_runtime.c:
//   host      https://retroachievements.org
//   endpoint  POST /dorequest.php, application/x-www-form-urlencoded
//   login     r=login2, u=<user>, t=<api token>        (the password is never stored or sent here)
//   game id   r=gameid, m=<game hash>
//
// Not included yet: JSON response parsing and the rc_client state machine. Both need rcheevos, which
// is not vendored in this repository.
#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ds2::ra {

inline constexpr std::string_view kHost = "https://retroachievements.org";
inline constexpr std::string_view kDoRequestPath = "/dorequest.php";
// Stable and identifying. Do not change it per user or per session.
inline constexpr std::string_view kUserAgent = "DeadSpace2Recomp-PS5/1.0 (+https://github.com/renan-marcel/Dead-Space-2-Recomp-Ps5)";

// application/x-www-form-urlencoded: unreserved characters stay, everything else is %XX.
inline std::string UrlEncode(std::string_view in) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(in.size());
  for (unsigned char c : in) {
    const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
    if (unreserved) {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(kHex[c >> 4]);
      out.push_back(kHex[c & 0x0F]);
    }
  }
  return out;
}

struct Field {
  std::string name;
  std::string value;
};

// One HTTP request for the RetroAchievements API.
struct Request {
  std::string url;   // Full URL, no credentials in it.
  std::string body;  // Form body. May contain the API token: never log it as is (see RedactBody).
};

inline std::string BuildBody(const std::vector<Field>& fields) {
  std::string body;
  for (const Field& f : fields) {
    if (!body.empty()) body.push_back('&');
    body += UrlEncode(f.name);
    body.push_back('=');
    body += UrlEncode(f.value);
  }
  return body;
}

inline std::string DoRequestUrl() { return std::string(kHost) + std::string(kDoRequestPath); }

// Login with the API token saved from an earlier login. The password is not an input.
inline std::optional<Request> LoginWithToken(std::string_view username, std::string_view api_token) {
  if (username.empty() || api_token.empty()) return std::nullopt;
  return Request{DoRequestUrl(),
                 BuildBody({{"r", "login2"}, {"u", std::string(username)}, {"t", std::string(api_token)}})};
}

// Identify the game by its hash (r=gameid, m=hash). Returns nullopt when the hash is empty.
inline std::optional<Request> ResolveGameHash(std::string_view game_hash) {
  if (game_hash.empty()) return std::nullopt;
  return Request{DoRequestUrl(), BuildBody({{"r", "gameid"}, {"m", std::string(game_hash)}})};
}

// Replaces the value of every "t" (API token) field with "***". Use it on anything that gets logged.
inline std::string RedactBody(std::string_view body) {
  std::string out;
  size_t start = 0;
  while (start <= body.size()) {
    const size_t amp = body.find('&', start);
    const size_t end = amp == std::string_view::npos ? body.size() : amp;
    const std::string_view pair = body.substr(start, end - start);
    if (pair.size() >= 2 && pair[0] == 't' && pair[1] == '=') {
      out += "t=***";
    } else {
      out.append(pair);
    }
    if (amp == std::string_view::npos) break;
    out.push_back('&');
    start = amp + 1;
  }
  return out;
}

// ---- Game ids: catalog (XDBF id) -> RetroAchievements id -----------------------------------------
//
// The user registers the exported achievements on retroachievements.org and then writes the ids it
// assigned here, one pair per line: "<xdbf_id> <ra_id>" (or with "=" between them). '#' starts a comment.
// Ids that appear twice on one side are rejected, because they would make an unlock map ambiguous.
struct IdPair {
  uint32_t xdbf_id = 0;
  uint32_t ra_id = 0;
};

struct MappingResult {
  std::vector<IdPair> pairs;
  std::vector<std::string> errors;  // "line N: ..." messages. Valid lines are still in pairs.
};

inline std::optional<uint32_t> ParseUnsigned(std::string_view text) {
  if (text.empty() || text.size() > 10) return std::nullopt;
  uint64_t v = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return std::nullopt;
    v = v * 10 + static_cast<uint64_t>(c - '0');
  }
  if (v > 0xFFFFFFFFu) return std::nullopt;
  return static_cast<uint32_t>(v);
}

inline std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

inline MappingResult ParseMapping(std::string_view text) {
  MappingResult result;
  size_t line_no = 0;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t nl = text.find('\n', start);
    std::string_view line = text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start);
    start = nl == std::string_view::npos ? text.size() + 1 : nl + 1;
    ++line_no;

    const size_t hash = line.find('#');
    if (hash != std::string_view::npos) line = line.substr(0, hash);
    line = Trim(line);
    if (line.empty()) continue;

    const size_t sep = line.find_first_of(" \t=");
    if (sep == std::string_view::npos) {
      result.errors.push_back("line " + std::to_string(line_no) + ": expected two ids");
      continue;
    }
    std::string_view left = Trim(line.substr(0, sep));
    std::string_view right = Trim(line.substr(sep + 1));
    if (!right.empty() && right.front() == '=') right = Trim(right.substr(1));

    const auto xdbf = ParseUnsigned(left);
    const auto ra = ParseUnsigned(right);
    if (!xdbf || !ra) {
      result.errors.push_back("line " + std::to_string(line_no) + ": ids must be unsigned 32-bit numbers");
      continue;
    }
    result.pairs.push_back({*xdbf, *ra});
  }

  // Reject duplicates on either side: the first occurrence is kept, later ones are reported.
  std::vector<IdPair> kept;
  for (const IdPair& p : result.pairs) {
    const bool dup_xdbf = std::any_of(kept.begin(), kept.end(), [&](const IdPair& k) { return k.xdbf_id == p.xdbf_id; });
    const bool dup_ra = std::any_of(kept.begin(), kept.end(), [&](const IdPair& k) { return k.ra_id == p.ra_id; });
    if (dup_xdbf || dup_ra) {
      result.errors.push_back("duplicate id: xdbf " + std::to_string(p.xdbf_id) + " -> ra " + std::to_string(p.ra_id));
      continue;
    }
    kept.push_back(p);
  }
  result.pairs = std::move(kept);
  return result;
}

// ---- Token storage -------------------------------------------------------------------------------
//
// Stores only the API token that login returned. The password is never written. The file is
// restricted to the owner where the platform supports it. This is not a secure enclave: the token is
// a reusable credential, so the file must stay in the user's data folder and must not be shared.

class FileTokenStore {
 public:
  explicit FileTokenStore(std::filesystem::path file) : file_(std::move(file)) {}

  std::optional<std::string> Load() const {
    std::ifstream in(file_, std::ios::binary);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string token(Trim(ss.str()));
    if (token.empty()) return std::nullopt;
    return token;
  }

  bool Save(std::string_view token) const {
    if (token.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(file_.parent_path(), ec);
    const std::filesystem::path tmp = file_.string() + ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out) return false;
      out << token;
      if (!out) return false;
    }
    std::filesystem::permissions(tmp, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);
    std::filesystem::rename(tmp, file_, ec);
    return !ec;
  }

  void Clear() const {
    std::error_code ec;
    std::filesystem::remove(file_, ec);
  }

  const std::filesystem::path& path() const { return file_; }

 private:
  static std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
  }

  std::filesystem::path file_;
};

// ---- Responses -----------------------------------------------------------------------------------
//
// Worker threads push finished HTTP responses here. The thread that owns the RetroAchievements
// state drains them, so no game or UI thread waits on the network.

struct Response {
  uint64_t request_id = 0;
  int http_status = 0;  // 0 means the transport failed before a response.
  std::string body;
};

class ResponseQueue {
 public:
  void Push(Response response) {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(std::move(response));
  }

  // Moves every pending response out, in arrival order.
  std::vector<Response> Drain() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Response> out(std::make_move_iterator(queue_.begin()), std::make_move_iterator(queue_.end()));
    queue_.clear();
    return out;
  }

  size_t Size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
  }

 private:
  mutable std::mutex mutex_;
  std::deque<Response> queue_;
};

}  // namespace ds2::ra
