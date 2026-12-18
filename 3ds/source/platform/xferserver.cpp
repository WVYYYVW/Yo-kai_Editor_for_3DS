// パソコンと Wi-Fi で 3gx をやり取りする HTTP サーバー (xferserver.hpp を参照)
#include "platform/xferserver.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "platform/pluginfs.hpp"

namespace xfer {

namespace {

#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;     // 相手が切っても止まらないように (Linux)
#else
constexpr int kSendFlags = 0;
#endif

constexpr size_t kMaxHeader = 16 * 1024;
constexpr uint64_t kMaxUpload = 32ull * 1024 * 1024;
constexpr size_t kBudget = 256 * 1024;       // 1 回の poll で扱う量の上限 (画面を止めないため)
constexpr size_t kChunk = 32 * 1024;
constexpr int kIdleSeconds = 15;
constexpr size_t kMaxConns = 4;              // ブラウザは使わない接続を先に開くことがあるので、少し多めに受ける
constexpr size_t kMaxEvents = 6;

double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void setNonBlocking(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }

std::string lower(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string hex16(uint64_t id) {
    char b[20];
    std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(id));
    return b;
}

std::string pctEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            o += static_cast<char>(c);
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

const char* reason(int code) {
    switch (code) {
    case 100: return "Continue";
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 431: return "Request Header Fields Too Large";
    default: return "Internal Server Error";
    }
}

// 「名前.3gx」(大文字小文字は問わない) か
bool is3gxName(const std::string& n) {
    std::string b = plg::baseName(n);
    return !b.empty() && n.size() == b.size() + 4;
}

extern const char kPage[];

}  // namespace

// ---- 1 つの接続 -----------------------------------------------------------------------

struct Server::Conn {
    enum State { Header, Body, Send } state = Header;
    int fd = -1;
    int slot = 0;
    double last = 0;
    std::string in;                 // 見出し (と、見出しのあとに続いて届いた本文の頭)
    std::string out;                // 送るもの
    size_t outPos = 0;
    FILE* file = nullptr;           // 受け取り中の一時ファイル / 送り出し中のファイル
    uint64_t remain = 0;            // 受け取る残り / 送る残り
    uint64_t total = 0;
    bool sendingFile = false;
    // 受け取りの行き先
    std::string tmp, dir, base, name;
    bool isLib = false, use = false;
};

std::string percentDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '+') o += ' ';
        else if (c == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                 std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            o += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else o += c;
    }
    return o;
}

std::string jsonEscape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else o += static_cast<char>(c);
    }
    return o;
}

Server::~Server() { stop(); }

bool Server::start(int port, std::string& err) {
    stop();
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { err = "ソケットを作れません"; return false; }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(port));
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(fd, 8) != 0) {
        ::close(fd);
        err = "待ち受けを始められません (ポート " + std::to_string(port) + ")";
        return false;
    }
    setNonBlocking(fd);
    listen_ = fd;
    log("待ち受けを始めました");
    return true;
}

void Server::stop() {
    for (Conn* c : conns_) {
        close(*c);
        delete c;
    }
    conns_.clear();
    if (listen_ >= 0) ::close(listen_);
    listen_ = -1;
    status = Status{};
}

void Server::log(const std::string& s) {
    events.push_back(s);
    if (events.size() > kMaxEvents) events.erase(events.begin());
}

void Server::close(Conn& c) {
    if (c.file) std::fclose(c.file);
    c.file = nullptr;
    if (!c.tmp.empty()) std::remove(c.tmp.c_str());   // 受け取りの途中で切れたもの
    c.tmp.clear();
    if (c.fd >= 0) ::close(c.fd);
    c.fd = -1;
}

void Server::accept_() {
    while (conns_.size() < kMaxConns) {
        sockaddr_in a{};
        socklen_t len = sizeof a;
        int fd = ::accept(listen_, reinterpret_cast<sockaddr*>(&a), &len);
        if (fd < 0) return;
        setNonBlocking(fd);
        Conn* c = new Conn;
        c->fd = fd;
        c->last = now();
        // 一時ファイルの名前が重ならないよう、空いている番号を使う
        for (int k = 0;; ++k) {
            bool used = false;
            for (Conn* o : conns_) used = used || o->slot == k;
            if (!used) { c->slot = k; break; }
        }
        conns_.push_back(c);
    }
}

void Server::poll() {
    if (listen_ < 0) return;
    accept_();
    size_t budget = kBudget;
    double t = now();
    for (Conn* c : conns_) {
        if (c->fd >= 0) step(*c, budget);
        if (c->fd >= 0 && t - c->last > kIdleSeconds) {
            if (c->state == Conn::Body) log("受け取りが止まったので切りました: " + c->name);
            close(*c);
        }
    }
    // 終わった接続を片付け、画面に出す様子を作る
    status = Status{};
    for (size_t i = 0; i < conns_.size();) {
        Conn* c = conns_[i];
        if (c->fd < 0) {
            delete c;
            conns_.erase(conns_.begin() + static_cast<long>(i));
            continue;
        }
        if (c->state == Conn::Body || (c->state == Conn::Send && c->sendingFile)) {
            status.busy = true;
            status.upload = c->state == Conn::Body;
            status.name = c->name;
            status.total = c->total;
            status.done = c->total - c->remain;
        }
        ++i;
    }
}

void Server::respond(Conn& c, int code, const std::string& type, const std::string& body) {
    char head[256];
    std::snprintf(head, sizeof head,
                  "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                  code, reason(code), type.c_str(), static_cast<unsigned>(body.size()));
    c.out = head + body;
    c.outPos = 0;
    c.sendingFile = false;
    c.state = Conn::Send;
}

bool Server::dirFor(const std::string& dest, std::string& dir, bool& isLib) const {
    if (dest == "lib") {
        dir = plg::libraryDir(root);
        isLib = true;
        return true;
    }
    for (auto& t : titles)
        if (hex16(t.id) == dest) {
            dir = plg::titleDir(root, t.id);
            isLib = false;
            return true;
        }
    return false;
}

std::string Server::listJson() const {
    auto files = [&](const std::string& dir) {
        std::string o = "[";
        bool first = true;
        for (auto& n : plg::list(dir)) {
            if (!first) o += ",";
            first = false;
            o += "{\"name\":\"" + jsonEscape(n) + "\",\"base\":\"" + jsonEscape(plg::baseName(n)) +
                 "\",\"active\":" + (plg::isActive(n) ? "true" : "false") +
                 ",\"size\":" + std::to_string(plg::fileSize(dir + "/" + n)) + "}";
        }
        return o + "]";
    };
    std::string o = "{\"library\":" + files(plg::libraryDir(root)) + ",\"titles\":[";
    for (size_t i = 0; i < titles.size(); ++i) {
        if (i) o += ",";
        o += "{\"id\":\"" + hex16(titles[i].id) + "\",\"name\":\"" + jsonEscape(titles[i].name) +
             "\",\"files\":" + files(plg::titleDir(root, titles[i].id)) + "}";
    }
    return o + "]}";
}

void Server::dispatch(Conn& c) {
    size_t end = c.in.find("\r\n\r\n");
    std::string head = c.in.substr(0, end);
    std::string rest = c.in.substr(end + 4);
    c.in.clear();
    // 1 行目: メソッド パス HTTP/1.x
    size_t e1 = head.find("\r\n");
    std::string line = head.substr(0, e1);
    size_t s1 = line.find(' '), s2 = line.rfind(' ');
    if (s1 == std::string::npos || s2 == s1) { respond(c, 400, "text/plain; charset=utf-8", "bad request"); return; }
    std::string method = line.substr(0, s1), target = line.substr(s1 + 1, s2 - s1 - 1);
    std::map<std::string, std::string> hdr;
    for (size_t p = e1 == std::string::npos ? head.size() : e1 + 2; p < head.size();) {
        size_t q = head.find("\r\n", p);
        if (q == std::string::npos) q = head.size();
        std::string h = head.substr(p, q - p);
        size_t colon = h.find(':');
        if (colon != std::string::npos) hdr[lower(trim(h.substr(0, colon)))] = trim(h.substr(colon + 1));
        p = q + 2;
    }
    std::string path = target, query;
    size_t qm = target.find('?');
    if (qm != std::string::npos) { path = target.substr(0, qm); query = target.substr(qm + 1); }
    std::map<std::string, std::string> arg;
    for (size_t p = 0; p <= query.size() && !query.empty();) {
        size_t amp = query.find('&', p);
        if (amp == std::string::npos) amp = query.size();
        std::string kv = query.substr(p, amp - p);
        size_t eq = kv.find('=');
        if (eq == std::string::npos) arg[percentDecode(kv)] = "";
        else arg[percentDecode(kv.substr(0, eq))] = percentDecode(kv.substr(eq + 1));
        p = amp + 1;
    }
    const std::string text = "text/plain; charset=utf-8", json = "application/json; charset=utf-8";

    if (path == "/" || path == "/index.html") {
        if (method != "GET") { respond(c, 405, text, "GET だけ使えます"); return; }
        respond(c, 200, "text/html; charset=utf-8", kPage);
        return;
    }
    if (path == "/api/list") { respond(c, 200, json, listJson()); return; }

    std::string dir, name = arg["name"];
    bool isLib = false;
    bool known = path == "/file" || path == "/upload" || path == "/use" || path == "/delete";
    if (!known) { respond(c, 404, text, "ありません"); return; }
    if (!dirFor(arg["dest"], dir, isLib)) { respond(c, 400, text, "行き先 (dest) が正しくありません"); return; }

    if (path == "/upload") {
        if (method != "PUT" && method != "POST") { respond(c, 405, text, "PUT で送ってください"); return; }
        if (!plg::safeName(name) || !is3gxName(name)) { respond(c, 400, text, "名前は「○○.3gx」にしてください: " + name); return; }
        auto it = hdr.find("content-length");
        if (it == hdr.end()) { respond(c, 411, text, "Content-Length が要ります"); return; }
        char* endp = nullptr;
        unsigned long long len = std::strtoull(it->second.c_str(), &endp, 10);
        if (it->second.empty() || *endp) { respond(c, 400, text, "Content-Length が正しくありません"); return; }
        if (len > kMaxUpload) { respond(c, 413, text, "大きすぎます (32 MB まで)"); return; }
        plg::mkdirs(dir);
        c.dir = dir;
        c.isLib = isLib;
        c.use = arg["use"] == "1";
        c.name = name;
        c.base = plg::baseName(name);
        c.tmp = dir + "/.upload" + std::to_string(c.slot) + ".tmp";
        c.file = std::fopen(c.tmp.c_str(), "wb");
        if (!c.file) {
            c.tmp.clear();
            respond(c, 500, text, "SD に書き込めません");
            return;
        }
        c.total = c.remain = len;
        if (lower(hdr["expect"]) == "100-continue") {
            const char* cont = "HTTP/1.1 100 Continue\r\n\r\n";
            send(c.fd, cont, std::strlen(cont), kSendFlags);
        }
        // 見出しと一緒に届いた本文の頭
        size_t take = static_cast<size_t>(std::min<uint64_t>(rest.size(), c.remain));
        if (take && std::fwrite(rest.data(), 1, take, c.file) != take) {
            close(c);
            return;
        }
        c.remain -= take;
        c.state = Conn::Body;
        log("受け取り中: " + name);
        if (c.remain == 0) finishUpload(c);
        return;
    }

    if (!plg::safeName(name) && !(path == "/use" && name.empty())) { respond(c, 400, text, "名前が正しくありません"); return; }
    if (path == "/file") {
        if (!plg::isPluginName(name) || !plg::exists(dir + "/" + name)) { respond(c, 404, text, "ありません: " + name); return; }
        long long size = plg::fileSize(dir + "/" + name);
        c.file = std::fopen((dir + "/" + name).c_str(), "rb");
        if (!c.file || size < 0) { respond(c, 500, text, "読めません"); return; }
        std::string dl = plg::baseName(name) + ".3gx";
        std::string ascii;
        for (unsigned char ch : dl) ascii += (ch >= 0x20 && ch < 0x7F && ch != '"' && ch != '\\') ? static_cast<char>(ch) : '_';
        c.out = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: " + std::to_string(size) +
                "\r\nContent-Disposition: attachment; filename=\"" + ascii + "\"; filename*=UTF-8''" + pctEncode(dl) +
                "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
        c.outPos = 0;
        c.sendingFile = true;
        c.total = c.remain = static_cast<uint64_t>(size);
        c.name = name;
        c.state = Conn::Send;
        log("送り出し: " + name);
        return;
    }
    if (method != "POST") { respond(c, 405, text, "POST で送ってください"); return; }
    if (path == "/use") {
        if (isLib) { respond(c, 400, text, "置き場では切り替えられません"); return; }
        std::string err;
        if (!plg::select(dir, name, err)) { respond(c, 400, text, err); return; }
        ++changes;
        log(name.empty() ? "プラグインを止めました" : "使うもの: " + plg::baseName(name));
        respond(c, 200, text, "ok");
        return;
    }
    // /delete
    if (!plg::isPluginName(name) || !plg::exists(dir + "/" + name)) { respond(c, 404, text, "ありません: " + name); return; }
    if (std::remove((dir + "/" + name).c_str()) != 0) { respond(c, 500, text, "消せませんでした"); return; }
    ++changes;
    log("消しました: " + name);
    respond(c, 200, text, "ok");
}

void Server::finishUpload(Conn& c) {
    bool ok = std::fclose(c.file) == 0;
    c.file = nullptr;
    std::string tmp = c.tmp, err, placed;
    c.tmp.clear();
    if (!ok) {
        std::remove(tmp.c_str());
        respond(c, 500, "text/plain; charset=utf-8", "SD に書き込めませんでした (空きを確かめてください)");
        return;
    }
    if (!plg::place(tmp, c.dir, c.isLib, c.base, c.use, err, &placed)) {
        respond(c, 500, "text/plain; charset=utf-8", err);
        return;
    }
    ++changes;
    log("受け取りました: " + placed);
    respond(c, 200, "text/plain; charset=utf-8", placed);
}

void Server::step(Conn& c, size_t& budget) {
    char buf[kChunk];
    while (budget > 0 && c.fd >= 0) {
        if (c.state == Conn::Header) {
            ssize_t n = recv(c.fd, buf, sizeof buf, 0);
            if (n == 0) { close(c); return; }
            if (n < 0) { if (!wouldBlock()) close(c); return; }
            c.last = now();
            budget -= std::min(budget, static_cast<size_t>(n));
            c.in.append(buf, static_cast<size_t>(n));
            size_t end = c.in.find("\r\n\r\n");
            if (end == std::string::npos) {
                if (c.in.size() > kMaxHeader) respond(c, 431, "text/plain; charset=utf-8", "見出しが長すぎます");
                continue;
            }
            if (end > kMaxHeader) { respond(c, 431, "text/plain; charset=utf-8", "見出しが長すぎます"); continue; }
            dispatch(c);
        } else if (c.state == Conn::Body) {
            size_t want = static_cast<size_t>(std::min<uint64_t>(std::min(sizeof buf, budget), c.remain));
            ssize_t n = recv(c.fd, buf, want, 0);
            if (n == 0) { log("受け取りの途中で切れました: " + c.name); close(c); return; }
            if (n < 0) { if (!wouldBlock()) close(c); return; }
            c.last = now();
            budget -= static_cast<size_t>(n);
            if (std::fwrite(buf, 1, static_cast<size_t>(n), c.file) != static_cast<size_t>(n)) {
                std::fclose(c.file);
                c.file = nullptr;
                std::remove(c.tmp.c_str());
                c.tmp.clear();
                respond(c, 500, "text/plain; charset=utf-8", "SD に書き込めませんでした (空きを確かめてください)");
                continue;
            }
            c.remain -= static_cast<uint64_t>(n);
            if (c.remain == 0) finishUpload(c);
        } else {
            // 送るものが無くなったら、ファイルの続きを読む
            if (c.outPos >= c.out.size()) {
                if (c.sendingFile && c.remain > 0 && c.file) {
                    size_t n = std::fread(buf, 1, static_cast<size_t>(std::min<uint64_t>(sizeof buf, c.remain)), c.file);
                    if (n == 0) { close(c); return; }
                    c.out.assign(buf, n);
                    c.outPos = 0;
                    c.remain -= n;
                } else {
                    close(c);       // 送り終わった (Connection: close)
                    return;
                }
            }
            ssize_t n = send(c.fd, c.out.data() + c.outPos, c.out.size() - c.outPos, kSendFlags);
            if (n < 0) { if (!wouldBlock()) close(c); return; }
            c.last = now();
            c.outPos += static_cast<size_t>(n);
            budget -= std::min(budget, static_cast<size_t>(n));
        }
    }
}

// ---- やり取りのページ ------------------------------------------------------------------

namespace {
const char kPage[] = R"HTML(<!DOCTYPE html>
<html lang="ja"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>3gx のやり取り - 妖怪ウォッチ セーブエディタ</title>
<style>
body{font-family:system-ui,"Hiragino Sans","Yu Gothic UI",Meiryo,sans-serif;margin:0;background:#eceef1;color:#0a0c10}
header{background:#fff;border-bottom:3px solid #d01f2b;padding:14px 20px}
header h1{margin:0;font-size:20px}
header p{margin:4px 0 0;color:#3a414c;font-size:14px}
main{max-width:900px;margin:0 auto;padding:16px}
section{background:#fff;border:1px solid #8c94a0;border-radius:8px;padding:14px 16px;margin-bottom:16px}
h2{font-size:17px;margin:0 0 4px}
.sub{color:#3a414c;font-size:13px;margin:0 0 10px;word-break:break-all}
table{width:100%;border-collapse:collapse;font-size:15px}
td{padding:7px 6px;border-top:1px solid #d8dce2;vertical-align:middle}
td.name{word-break:break-all}
td.size{color:#3a414c;white-space:nowrap;text-align:right}
td.btns{white-space:nowrap;text-align:right}
.on{color:#0e7f43;font-weight:bold}.off{color:#3a414c}
button{font:inherit;font-size:14px;padding:5px 10px;margin-left:4px;border:1px solid #8c94a0;border-radius:6px;background:#fff;cursor:pointer}
button:hover{background:#f1f2f4}
button.main{background:#d01f2b;border-color:#d01f2b;color:#fff}
button.danger{color:#c01620;border-color:#c01620}
.empty{color:#3a414c;font-size:14px;padding:6px 0}
.row{display:flex;flex-wrap:wrap;gap:10px;align-items:center;margin:8px 0}
progress{width:100%;height:16px}
#msg{min-height:20px;font-size:14px}
.err{color:#c01620}
</style></head><body>
<header><h1>3gx のやり取り</h1>
<p>3DS で「パソコンと Wi-Fi でやり取りする」の画面を開いている間だけ使えます。終わったら 3DS で B を押してください。</p></header>
<main>
<section>
<h2>3DS へ送る</h2>
<div class="row"><input type="file" id="files" accept=".3gx" multiple></div>
<div class="row"><label>送り先: <select id="dest"></select></label>
<label id="uselabel"><input type="checkbox" id="use" checked> このゲームで使うものにする</label></div>
<div class="row"><button class="main" id="send">送る</button></div>
<progress id="bar" max="1" value="0" hidden></progress>
<div id="msg"></div>
</section>
<div id="lists"><p class="empty">読み込み中…</p></div>
</main>
<script>
const $ = id => document.getElementById(id);
let data = {library: [], titles: []};
function size(n) { return n < 1024 ? n + " B" : n < 1048576 ? (n / 1024).toFixed(1) + " KB" : (n / 1048576).toFixed(2) + " MB"; }
function say(t, bad) { $("msg").textContent = t; $("msg").className = bad ? "err" : ""; }
function q(dest, name) { return "dest=" + encodeURIComponent(dest) + "&name=" + encodeURIComponent(name); }
async function post(url) {
  const r = await fetch(url, {method: "POST"});
  const t = await r.text();
  if (!r.ok) throw new Error(t);
  return t;
}
function el(tag, attrs, text) {
  const e = document.createElement(tag);
  for (const k in attrs || {}) e.setAttribute(k, attrs[k]);
  if (text !== undefined) e.textContent = text;
  return e;
}
function button(label, cls, fn) {
  const b = el("button", cls ? {class: cls} : {}, label);
  b.onclick = async () => { try { await fn(); } catch (e) { say(e.message, true); } await load(); };
  return b;
}
function fileTable(dest, files, isGame) {
  const t = el("table");
  if (isGame) {
    const tr = el("tr");
    const none = !files.some(f => f.active);
    tr.append(el("td", {class: "name"}, "使わない (プラグインを止める)"), el("td", {class: none ? "on" : "off"}, none ? "● 今これ" : ""), el("td"));
    const b = el("td", {class: "btns"});
    if (!none) b.append(button("止める", "", () => post("/use?" + q(dest, ""))));
    tr.append(b);
    t.append(tr);
  }
  for (const f of files) {
    const tr = el("tr");
    tr.append(el("td", {class: "name"}, f.base));
    tr.append(el("td", {class: f.active ? "on" : "off"}, isGame ? (f.active ? "● 使う" : "止めている") : ""));
    tr.append(el("td", {class: "size"}, size(f.size)));
    const b = el("td", {class: "btns"});
    const a = el("a", {href: "/file?" + q(dest, f.name)});
    a.append(el("button", {}, "ダウンロード"));
    b.append(a);
    if (isGame && !f.active) b.append(button("これを使う", "main", () => post("/use?" + q(dest, f.name))));
    b.append(button("消す", "danger", async () => {
      if (confirm(f.base + " を 3DS の SD カードから消します。元に戻せません。")) await post("/delete?" + q(dest, f.name));
    }));
    tr.append(b);
    t.append(tr);
  }
  return t;
}
function render() {
  const box = $("lists");
  box.textContent = "";
  const lib = el("section");
  lib.append(el("h2", {}, "置き場 (SD の 3ds/YokaiEditor/plugins)"));
  lib.append(el("p", {class: "sub"}, "ここに置いた 3gx は、3DS の 3gx の画面 (X) から各ゲームへ写せます。"));
  lib.append(data.library.length ? fileTable("lib", data.library, false) : el("p", {class: "empty"}, "まだありません"));
  box.append(lib);
  for (const g of data.titles) {
    const s = el("section");
    s.append(el("h2", {}, g.name));
    s.append(el("p", {class: "sub"}, "SD の luma/plugins/" + g.id + "/ (選んだ 1 つだけを使い、ほかは .3gx.off にして止めます)"));
    s.append(g.files.length ? fileTable(g.id, g.files, true) : el("p", {class: "empty"}, "まだありません"));
    if (g.files.filter(f => f.active).length > 1) s.append(el("p", {class: "err"}, "使うものが 2 つ以上あります。Luma は最初に見つけた 1 つだけを読みます。「これを使う」で 1 つに決めてください。"));
    box.append(s);
  }
  if (!data.titles.length) box.append(el("p", {class: "empty"}, "3DS でゲームが見つかっていないので、置き場だけ使えます。"));
  const sel = $("dest"), keep = sel.value;
  sel.textContent = "";
  for (const g of data.titles) sel.append(el("option", {value: g.id}, g.name));
  sel.append(el("option", {value: "lib"}, "置き場 (3ds/YokaiEditor/plugins)"));
  if ([...sel.options].some(o => o.value === keep)) sel.value = keep;
  sel.onchange();
}
async function load() {
  try {
    const r = await fetch("/api/list", {cache: "no-store"});
    data = await r.json();
    render();
  } catch (e) {
    say("3DS につながりません。3DS でやり取りの画面が開いているか確かめてください。", true);
  }
}
function put(file, dest, use) {
  return new Promise((ok, ng) => {
    const x = new XMLHttpRequest();
    x.open("PUT", "/upload?" + q(dest, file.name) + "&use=" + (use ? 1 : 0));
    x.upload.onprogress = e => { if (e.lengthComputable) { $("bar").max = e.total; $("bar").value = e.loaded; } };
    x.onload = () => x.status === 200 ? ok(x.responseText) : ng(new Error(x.responseText || ("エラー " + x.status)));
    x.onerror = () => ng(new Error("送れませんでした (3DS との接続が切れました)"));
    x.send(file);
  });
}
$("dest").onchange = () => { $("uselabel").hidden = $("dest").value === "lib"; };
$("send").onclick = async () => {
  const files = [...$("files").files];
  if (!files.length) { say("送るファイルを選んでください", true); return; }
  const dest = $("dest").value;
  let use = $("use").checked && dest !== "lib";
  $("send").disabled = true;
  $("bar").hidden = false;
  try {
    for (let i = 0; i < files.length; i++) {
      say("送っています (" + (i + 1) + " / " + files.length + "): " + files[i].name);
      // 何個か送るときは、最後のものを使うものにする
      await put(files[i], dest, use && i === files.length - 1);
    }
    say(files.length + " 個送りました");
    $("files").value = "";
  } catch (e) {
    say(e.message, true);
  }
  $("send").disabled = false;
  $("bar").hidden = true;
  await load();
};
load();
</script>
</body></html>
)HTML";
}  // namespace

}  // namespace xfer
