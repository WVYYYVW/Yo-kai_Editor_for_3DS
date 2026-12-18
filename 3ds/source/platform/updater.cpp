// アプリ内アップデート (updater.hpp を参照)
#include "platform/updater.hpp"

#ifndef UPD_PARSE_ONLY      // パソコンで答えの読み取りだけを試すときは、通信の部分を外す
#include <3ds.h>
#include <curl/curl.h>
#include <mbedtls/sha256.h>
#include <malloc.h>
#else
#include <cstdint>
typedef uint32_t u32;
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace upd {

namespace {

#ifndef UPD_PARSE_ONLY
const char* const kLatestUrl = "https://api.github.com/repos/WVYYYVW/Yo-kai_Editor_for_3DS/releases/latest";
const char* const kCaFile = "romfs:/cacert.pem";
constexpr size_t kSocSize = 0x100000;

// 通信の準備 (soc と curl)。この間だけつなぐ
class Net {
public:
    Net() {
        buf_ = static_cast<u32*>(memalign(0x1000, kSocSize));
        ok_ = buf_ && R_SUCCEEDED(socInit(buf_, kSocSize));
        if (ok_) ok_ = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    }
    ~Net() {
        if (ok_) curl_global_cleanup();
        socExit();
        free(buf_);
    }
    bool ok() const { return ok_; }
private:
    u32* buf_ = nullptr;
    bool ok_ = false;
};

bool online(std::string& err) {
    u32 status = 0;
    if (R_SUCCEEDED(acInit())) {
        ACU_GetWifiStatus(&status);
        acExit();
    }
    if (!status) {
        err = "インターネットにつながっていません。\nWi-Fi の設定を確かめてください。";
        return false;
    }
    return true;
}

// curl の共通の設定 (証明書を確かめる・リダイレクトに従う・遅すぎたら諦める)
CURL* makeCurl(const char* url, curl_slist*& headers) {
    CURL* c = curl_easy_init();
    if (!c) return nullptr;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "YokaiEditor-3DS/" APP_VERSION_STR);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CAINFO, kCaFile);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 64L);     // 30 秒のあいだ 64 B/s 未満なら諦める
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 64L * 1024);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    headers = curl_slist_append(nullptr, "Accept: application/vnd.github+json");
    headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    return c;
}

std::string curlError(CURLcode rc, long http) {
    char b[160];
    if (rc == CURLE_OK) std::snprintf(b, sizeof b, "GitHub の答えが HTTP %ld でした。", http);
    else if (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE)
        std::snprintf(b, sizeof b, "相手が本物の GitHub か確かめられませんでした (%d)。\n3DS の時計が合っているか確かめてください。", rc);
    else std::snprintf(b, sizeof b, "通信に失敗しました: %s (%d)", curl_easy_strerror(rc), rc);
    return b;
}

size_t toString(char* p, size_t sz, size_t n, void* user) {
    auto* s = static_cast<std::string*>(user);
    if (s->size() > 4 * 1024 * 1024) return 0;   // 答えが大きすぎる
    s->append(p, sz * n);
    return sz * n;
}

#endif  // UPD_PARSE_ONLY
// 専用版 (妖怪ウォッチ2 だけ) は別の名前の CIA を取ってくる (中身もタイトル ID も違うため)
#ifdef YW2_ONLY
const char* const kCiaName = "YokaiEditorYW2.cia";
#else
const char* const kCiaName = "YokaiEditor.cia";
#endif

// ---- JSON から欲しい値だけを取り出す (GitHub の答えの形は決まっているので、小さく済ませる) ----

void putUtf8(std::string& out, u32 cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | cp >> 6); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | cp >> 12);
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | cp >> 18);
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

u32 hex4(const std::string& s, size_t i) {
    if (i + 4 > s.size()) return 0xFFFD;
    u32 v = 0;
    for (size_t k = i; k < i + 4; ++k) {
        char c = s[k];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return 0xFFFD;
    }
    return v;
}

// s[i] が '"' の文字列を読み、out に入れる。戻り値は閉じの '"' の次 (失敗なら npos)
size_t readString(const std::string& s, size_t i, std::string& out) {
    out.clear();
    if (i >= s.size() || s[i] != '"') return std::string::npos;
    for (++i; i < s.size(); ++i) {
        char c = s[i];
        if (c == '"') return i + 1;
        if (c != '\\') { out += c; continue; }
        if (++i >= s.size()) break;
        switch (s[i]) {
        case 'n': out += '\n'; break;
        case 'r': break;                       // 改行は \n だけにする
        case 't': out += ' '; break;
        case 'b': case 'f': break;
        case 'u': {
            u32 cp = hex4(s, i + 1);
            i += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && i + 6 < s.size() && s[i + 1] == '\\' && s[i + 2] == 'u') {
                u32 lo = hex4(s, i + 3);
                if (lo >= 0xDC00 && lo < 0xE000) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 6;
                }
            }
            putUtf8(out, cp);
            break;
        }
        default: out += s[i]; break;          // \" \\ \/
        }
    }
    return std::string::npos;
}

// "key": の値の始まり (空白を飛ばした所)。from から to の間で最後 (last) か最初に見つかったもの
size_t valueAt(const std::string& s, const char* key, size_t from, size_t to, bool last) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = std::string::npos;
    for (size_t q = s.find(k, from); q != std::string::npos && q < to; q = s.find(k, q + 1)) {
        p = q;
        if (!last) break;
    }
    if (p == std::string::npos) return p;
    p += k.size();
    while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) ++p;
    if (p >= s.size() || s[p] != ':') return std::string::npos;
    ++p;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) ++p;
    return p;
}

bool stringValue(const std::string& s, const char* key, std::string& out, size_t from = 0,
                 size_t to = std::string::npos, bool last = false) {
    size_t p = valueAt(s, key, from, to, last);
    return p != std::string::npos && readString(s, p, out) != std::string::npos;
}

bool endsWith(const std::string& s, const char* t) {
    size_t n = std::strlen(t);
    return s.size() >= n && s.compare(s.size() - n, n, t) == 0;
}

std::vector<int> versionParts(const std::string& v) {
    std::vector<int> out;
    size_t i = 0;
    while (i < v.size() && !(v[i] >= '0' && v[i] <= '9')) ++i;   // 先頭の v など
    while (i < v.size()) {
        int n = 0;
        bool any = false;
        while (i < v.size() && v[i] >= '0' && v[i] <= '9') { n = n * 10 + (v[i] - '0'); ++i; any = true; }
        if (!any) break;
        out.push_back(n);
        if (i < v.size() && v[i] == '.') ++i;
        else break;
    }
    return out;
}

#ifndef UPD_PARSE_ONLY
// ---- CIA を落としながら入れる ----

struct Install {
    Handle cia = 0;
    u64 offset = 0;
    long long total = 0;
    mbedtls_sha256_context sha;
    const std::function<void(long long, long long)>* progress = nullptr;
    u64 lastReport = 0;
    bool writeFailed = false;
};

size_t toCia(char* p, size_t sz, size_t n, void* user) {
    auto* in = static_cast<Install*>(user);
    size_t len = sz * n;
    u32 written = 0;
    if (R_FAILED(FSFILE_Write(in->cia, &written, in->offset, p, static_cast<u32>(len), 0)) || written != len) {
        in->writeFailed = true;
        return 0;                              // curl を止める
    }
    mbedtls_sha256_update_ret(&in->sha, reinterpret_cast<const unsigned char*>(p), len);
    in->offset += len;
    if (in->progress && *in->progress && in->offset - in->lastReport >= 32 * 1024) {
        in->lastReport = in->offset;
        (*in->progress)(static_cast<long long>(in->offset), in->total);
    }
    return len;
}
#endif  // UPD_PARSE_ONLY

}  // namespace

bool isNewer(const std::string& tag, const std::string& current) {
    std::vector<int> a = versionParts(tag), b = versionParts(current);
    if (a.empty()) return false;
    size_t n = std::max(a.size(), b.size());
    a.resize(n, 0);
    b.resize(n, 0);
    return a > b;
}

#ifndef UPD_PARSE_ONLY
bool fetchLatest(Release& r, std::string& err) {
    if (!online(err)) return false;
    Net net;
    if (!net.ok()) { err = "通信の準備ができませんでした。"; return false; }
    curl_slist* headers = nullptr;
    CURL* c = makeCurl(kLatestUrl, headers);
    if (!c) { err = "通信の準備ができませんでした。"; return false; }
    std::string body;
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    CURLcode rc = curl_easy_perform(c);
    long http = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http);
    curl_easy_cleanup(c);
    curl_slist_free_all(headers);
    if (rc == CURLE_OK && http == 404) { err = "GitHub にまだリリースがありません。"; return false; }
    if (rc != CURLE_OK || http != 200) { err = curlError(rc, http); return false; }

    if (!parseRelease(body, r)) { err = "GitHub の答えを読めませんでした。"; return false; }
    return true;
}
#endif  // UPD_PARSE_ONLY

bool parseRelease(const std::string& body, Release& r) {
    r = Release();
    if (!stringValue(body, "tag_name", r.tag)) return false;
    // "assets" より後ろだけを見る (前にある作者の情報などと混ぜないため)
    size_t assets = body.find("\"assets\"");
    size_t assetsFrom = assets == std::string::npos ? body.size() : assets;
    stringValue(body, "name", r.name, 0, assetsFrom);
    stringValue(body, "body", r.notes);
    // 添付の 1 つずつ: browser_download_url は各添付の最後の方にある。
    // 大きさと digest は、1 つ前の添付の browser_download_url から、この URL までの間にある
    size_t prev = assetsFrom;
    for (size_t p = valueAt(body, "browser_download_url", prev, std::string::npos, false); p != std::string::npos;
         p = valueAt(body, "browser_download_url", prev, std::string::npos, false)) {
        std::string url;
        size_t end = readString(body, p, url);
        if (end == std::string::npos) break;
        std::string name;
        stringValue(body, "name", name, prev, p, true);
        if (name == kCiaName || (r.ciaUrl.empty() && endsWith(url, ".cia"))) {
            r.ciaUrl = url;
            size_t sp = valueAt(body, "size", prev, p, true);
            r.size = sp == std::string::npos ? 0 : std::atoll(body.c_str() + sp);
            std::string digest;
            r.sha256.clear();
            if (stringValue(body, "digest", digest, prev, p, true) && digest.rfind("sha256:", 0) == 0)
                r.sha256 = digest.substr(7);
            if (name == kCiaName) break;
        }
        prev = end;
    }
    return true;
}

#ifndef UPD_PARSE_ONLY
bool installCia(const Release& r, const std::function<void(long long, long long)>& progress, std::string& err) {
    if (r.ciaUrl.empty()) { err = "リリースに CIA が付いていません。"; return false; }
    if (!online(err)) return false;
    Net net;
    if (!net.ok()) { err = "通信の準備ができませんでした。"; return false; }

    Install in;
    in.total = r.size;
    in.progress = &progress;
    if (R_FAILED(AM_StartCiaInstall(MEDIATYPE_SD, &in.cia))) { err = "インストールを始められませんでした。"; return false; }
    mbedtls_sha256_init(&in.sha);
    mbedtls_sha256_starts_ret(&in.sha, 0);

    curl_slist* headers = nullptr;
    CURL* c = makeCurl(r.ciaUrl.c_str(), headers);
    CURLcode rc = CURLE_FAILED_INIT;
    long http = 0;
    if (c) {
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, nullptr);   // 添付は ふつうのダウンロード
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toCia);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &in);
        rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http);
        curl_easy_cleanup(c);
    }
    curl_slist_free_all(headers);

    unsigned char sum[32];
    mbedtls_sha256_finish_ret(&in.sha, sum);
    mbedtls_sha256_free(&in.sha);
    char hex[65];
    for (int i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", sum[i]);

    auto cancel = [&](const std::string& why) {
        AM_CancelCIAInstall(in.cia);
        err = why;
        return false;
    };
    if (in.writeFailed) return cancel("SD カードに書き込めませんでした。空きを確かめてください。");
    if (rc != CURLE_OK || http != 200) return cancel(curlError(rc, http));
    if (r.size > 0 && static_cast<long long>(in.offset) != r.size) return cancel("ダウンロードが途中で切れました。");
    if (!r.sha256.empty() && r.sha256 != hex) return cancel("ダウンロードしたファイルが壊れています (SHA-256 が合いません)。");
    if (progress) progress(static_cast<long long>(in.offset), in.total);
    if (R_FAILED(AM_FinishCiaInstall(in.cia))) { err = "インストールを終えられませんでした。"; return false; }
    return true;
}
#endif  // UPD_PARSE_ONLY

}  // namespace upd
