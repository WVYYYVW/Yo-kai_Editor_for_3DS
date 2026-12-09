// 一覧 (妖怪・どうぐ・そうび …) と、1 件 (または複数件) の編集画面、妖怪大辞典。
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "app.hpp"
#include "ui/widgets.hpp"

using namespace ui;

namespace app {

static const yw::FieldDef* findField(const yw::EntrySpec& s, const char* key) {
    for (auto& f : s.fields)
        if (f.key == key) return &f;
    return nullptr;
}

// 一覧の 1 行分の値を作る (並べ替えに使う値もここで入れる)
static yw::ListRow makeRow(const yw::EntrySpec& spec, uint32_t i, const yw::Bytes& e) {
    App& a = the();
    yw::ListRow r;
    r.saveIndex = static_cast<int>(i);
    r.empty = yw::entryIsEmpty(spec, e);
    if (const yw::FieldDef* id = findField(spec, "id")) {
        r.id = static_cast<uint32_t>(yw::readField(e, *id));
        if (!r.empty) {
            r.name = id->table ? id->table->nameOf(r.id) : std::to_string(r.id);
            if (id->table)
                if (const yw::DataEntry* d = id->table->byId(r.id)) r.number = d->index;
        }
    }
    if (const yw::FieldDef* nick = findField(spec, "nickname")) {
        std::string n = yw::readText(e, *nick);
        if (!n.empty() && !r.empty) r.name = n + " (" + r.name + ")";
    }
    if (r.empty) r.name = "(空き)";
    r.sortKey = yw::normalizeForSort(r.name);
    if (const yw::FieldDef* f = findField(spec, "level")) r.level = yw::readField(e, *f);
    if (const yw::FieldDef* f = findField(spec, "count")) r.count = yw::readField(e, *f);
    if (const yw::FieldDef* f = findField(spec, "value")) r.value = yw::readField(e, *f);
    (void)a;
    return r;
}

// 下画面の card: 枠の中身の主な項目 (名前・番号と、最初の 5 項目)
static void drawEntryCard(const yw::EntrySpec& spec, const yw::Bytes& e, const std::string& heading, const std::string& sub) {
    Gfx& g = gfx();
    card();
    float x = layout::cardX + 8, r = layout::cardX + layout::cardW - 8;
    float sw = g.text(sub, r, 44, 0.44f, color::inkSoft, Right, 160);
    g.text(heading, x, 40, 0.62f, color::ink, Left, layout::cardW - 20 - sw);
    g.rect(x, 62, layout::cardW - 16, 1, color::stripe);
    int shown = 0;
    for (const yw::FieldDef& f : spec.fields) {
        if (shown >= 6) break;
        if (f.label.empty() || f.key == "id" || f.key == "nickname" || f.key == "num1" || f.key == "num2") continue;
        float y = 68 + shown * 18.5f;
        float lw = g.text(f.label, x, y, 0.44f, color::inkSoft, Left, 120);
        g.text(yw::formatField(e, f), r, y, 0.47f, color::ink, Right, layout::cardW - 28 - lw);
        ++shown;
    }
}

// 上画面の下の 2 行に説明を出す。入りきらなければ「… (X:続き)」
static bool drawHelpLines(const std::string& help) {
    if (help.empty()) return false;
    Gfx& g = gfx();
    auto lines = wrap(help, 376, 0.42f);
    bool more = lines.size() > 2;
    if (more) {
        lines.resize(2);
        lines[1] = lines[1] + " …(X:続き)";
    }
    for (size_t i = 0; i < lines.size(); ++i) g.text(lines[i], 12, 192 + i * 13, 0.42f, color::ink, Left, 376);
    return more;
}

// ---- 編集画面 ------------------------------------------------------------------------------
// 上画面: 項目の一覧。下画面: 選んでいる項目を大きく出し、±・変える・適用 などのボタン

class EntryEditor : public Scene {
public:
    EntryEditor(const yw::EntrySpec* spec, std::vector<uint32_t> idx, bool isYoukai)
        : spec_(spec), idx_(std::move(idx)), isYoukai_(isYoukai) {
        edit_ = yw::PendingEdit(spec_, yw::readEntry(the().save.body, *spec_, idx_[0]));
        for (auto& f : spec_->fields)
            if (!f.readOnly) fields_.push_back(&f);
        lv_.count = static_cast<int>(fields_.size());
        placeOnTop(lv_, layout::wideCardW, 96);
        lv_.lrPages = false;           // ←→ と L/R は値を変えるのに使う
        lv_.drawRow = [this](int i, float x, float y, float w, float h, bool sel) {
            const yw::FieldDef& f = *fields_[i];
            fieldRow(x, y, w, h, f.label, valueText(f), sel, edit_.changed(f));
        };
    }

    // 項目の値の文字。持ち物はセーブの一覧から名前を引く
    std::string valueText(const yw::FieldDef& f) const {
        if (f.kind == yw::FieldKind::Held)
            return yw::heldName(the().save.body, the().specs, f.offset,
                                static_cast<uint32_t>(yw::readField(edit_.current(), f)));
        return yw::formatField(edit_.current(), f);
    }

    // 持ち物を選ぶ。そうびの「持たせている数」・魂の印も一緒に変えるので、選んだらすぐセーブ (メモリ上) に書く
    void editHeld(const yw::FieldDef& f, uint32_t now) {
        App& a = the();
        if (idx_.size() > 1) {
            message(f.label, "持ち物は 1 体ずつ選んでください (一括編集ではできません)。", [this] { drawTop(); });
            return;
        }
        auto list = yw::heldChoices(a.save.body, a.specs, f.offset);
        std::vector<std::string> names{"(外す)"};
        int cur = 0;
        for (size_t k = 0; k < list.size(); ++k) {
            names.push_back(list[k].label);
            if (list[k].key == now) cur = static_cast<int>(k) + 1;
        }
        int c = choose(f.label, names, cur, [this] { drawTop(); });
        if (c < 0) return;
        uint32_t key = c == 0 ? 0 : list[c - 1].key;
        if (key == now) return;
        if (edit_.anyChanged()) apply();          // ほかの まだ適用していない変更を先に書く
        std::string err;
        if (!yw::setHeld(a.save.body, a.specs, idx_[0], f.offset, key, err)) {
            message(f.label, err, [this] { drawTop(); });
            return;
        }
        a.dirty = true;
        edit_ = yw::PendingEdit(spec_, yw::readEntry(a.save.body, *spec_, idx_[0]));
        toast(key ? "持たせました (保存するとゲームに反映)" : "外しました (保存するとゲームに反映)");
    }

    void editField(const yw::FieldDef& f) {
        long long v = yw::readField(edit_.current(), f);
        switch (f.kind) {
        case yw::FieldKind::Held:
            editHeld(f, static_cast<uint32_t>(v));
            break;
        case yw::FieldKind::Number:
            if (inputNumber(f.label, v, f.min, f.max)) edit_.set(f, v);
            break;
        case yw::FieldKind::Flag:
            edit_.set(f, v ? 0 : 1);
            break;
        case yw::FieldKind::Choice: {
            std::vector<std::string> opts;
            int cur = 0;
            for (size_t k = 0; k < f.choices.size(); ++k) {
                opts.push_back(f.choices[k].label);
                if (f.choices[k].value == v) cur = static_cast<int>(k);
            }
            int c = choose(f.label, opts, cur, [this] { drawTop(); });
            if (c >= 0) edit_.set(f, f.choices[c].value);
            break;
        }
        case yw::FieldKind::Table: {
            uint32_t id = static_cast<uint32_t>(v);
            if (f.table && pickFromTable(f.label + "を選ぶ", *f.table, id, false)) edit_.set(f, id);
            break;
        }
        case yw::FieldKind::Text: {
            std::string s = yw::readText(edit_.current(), f);
            if (inputText(f.label, s, f.sjis ? (f.textBytes - 1) / 2 : (f.textBytes - 1) / 3)) edit_.setText(f, s);
            break;
        }
        }
    }

    void apply() {
        App& a = the();
        if (!edit_.anyChanged()) return;
        if (idx_.size() > 1) {
            int n = yw::applyToMany(a.save.body, *spec_, edit_, idx_);
            message("一括編集", std::to_string(n) + " 件に、変更した項目だけを書き込みました。");
        } else {
            yw::writeEntry(a.save.body, *spec_, idx_[0], edit_.current());
            toast("適用しました (保存するとゲームに反映)");
        }
        a.dirty = true;
        edit_ = yw::PendingEdit(spec_, yw::readEntry(a.save.body, *spec_, idx_[0]));
    }

    void removeEntry() {
        std::string what = idx_.size() > 1 ? std::to_string(idx_.size()) + " 件の枠" : "この枠";
        if (!confirm("削除", what + "を 00 で埋めます。\nこの操作は保存するまでは取り消せます\n(保存しなければゲームには反映されません)。",
                     [this] { drawTop(); }, true))
            return;
        for (uint32_t i : idx_) {
            if (isYoukai_ && the().specs.onClearYoukai) the().specs.onClearYoukai(the().save.body, i);
            yw::clearEntry(the().save.body, *spec_, i);
        }
        the().dirty = true;
        done = true;
    }

    const yw::FieldDef* current() const {
        return lv_.cursor < static_cast<int>(fields_.size()) ? fields_[lv_.cursor] : nullptr;
    }

    // 下画面のボタン
    std::vector<Button> stepButtons() const {
        return {{6, 136, 74, 44, "−10"}, {84, 136, 74, 44, "−1"}, {162, 136, 74, 44, "+1"}, {240, 136, 74, 44, "+10"}};
    }
    Button changeButton() const {
        const yw::FieldDef* f = current();
        std::string l = !f ? "変える" : f->kind == yw::FieldKind::Flag ? "切り替える" : f->kind == yw::FieldKind::Text ? "入力する" : "選ぶ";
        return {6, 136, 308, 44, l};
    }
    Button applyButton() const { return {3, layout::buttonsY, 102, layout::buttonsH, "適用"}; }
    Button revertButton() const { return {109, layout::buttonsY, 102, layout::buttonsH, "元に戻す"}; }
    Button deleteButton() const { return {215, layout::buttonsY, 102, layout::buttonsH, "削除"}; }

    void update() override {
        lv_.update();
        Input& in = input();
        const yw::FieldDef* f = current();
        bool isNum = f && f->kind == yw::FieldKind::Number;
        // 数値は ←→ で 1 ずつ、L/R を押しながらで 10 ずつ変えられる
        if (isNum && (in.repeat & (KEY_LEFT | KEY_RIGHT))) {
            long long step = (in.held & (KEY_L | KEY_R)) ? 10 : 1;
            long long v = yw::readField(edit_.current(), *f) + ((in.repeat & KEY_RIGHT) ? step : -step);
            edit_.set(*f, std::clamp(v, f->min, f->max));
        }
        if (isNum) {
            static const int steps[] = {-10, -1, 1, 10};
            auto bs = stepButtons();
            for (int k = 0; k < 4; ++k)
                if (bs[k].hit()) {
                    long long v = yw::readField(edit_.current(), *f) + steps[k];
                    edit_.set(*f, std::clamp(v, f->min, f->max));
                    return;
                }
        }
        if ((in.down & KEY_START) || applyButton().hit()) { apply(); return; }
        if (revertButton().hit()) { edit_.revert(); return; }
        if (deleteButton().hit()) { removeEntry(); return; }
        if ((in.down & KEY_X) && f && !f->help.empty()) {
            helpText(f->label, f->help);
            return;
        }
        if (in.down & KEY_B) {
            if (edit_.anyChanged() && !confirm("戻る", "適用していない変更があります。\n捨てて戻りますか?", [this] { drawTop(); }, true))
                return;
            done = true;
            return;
        }
        bool tap = cardTapped(layout::wideCardW, 96) || (!isNum && changeButton().hit());
        if (f && ((in.down & KEY_A) || tap)) {
            lv_.flash();
            editField(*f);
        }
    }

    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        std::string title = spec_->name + (idx_.size() > 1 ? " (" + std::to_string(idx_.size()) + "件を一括編集)" : "");
        yw::ListRow r = makeRow(*spec_, idx_[0], edit_.current());
        g.headerBar(title + "  " + r.name, "枠 " + std::to_string(idx_[0] + 1));
        lv_.draw();
        std::string help;
        if (const yw::FieldDef* f = current()) help = f->help;
        if (help.empty()) help = edit_.anyChanged() ? "青い項目は、まだ適用していない変更です (START で適用)" : "";
        drawHelpLines(help);
        g.footerHint("A:変える ←→:±1 (L/R+←→:±10) X:説明 START:適用 B:戻る", true);
    }

    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("項目 " + std::to_string(lv_.cursor + 1) + " / " + std::to_string(lv_.count),
                    edit_.anyChanged() ? "未適用あり" : "", false);
        const yw::FieldDef* f = current();
        card(layout::wideCardW, 96);
        if (f) {
            bool ch = edit_.changed(*f);
            g.text(f->label, 14, 40, 0.5f, color::inkSoft, Left, 290);
            std::string val = valueText(*f);
            const float s = 0.82f;
            g.text(val, 160, midY(58, 44, s), s, ch ? color::changed : color::ink, Center, 296);
            std::string sub;
            if (f->kind == yw::FieldKind::Number)
                sub = "範囲 " + std::to_string(f->min) + "〜" + std::to_string(f->max);
            if (!f->help.empty()) sub += sub.empty() ? "X:説明を見る" : "   X:説明を見る";
            g.text(sub, 160, 108, 0.42f, color::inkSoft, Center, 296);
            if (f->kind == yw::FieldKind::Number) {
                for (auto& b : stepButtons()) b.draw();
            } else {
                changeButton().draw(false, color::gold);
            }
        }
        applyButton().draw(false, edit_.anyChanged() ? color::gold : color::paper);
        revertButton().draw();
        Button d = deleteButton();
        d.draw(false, color::dangerBg);
    }

private:
    const yw::EntrySpec* spec_;
    std::vector<uint32_t> idx_;
    bool isYoukai_;
    yw::PendingEdit edit_;
    std::vector<const yw::FieldDef*> fields_;
    ListView lv_;
};

std::unique_ptr<Scene> makeEntryEditor(const yw::EntrySpec* spec, std::vector<uint32_t> idx, bool isYoukai) {
    return std::make_unique<EntryEditor>(spec, std::move(idx), isYoukai);
}

// ---- 一覧 -------------------------------------------------------------------------------

class EntryList : public Scene {
public:
    EntryList(const yw::EntrySpec* spec, bool isYoukai, uint32_t filterId, std::string title)
        : spec_(spec), isYoukai_(isYoukai), filterId_(filterId), title_(std::move(title)) {
        if (title_.empty()) title_ = spec_->name;
        q_.hideEmpty = true;
        placeOnTop(lv_);
        lv_.cursorFrame = true;
        lv_.drawRow = [this](int k, float x, float y, float w, float h, bool sel) {
            const yw::ListRow& r = rows_[view_[k]];
            Gfx& g = gfx();
            bool mk = marked_.count(r.saveIndex);
            g.rect(x, y, w, h - 1, sel ? color::select : (k % 2 ? color::paper : color::cream));
            if (mk) g.rect(x, y, 5, h - 1, color::marked);
            char left[16] = "";
            if (r.number >= 0) std::snprintf(left, sizeof left, "%03d", r.number);
            g.text(left, x + 8, midY(y, h, sz::rowSub), sz::rowSub, color::inkSoft);
            g.text(r.name, x + 46, midY(y, h, sz::row), sz::row, r.empty ? color::inkSoft : color::ink, Left, w - 120);
            char right[24] = "";
            if (r.empty) right[0] = 0;
            else if (isYoukai_) std::snprintf(right, sizeof right, "Lv.%lld", r.level);
            else if (findField(*spec_, "count")) std::snprintf(right, sizeof right, "×%lld", r.count);
            g.text(right, x + w - 6, midY(y, h, sz::rowSub), sz::rowSub, color::ink, Right);
        };
        reload();
    }

    void reload() {
        App& a = the();
        rows_.clear();
        for (uint32_t i = 0; i < spec_->count; ++i) {
            yw::Bytes e = yw::readEntry(a.save.body, *spec_, i);
            yw::ListRow r = makeRow(*spec_, i, e);
            if (filterId_ && (r.empty || r.id != filterId_)) continue;
            rows_.push_back(r);
        }
        view_ = sortRows(rows_, q_);
        lv_.count = static_cast<int>(view_.size());
        lv_.clamp();
    }

    std::vector<yw::SortKey> keys() const {
        std::vector<yw::SortKey> k{yw::SortKey::SaveOrder, yw::SortKey::Name};
        if (isYoukai_) { k.push_back(yw::SortKey::Number); k.push_back(yw::SortKey::Level); }
        if (isYoukai_ && !the().infoById.empty()) { k.push_back(kSortRank); k.push_back(kSortTribe); }
        if (findField(*spec_, "count")) k.push_back(yw::SortKey::Count);
        k.push_back(yw::SortKey::Id);
        return k;
    }

    void addNew() {
        App& a = the();
        const yw::FieldDef* idf = findField(*spec_, "id");
        if (!idf || !idf->table) return;
        // 魂・そうび: 妖怪に持たせたまま追加すると、持ち物が表示されないのに存在するなど
        // ゲーム内でおかしくなるため、注意を出してから すべての妖怪の持ち物を外す
        bool held = false;
        if (!isYoukai_ && a.specs.clearHeldItems && !a.specs.lists.empty()) {
            ptrdiff_t li = spec_ - a.specs.lists.data();
            held = li >= 0 && li < static_cast<ptrdiff_t>(a.specs.listHeld.size()) && a.specs.listHeld[li];
        }
        if (held && !confirm("魂・そうびの追加",
                             "妖怪に魂やそうびを持たせたまま追加すると、持ち物が表示されないのに存在する状態になるなど、"
                             "ゲーム内でおかしくなることがあります。\n\n"
                             "そのため追加の前に、すべての妖怪の持ち物 (魂・そうび) を外して空にします。"
                             "外した物は一覧に残ります。\n\n続けますか?", [this] { drawTop(); })) {
            return;
        }
        uint32_t id = filterId_;
        if (!id && !pickFromTable("追加する種類を選ぶ", *idf->table, id, false)) return;
        int index = -1;
        std::string err;
        int unequipped = held ? a.specs.clearHeldItems(a.save.body) : 0;
        if (held) a.dirty = true;
        if (isYoukai_) {
            if (!a.specs.addYoukai || !a.specs.addYoukai(a.save.body, id, index, err)) {
                message("追加できません", err.empty() ? "空きの枠がありません。" : err);
                return;
            }
        } else {
            index = yw::firstEmpty(a.save.body, *spec_);
            if (index < 0) { message("追加できません", "空きの枠がありません。"); return; }
            yw::Bytes e(spec_->size, 0);
            // 番号1 = 基準値 + 枠の位置、番号2 = いちばん大きい番号2 + 1 (一覧の最後に並ぶ)
            // 番号1 がほかの枠と重なると、妖怪の持ち物などの参照が混ざるので、重なるときは いちばん大きい番号1 + 1
            long long maxNum1 = -1, maxNum2 = 0;
            std::vector<long long> usedN1;
            const yw::FieldDef* n1 = findField(*spec_, "num1");
            const yw::FieldDef* n2 = findField(*spec_, "num2");
            for (uint32_t i = 0; i < spec_->count; ++i) {
                yw::Bytes o = yw::readEntry(a.save.body, *spec_, i);
                if (yw::entryIsEmpty(*spec_, o)) continue;
                if (n2) maxNum2 = std::max(maxNum2, yw::readField(o, *n2));
                if (n1) {
                    long long v = yw::readField(o, *n1);
                    usedN1.push_back(v);
                    maxNum1 = std::max(maxNum1, v);
                }
            }
            if (n1) {
                long long v = n1->min + index;
                if (std::find(usedN1.begin(), usedN1.end(), v) != usedN1.end()) v = maxNum1 + 1;
                yw::writeField(e, *n1, std::min(v, n1->max));
            }
            if (n2) yw::writeField(e, *n2, maxNum2 + 1);
            yw::writeField(e, *idf, id);
            if (const yw::FieldDef* c = findField(*spec_, "count")) yw::writeField(e, *c, 1);
            yw::writeEntry(a.save.body, *spec_, index, e);
        }
        a.dirty = true;
        if (held) message("持ち物を外しました", std::to_string(unequipped) + " 体の妖怪の持ち物 (魂・そうび) を外しました。");
        reload();
        push(makeEntryEditor(spec_, {static_cast<uint32_t>(index)}, isYoukai_));
    }

    // 選んでいる妖怪を複製する (中身はそのまま。番号・入手番号は新しくし、持ち物は外す)
    void duplicateCurrent() {
        App& a = the();
        if (!lv_.count) return;
        const yw::ListRow& cur = rows_[view_[lv_.cursor]];
        if (cur.empty) { message("複製できません", "空きの枠は複製できません。", [this] { drawTop(); }); return; }
        if (!confirm("妖怪を複製", cur.name + " を複製します。\n"
                     "レベル・IV・技などはそのまま写し、番号と入手番号は新しくします。持ち物は写しません。\n\n複製しますか?",
                     [this] { drawTop(); }))
            return;
        int index = -1;
        std::string err;
        if (!yw::duplicateYoukai(a.save.body, a.specs, static_cast<uint32_t>(cur.saveIndex), index, err)) {
            message("複製できません", err.empty() ? "空きの枠がありません。" : err, [this] { drawTop(); });
            return;
        }
        a.dirty = true;
        toast("複製しました");
        reload();
        push(makeEntryEditor(spec_, {static_cast<uint32_t>(index)}, isYoukai_));
    }

    void toolsMenu() {
        App& a = the();
        std::vector<yw::ListTool> tools;
        if (isYoukai_) {
            // 複製は選んでいる妖怪を使うので、ほかのツールと分けて扱う (run が空 = 複製)
            if (lv_.count && !rows_[view_[lv_.cursor]].empty) tools.push_back({"選んでいる妖怪を複製", "", nullptr});
            for (auto& t : a.specs.youkaiTools) tools.push_back(t);
        } else {
            uint16_t base = 0;
            size_t li = a.specs.lists.size();
            for (size_t k = 0; k < a.specs.lists.size(); ++k)
                if (&a.specs.lists[k] == spec_) {
                    li = k;
                    if (k < a.specs.listBase.size()) base = a.specs.listBase[k];
                }
            const yw::EntrySpec* sp = spec_;
            tools.push_back({"自動付番", "使っている枠に、番号1・番号2 を前から順に振り直します。",
                             [sp, base](yw::SaveBody& b) {
                                 return std::to_string(yw::autoNumber(b, *sp, base)) + " 件に番号を振り直しました。";
                             }});
            if (li < a.specs.listTools.size())
                for (auto& t : a.specs.listTools[li]) tools.push_back(t);
        }
        std::vector<std::string> names;
        for (auto& t : tools) names.push_back(t.label);
        int c = choose("ツール", names, 0, [this] { drawTop(); });
        if (c < 0) return;
        if (!tools[c].run) { duplicateCurrent(); return; }
        if (!confirm(tools[c].label, tools[c].description + "\n実行しますか?", [this] { drawTop(); }, true)) return;
        message(tools[c].label, tools[c].run(a.save.body), [this] { drawTop(); });
        a.dirty = true;
        reload();
    }

    void update() override {
        if (needReload_) { reload(); needReload_ = false; }
        bool picked = lv_.update();
        if (pageButtons().update(lv_)) return;
        if (lv_.count && cardTapped()) { picked = true; lv_.flash(); }
        Input& in = input();
        u32 d = in.down;
        Button bSort{3, 188, 77, 46, "並べ替え"}, bSearch{82, 188, 77, 46, "検索"},
            bMulti{161, 188, 77, 46, multi_ ? "選択終了" : "複数選択"}, bAdd{240, 188, 77, 46, "追加"};
        if (d & KEY_B) {
            if (multi_) { multi_ = false; marked_.clear(); return; }
            done = true;
            return;
        }
        if ((d & KEY_Y) || bSort.hit()) {
            if (sortMenu(q_, keys(), false, "", [this] { drawTop(); })) reload();
            return;
        }
        if (bSearch.hit()) {
            inputText("名前の一部 (ひらがな・カタカナどちらでも)", q_.text, 20);
            reload();
            return;
        }
        if ((d & KEY_SELECT) || bMulti.hit()) {
            multi_ = !multi_;
            if (!multi_) marked_.clear();
            return;
        }
        if ((d & KEY_X) || bAdd.hit()) { addNew(); needReload_ = true; return; }
        if ((d & KEY_L) && !multi_) { toolsMenu(); return; }
        if (!lv_.count) return;
        const yw::ListRow& cur = rows_[view_[lv_.cursor]];
        if (multi_) {
            if ((d & KEY_A) || picked) {
                if (marked_.count(cur.saveIndex)) marked_.erase(cur.saveIndex);
                else if (!cur.empty) marked_.insert(cur.saveIndex);
            }
            if (d & KEY_R) {                           // 表示中のものを全部選ぶ / 外す
                bool all = true;
                for (int k : view_)
                    if (!rows_[k].empty && !marked_.count(rows_[k].saveIndex)) all = false;
                for (int k : view_)
                    if (!rows_[k].empty) {
                        if (all) marked_.erase(rows_[k].saveIndex);
                        else marked_.insert(rows_[k].saveIndex);
                    }
            }
            if ((d & KEY_START) && !marked_.empty()) {
                std::vector<uint32_t> idx(marked_.begin(), marked_.end());
                needReload_ = true;
                push(makeEntryEditor(spec_, idx, isYoukai_));
            }
            return;
        }
        if ((d & KEY_A) || picked) {
            if (cur.empty) { addNew(); needReload_ = true; return; }
            needReload_ = true;
            push(makeEntryEditor(spec_, {static_cast<uint32_t>(cur.saveIndex)}, isYoukai_));
        }
    }

    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        int used = 0;
        for (auto& r : rows_) used += !r.empty;
        g.headerBar(title_, std::to_string(used) + " / " + std::to_string(spec_->count));
        if (lv_.count) {
            lv_.draw();
        } else {
            g.panel(8, 44, 384, 60);
            g.text(filterId_ ? "まだ持っていません。X または「追加」で加えられます。" : "表示するものがありません。", 200, 64, 0.5f,
                   color::ink, Center, 370);
        }
        std::string cond = std::string("並び: ") + sortLabel(q_.key) + (q_.descending ? "・逆順" : "") + "   " +
                           std::to_string(lv_.count) + "件";
        if (!q_.text.empty()) cond += "   検索「" + q_.text + "」";
        if (multi_) cond = "複数選択中: " + std::to_string(marked_.size()) + "件 (A:選ぶ R:全部 START:一括編集)";
        statusLine(cond, multi_ ? color::marked : color::ink);
        g.footerHint(multi_ ? "A:選ぶ R:全部 START:一括編集 B:やめる" : "A:編集 X:追加 Y:並べ替え L:ツール SELECT:複数選択 B:戻る", true);
    }
    PageButtons pageButtons() const { return {layout::pageX, layout::cardY, layout::pageW, layout::pageH}; }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar(multi_ ? "複数選択中 " + std::to_string(marked_.size()) + "件" : "選んでいるもの",
                    lv_.count ? std::to_string(lv_.cursor + 1) + " / " + std::to_string(lv_.count) : "", false);
        if (lv_.count) {
            const yw::ListRow& r = rows_[view_[lv_.cursor]];
            if (r.empty) {
                card();
                g.text("(空き)", layout::cardX + layout::cardW / 2, 80, 0.7f, color::inkSoft, Center);
                g.text("タップ または A で、ここに追加", layout::cardX + layout::cardW / 2, 120, 0.46f, color::ink, Center, 250);
            } else {
                yw::Bytes e = yw::readEntry(the().save.body, *spec_, r.saveIndex);
                std::string sub = r.number >= 0 ? "No." + std::to_string(r.number) : "";
                if (isYoukai_) {
                    std::string rt = rankTribeText(youkaiInfo(r));
                    if (!rt.empty()) sub += (sub.empty() ? "" : "  ") + rt;
                }
                drawEntryCard(*spec_, e, r.name, sub);
                if (marked_.count(r.saveIndex)) g.rect(layout::cardX + 2, layout::cardY + 2, 5, layout::cardH - 4, color::marked);
            }
        } else {
            card();
            g.text("「追加」で加えられます", layout::cardX + layout::cardW / 2, 100, 0.5f, color::inkSoft, Center, 250);
        }
        pageButtons().draw();
        Button{3, 188, 77, 46, "並べ替え"}.draw();
        Button{82, 188, 77, 46, "検索"}.draw(!q_.text.empty());
        Button{161, 188, 77, 46, multi_ ? "選択終了" : "複数選択"}.draw(multi_);
        Button{240, 188, 77, 46, "追加"}.draw(false, color::gold);
    }

private:
    const yw::EntrySpec* spec_;
    bool isYoukai_;
    uint32_t filterId_;
    std::string title_;
    std::vector<yw::ListRow> rows_;
    std::vector<int> view_;
    yw::ListQuery q_;
    ListView lv_;
    bool multi_ = false, needReload_ = false;
    std::set<int> marked_;
};

std::unique_ptr<Scene> makeEntryList(const yw::EntrySpec* spec, bool isYoukai, uint32_t filterId, const std::string& title) {
    return std::make_unique<EntryList>(spec, isYoukai, filterId, title);
}

// ---- 妖怪大辞典 ------------------------------------------------------------------------------

class Medallium : public Scene {
public:
    Medallium() {
        q_.key = yw::SortKey::Number;
        placeOnTop(lv_);
        lv_.cursorFrame = true;
        lv_.drawRow = [this](int k, float x, float y, float w, float h, bool sel) {
            const yw::ListRow& r = rows_[view_[k]];
            Gfx& g = gfx();
            g.rect(x, y, w, h - 1, sel ? color::select : (k % 2 ? color::paper : color::cream));
            char n[8];
            std::snprintf(n, sizeof n, "%03d", r.number);
            g.text(n, x + 6, midY(y, h, sz::rowSub), sz::rowSub, color::inkSoft);
            // 見た: 小さな丸、ともだち: 金の丸
            if (r.flagged) g.circle(x + 50, y + h / 2, 7, color::gold);
            else if (r.value) g.circle(x + 50, y + h / 2, 5, color::inkSoft);
            g.text(r.value || r.flagged ? r.name : "？？？", x + 64, midY(y, h, sz::row), sz::row, color::ink, Left, w - 120);
            if (r.count) g.text("×" + std::to_string(r.count), x + w - 6, midY(y, h, sz::rowSub), sz::rowSub, color::ink, Right);
        };
        reload();
    }

    void reload() {
        App& a = the();
        rows_.clear();
        // 図鑑番号ごとの、持っている数
        std::map<int, long long> owned;
        const yw::EntrySpec& ys = a.specs.youkai;
        const yw::FieldDef* idf = findField(ys, "id");
        for (uint32_t i = 0; idf && i < ys.count; ++i) {
            yw::Bytes e = yw::readEntry(a.save.body, ys, i);
            if (yw::entryIsEmpty(ys, e)) continue;
            if (const yw::DataEntry* d = a.data.youkai.byId(static_cast<uint32_t>(yw::readField(e, *idf)))) ++owned[d->index];
        }
        int i = 0;
        for (auto& e : a.data.youkaiNum.entries()) {
            yw::ListRow r;
            r.saveIndex = i++;
            r.number = e.index;
            r.name = e.name;
            r.sortKey = e.sortKey;
            r.count = owned[e.index];
            r.value = a.specs.seen ? a.specs.seen(a.save.body, e.index) : 0;            // 見た
            r.flagged = a.specs.befriended ? a.specs.befriended(a.save.body, e.index) : false;  // ともだち
            rows_.push_back(r);
        }
        view_ = sortRows(rows_, q_);
        lv_.count = static_cast<int>(view_.size());
        lv_.clamp();
    }

    // この図鑑番号に当たる妖怪の種類 (ID)。複数ある場合もある
    std::vector<const yw::DataEntry*> typesOf(int number) {
        std::vector<const yw::DataEntry*> out;
        for (auto& e : the().data.youkai.entries())
            if (e.index == number) out.push_back(&e);
        return out;
    }

    void update() override {
        if (needReload_) { reload(); needReload_ = false; }
        bool picked = lv_.update();
        if (pageButtons().update(lv_)) return;
        if (lv_.count && cardTapped()) { picked = true; lv_.flash(); }
        u32 d = input().down;
        Button bSort{3, 188, 102, 46, "並べ替え"}, bSearch{109, 188, 102, 46, "検索"}, bMark{215, 188, 102, 46, "図鑑を変える"};
        if (d & KEY_B) { done = true; return; }
        if ((d & KEY_Y) || bSort.hit()) {
            std::vector<yw::SortKey> keys{yw::SortKey::Number, yw::SortKey::Name, yw::SortKey::Count};
            if (!the().infoById.empty()) { keys.push_back(kSortRank); keys.push_back(kSortTribe); }
            if (sortMenu(q_, keys, true, "ともだち", [this] { drawTop(); })) reload();
            return;
        }
        if ((d & KEY_X) || bSearch.hit()) {
            inputText("名前の一部 (ひらがな・カタカナどちらでも)", q_.text, 20);
            reload();
            return;
        }
        if (!lv_.count) return;
        const yw::ListRow& r = rows_[view_[lv_.cursor]];
        if ((d & KEY_SELECT) || bMark.hit()) {
            App& a = the();
            if (!a.specs.setMedallium) return;
            int c = choose("図鑑の状態: " + r.name, {"見ていない", "見た", "ともだちになった"},
                           r.flagged ? 2 : r.value ? 1 : 0, [this] { drawTop(); });
            if (c >= 0) {
                a.specs.setMedallium(a.save.body, r.number, c >= 1, c == 2);
                a.dirty = true;
                reload();
            }
            return;
        }
        if ((d & KEY_A) || picked) {
            auto types = typesOf(r.number);
            if (types.empty()) return;
            int t = 0;
            if (types.size() > 1) {
                std::vector<std::string> names;
                for (auto* e : types) names.push_back(e->name);
                t = choose("どの妖怪?", names, 0, [this] { drawTop(); });
                if (t < 0) return;
            }
            needReload_ = true;
            push(makeEntryList(&the().specs.youkai, true, types[t]->id, "No." + std::to_string(r.number) + " " + types[t]->name));
        }
    }

    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        int seen = 0, friends = 0;
        for (auto& r : rows_) { seen += r.value || r.flagged; friends += r.flagged; }
        g.headerBar("妖怪大辞典", "ともだち " + std::to_string(friends) + " / 見た " + std::to_string(seen));
        lv_.draw();
        std::string cond = std::string("並び: ") + sortLabel(q_.key) + (q_.descending ? "・逆順" : "") + "   " +
                           std::to_string(lv_.count) + "件";
        if (!q_.text.empty()) cond += "   検索「" + q_.text + "」";
        statusLine(cond);
        g.footerHint("A:この妖怪を見る・追加 Y:並べ替え X:検索 SELECT:図鑑を変える", true);
    }
    PageButtons pageButtons() const { return {layout::pageX, layout::cardY, layout::pageW, layout::pageH}; }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("図鑑", lv_.count ? std::to_string(lv_.cursor + 1) + " / " + std::to_string(lv_.count) : "", false);
        card();
        if (lv_.count) {
            const yw::ListRow& r = rows_[view_[lv_.cursor]];
            float cx = layout::cardX + layout::cardW / 2, x = layout::cardX + 10, rx = layout::cardX + layout::cardW - 10;
            char n[16];
            std::snprintf(n, sizeof n, "No.%03d", r.number);
            g.text(n, x, 42, 0.48f, color::inkSoft);
            if (r.flagged) g.circle(rx - 8, 50, 8, color::gold);
            else if (r.value) g.circle(rx - 8, 50, 6, color::inkSoft);
            g.text(rankTribeText(youkaiInfo(r)), rx - 22, 42, 0.46f, color::inkSoft, Right, 170);
            g.text(r.value || r.flagged ? r.name : "？？？", cx, 66, 0.75f, color::ink, Center, layout::cardW - 20);
            g.rect(x, 100, layout::cardW - 20, 1, color::stripe);
            g.text("図鑑", x, 108, 0.46f, color::inkSoft);
            g.text(r.flagged ? "ともだちになった" : r.value ? "見た" : "見ていない", rx, 108, 0.5f, color::ink, Right);
            g.text("持っている数", x, 132, 0.46f, color::inkSoft);
            g.text(std::to_string(r.count) + " 体", rx, 132, 0.5f, color::ink, Right);
            g.text("タップ: この妖怪の一覧へ", cx, 160, 0.42f, color::inkSoft, Center, layout::cardW - 20);
        }
        pageButtons().draw();
        Button{3, 188, 102, 46, "並べ替え"}.draw();
        Button{109, 188, 102, 46, "検索"}.draw(!q_.text.empty());
        Button{215, 188, 102, 46, "図鑑を変える"}.draw();
    }

private:
    std::vector<yw::ListRow> rows_;
    std::vector<int> view_;
    yw::ListQuery q_;
    ListView lv_;
    bool needReload_ = false;
};

std::unique_ptr<Scene> makeMedallium() { return std::make_unique<Medallium>(); }

// ---- プレイヤー -----------------------------------------------------------------------------

class PlayerScene : public Scene {
public:
    PlayerScene() {
        App& a = the();
        specs_.push_back(&a.specs.player);
        for (auto& e : a.specs.playerExtra) specs_.push_back(&e);
        for (size_t k = 0; k < specs_.size(); ++k) {
            edits_.emplace_back(specs_[k], yw::readEntry(a.save.body, *specs_[k], 0));
            for (auto& f : specs_[k]->fields) rows_.push_back({k, &f});
        }
        lv_.count = static_cast<int>(rows_.size());
        placeOnTop(lv_, layout::wideCardW, 96);
        lv_.lrPages = false;               // ←→ と L/R は値を変えるのに使う
        lv_.drawRow = [this](int i, float x, float y, float w, float h, bool sel) {
            auto& r = rows_[i];
            const yw::PendingEdit& e = edits_[r.first];
            fieldRow(x, y, w, h, r.second->label, yw::formatField(e.current(), *r.second), sel, e.changed(*r.second));
        };
    }
    bool anyChanged() const {
        for (auto& e : edits_)
            if (e.anyChanged()) return true;
        return false;
    }
    void apply() {
        App& a = the();
        if (!anyChanged()) return;
        for (size_t k = 0; k < specs_.size(); ++k) {
            if (!edits_[k].anyChanged()) continue;
            yw::writeEntry(a.save.body, *specs_[k], 0, edits_[k].current());
            edits_[k] = yw::PendingEdit(specs_[k], yw::readEntry(a.save.body, *specs_[k], 0));
            a.dirty = true;
        }
        toast("適用しました (保存するとゲームに反映)");
    }
    void revert() {
        for (auto& e : edits_) e.revert();
    }
    // ツール (一日一回イベントリセット など)。適用していない変更は先に適用する
    void toolsMenu() {
        App& a = the();
        const auto& tools = a.specs.playerTools;
        if (tools.empty()) return;
        std::vector<std::string> names;
        for (auto& t : tools) names.push_back(t.label);
        int c = choose("ツール", names, 0, [this] { drawTop(); });
        if (c < 0) return;
        if (!confirm(tools[c].label, tools[c].description + "\n実行しますか?", [this] { drawTop(); }, true)) return;
        if (anyChanged()) apply();
        std::string msg = tools[c].run(a.save.body);
        a.dirty = true;
        for (size_t k = 0; k < specs_.size(); ++k) edits_[k] = yw::PendingEdit(specs_[k], yw::readEntry(a.save.body, *specs_[k], 0));
        message(tools[c].label, msg + "\n(保存するとゲームに反映)", [this] { drawTop(); });
    }
    void addTo(long long delta) {
        if (lv_.cursor >= static_cast<int>(rows_.size())) return;
        auto& r = rows_[lv_.cursor];
        long long v = yw::readField(edits_[r.first].current(), *r.second) + delta;
        edits_[r.first].set(*r.second, std::clamp(v, r.second->min, r.second->max));
    }

    std::vector<Button> stepButtons() const {
        return {{6, 136, 74, 44, "−1000"}, {84, 136, 74, 44, "−1"}, {162, 136, 74, 44, "+1"}, {240, 136, 74, 44, "+1000"}};
    }
    Button inputButton() const { return {3, layout::buttonsY, 102, layout::buttonsH, "入力する"}; }
    Button applyButton() const { return {109, layout::buttonsY, 102, layout::buttonsH, "適用"}; }
    Button revertButton() const { return {215, layout::buttonsY, 102, layout::buttonsH, "元に戻す"}; }

    void update() override {
        lv_.update();
        Input& in = input();
        int n = static_cast<int>(rows_.size());
        if (lv_.cursor < n && (in.repeat & (KEY_LEFT | KEY_RIGHT))) {
            long long step = (in.held & (KEY_L | KEY_R)) ? 1000 : 1;
            addTo((in.repeat & KEY_RIGHT) ? step : -step);
        }
        static const long long steps[] = {-1000, -1, 1, 1000};
        auto bs = stepButtons();
        for (int k = 0; k < 4; ++k)
            if (bs[k].hit()) { addTo(steps[k]); return; }
        if ((in.down & KEY_START) || applyButton().hit()) { apply(); return; }
        if (revertButton().hit()) { revert(); return; }
        if (in.down & KEY_X) { toolsMenu(); return; }
        if (in.down & KEY_B) {
            if (anyChanged() && !confirm("戻る", "適用していない変更があります。\n捨てて戻りますか?", [this] { drawTop(); }, true))
                return;
            done = true;
            return;
        }
        if (lv_.cursor >= n) return;
        if ((in.down & KEY_A) || cardTapped(layout::wideCardW, 96) || inputButton().hit()) {
            lv_.flash();
            auto& r = rows_[lv_.cursor];
            long long v = yw::readField(edits_[r.first].current(), *r.second);
            if (inputNumber(r.second->label, v, r.second->min, r.second->max)) edits_[r.first].set(*r.second, v);
        }
    }
    void drawTop() override {
        Gfx& g = gfx();
        g.background(true);
        g.headerBar("プレイヤー", the().title.name);
        lv_.draw();
        if (lv_.cursor < static_cast<int>(rows_.size())) {
            auto lines = wrap(rows_[lv_.cursor].second->help, 376, 0.42f);
            for (size_t i = 0; i < lines.size() && i < 2; ++i)
                g.text(lines[i], 12, 192 + i * 13, 0.42f, color::ink, Left, 376);
        }
        g.footerHint(the().specs.playerTools.empty() ? "A:入力 ←→:±1 (L/R+←→:±1000) START:適用 B:戻る"
                                                     : "A:入力 ←→:±1 (L/R+←→:±1000) X:ツール START:適用 B:戻る", true);
    }
    void drawBottom() override {
        Gfx& g = gfx();
        g.background(false);
        g.headerBar("項目 " + std::to_string(lv_.cursor + 1) + " / " + std::to_string(lv_.count),
                    anyChanged() ? "未適用あり" : "", false);
        card(layout::wideCardW, 96);
        if (lv_.cursor < static_cast<int>(rows_.size())) {
            auto& r = rows_[lv_.cursor];
            const yw::PendingEdit& e = edits_[r.first];
            g.text(r.second->label, 14, 40, 0.5f, color::inkSoft, Left, 290);
            std::string val = yw::formatField(e.current(), *r.second);
            const float s = 0.82f;
            g.text(val, 160, midY(58, 44, s), s, e.changed(*r.second) ? color::changed : color::ink, Center, 296);
            g.text("範囲 " + std::to_string(r.second->min) + "〜" + std::to_string(r.second->max) + "   タップで入力", 160, 108,
                   0.42f, color::inkSoft, Center, 296);
        }
        for (auto& b : stepButtons()) b.draw();
        inputButton().draw();
        applyButton().draw(false, anyChanged() ? color::gold : color::paper);
        revertButton().draw();
    }

private:
    std::vector<const yw::EntrySpec*> specs_;
    std::vector<yw::PendingEdit> edits_;
    std::vector<std::pair<size_t, const yw::FieldDef*>> rows_;
    ListView lv_;
};

std::unique_ptr<Scene> makePlayer() { return std::make_unique<PlayerScene>(); }

}  // namespace app
