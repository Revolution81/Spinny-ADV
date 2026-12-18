#pragma once
#include <vector>
static std::vector<uint8_t> blob;
class Preferences {
public:
    void begin(const char*, bool) {}
    void end() {}
    size_t getBytes(const char*, void* dst, size_t n) {
        if (blob.empty() || blob.size() > n) return 0;
        memcpy(dst, blob.data(), blob.size());
        return blob.size();
    }
    size_t putBytes(const char*, const void* src, size_t n) {
        auto p = static_cast<const uint8_t*>(src);
        blob.assign(p, p + n);
        return n;
    }
};
