// 3gx プラグインのファイル操作 (pluginfs.hpp を参照)
#include "platform/pluginfs.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace plg {

namespace {

bool endsWith(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool endsWithNoCase(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        char a = s[s.size() - n + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

}  // namespace

std::string libraryDir(const std::string& root) { return root + "/3ds/YokaiEditor/plugins"; }

std::string titleDir(const std::string& root, uint64_t titleId) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "/luma/plugins/%016llX", static_cast<unsigned long long>(titleId));
    return root + buf;
}

bool isPluginName(const std::string& n) { return endsWithNoCase(n, ".3gx") || endsWithNoCase(n, ".3gx.off"); }

std::string baseName(const std::string& n) {
    if (endsWithNoCase(n, ".3gx.off")) return n.substr(0, n.size() - 8);
    if (endsWithNoCase(n, ".3gx")) return n.substr(0, n.size() - 4);
    return n;
}

bool isActive(const std::string& n) { return endsWith(n, ".3gx"); }

bool safeName(const std::string& n) {
    if (n.empty() || n.size() > 120 || n[0] == '.' || n.find("..") != std::string::npos) return false;
    for (unsigned char c : n)
        if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
            c == '|')
            return false;
    return true;
}

bool exists(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

long long fileSize(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : -1;
}

void mkdirs(const std::string& path) {
    // 最初の「/」の後ろ (3DS では "sdmc:/" の後ろ) から 1 段ずつ作る
    size_t from = path.find('/');
    if (from == std::string::npos) return;
    for (size_t i = from + 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0777);
}

std::vector<std::string> list(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.' || e->d_type == DT_DIR || !isPluginName(n)) continue;
            out.push_back(n);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        return baseName(a) != baseName(b) ? baseName(a) < baseName(b) : a < b;
    });
    return out;
}

std::string freeName(const std::string& dir, const std::string& base, const char* ext) {
    std::string n = base + ext;
    for (int k = 2; exists(dir + "/" + n) && k < 100; ++k) n = base + " (" + std::to_string(k) + ")" + ext;
    return n;
}

bool copyFile(const std::string& from, const std::string& to, std::string& err) {
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) { err = "読めません: " + from; return false; }
    FILE* out = std::fopen(to.c_str(), "wb");
    if (!out) { std::fclose(in); err = "書き込めません: " + to; return false; }
    std::vector<char> buf(64 * 1024);
    bool ok = true;
    size_t n;
    while ((n = std::fread(buf.data(), 1, buf.size(), in)) > 0)
        if (std::fwrite(buf.data(), 1, n, out) != n) { ok = false; break; }
    if (std::ferror(in)) ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    if (!ok) { std::remove(to.c_str()); err = "写している途中で失敗しました (SD の空きを確かめてください)"; }
    return ok;
}

bool select(const std::string& dir, const std::string& keep, std::string& err, std::string* keepNow) {
    std::vector<std::string> files = list(dir);
    // 先にほかのものを止める (同じ名前で .3gx がぶつからないように)
    for (auto& n : files) {
        if (n == keep || !isActive(n)) continue;
        std::string to = freeName(dir, baseName(n), ".3gx.off");
        if (std::rename((dir + "/" + n).c_str(), (dir + "/" + to).c_str()) != 0) {
            err = "名前を変えられません: " + n;
            return false;
        }
    }
    if (keepNow) *keepNow = keep;
    if (keep.empty() || isActive(keep)) return true;
    if (std::find(files.begin(), files.end(), keep) == files.end()) { err = "見つかりません: " + keep; return false; }
    std::string to = freeName(dir, baseName(keep), ".3gx");
    if (std::rename((dir + "/" + keep).c_str(), (dir + "/" + to).c_str()) != 0) {
        err = "名前を変えられません: " + keep;
        return false;
    }
    if (keepNow) *keepNow = to;
    return true;
}

bool place(const std::string& tmp, const std::string& dir, bool isLibrary, const std::string& base, bool use,
           std::string& err, std::string* placed) {
    std::string name;
    if (isLibrary) {
        name = base + ".3gx";
        std::remove((dir + "/" + name).c_str());
    } else {
        bool wasActive = exists(dir + "/" + base + ".3gx");
        std::remove((dir + "/" + base + ".3gx").c_str());
        std::remove((dir + "/" + base + ".3gx.off").c_str());
        use = use || wasActive;
        name = base + ".3gx.off";       // まず止めた名前で置き、使うなら select で切り替える
    }
    if (std::rename(tmp.c_str(), (dir + "/" + name).c_str()) != 0) {
        std::remove(tmp.c_str());
        err = "置けませんでした: " + name;
        return false;
    }
    if (!isLibrary && use && !select(dir, name, err, &name)) return false;
    if (placed) *placed = name;
    return true;
}

}  // namespace plg
