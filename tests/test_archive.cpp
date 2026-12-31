// The volume index readers and the image the shared engine reads through, on made-up volumes
// (no game data), then on the discs of GT4R_DISC.

#include "test_framework.h"

#include "base/config.h"
#include "disc/disc.h"
#include "disc/timed_disc.h"
#include "formats/tex1.h"
#include "gt4r/disc/archive_image.h"
#include "gt4r/disc/archive_index.h"

#include <zlib.h>

#include <cstring>
#include <map>

using namespace gt4r;

namespace {

class MemoryReader : public gt3r::Reader {
public:
    explicit MemoryReader(Bytes data) : data_(std::move(data)) {}
    u64 size() const override { return data_.size(); }
    const std::string& path() const override { return path_; }
    void read_at(u64 offset, void* out, size_t len) override {
        if (offset > data_.size() || data_.size() - offset < len) throw FormatError("memory reader: past the end");
        ++reads, bytes += len;
        std::memcpy(out, data_.data() + offset, len);
    }
    using gt3r::Reader::read_at;
    Bytes data_;
    size_t reads = 0, bytes = 0;

private:
    std::string path_ = "memory";
};

void put16(Bytes& b, size_t o, u16 v) { std::memcpy(b.data() + o, &v, 2); }
void put32(Bytes& b, size_t o, u32 v) { std::memcpy(b.data() + o, &v, 4); }

// A raw DEFLATE stream of `d`; `ended` false: without the end marker, as the game's index pages are.
Bytes deflate_raw(ByteSpan d, bool ended = true) {
    Bytes out(compressBound(uLong(d.size())) + 64);
    z_stream zs{};
    deflateInit2(&zs, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    zs.next_in = const_cast<Bytef*>(d.data()), zs.avail_in = uInt(d.size());
    zs.next_out = out.data(), zs.avail_out = uInt(out.size());
    deflate(&zs, ended ? Z_FINISH : Z_SYNC_FLUSH);
    out.resize(out.size() - zs.avail_out);
    deflateEnd(&zs);
    return out;
}

Bytes pack_file(ByteSpan d) {
    Bytes out(8);
    put32(out, 0, ArchiveIndex::kPackedMagic);
    put32(out, 4, u32(0) - u32(d.size()));
    const Bytes z = deflate_raw(d);
    out.insert(out.end(), z.begin(), z.end());
    return out;
}

Bytes pattern(size_t n, u8 seed) {
    Bytes b(n);
    for (size_t i = 0; i < n; ++i) b[i] = u8(seed + i * 7 + (i >> 8));
    return b;
}

// One index page: entries of {parent id, name, value bytes}.
struct Entry {
    u32 parent;
    std::string name;
    Bytes value;
};
Bytes index_page(s16 kind, const std::vector<Entry>& entries) {
    Bytes page(ArchiveIndex::kPage, 0);
    put16(page, 0, u16(kind));
    put16(page, 2, u16(entries.size() * 2));
    put32(page, 4, 0xFFFFFFFF), put32(page, 8, 0xFFFFFFFF);
    size_t at = 0x0C;
    for (size_t k = 0; k < entries.size(); ++k) {
        const Entry& e = entries[k];
        const size_t row = page.size() - 8 * (k + 1);
        put16(page, row, u16(at)), put16(page, row + 2, u16(4 + e.name.size()));
        page[at] = u8(e.parent >> 24), page[at + 1] = u8(e.parent >> 16), page[at + 2] = u8(e.parent >> 8), page[at + 3] = u8(e.parent);
        std::memcpy(page.data() + at + 4, e.name.data(), e.name.size());
        at += 4 + e.name.size();
        put16(page, row + 4, u16(at)), put16(page, row + 6, u16(e.value.size()));
        std::memcpy(page.data() + at, e.value.data(), e.value.size());
        at += e.value.size();
    }
    for (u8& b : page) b ^= 0x55;
    return deflate_raw(page, kind != 0); // (the disc's pages: one in 407 is ended)
}
Bytes folder_value(u32 id) {
    Bytes v(5, 0);
    put32(v, 1, id);
    return v;
}
Bytes file_value(u32 page, u32 size) {
    Bytes v(13, 0);
    v[0] = 1, put32(v, 1, page), put32(v, 5, 1100000000), put32(v, 9, size);
    return v;
}
Bytes packed_value(u32 page, u32 stored, u32 size) {
    Bytes v(17, 0);
    v[0] = 2, put32(v, 1, page), put32(v, 5, 1100000000), put32(v, 9, stored), put32(v, 13, size);
    return v;
}

} // namespace

TEST(paged_index_lists_files) {
    const Bytes plain = pattern(3000, 1), big = pattern(70000, 9);
    const Bytes packed = pack_file(big);
    // A volume: an unused front table's header, the index on page 3, then the files' pages.
    const u64 index_at = 3 * ArchiveIndex::kPage;
    const std::vector<Bytes> pages = {
        index_page(1, {}), // a search page: skipped
        index_page(0, {{0, ".", folder_value(1)}, {1, "crs", folder_value(2)}, {2, "bestline", folder_value(3)},
                       {1, "Top.TXT", file_value(0, u32(plain.size()))}}),
        index_page(0, {{3, "line0001", packed_value(2, u32(packed.size()), u32(big.size()))}, {2, "empty", file_value(0, 0)}}),
    };
    Bytes index(0x40 + 4 * (pages.size() + 1), 0);
    std::vector<u32> ends = {u32(index.size())};
    for (const Bytes& p : pages) index.insert(index.end(), p.begin(), p.end()), ends.push_back(u32(index.size()));
    put32(index, 0, ArchiveIndex::kMagic), put16(index, 4, 1), put16(index, 6, 3);
    put32(index, 8, u32(index.size()));
    const u32 index_pages = u32((index.size() + ArchiveIndex::kPage - 1) / ArchiveIndex::kPage);
    put32(index, 0x0C, index_pages);
    put16(index, 0x10, u16(ArchiveIndex::kPage)), put16(index, 0x12, u16(pages.size()));
    for (size_t i = 0; i < ends.size(); ++i) put32(index, 0x40 + i * 4, ends[i] ^ (0x14AC327Au * u32(i + 1)));
    const u64 data_at = index_at + u64(index_pages) * ArchiveIndex::kPage;
    Bytes vol(data_at + 2 * ArchiveIndex::kPage + packed.size(), 0);
    put32(vol, 0, ArchiveIndex::kMagic), put16(vol, 4, 2), put16(vol, 6, 2); // (an unused front table: no size)
    std::memcpy(vol.data() + index_at, index.data(), index.size());
    std::memcpy(vol.data() + data_at, plain.data(), plain.size());
    std::memcpy(vol.data() + data_at + 2 * ArchiveIndex::kPage, packed.data(), packed.size());

    // The volume sits at an offset of the disc image.
    const u64 base = 0x1800;
    Bytes disc(base, 0xEE);
    disc.insert(disc.end(), vol.begin(), vol.end());
    MemoryReader r(disc);
    CHECK(ArchiveIndex::find(r, base, vol.size()) == index_at);
    r.reads = 0;
    const auto found = ArchiveIndex::read_if_present(r, base, vol.size());
    CHECK(found && found->offset == index_at);
    CHECK(r.reads == 3); // one search block, the header and the index
    const ArchiveIndex ix = ArchiveIndex::read(r, base, vol.size());
    CHECK(ix.offset == index_at && ix.size == index.size() && ix.data_offset == data_at);
    CHECK(ix.folders == 3 && ix.files.size() == 3);
    std::map<std::string, ArchiveFile> by;
    for (const ArchiveFile& f : ix.files) by[f.path] = f;
    CHECK(by.count("Top.TXT") && by["Top.TXT"].size == plain.size() && !by["Top.TXT"].packed && by["Top.TXT"].offset == data_at);
    CHECK(by.count("crs/empty") && by["crs/empty"].size == 0);
    const ArchiveFile& line = by["crs/bestline/line0001"];
    CHECK(line.packed && line.size == big.size() && line.stored_size == packed.size() && line.modified == 1100000000);
    CHECK(unpack_file(r.read_at(base + line.offset, line.stored_size), line.size) == big);

    // A volume without one, and a file past the volume's end.
    CHECK(!ArchiveIndex::find(r, base, index_at));
    CHECK(!ArchiveIndex::read_if_present(r, base, index_at));
    // A short last search block. Only the eight bytes of the header fit.
    const u64 last = ArchiveIndex::kPage + (1u << 20);
    Bytes late(last + 8);
    std::memcpy(late.data() + last, index.data(), 8);
    MemoryReader second(std::move(late));
    CHECK(ArchiveIndex::find(second, 0, last + 8) == last);
    CHECK(second.reads == 2);
    CHECK(!ArchiveIndex::find(second, 0, last + 7));
    bool threw = false;
    try {
        ArchiveIndex::read(r, base, vol.size() - 16);
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(paged_index_found_where_the_program_says) {
    // An index (one empty page of entries) on page 700 of a volume of 1,500 pages.
    constexpr u32 kIndexPage = 700;
    const u64 index_at = u64(kIndexPage) * ArchiveIndex::kPage;
    const Bytes page = index_page(0, {{0, ".", folder_value(1)}, {1, "name", file_value(0, 16)}});
    Bytes index(0x48, 0);
    put32(index, 0, ArchiveIndex::kMagic), put16(index, 4, 1), put16(index, 6, 3);
    put32(index, 8, u32(0x48 + page.size())), put32(index, 0x0C, 1);
    put16(index, 0x10, u16(ArchiveIndex::kPage)), put16(index, 0x12, 1);
    put32(index, 0x40, 0x48 ^ 0x14AC327Au), put32(index, 0x44, u32(0x48 + page.size()) ^ (0x14AC327Au * 2));
    index.insert(index.end(), page.begin(), page.end());
    Bytes vol(1500 * ArchiveIndex::kPage, 0);
    std::memcpy(vol.data() + index_at, index.data(), index.size());
    auto same = [&](const std::optional<ArchiveIndex>& ix) {
        return ix && ix->offset == index_at && ix->size == index.size() && ix->files.size() == 1 && ix->files[0].path == "name" &&
               ix->files[0].offset == index_at + ArchiveIndex::kPage;
    };

    // On the program's page: that page's header and the index, nothing before them.
    MemoryReader r(vol);
    CHECK(same(ArchiveIndex::read_if_present(r, 0, vol.size(), kIndexPage)));
    CHECK(r.reads == 3 && r.bytes == 8 + 0x40 + index.size());
    // A page without a header, or past the volume: the same index by the search.
    for (const u32 wrong : {0u, 1u, kIndexPage - 1, kIndexPage + 1, 1499u, 1500u, 0x7FFFFFFFu, 0xFFFFFFFFu})
        CHECK(same(ArchiveIndex::read_if_present(r, 0, vol.size(), wrong)));
    // A volume that ends inside the header there.
    CHECK(!ArchiveIndex::find(r, 0, index_at + 7, kIndexPage) && ArchiveIndex::find(r, 0, index_at + 8, kIndexPage) == index_at);
    // No index: none, whatever the page.
    MemoryReader none(Bytes(vol.size(), 0));
    CHECK(!ArchiveIndex::read_if_present(none, 0, vol.size(), kIndexPage));
    // A stray header on an earlier page: the index is the one on the page the program reads.
    MemoryReader stray(vol);
    std::memcpy(stray.data_.data() + 5 * ArchiveIndex::kPage, index.data(), 8);
    CHECK(ArchiveIndex::find(stray, 0, vol.size()) == 5 * ArchiveIndex::kPage);
    CHECK(same(ArchiveIndex::read_if_present(stray, 0, vol.size(), kIndexPage)));
    // A damaged index there is an error, as it is for the search.
    MemoryReader damaged(vol);
    put16(damaged.data_, size_t(index_at) + 0x10, 0x400);
    for (const u32 at : {0u, kIndexPage}) {
        bool threw = false;
        try {
            ArchiveIndex::read_if_present(damaged, 0, vol.size(), at);
        } catch (const FormatError&) {
            threw = true;
        }
        CHECK(threw);
    }
}

TEST(program_names_the_index_page) {
    // The release record: the product code twice, the region, the page.
    const std::string code = "SCUS-97328";
    auto program = [&](size_t at, const std::string& region, u32 page) {
        Bytes p(0x400, 0x20);
        std::memset(p.data() + at, 0, 40);
        std::memcpy(p.data() + at, code.data(), code.size()), std::memcpy(p.data() + at + 16, code.data(), code.size());
        std::memcpy(p.data() + at + 32, region.data(), region.size());
        put32(p, at + 36, page);
        return p;
    };
    CHECK(program_index_page(program(0x100, "us", 0x2159), code) == 0x2159u);
    CHECK(program_index_page(program(0x100, "us", 0), code) == 0u);
    CHECK(program_index_page(program(0x400 - 40, "us", 77), code) == 77u); // the program's last bytes
    // Not a record: no region, another product, off a word's boundary, cut short.
    CHECK(!program_index_page(program(0x100, "", 0x2159), code));
    CHECK(!program_index_page(program(0x100, "usa", 0x2159), code));
    CHECK(!program_index_page(program(0x100, "us", 0x2159), "SCUS-97436"));
    CHECK(!program_index_page(program(0x102, "us", 0x2159), code));
    const Bytes whole = program(0x400 - 40, "us", 77);
    CHECK(!program_index_page(ByteSpan(whole).first(whole.size() - 1), code));
    CHECK(!program_index_page({}, code) && !program_index_page(whole, "") && !program_index_page(whole, "SCUS-97328-SPEC-II"));
}

TEST(front_table_fits_its_volume) {
    // A volume of one folder with 40 packed files, a page each, and a plain one.
    constexpr u32 kFiles = 41;
    const Bytes plain = pattern(900, 4), packed = pack_file(plain);
    Bytes vol(0x14 + 8 + 4 * (kFiles + 1) + 16 * kFiles, 0);
    const u32 names = u32(vol.size());
    vol.push_back(u8(~u8('a'))), vol.push_back(0xFF);
    const u32 table = u32(vol.size());
    vol.resize((kFiles + 1) * ArchiveIndex::kPage, 0);
    put32(vol, 0, ArchiveIndex::kMagic), put16(vol, 4, 2), put16(vol, 6, 2), put32(vol, 8, table);
    put32(vol, 0x14, names | 1u << 24), put32(vol, 0x18, kFiles + 1);
    for (u32 i = 0; i < kFiles; ++i) {
        const u32 node = 0x14 + 8 + 4 * (kFiles + 1) + 16 * i;
        put32(vol, 0x20 + 4 * i, node);
        put32(vol, node, names | (i ? 2u << 24 : 0u)), put32(vol, node + 4, i + 1);
        put32(vol, node + 8, u32(plain.size())), put32(vol, node + 12, u32(packed.size()));
        const Bytes& stored = i ? packed : plain;
        std::memcpy(vol.data() + (i + 1) * ArchiveIndex::kPage, stored.data(), stored.size());
    }
    auto fits = [](const Bytes& v) {
        MemoryReader r(v);
        return front_table_fits(r, 0, v.size());
    };
    MemoryReader listed(vol);
    CHECK(read_front_table(listed, 0, vol.size()).size() == kFiles);
    CHECK(fits(vol));
    // Files that are not where it says, of another size, or past the end; no table.
    Bytes bad = vol;
    for (u32 i = 5; i < kFiles; ++i) put32(bad, (i + 1) * ArchiveIndex::kPage, 0);
    CHECK(!fits(bad));
    bad = vol;
    for (u32 i = 1; i < kFiles; ++i) put32(bad, (i + 1) * ArchiveIndex::kPage + 4, 12);
    CHECK(!fits(bad));
    CHECK(!fits(Bytes(vol.begin(), vol.end() - ArchiveIndex::kPage)));
    bad = vol, put32(bad, 0, 0);
    CHECK(!fits(bad));
    CHECK(!fits(Bytes(8, 0)));
}

TEST(image_presents_files_plain) {
    // A disc with three files' stored bytes; the image presents them as one plain volume.
    const Bytes a = pattern(5000, 3), b = pattern(100000, 5), c = pattern(1, 7);
    const Bytes b_packed = pack_file(b);
    Bytes disc(0x300, 0xAA);
    std::vector<ImageFile> files;
    auto add = [&](const std::string& path, const Bytes& stored, u32 size, bool packed) {
        files.push_back({path, disc.size(), size, u32(stored.size()), packed, 0});
        disc.insert(disc.end(), stored.begin(), stored.end());
        disc.resize(disc.size() + 37, 0xBB);
    };
    add("projects/arcade/US/CarRoot.gpb", a, u32(a.size()), false);
    add("crs/akasaka", b_packed, u32(b.size()), true);
    add("crs/none", {}, 0, false);
    add("photo/000.JPG", c, 1, false);
    gt3r::TimedDisc r(std::make_unique<MemoryReader>(disc));
    ArchiveImage image(r, files);
    CHECK(image.size() % ArchiveImage::kSector == 0);

    // Its table reads back as the same files, every one plain.
    const std::vector<ArchiveFile> listed = read_front_table(image, 0, image.size());
    CHECK(listed.size() == files.size());
    std::map<std::string, ArchiveFile> by;
    for (const ArchiveFile& f : listed) by[f.path] = f;
    const u64 before = gt3r::hitch::work.disc_reads;
    for (const ImageFile& f : files) {
        CHECK(by.count(f.path) && by[f.path].size == f.size && !by[f.path].packed);
        if (f.path == "crs/akasaka") CHECK(image.read_at(by[f.path].offset, f.size) == b);
        if (f.path == "projects/arcade/US/CarRoot.gpb") CHECK(image.read_at(by[f.path].offset, f.size) == a);
    }
    // Reads across a file's end give the padding as zeros, then the next file.
    const u64 at = by["crs/akasaka"].offset;
    const Bytes tail = image.read_at(at + b.size() - 4, 4 + 16);
    // Only the plain file and the packed cache miss reach the disc.
    CHECK(gt3r::hitch::work.disc_reads == before + 2);
    CHECK(std::memcmp(tail.data(), b.data() + b.size() - 4, 4) == 0);
    for (size_t i = 4; i < tail.size(); ++i) CHECK(tail[i] == 0);
    const Bytes whole = image.read_at(0, size_t(image.size()));
    CHECK(std::memcmp(whole.data() + by["photo/000.JPG"].offset, c.data(), 1) == 0);
    CHECK(std::memcmp(whole.data() + at, b.data(), b.size()) == 0);

    // The shared engine's volume over it: paths as stored, contents, ranges, folders.
    gt3r::Volume vol(image, 0, image.size());
    CHECK(vol.entries().size() == files.size());
    const gt3r::Volume::Entry* e = vol.find("crs/akasaka");
    CHECK(e && !e->compressed && vol.read(*e) == b);
    Bytes part(1000);
    vol.read_range(*e, 65000, part.data(), part.size());
    CHECK(std::memcmp(part.data(), b.data() + 65000, part.size()) == 0);
    CHECK(vol.find("projects/arcade/US/CarRoot.gpb") && vol.read(*vol.find("projects/arcade/US/CarRoot.gpb")) == a);
    CHECK(vol.find("crs/none") && vol.read(*vol.find("crs/none")).empty());
    const std::vector<std::string> top = vol.list_dir("");
    CHECK(top == (std::vector<std::string>{"crs/", "photo/", "projects/"}));
    CHECK(vol.list_dir("crs") == (std::vector<std::string>{"akasaka", "none"}));
}

TEST(disc_files_read_whole) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        const DiscInfo& info = disc->info();
        std::printf("  %s %s: %zu files, files %s\n", info.serial.c_str(), game_name(info.game), disc->files().size(), info.digest.c_str());
        CHECK(info.problem.empty());
        CHECK(!disc->files().empty() && disc->volume().entries().size() == disc->files().size());
        CHECK(!disc->file("missing-file-for-this-test"));
        // Every packed file starts as a packed file does and says its size.
        size_t packed = 0, bad = 0;
        for (const ImageFile& f : disc->files()) {
            CHECK(disc->file(f.path) == &f);
            if (!f.packed) continue;
            ++packed;
            ImageFile head = f;
            head.stored_size = 8;
            const Bytes h = disc->read_stored(head);
            if (rd32(h, 0) != ArchiveIndex::kPackedMagic || u32(0) - rd32(h, 4) != f.size) ++bad;
        }
        CHECK(packed > 0 && bad == 0);
        // Every standalone texture set under advertise/ and race/ decodes through the volume.
        size_t sets = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 10, "advertise/") != 0 && e.path.compare(0, 5, "race/") != 0) continue;
            const Bytes data = disc->volume().read(e);
            CHECK(data.size() == e.size);
            for (size_t off : gt3r::find_tex1_sets(data)) {
                gt3r::Tex1::parse(ByteSpan(data).subspan(off));
                ++sets;
            }
        }
        CHECK(sets > 0);
        // The program unpacks.
        CHECK(disc->read_program().size() > 1000000);
    }
}

// Every disc's index is on its program's page, the first page with one, and opening the disc does not search for it.
TEST(disc_index_is_on_the_programs_page) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    class DiscReader : public gt3r::Reader {
    public:
        explicit DiscReader(Disc& disc) : disc_(disc) {}
        u64 size() const override { return ~0ull; }
        const std::string& path() const override { return path_; }
        void read_at(u64 offset, void* out, size_t len) override {
            const Bytes b = disc_.read_stored(ImageFile{"", offset, u32(len), u32(len), false, 0});
            std::memcpy(out, b.data(), len);
        }

    private:
        Disc& disc_;
        std::string path_ = "disc";
    };
    for (const auto& disc : test::discs()) {
        const DiscInfo& info = disc->info();
        DiscReader r(*disc);
        const auto page = program_index_page(disc->program_image()->program, gt3r::short_serial(info.serial));
        std::printf("  %s: page %d\n", info.serial.c_str(), page ? int(*page) : -1);
        CHECK(page);
        for (const VolumeInfo& v : disc->volumes()) {
            const std::optional<u64> searched = ArchiveIndex::find(r, v.offset, v.size);
            CHECK(v.paged == searched.has_value());
            CHECK(page && u64(*page) * ArchiveIndex::kPage == searched.value_or(0));
            CHECK(front_table_fits(r, v.offset, v.size) == !v.paged);
        }
    }
    const std::string paths = std::getenv("GT4R_DISC");
    for (const std::string_view path : gt3r::split(paths, ';')) {
        if (path.empty()) continue;
        const u64 before = gt3r::hitch::work.disc_reads;
        const auto disc = Disc::open(std::string(path));
        const u64 reads = gt3r::hitch::work.disc_reads - before;
        std::printf("  %s: %llu reads\n", disc->info().serial.c_str(), (unsigned long long)reads);
        CHECK(reads < 40); // (a search takes 17 in each of a disc's volumes, 64 in one without an index)
    }
}

TEST(known_discs_are_recognised) {
    bool matched = false;
    for (const auto& disc : test::discs()) {
        const DiscInfo& info = disc->info();
        if (info.serial == "SCUS_973.28") {
            matched = true;
            CHECK(info.game == Game::GT4 && info.verified);
            CHECK(disc->volumes().size() == 2 && disc->volumes()[0].paged && disc->volumes()[1].paged);
            CHECK(disc->files().size() == 18419); // 18,352 in GT4.VOL and the 67 movies of GT4L1.VOL
            CHECK(disc->volume().find("mpeg/main/start_game.pss") && disc->volume().find("projects/GT4Application.adc"));
        } else if (info.serial == "SCUS_974.36") {
            matched = true;
            CHECK(info.game == Game::GT4 && info.verified);
            CHECK(disc->volumes().size() == 1 && disc->volumes()[0].paged && disc->files().size() == (test::spec_ii(*disc) ? 26891 : 19340));
            // Its sound at the retail paths (release_layout.h).
            CHECK(disc->volume().find("sound/gt4se.inf") && disc->volume().find("sound/engine/00001") && disc->volume().find("bgm/us/ads.inf"));
            CHECK(disc->volume().find("music/us/mid.inf") && !disc->volume().find("sound_gt/sound/gt4sys.ins") && !disc->volume().find("carsound/engine/00001"));
        } else if (info.serial == "SCPS_150.55") {
            matched = true;
            CHECK(info.game == Game::Prologue && info.verified);
            CHECK(disc->volumes().size() == 1 && !disc->volumes()[0].paged);
            CHECK(disc->files().size() == 2592);
        }
    }
    if (!matched) SKIP("set GT4R_DISC to the US, online public test or Prologue disc");
}
