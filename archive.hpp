#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>
#include "errors.hpp"

namespace ReliefOps {

struct TransitRecord {
    char callsign[16];
    char destination[24];
    char cargoCode[16];
    double kg;
    double km;
    double hours;
    int medical;
};

struct CargoRecord {
    char code[16];
    char vehicle[16];
    int kind;
    int priority;
    double kg;
};

template <std::size_t N>
void copyText(char (&dst)[N], const std::string& src) {
    std::strncpy(dst, src.c_str(), N - 1);
    dst[N - 1] = '\0';
}

template <typename Rec>
class BinaryArchive {
    static_assert(std::is_trivially_copyable<Rec>::value, "records are written as raw bytes");

    struct Header {
        char magic[4];
        std::uint32_t count;
    };

    std::string path_;
public:
    explicit BinaryArchive(std::string path) : path_(std::move(path)) {}

    std::vector<Rec> restore() const {
        std::ifstream in(path_, std::ios::binary);
        if (!in) return {};

        Header h{};
        in.read(reinterpret_cast<char*>(&h), sizeof h);
        if (!in || std::memcmp(h.magic, "ERLH", 4) != 0) throw ArchiveCorruptException(path_);

        in.seekg(0, std::ios::end);
        std::streamoff size = in.tellg();
        std::streamoff expected = static_cast<std::streamoff>(sizeof h) +
                                  static_cast<std::streamoff>(h.count) * static_cast<std::streamoff>(sizeof(Rec));
        if (size != expected) throw ArchiveCorruptException(path_);

        in.seekg(sizeof h);
        std::vector<Rec> rows(h.count);
        if (h.count) in.read(reinterpret_cast<char*>(rows.data()), h.count * sizeof(Rec));
        if (!in) throw ArchiveCorruptException(path_);
        return rows;
    }

    void commit(const std::vector<Rec>& rows) const {
        const std::string tmp = path_ + ".tmp";
        {
            std::fstream out(tmp, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!out) throw ReliefException("could not open " + tmp + " for writing");

            Header h{};
            std::memcpy(h.magic, "ERLH", 4);
            out.write(reinterpret_cast<const char*>(&h), sizeof h);
            if (!rows.empty()) out.write(reinterpret_cast<const char*>(rows.data()), rows.size() * sizeof(Rec));

            out.seekp(0);
            h.count = static_cast<std::uint32_t>(rows.size());
            out.write(reinterpret_cast<const char*>(&h), sizeof h);
            out.flush();

            if (!out) {
                out.close();
                std::remove(tmp.c_str());
                throw ReliefException("write to " + tmp + " failed, original left untouched");
            }
        }
        std::filesystem::rename(tmp, path_);
    }

    void append(const Rec& r) const {
        std::vector<Rec> all = restore();
        all.push_back(r);
        commit(all);
    }
};

}
