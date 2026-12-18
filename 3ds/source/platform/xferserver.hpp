// パソコンと Wi-Fi で 3gx をやり取りするための小さな HTTP サーバー。
//
// 同じ Wi-Fi のパソコンのブラウザで http://<3DS の IP>:<port>/ を開くと、3gx の一覧・アップロード・
// ダウンロード・使うものの切り替え・削除ができる。画面を開いている間だけ動かす (poll を毎フレーム呼ぶ)。
// 3DS (libctru の soc) でもパソコン (Linux) でも動くよう、POSIX のソケットだけを使う。
//
//   GET  /                         やり取りのページ (HTML)
//   GET  /api/list                 置き場と各ゲームの 3gx の一覧 (JSON)
//   GET  /file?dest=&name=         ダウンロード
//   PUT  /upload?dest=&name=&use=  アップロード (本文がそのままファイルの中身。Content-Length が要る)
//   POST /use?dest=&name=          ゲームで使うものを 1 つにする (name が空なら全部止める)
//   POST /delete?dest=&name=       消す
// dest は "lib" (SD の 3ds/YokaiEditor/plugins) か、ゲームのタイトル ID (16 桁)
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace xfer {

struct Title {
    uint64_t id = 0;
    std::string name;
};

// 画面に出すための今の様子
struct Status {
    bool busy = false;          // 送り受けの途中か
    bool upload = false;        // true = 受け取り中、false = 送り出し中
    std::string name;           // そのファイル名
    uint64_t done = 0, total = 0;
};

class Server {
public:
    ~Server();
    bool start(int port, std::string& err);
    void stop();
    void poll();                // 毎フレーム呼ぶ (1 回で扱う量には上限がある)
    bool running() const { return listen_ >= 0; }

    std::string root = "sdmc:";         // SD の頭
    std::vector<Title> titles;          // やり取りしてよいゲーム
    Status status;
    std::vector<std::string> events;    // 最近の出来事 (新しいものが後ろ)
    int changes = 0;                    // SD の中身を変えた回数

    struct Conn;
private:
    void accept_();
    void step(Conn& c, size_t& budget);
    void dispatch(Conn& c);
    void finishUpload(Conn& c);
    void respond(Conn& c, int code, const std::string& type, const std::string& body);
    void close(Conn& c);
    void log(const std::string& s);
    bool dirFor(const std::string& dest, std::string& dir, bool& isLib) const;
    std::string listJson() const;

    int listen_ = -1;
    std::vector<Conn*> conns_;
};

// パソコンで試すための関数 (受け取った名前の確かめなど)
std::string percentDecode(const std::string& s);
std::string jsonEscape(const std::string& s);

}  // namespace xfer
