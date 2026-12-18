// 3gx プラグインのファイル操作 (Luma3DS のプラグインローダー用)。3DS でもパソコンでも動くよう、POSIX だけを使う。
//
// Luma は /luma/plugins/<タイトル ID 16 桁>/ の中で、名前が小文字の「.3gx」で終わるファイルを
// 最初に見つけた 1 つだけ読み込む (Luma3DS の sysmodules/rosalina/source/plugin/file_loader.c)。
// そこで、使わないものは「.3gx.off」に名前を変えて止め、選んだ 1 つだけを「.3gx」にする。
// root は SD の頭 (3DS では "sdmc:"、パソコンで試すときは一時フォルダ)。
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace plg {

std::string libraryDir(const std::string& root);                 // <root>/3ds/YokaiEditor/plugins (置き場)
std::string titleDir(const std::string& root, uint64_t titleId); // <root>/luma/plugins/<タイトル ID>

bool isPluginName(const std::string& n);     // .3gx / .3gx.off (大文字も数える)
std::string baseName(const std::string& n);  // 拡張子を除いた名前
bool isActive(const std::string& n);         // Luma が読む名前 (小文字の .3gx で終わる)
// ファイル名として使ってよいか (フォルダの区切り・「..」・先頭の「.」・制御文字は不可)
bool safeName(const std::string& n);

bool exists(const std::string& path);
long long fileSize(const std::string& path);   // 無ければ -1
void mkdirs(const std::string& path);
std::vector<std::string> list(const std::string& dir);     // 3gx だけ、名前の順
// 同じ名前があれば「名前 (2)」のようにずらした名前を返す
std::string freeName(const std::string& dir, const std::string& base, const char* ext);
bool copyFile(const std::string& from, const std::string& to, std::string& err);

// dir の中で keep (ファイル名。空 = どれも使わない) だけを .3gx にし、ほかの .3gx は .3gx.off にする。
// keep の新しい名前を *keepNow に返す
bool select(const std::string& dir, const std::string& keep, std::string& err, std::string* keepNow = nullptr);

// 受け取ったファイル (tmp) を置く。置き場には「名前.3gx」で置く (同じ名前は上書き)。
// ゲームのフォルダでは、同じ名前の古いものを消して置き、use か古いものが使われていたなら使うものにする
bool place(const std::string& tmp, const std::string& dir, bool isLibrary, const std::string& base, bool use,
           std::string& err, std::string* placed = nullptr);

}  // namespace plg
