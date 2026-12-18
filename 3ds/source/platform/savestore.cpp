#include "platform/savestore.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <sys/stat.h>

namespace app {

const std::vector<KnownTitle>& knownTitles() {
    // タイトル ID = 0x00040000_00000000 | (固有 ID << 8)。固有 ID は使用者の SD (Checkpoint のフォルダ名) で確認したもの。
    // ここに無いタイトルでも head.yw と game*.yw があれば一覧に出し、開くときに中身から種類を判定する
    static const std::vector<KnownTitle> t = {
        {0x000400000012F900ULL, "妖怪ウォッチ2 元祖", yw::Game::YW2},
        {0x0004000000155100ULL, "妖怪ウォッチ2 真打", yw::Game::YW2},
        {0x00040000001AF400ULL, "妖怪ウォッチ3 スキヤキ", yw::Game::YW3},
        {0x000400000016C600ULL, "妖怪ウォッチバスターズ 白犬隊", yw::Game::YWB},
        {0x000400000016C700ULL, "妖怪ウォッチバスターズ 赤猫団", yw::Game::YWB},
    };
    return t;
}

// ---- 文字コード -------------------------------------------------------------------

static std::string utf16ToUtf8(const u16* s, size_t max) {
    std::string out;
    for (size_t i = 0; i < max && s[i]; ++i) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < max) { c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00); ++i; }
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
        else { out += char(0xF0 | c >> 18); out += char(0x80 | ((c >> 12) & 0x3F)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    }
    return out;
}

static std::u16string utf8ToUtf16(const std::string& s) {
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        uint32_t cp; int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; len = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; len = 3; }
        else { cp = c & 0x07; len = 4; }
        for (int k = 1; k < len && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
        i += len;
        if (cp >= 0x10000) { cp -= 0x10000; out += char16_t(0xD800 + (cp >> 10)); out += char16_t(0xDC00 + (cp & 0x3FF)); }
        else out += char16_t(cp);
    }
    return out;
}

static FS_Path utf16Path(const std::u16string& p) {
    return FS_Path{PATH_UTF16, (p.size() + 1) * 2, p.c_str()};
}

// ---- 準備 -------------------------------------------------------------------------

bool SaveStore::init() {
    amReady_ = R_SUCCEEDED(amInit());
    return R_SUCCEEDED(FSUSER_OpenArchive(&sdmc_, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")));
}

void SaveStore::exit() {
    if (sdmc_) FSUSER_CloseArchive(sdmc_);
    if (amReady_) amExit();
}

static Result openExtdata(uint32_t extdataId, FS_Archive& arch) {
    const u32 path[3] = {MEDIATYPE_SD, extdataId, 0};
    return FSUSER_OpenArchive(&arch, ARCHIVE_EXTDATA, FS_Path{PATH_BINARY, sizeof path, path});
}

Result SaveStore::openSave(const GameTitle& t, FS_Archive& arch) {
    if (t.extdata) return openExtdata(t.extdataId, arch);
    const u32 path[3] = {static_cast<u32>(t.media), static_cast<u32>(t.titleId), static_cast<u32>(t.titleId >> 32)};
    return FSUSER_OpenArchive(&arch, ARCHIVE_USER_SAVEDATA, FS_Path{PATH_BINARY, sizeof path, path});
}

// セーブ領域の確定。追加データにはコミットが無い (書き込みはその場で確定する)
static Result commitSave(const GameTitle& t, FS_Archive arch) {
    if (t.extdata) return 0;
    return FSUSER_ControlArchive(arch, ARCHIVE_ACTION_COMMIT_SAVE_DATA, nullptr, 0, nullptr, 0);
}

// ---- タイトルの検出 -----------------------------------------------------------------

// SMDH (アイコン情報) からタイトル名を読む。取れなければ空
static std::string readTitleName(uint64_t id, FS_MediaType media) {
    static const u32 filePath[5] = {0x0, 0x0, 0x2, 0x6E6F6369 /* "icon" */, 0x0};
    u32 archPath[4] = {static_cast<u32>(id), static_cast<u32>(id >> 32), static_cast<u32>(media), 0x0};
    Handle h;
    if (R_FAILED(FSUSER_OpenFileDirectly(&h, ARCHIVE_SAVEDATA_AND_CONTENT, FS_Path{PATH_BINARY, sizeof archPath, archPath},
                                         FS_Path{PATH_BINARY, sizeof filePath, filePath}, FS_OPEN_READ, 0)))
        return {};
    std::vector<u8> smdh(0x36C0);
    u32 read = 0;
    Result r = FSFILE_Read(h, &read, 0, smdh.data(), smdh.size());
    FSFILE_Close(h);
    if (R_FAILED(r) || read < 0x2008 || std::memcmp(smdh.data(), "SMDH", 4) != 0) return {};
    // 言語ごとのタイトル (0x200 バイトずつ)。日本語 (0) を優先し、空なら英語 (1)
    for (int lang : {0, 1}) {
        const u16* shortDesc = reinterpret_cast<const u16*>(smdh.data() + 0x8 + 0x200 * lang);
        std::string s = utf16ToUtf8(shortDesc, 0x40);
        if (!s.empty()) return s;
    }
    return {};
}

static bool fileExists(FS_Archive arch, const char* path) {
    Handle h;
    if (R_FAILED(FSUSER_OpenFile(&h, arch, fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0))) return false;
    FSFILE_Close(h);
    return true;
}

std::vector<GameTitle> SaveStore::scan(std::string& log) {
    std::vector<GameTitle> found;
    std::vector<std::pair<uint64_t, FS_MediaType>> ids;
    // ゲームカード
    {
        u32 n = 0;
        u64 id = 0;
        if (amReady_ && R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_GAME_CARD, &n)) && n > 0 &&
            R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_GAME_CARD, 1, &id)) && n > 0)
            ids.emplace_back(id, MEDIATYPE_GAME_CARD);
    }
    // SD
    if (amReady_) {
        u32 n = 0;
        if (R_SUCCEEDED(AM_GetTitleCount(MEDIATYPE_SD, &n)) && n > 0) {
            std::vector<u64> list(n);
            if (R_SUCCEEDED(AM_GetTitleList(&n, MEDIATYPE_SD, n, list.data())))
                for (u32 i = 0; i < n; ++i)
                    if ((list[i] >> 32) == 0x00040000) ids.emplace_back(list[i], MEDIATYPE_SD);   // ゲーム本体のみ
        }
    }
    for (auto& [id, media] : ids) {
        GameTitle t;
        t.titleId = id;
        t.media = media;
        FS_Archive arch;
        if (R_FAILED(openSave(t, arch))) continue;
        bool hasHead = fileExists(arch, "/head.yw");
        for (int i = 1; i <= 3; ++i) {
            char p[16];
            std::snprintf(p, sizeof p, "/game%d.yw", i);
            if (fileExists(arch, p)) t.slots.push_back(i);
        }
        FSUSER_CloseArchive(arch);
#ifndef YW2_ONLY
        // 追加データ (バスターズ 月兎組): ID は固有 ID (タイトル ID の 8〜27 ビット)。"yw" で始まるフォルダに head.yw と game*.yw
        uint32_t extId = static_cast<uint32_t>(id >> 8) & 0xFFFFF;
        FS_Archive ext;
        if (media == MEDIATYPE_SD || media == MEDIATYPE_GAME_CARD) {
            if (R_SUCCEEDED(openExtdata(extId, ext))) {
                Handle d;
                if (R_SUCCEEDED(FSUSER_OpenDirectory(&d, ext, fsMakePath(PATH_ASCII, "/")))) {
                    FS_DirectoryEntry e;
                    u32 n = 0;
                    while (R_SUCCEEDED(FSDIR_Read(d, &n, 1, &e)) && n == 1) {
                        if (!(e.attributes & FS_ATTRIBUTE_DIRECTORY)) continue;
                        std::string dn = utf16ToUtf8(e.name, 0x106);
                        if (dn.compare(0, 2, "yw") != 0) continue;
                        GameTitle x;
                        x.titleId = id;
                        x.media = media;
                        x.extdata = true;
                        x.extdataId = extId;
                        x.dir = "/" + dn;
                        x.game = yw::Game::YWB;
                        for (int i = 1; i <= 3; ++i) {
                            char p[64];
                            std::snprintf(p, sizeof p, "%s/game%d.yw", x.dir.c_str(), i);
                            if (fileExists(ext, p)) x.slots.push_back(i);
                        }
                        if (!fileExists(ext, (x.dir + "/head.yw").c_str()) || x.slots.empty()) continue;
                        x.name = readTitleName(id, media);
                        if (x.name.empty()) x.name = "妖怪ウォッチバスターズ";
                        x.name += " (追加データ " + dn + ")";
                        found.push_back(x);
                        log += x.name + "\n";
                    }
                    FSDIR_Close(d);
                }
                FSUSER_CloseArchive(ext);
            }
        }
#endif
        if (!hasHead || t.slots.empty()) continue;            // 妖怪ウォッチのセーブではない

        t.name = readTitleName(id, media);
        for (auto& k : knownTitles())
            if (k.id == id) {
                t.game = k.game;
                if (t.name.empty()) t.name = k.name;
            }
        if (t.name.empty()) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%016llX", static_cast<unsigned long long>(id));
            t.name = buf;
        }
#ifdef YW2_ONLY
        // 妖怪ウォッチ2 専用版: 3・バスターズと分かっているゲームは出さない (分からないものは開くときに確かめる)
        if (t.game == yw::Game::YW3 || t.game == yw::Game::YWB) continue;
#endif
        if (media == MEDIATYPE_GAME_CARD) t.name += " (カード)";
        found.push_back(t);
        log += t.name + "\n";
    }
    return found;
}

// ---- 読み書き -----------------------------------------------------------------------

static bool readAll(FS_Archive arch, const FS_Path& path, yw::Bytes& out) {
    Handle h;
    if (R_FAILED(FSUSER_OpenFile(&h, arch, path, FS_OPEN_READ, 0))) return false;
    u64 size = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(h, &size));
    if (ok) {
        out.resize(size);
        u32 read = 0;
        ok = R_SUCCEEDED(FSFILE_Read(h, &read, 0, out.data(), size)) && read == size;
    }
    FSFILE_Close(h);
    return ok;
}

static bool writeAll(FS_Archive arch, const FS_Path& path, const yw::Bytes& data, bool truncate) {
    Handle h;
    if (R_FAILED(FSUSER_OpenFile(&h, arch, path, FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;
    bool ok = true;
    if (truncate) ok = R_SUCCEEDED(FSFILE_SetSize(h, data.size()));
    u32 written = 0;
    if (ok) ok = R_SUCCEEDED(FSFILE_Write(h, &written, 0, data.data(), data.size(), FS_WRITE_FLUSH)) && written == data.size();
    FSFILE_Close(h);
    return ok;
}

bool SaveStore::readFile(const GameTitle& t, const std::string& path, yw::Bytes& out) {
    FS_Archive arch;
    if (R_FAILED(openSave(t, arch))) return false;
    bool ok = readAll(arch, fsMakePath(PATH_ASCII, (t.dir + path).c_str()), out);
    FSUSER_CloseArchive(arch);
    return ok;
}

bool SaveStore::writeFiles(const GameTitle& t, const std::vector<std::pair<std::string, yw::Bytes>>& files, std::string& err) {
    std::string dir;
    if (!backup(t, "before-write", dir, err)) {
        err = "バックアップに失敗したため、書き込みを中止しました: " + err;
        return false;
    }
    FS_Archive arch;
    if (R_FAILED(openSave(t, arch))) { err = "セーブ領域を開けません"; return false; }
    bool ok = true;
    for (auto& [name, data] : files) {
        std::string path = t.dir + name;
        // セーブ領域のファイルは作成時の大きさから変えられないので、大きさが同じことを確かめる
        yw::Bytes current;
        if (!readAll(arch, fsMakePath(PATH_ASCII, path.c_str()), current) || current.size() != data.size()) {
            err = path + " の大きさが元と違うため書き込めません";
            ok = false;
            break;
        }
        if (!writeAll(arch, fsMakePath(PATH_ASCII, path.c_str()), data, false)) {
            err = path + " の書き込みに失敗しました";
            ok = false;
            break;
        }
    }
    if (ok && R_FAILED(commitSave(t, arch))) {
        err = "セーブ領域の確定 (コミット) に失敗しました";
        ok = false;
    }
    FSUSER_CloseArchive(arch);
    if (!ok) err += "\nバックアップ: " + dir;
    return ok;
}

// ---- バックアップ -------------------------------------------------------------------

std::string SaveStore::backupRoot(const GameTitle& t) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "/3ds/YokaiEditor/backups/%016llX", static_cast<unsigned long long>(t.titleId));
    // 追加データは、セーブ領域とは別のフォルダに分ける ("<タイトル ID>_extdata/yw-b_ca")
    if (t.extdata) return std::string(buf) + "_extdata" + t.dir;
    return buf;
}

static void mkdirs(FS_Archive sd, const std::string& path) {
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/')
            FSUSER_CreateDirectory(sd, fsMakePath(PATH_ASCII, path.substr(0, i).c_str()), 0);   // 既にあれば失敗するが問題ない
}

// セーブ領域の dir 以下を SD の dst 以下へ再帰的にコピーする
static bool copyTree(FS_Archive save, const std::u16string& dir, FS_Archive sd, const std::string& dst, int& count, std::string& err,
                     const std::function<void(const std::string&)>& progress) {
    Handle d;
    if (R_FAILED(FSUSER_OpenDirectory(&d, save, utf16Path(dir)))) { err = "セーブ領域のフォルダを開けません"; return false; }
    mkdirs(sd, dst);
    FS_DirectoryEntry e;
    u32 n = 0;
    bool ok = true;
    while (ok && R_SUCCEEDED(FSDIR_Read(d, &n, 1, &e)) && n == 1) {
        std::u16string name(reinterpret_cast<const char16_t*>(e.name));
        std::u16string src = dir + (dir.back() == u'/' ? u"" : u"/") + name;
        std::string dstPath = dst + "/" + utf16ToUtf8(e.name, 0x106);
        if (e.attributes & FS_ATTRIBUTE_DIRECTORY) {
            ok = copyTree(save, src, sd, dstPath, count, err, progress);
        } else {
            if (progress) progress("バックアップ中: " + utf16ToUtf8(e.name, 0x106));
            yw::Bytes data;
            ok = readAll(save, utf16Path(src), data);
            if (ok) ok = writeAll(sd, fsMakePath(PATH_ASCII, dstPath.c_str()), data, true);
            if (ok) {
                // 書いたものを読み直して同じか確かめる
                yw::Bytes check;
                ok = readAll(sd, fsMakePath(PATH_ASCII, dstPath.c_str()), check) && check == data;
            }
            if (!ok) err = "コピーに失敗: " + dstPath;
            ++count;
        }
    }
    FSDIR_Close(d);
    return ok;
}

bool SaveStore::backup(const GameTitle& t, const char* reason, std::string& outDir, std::string& err) {
    time_t now = time(nullptr);
    struct tm* tm = gmtime(&now);   // 3DS の時計は現地時刻を UTC として返す
    char stamp[48];
    std::snprintf(stamp, sizeof stamp, "%04d%02d%02d-%02d%02d%02d_%s", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                  tm->tm_hour, tm->tm_min, tm->tm_sec, reason);
    outDir = backupRoot(t) + "/" + stamp;
    FS_Archive arch;
    if (R_FAILED(openSave(t, arch))) { err = "セーブ領域を開けません"; return false; }
    int count = 0;
    // 追加データは、そのセーブのフォルダだけを取る
    bool ok = copyTree(arch, t.extdata ? utf8ToUtf16(t.dir) : std::u16string(u"/"), sdmc_, outDir, count, err, onProgress);
    FSUSER_CloseArchive(arch);
    if (ok && count == 0) { err = "セーブ領域にファイルがありません"; ok = false; }
    if (ok) lastBackupDir = outDir;
    return ok;
}

std::vector<std::string> SaveStore::listBackups(const GameTitle& t) {
    std::vector<std::string> out;
    std::string root = "sdmc:" + backupRoot(t);
    if (DIR* d = opendir(root.c_str())) {
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.') out.push_back(backupRoot(t) + "/" + e->d_name);
        closedir(d);
    }
    std::sort(out.rbegin(), out.rend());   // 新しい順
    return out;
}

bool SaveStore::deleteBackup(const GameTitle& t, const std::string& dir, std::string& err) {
    // 間違ったフォルダを消さないよう、「このゲームのバックアップの場所/フォルダ名」の形だけを受け付ける
    std::string root = backupRoot(t) + "/";
    std::string name = dir.size() > root.size() ? dir.substr(root.size()) : "";
    if (dir.compare(0, root.size(), root) != 0 || name.empty() || name.find('/') != std::string::npos ||
        dir.find("..") != std::string::npos) {
        err = "このバックアップは消せません";
        return false;
    }
    if (!sdmc_ || R_FAILED(FSUSER_DeleteDirectoryRecursively(sdmc_, fsMakePath(PATH_ASCII, dir.c_str())))) {
        err = "バックアップを消せませんでした (SD カードを確かめてください)";
        return false;
    }
    return true;
}

// SD の src 以下を、セーブ領域の dir 以下へ書き戻す (存在するファイルのみ上書き)
static bool restoreTree(FS_Archive sd, const std::string& src, FS_Archive save, const std::u16string& dir, std::string& err) {
    Handle d;
    if (R_FAILED(FSUSER_OpenDirectory(&d, sd, fsMakePath(PATH_ASCII, src.c_str())))) { err = "バックアップを開けません"; return false; }
    FS_DirectoryEntry e;
    u32 n = 0;
    bool ok = true;
    while (ok && R_SUCCEEDED(FSDIR_Read(d, &n, 1, &e)) && n == 1) {
        std::string name = utf16ToUtf8(e.name, 0x106);
        std::u16string dst = dir + (dir.back() == u'/' ? u"" : u"/") + utf8ToUtf16(name);
        if (e.attributes & FS_ATTRIBUTE_DIRECTORY) {
            FSUSER_CreateDirectory(save, utf16Path(dst), 0);
            ok = restoreTree(sd, src + "/" + name, save, dst, err);
        } else {
            yw::Bytes data;
            ok = readAll(sd, fsMakePath(PATH_ASCII, (src + "/" + name).c_str()), data);
            if (ok) {
                // 大きさが違うファイルは作り直す
                yw::Bytes current;
                if (readAll(save, utf16Path(dst), current) && current.size() != data.size())
                    FSUSER_DeleteFile(save, utf16Path(dst));
                Handle h;
                if (R_FAILED(FSUSER_OpenFile(&h, save, utf16Path(dst), FS_OPEN_READ, 0)))
                    FSUSER_CreateFile(save, utf16Path(dst), 0, data.size());
                else
                    FSFILE_Close(h);
                ok = writeAll(save, utf16Path(dst), data, false);
            }
            if (!ok) err = "書き戻しに失敗: " + name;
        }
    }
    FSDIR_Close(d);
    return ok;
}

bool SaveStore::restore(const GameTitle& t, const std::string& backupDir, std::string& err) {
    std::string dir;
    if (!backup(t, "before-restore", dir, err)) {
        err = "今のセーブのバックアップに失敗したため、復元を中止しました: " + err;
        return false;
    }
    FS_Archive arch;
    if (R_FAILED(openSave(t, arch))) { err = "セーブ領域を開けません"; return false; }
    bool ok = restoreTree(sdmc_, backupDir, arch, t.extdata ? utf8ToUtf16(t.dir) : std::u16string(u"/"), err);
    if (ok && R_FAILED(commitSave(t, arch))) {
        err = "セーブ領域の確定 (コミット) に失敗しました";
        ok = false;
    }
    FSUSER_CloseArchive(arch);
    return ok;
}

}  // namespace app
