#include "ywcore/editor.hpp"
#include "ywcore/textcodec.hpp"

#include <algorithm>
#include <cstdio>

namespace yw {

static uint32_t rawRead(const Bytes& b, uint32_t off, int width) {
    uint32_t v = 0;
    for (int i = 0; i < width && off + i < b.size(); ++i) v |= uint32_t(b[off + i]) << (8 * i);
    return v;
}

static void rawWrite(Bytes& b, uint32_t off, int width, uint32_t v) {
    for (int i = 0; i < width && off + i < b.size(); ++i) b[off + i] = static_cast<uint8_t>(v >> (8 * i));
}

static int fieldBits(const FieldDef& f) {
    if (f.kind == FieldKind::Flag) return 1;
    return f.bits ? f.bits : f.width * 8;
}

long long readField(const Bytes& e, const FieldDef& f) {
    uint32_t raw = rawRead(e, f.offset, f.width);
    int bits = fieldBits(f);
    uint32_t mask = bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1);
    uint32_t v = (raw >> f.shift) & mask;
    if (f.isSigned && bits < 32 && (v & (1u << (bits - 1)))) return static_cast<long long>(v) - (1LL << bits);
    if (f.isSigned && bits == 32) return static_cast<int32_t>(v);
    return v;
}

void writeField(Bytes& e, const FieldDef& f, long long value) {
    int bits = fieldBits(f);
    uint32_t mask = bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1);
    uint32_t raw = rawRead(e, f.offset, f.width);
    raw &= ~(mask << f.shift);                                  // 他のビットは変えない
    raw |= (static_cast<uint32_t>(value) & mask) << f.shift;
    rawWrite(e, f.offset, f.width, raw);
}

std::string readText(const Bytes& e, const FieldDef& f) {
    size_t n = 0;
    while (n < static_cast<size_t>(f.textBytes) && f.offset + n < e.size() && e[f.offset + n]) ++n;
    if (f.sjis) return sjisToUtf8(e.data() + f.offset, n);
    return std::string(reinterpret_cast<const char*>(e.data() + f.offset), n);
}

void writeText(Bytes& e, const FieldDef& f, const std::string& utf8) {
    // 文字の途中で切らないよう、入りきる所まで (末尾の 0 を 1 バイト残す)
    size_t limit = f.textBytes > 0 ? static_cast<size_t>(f.textBytes - 1) : 0;
    std::vector<uint8_t> bytes;
    if (f.sjis) {
        bytes = utf8ToSjis(utf8, limit);
    } else {
        size_t n = 0;
        while (n < utf8.size()) {
            unsigned char c = utf8[n];
            size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
            if (n + len > limit) break;
            n += len;
        }
        bytes.assign(utf8.begin(), utf8.begin() + n);
    }
    for (size_t i = 0; i < static_cast<size_t>(f.textBytes) && f.offset + i < e.size(); ++i)
        e[f.offset + i] = i < bytes.size() ? bytes[i] : 0;
}

std::string formatField(const Bytes& e, const FieldDef& f) {
    if (f.kind == FieldKind::Text) return readText(e, f);
    long long v = readField(e, f);
    switch (f.kind) {
    case FieldKind::Flag: return v ? "ON" : "OFF";
    case FieldKind::Choice:
        for (auto& c : f.choices)
            if (c.value == v) return c.label;
        return "(不明 " + std::to_string(v) + ")";
    case FieldKind::Held:
        if (v == 0) return "(なし)";
        return "番号 " + std::to_string(v & 0xFFFF) + "-" + std::to_string((v >> 16) & 0xFFFF);
    case FieldKind::Table:
        if (v == 0) return "(なし)";
        return f.table ? f.table->nameOf(static_cast<uint32_t>(v)) : std::to_string(v);
    default: return std::to_string(v);
    }
}

Bytes readEntry(const SaveBody& body, const EntrySpec& spec, uint32_t index) {
    if (index >= spec.count) return {};
    return body.readBytes(spec.section, spec.start + index * spec.size, spec.size);
}

bool writeEntry(SaveBody& body, const EntrySpec& spec, uint32_t index, const Bytes& entry) {
    if (index >= spec.count || entry.size() != spec.size) return false;
    return body.writeBytes(spec.section, spec.start + index * spec.size, entry);
}

bool entryIsEmpty(const EntrySpec& spec, const Bytes& entry) {
    if (spec.isEmpty) return spec.isEmpty(entry);
    return std::all_of(entry.begin(), entry.end(), [](uint8_t b) { return b == 0; });
}

bool clearEntry(SaveBody& body, const EntrySpec& spec, uint32_t index) {
    return writeEntry(body, spec, index, Bytes(spec.size, 0));
}

int firstEmpty(const SaveBody& body, const EntrySpec& spec) {
    for (uint32_t i = 0; i < spec.count; ++i)
        if (entryIsEmpty(spec, readEntry(body, spec, i))) return static_cast<int>(i);
    return -1;
}

PendingEdit::PendingEdit(const EntrySpec* spec, Bytes original)
    : spec_(spec), original_(original), current_(std::move(original)) {}

bool PendingEdit::changed(const FieldDef& f) const {
    if (f.kind == FieldKind::Text) return readText(original_, f) != readText(current_, f);
    return readField(original_, f) != readField(current_, f);
}

void PendingEdit::applyChangedTo(Bytes& other) const {
    if (!spec_) return;
    for (const FieldDef& f : spec_->fields) {
        if (!changed(f)) continue;
        if (f.kind == FieldKind::Text) writeText(other, f, readText(current_, f));
        else writeField(other, f, readField(current_, f));
    }
}

int applyToMany(SaveBody& body, const EntrySpec& spec, const PendingEdit& edit, const std::vector<uint32_t>& indices) {
    int n = 0;
    for (uint32_t i : indices) {
        Bytes e = readEntry(body, spec, i);
        if (e.empty()) continue;
        edit.applyChangedTo(e);
        if (writeEntry(body, spec, i, e)) ++n;
    }
    return n;
}

}  // namespace yw
