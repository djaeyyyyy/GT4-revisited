// The enciphered program (program_cipher.h): the cipher against a published Salsa20 vector, the key found in a made-up
// boot program (no game data), then every disc of GT4R_DISC whose CORE.GT4 is enciphered.

#include "test_framework.h"

#include "gt4r/disc/program_cipher.h"

#include <zlib.h>

#include <cstring>

using namespace gt4r;

namespace {

Bytes hex(const char* s) {
    Bytes b;
    for (; s[0] && s[1]; s += 2) b.push_back(u8(std::stoi(std::string(s, 2), nullptr, 16)));
    return b;
}

Bytes deflate_raw(ByteSpan d) {
    Bytes out(compressBound(uLong(d.size())) + 64);
    z_stream z{};
    deflateInit2(&z, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    z.next_in = const_cast<u8*>(d.data()), z.avail_in = uInt(d.size());
    z.next_out = out.data(), z.avail_out = uInt(out.size());
    deflate(&z, Z_FINISH);
    out.resize(z.total_out);
    deflateEnd(&z);
    return out;
}

} // namespace

// eSTREAM's Salsa20/20 128-bit set 1, vector 0: key 80 00..00, nonce 0, the stream's first block.
TEST(salsa20_published_vector) {
    ProgramKey key{};
    key[0] = 0x80;
    const u8 nonce[8] = {};
    Bytes block(64, 0);
    salsa20_xor(key, nonce, 0, block.data(), block.size());
    CHECK(block == hex("4DFA5E481DA23EA09A31022050859936DA52FCEE218005164F267CB65F5CFD7F"
                       "2B4F97E0FF16924A52DF269515110A07F9E460BC65EF95DA58F740B7D1DBB0AA"));
}

// A made-up program packed as the retail CORE, enciphered, its key hidden in a made-up boot program: found and opened.
TEST(program_key_found_in_boot_program) {
    Bytes image(20000);
    for (size_t i = 0; i < image.size(); ++i) image[i] = u8((i * 2654435761u) >> 13);
    const Bytes stream = deflate_raw(image);
    Bytes plain = {0x01, 0x01, 0, 0, 0, 0};
    const u32 size = u32(image.size());
    std::memcpy(plain.data() + 2, &size, 4);
    plain.insert(plain.end(), stream.begin(), stream.end());

    const ProgramKey key = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p'};
    const u8 nonce[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    Bytes core(nonce, nonce + 8);
    Bytes body = plain;
    salsa20_xor(key, nonce, 0, body.data(), body.size());
    core.insert(core.end(), body.begin(), body.end());
    core.insert(core.end(), {0xAA, 0xBB, 0xCC, 0xDD});
    CHECK(!program_is_plain(core));

    Bytes boot(4096);
    for (size_t i = 0; i < boot.size(); ++i) boot[i] = u8(i * 7 + 3);
    for (size_t i = 0; i < 16; ++i) boot[0x9A4 + i] = key[i] ^ 0x55;
    const auto found = find_program_key(boot, core);
    CHECK(found && *found == key);
    if (found) CHECK(decipher_program(core, *found) == plain);
    for (size_t i = 0; i < 16; ++i) boot[0x9A4 + i] = 0;
    CHECK(!find_program_key(boot, core));
}

// Every disc's program unpacks, an enciphered one through its boot program's key.
TEST(enciphered_program_unpacks) {
    if (test::discs().empty()) SKIP("GT4R_DISC not set");
    bool any = false;
    for (const auto& disc : test::discs()) {
        const auto core = disc->find_file("CORE.GT4");
        if (!core || program_is_plain(core->first->read(core->second))) continue;
        any = true;
        const Bytes program = disc->read_program();
        CHECK(program_is_plain(program));
        const auto image = disc->program_image();
        CHECK(image && image->program.size() > 0x100000);
    }
    if (!any) SKIP("no disc with an enciphered program");
}
