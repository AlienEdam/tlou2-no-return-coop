// Included inside tw_face_stream::detail. Archive reads run on the face worker.
class Archive {
    std::ifstream file_;
    std::uint64_t physical_{}, logical_{};
    std::uint32_t rows_{};
    std::uint64_t toc_{}, count_{};

    bool Disk(std::uint64_t at, Bytes dest) {
        if (!Fits(physical_, at, dest.size())) return false;
        file_.seekg(static_cast<std::streamoff>(at));
        return static_cast<bool>(file_.read(reinterpret_cast<char*>(dest.data()),
                                           static_cast<std::streamsize>(dest.size())));
    }

    using Row = std::array<unsigned char,32>;
    bool RowAt(std::uint32_t i, Row& row) {
        return i < rows_ && Disk(32ull + 32ull*i, row);
    }

    bool Virtual(std::uint64_t at, Bytes dest) {
        if (!Fits(logical_, at, dest.size())) return false;
        if (!rows_) return Disk(at, dest);
        Row row{};
        std::uint32_t lo = 0, hi = rows_;
        while (lo < hi) {
            const auto mid = lo + (hi-lo)/2;
            if (!RowAt(mid, row)) return false;
            if (Read<std::uint64_t>(row.data()) <= at) lo = mid + 1;
            else hi = mid;
        }
        if (!lo) return false;
        std::vector<unsigned char> packed, plain;
        for (auto i = lo - 1; !dest.empty(); ++i) {
            if (!RowAt(i, row)) return false;
            const auto start = Read<std::uint64_t>(row.data());
            const auto offset = Read<std::uint64_t>(row.data()+8);
            const auto size = Read<std::uint32_t>(row.data()+16);
            const auto compressed = Read<std::uint32_t>(row.data()+20);
            if (!size || size > MaxBlock || compressed > MaxBlock + MaxBlock/255 + 16 ||
                at < start || at-start >= size || (i != lo-1 && start != at)) return false;
            const auto skip = static_cast<std::size_t>(at-start);
            auto part = dest.first((std::min)(dest.size(), size-skip));
            switch (row[24]) {
            case 0:
                if (compressed != size || !Fits(physical_, offset, size) || !Disk(offset+skip, part)) return false;
                break;
            case 3:
                packed.resize(compressed);
                plain.resize(size);
                if (!compressed || !Disk(offset, packed) || !DecodeLz4(packed, plain)) return false;
                std::memcpy(part.data(), plain.data()+skip, part.size());
                break;
            case 254:
                if (compressed) return false;
                std::fill(part.begin(), part.end(), static_cast<unsigned char>(0));
                break;
            default:
                return false;
            }
            at += part.size();
            dest = dest.subspan(part.size());
        }
        return true;
    }

    static std::uint64_t BigEndian(const unsigned char* bytes, unsigned count) {
        std::uint64_t result = 0;
        while (count--) result = (result << 8) | *bytes++;
        return result;
    }
public:
    bool Open(const std::filesystem::path& path) {
        file_.open(path, std::ios::binary | std::ios::ate);
        const auto end = file_.tellg();
        if (end < 32) return false;
        physical_ = logical_ = static_cast<std::uint64_t>(end);
        Row header{};
        if (!Disk(0, header)) return false;
        if (!std::memcmp(header.data(), "DSAR", 4)) {
            rows_ = Read<std::uint32_t>(header.data()+8);
            const auto first = Read<std::uint32_t>(header.data()+12);
            if (Read<std::uint32_t>(header.data()+4) != 0x00010003 || !rows_ || rows_ >= 1000000 ||
                32ull + 32ull*rows_ > first || first > physical_) return false;
            logical_ = Read<std::uint64_t>(header.data()+16);
            if (!Virtual(0, header)) return false;
        }
        if (std::memcmp(header.data(), "PSAR", 4) || std::memcmp(header.data()+8, "zlib", 4) ||
            BigEndian(header.data()+16,4) != 30 || BigEndian(header.data()+24,4) != 65536) return false;
        const auto toc = BigEndian(header.data()+12,4), count = BigEndian(header.data()+20,4);
        if (32 + count*30 > toc || toc > logical_ || toc > MaxMember) return false;
        toc_ = toc;
        count_ = count;
        return true;
    }
    bool FindMember(const std::array<unsigned char,16>& hash, Member& member) {
        // PSARC stores its name hashes in TOC order. Search without relying on ordering.
        std::array<unsigned char,30*1024> batch{};
        bool found = false;
        for (std::uint32_t base=0; base<count_;) {
            const auto n = static_cast<unsigned>((std::min)(count_-base, std::uint64_t{1024}));
            if (!Virtual(32ull + 30ull*base, Bytes(batch).first(30*n))) return false;
            for (unsigned i=0; i<n; ++i) {
                const auto* row = batch.data()+30*i;
                if (!std::equal(hash.begin(), hash.end(), row)) continue;
                const auto size = BigEndian(row+20,5);
                if (found || !size || size>MaxMember) return false;
                member = {nullptr,base+i,static_cast<unsigned>(size),0,hash,{}};
                found = true;
            }
            base += n;
        }
        return found;
    }
    bool ReadMember(const std::filesystem::path& path, const Member& member, Bytes out) {
        return Open(path) && ReadMember(member,out);
    }
    bool ReadMember(const Member& member, Bytes out) {
        const auto toc = toc_, blockTable = 32 + count_*30;
        if (member.entry>=count_ || out.empty() || out.size()!=member.size || out.size()>MaxMember) return false;
        std::array<unsigned char,30> entry{};
        if (!Virtual(32ull + 30ull*member.entry, entry) ||
            !std::equal(member.nameHash.begin(), member.nameHash.end(), entry.begin()) ||
            BigEndian(entry.data()+20,5) != member.size) return false;
        const auto at = BigEndian(entry.data()+25,5);
        const auto blocks = (out.size()+65535)/65536;
        const auto zindex = BigEndian(entry.data()+16,4);
        std::vector<unsigned char> lengths(2*blocks);
        if (at < toc || !Fits(toc, blockTable + 2*zindex, lengths.size()) ||
            !Virtual(blockTable + 2*zindex, lengths)) return false;
        // Retail facial members use uncompressed inner PSAR blocks inside the compressed DSAR.
        for (std::size_t i=0; i<blocks; ++i) {
            const auto stored = BigEndian(lengths.data()+2*i,2);
            if (stored && stored != (std::min)(std::size_t{65536}, out.size()-65536*i)) return false;
        }
        return Virtual(at, out);
    }
};
