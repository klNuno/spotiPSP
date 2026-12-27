#include "Proto.h"
#include <cstring>
#include <string>
#include <vector>

bool pbVarint(const uint8_t **p, const uint8_t *end, uint64_t *v) {
    *v = 0;
    for (int sh = 0; *p < end && sh < 64; sh += 7) {
        uint8_t b = *(*p)++;
        *v |= static_cast<uint64_t>(b & 0x7F) << sh;
        if (!(b & 0x80)) {
            return true;
        }
    }
    return false;
}

bool pbNext(const uint8_t **p, const uint8_t *end, PbTag *out) {
    uint64_t key = 0;
    if (*p >= end || !pbVarint(p, end, &key)) return false;
    out->field = static_cast<int>(key >> 3);
    out->wire = static_cast<int>(key & 7);
    out->val = 0;
    out->bytes = {nullptr, 0};
    if (out->wire == 2) {
        uint64_t len = 0;
        if (!pbVarint(p, end, &len) || len > static_cast<uint64_t>(end - *p)) return false;
        out->bytes = {*p, static_cast<size_t>(len)};
        *p += len;
        return true;
    }
    if (out->wire == 0) {
        return pbVarint(p, end, &out->val);
    }
    if (out->wire == 5 || out->wire == 1) {
        size_t len = out->wire == 5 ? 4 : 8;
        if (static_cast<size_t>(end - *p) < len) return false;
        out->bytes = {*p, len};
        *p += len;
        return true;
    }
    return false;
}

std::vector<PbField> pbLenFields(const uint8_t *p, const uint8_t *end, int want) {
    std::vector<PbField> out;
    PbTag t;
    while (pbNext(&p, end, &t)) {
        if (t.wire == 2 && t.field == want) out.push_back(t.bytes);
    }
    return out;
}

std::vector<PbField> pbLenFields(const PbField &msg, int want) {
    return pbLenFields(msg.first, msg.first + msg.second, want);
}

std::string pbString(const PbField &f) {
    return std::string(reinterpret_cast<const char*>(f.first), f.second);
}

uint64_t pbVarintField(const uint8_t *p, const uint8_t *end, int want) {
    PbTag t;
    while (pbNext(&p, end, &t)) {
        if (t.wire == 0 && t.field == want) return t.val;
    }
    return 0;
}

uint64_t pbVarintField(const PbField &msg, int want) {
    return pbVarintField(msg.first, msg.first + msg.second, want);
}

int32_t pbZigzag(uint64_t z) {
    return static_cast<int32_t>((z >> 1) ^ (~(z & 1) + 1));
}

// The gid is a big-endian 128-bit number; its base62 form has 22 digits.
std::string gid_to_base62(const uint8_t *gid, size_t len) {
    static const char *digits = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (!gid || len != 16) return "";
    uint8_t n[16];
    memcpy(n, gid, sizeof(n));
    char out[22];
    for (int k = 21; k >= 0; k--) {
        unsigned rem = 0;
        for (int i = 0; i < 16; i++) {
            unsigned v = (rem << 8) | n[i];
            n[i] = static_cast<uint8_t>(v / 62);
            rem = v % 62;
        }
        out[k] = digits[rem];
    }
    return std::string(out, sizeof(out));
}

std::string gid_to_base62(const std::string &gid) {
    return gid_to_base62(reinterpret_cast<const uint8_t*>(gid.data()), gid.size());
}

std::string bytes_to_hex(const uint8_t *bytes, size_t len) {
    static const char *hex = "0123456789abcdef";
    std::string out(len * 2, '\0');
    for (size_t i = 0; i < len; i++) {
        unsigned char c = bytes[i];
        out[i * 2] = hex[c >> 4];
        out[i * 2 + 1] = hex[c & 0x0F];
    }
    return out;
}

std::string bytes_to_hex(const std::string &bytes) {
    return bytes_to_hex(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
}
