// アプリ内アップデート: GitHub の最新のリリースを調べ、添付の CIA を落としながらそのまま入れる。
// 通信は libcurl + mbedtls。証明書は romfs:/cacert.pem のルート証明書で確かめる (確かめられなければつながない)
#pragma once
#include <functional>
#include <string>

namespace upd {

struct Release {
    std::string tag;        // v1.5.0 など
    std::string name;       // リリースの題
    std::string notes;      // リリースの説明 (本文)
    std::string ciaUrl;     // 添付の CIA (無ければ空)
    std::string sha256;     // GitHub が出す CIA の SHA-256 (16 進・小文字。出ていなければ空)
    long long size = 0;     // CIA の大きさ (バイト)
};

// GitHub の最新のリリース (下書き・プレリリースを除く) を調べる。false なら err に理由
bool fetchLatest(Release& r, std::string& err);

// GitHub の「リリース」の JSON から、版・説明・CIA の URL などを読む (fetchLatest の中身。試験用に分けてある)
bool parseRelease(const std::string& json, Release& r);

// tag (先頭の v は無くてもよい) が current より新しい版か。1.10.0 > 1.9.0 のように数で比べる
bool isNewer(const std::string& tag, const std::string& current);

// CIA を落としながら SD に入れる。progress(受け取ったバイト数, 全体) は別のスレッドから時々呼ばれる。
// SHA-256 が合わない・途中で切れたときは、入れかけたものを取り消して false
bool installCia(const Release& r, const std::function<void(long long, long long)>& progress, std::string& err);

}  // namespace upd
