// The test runner. Tests live in tests/*.cpp and register with TEST(); GT4R_DISC also runs the ones that need a disc.
//
//   gt4r_tests [-j N|auto] [--shard K/N] [--list] [name...]
//
// A name is a substring of the tests' names: with several, a test runs when its name holds any of them; with none, every
// test runs. -j N runs them in N processes at a time (-j auto: one per processor), each on a batch of the tests, and
// prints each batch's lines as it ends, then the summary of them all. --shard K/N runs only the K-th of N shares of the
// tests (every N-th, from the K-th), to split a run between machines or jobs. --list prints the names that would run.

#include "test_framework.h"

#include "gt4r/sim/program.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#if defined(_WIN32)
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace gt4r::test {

std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

int& failures() {
    static int n = 0;
    return n;
}

std::string fresh_dir(const char* name) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir.string();
}

std::filesystem::path fresh(const char* name) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

const std::vector<std::unique_ptr<Disc>>& discs() {
    static std::vector<std::unique_ptr<Disc>> list;
    static bool opened = false;
    if (opened) return list;
    opened = true;
    const char* env = std::getenv("GT4R_DISC");
    std::string all = env ? env : "";
    for (size_t at = 0; at <= all.size();) {
        size_t end = all.find(';', at);
        if (end == std::string::npos) end = all.size();
        const std::string path = all.substr(at, end - at);
        at = end + 1;
        if (path.empty()) continue;
        try {
            list.push_back(Disc::open(path));
        } catch (const std::exception& e) {
            std::printf("  FAIL GT4R_DISC %s: %s\n", path.c_str(), e.what());
            ++failures();
        }
    }
    return list;
}

const std::vector<Disc*>& reference_discs() {
    static std::vector<Disc*> list;
    static bool made = false;
    if (made) return list;
    made = true;
    for (const std::unique_ptr<Disc>& d : discs())
        if (d->info().game != Game::GT4 || d->info().serial == "SCUS_973.28") list.push_back(d.get());
    return list;
}

Disc* known_gt4_disc() {
    for (Disc* d : reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

Disc* last_known_gt4_disc() {
    Disc* disc = nullptr;
    for (Disc* d : reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    return disc;
}

} // namespace gt4r::test

namespace {

namespace fs = std::filesystem;

struct Options {
    std::vector<std::string> names; // substrings; empty: every test
    std::vector<size_t> picked;     // --tests i,j,...: these tests of the registry (a -j run's worker processes)
    int shard = 1, shards = 1;      // --shard K/N
    int jobs = 1;                   // -j N
    bool list = false;
};

void usage(const char* why) {
    std::fprintf(stderr, "%s\nusage: gt4r_tests [-j N|auto] [--shard K/N] [--list] [name...]\n", why);
}

// The options, or a usage message and false.
bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-j" || a == "--jobs") {
            if (++i >= argc) return usage("-j needs a number or auto"), false;
            const std::string v = argv[i];
            o.jobs = v == "auto" ? int(std::thread::hardware_concurrency()) : std::atoi(v.c_str());
            if (o.jobs < 1) {
                if (v != "auto") return usage("-j needs a number from 1 or auto"), false;
                o.jobs = 1;
            }
        } else if (a == "--shard") {
            if (++i >= argc || std::sscanf(argv[i], "%d/%d", &o.shard, &o.shards) != 2 || o.shards < 1 || o.shard < 1 ||
                o.shard > o.shards)
                return usage("--shard needs K/N, 1 <= K <= N"), false;
        } else if (a == "--tests") {
            if (++i >= argc) return usage("--tests needs registry indices"), false;
            for (const char* p = argv[i]; *p;) {
                char* end = nullptr;
                const unsigned long v = std::strtoul(p, &end, 10);
                if (end == p || v >= gt4r::test::registry().size()) return usage("--tests: bad index"), false;
                o.picked.push_back(size_t(v));
                p = *end == ',' ? end + 1 : end;
            }
        } else if (a == "--list") {
            o.list = true;
        } else if (a == "-h" || a == "--help") {
            return usage("Runs the unit tests (GT4R_DISC: also the disc tests)."), false;
        } else if (!a.empty() && a[0] == '-') {
            return usage(("unknown option " + a).c_str()), false;
        } else {
            o.names.push_back(a);
        }
    }
    return true;
}

// The registry indices of the tests these options run, in the registry's order: those whose names match, then this
// shard's share of them.
std::vector<size_t> chosen(const Options& o) {
    if (!o.picked.empty()) return o.picked;
    const std::vector<gt4r::test::TestCase>& reg = gt4r::test::registry();
    std::vector<size_t> all, mine;
    for (size_t i = 0; i < reg.size(); ++i) {
        bool match = o.names.empty();
        for (const std::string& n : o.names) match = match || std::strstr(reg[i].name, n.c_str());
        if (match) all.push_back(i);
    }
    for (size_t i = size_t(o.shard - 1); i < all.size(); i += size_t(o.shards)) mine.push_back(all[i]);
    return mine;
}

std::string in_quotes(const std::string& s) { return "\"" + s + "\""; }

// Runs `cmd` and returns its output (stdout and stderr) and exit status.
std::string run_command(std::string cmd, int& status) {
    cmd += " 2>&1";
#ifdef _WIN32
    cmd = in_quotes(cmd); // (cmd.exe /c takes away the first and last quote)
    FILE* pipe = _popen(cmd.c_str(), "rb");
#else
    FILE* pipe = popen(cmd.c_str(), "r"); // (not system(): macOS runs one system() at a time)
#endif
    std::string text;
    status = -1;
    if (!pipe) return text;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, pipe)) > 0;) text.append(buf, n);
#ifdef _WIN32
    status = _pclose(pipe);
#else
    const int st = pclose(pipe);
    status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
#endif
    return text;
}

// A crashed worker can leave only timestamped log lines. Accept the entire summary or none of its numbers.
bool batch_summary(std::string_view line, size_t count, int& ran, int& skipped, int& failed) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    auto field = [&](int& n, std::string_view suffix) {
        auto [end, error] = std::from_chars(line.data(), line.data() + line.size(), n);
        if (error != std::errc{} || n < 0) return false;
        line.remove_prefix(size_t(end - line.data()));
        if (!line.starts_with(suffix)) return false;
        line.remove_prefix(suffix.size());
        return true;
    };
    int r, s, f;
    if (!field(r, " run, ") || !field(s, " skipped, ") || !field(f, " failed checks") || !line.empty() || size_t(r) + size_t(s) != count)
        return false;
    ran = r, skipped = s, failed = f;
    return true;
}

TEST(test_runner_batch_summary) {
    int ran = 0, skipped = 0, failed = 0;
    CHECK(!batch_summary("2026-12-21 16:37:17.302 gt4r_tests", 3, ran, skipped, failed));
    CHECK(!batch_summary("2 run, 1 skipped, 0", 3, ran, skipped, failed));
    CHECK(!batch_summary("2 run, 1 skipped, 0 failed checks", 4, ran, skipped, failed));
    CHECK(ran == 0 && skipped == 0 && failed == 0);
    CHECK(batch_summary("2 run, 1 skipped, 5 failed checks\r", 3, ran, skipped, failed));
    CHECK(ran == 2 && skipped == 1 && failed == 5);
}

// Each new process has to open its own discs. Keep up to four tests together even near the end,
// but leave at least two batches per worker for a small selection when there are enough tests.
constexpr size_t batch_size(size_t total, size_t left, size_t jobs) {
    const size_t minimum = std::clamp<size_t>(total / jobs / 2, 1, 4);
    return std::min(left, std::clamp<size_t>(left / jobs / 4, minimum, 16));
}
static_assert(batch_size(4, 4, 4) == 1 && batch_size(70, 70, 10) == 3);
static_assert(batch_size(1290, 1290, 4) == 16 && batch_size(1290, 10, 4) == 4 && batch_size(1290, 2, 4) == 2);

// -j: the tests run in `jobs` processes at a time, each a run of this program on a batch of them (--tests). Each worker
// takes the next batch as its process ends, the batches shrinking toward the end (a share of what is left), so a long test
// holds up only its own worker. The batches are of a shuffled order (always the same one): a file's tests are neighbors
// in the registry, and its slow ones (the program comparisons, the recorded races) would share a batch. A batch's lines
// are printed as its process ends (so not in the registry's order), then the summary of them all.
int run_parallel(const char* self, std::vector<size_t> tests, int jobs) {
    std::shuffle(tests.begin(), tests.end(), std::mt19937(12345));
    std::error_code ec;
    std::string program = self;
    if (program.find_first_of("/\\") != std::string::npos) program = fs::absolute(program, ec).string();
    std::mutex mu; // the queue, the totals and stdout
    size_t next = 0;
    int ran = 0, skipped = 0, failed = 0;
    std::vector<std::thread> workers;
    for (int w = 0; w < jobs; ++w) {
        workers.emplace_back([&] {
            for (;;) {
                std::string list;
                size_t first = 0, count = 0;
                {
                    std::lock_guard<std::mutex> lock(mu);
                    if (next >= tests.size()) return;
                    count = batch_size(tests.size(), tests.size() - next, size_t(jobs));
                    first = next;
                    next += count;
                }
                for (size_t i = first; i < first + count; ++i) list += (list.empty() ? "" : ",") + std::to_string(tests[i]);
                int status = 0;
                const std::string text = run_command(in_quotes(program) + " --tests " + list, status);
                // The batch's summary: its last summary line (lines printed as the process exits may follow it).
                int r = 0, s = 0, f = 0;
                bool summary = false;
                size_t at = 0, len = 0;
                for (size_t end = text.size(); end > 0 && !summary;) {
                    const size_t nl = text.rfind('\n', end - 1);
                    const size_t start = nl == std::string::npos ? 0 : nl + 1;
                    summary = batch_summary(std::string_view(text).substr(start, end - start), count, r, s, f);
                    if (summary) at = start, len = end - start;
                    end = nl == std::string::npos ? 0 : nl;
                }
                std::lock_guard<std::mutex> lock(mu);
                // (each batch's own summary line left out: the last line is the whole run's)
                const std::string shown = summary ? text.substr(0, at) + text.substr(std::min(text.size(), at + len + 1)) : text;
                std::fwrite(shown.data(), 1, shown.size(), stdout);
                if (!summary) {
                    std::printf("FAIL a batch of %zu tests (from %s) ended without its summary (exit status %d)\n", count,
                                gt4r::test::registry()[tests[first]].name, status);
                    f = 1;
                } else if (status != 0 && f == 0) {
                    std::printf("FAIL a batch of %zu tests (from %s): exit status %d\n", count,
                                gt4r::test::registry()[tests[first]].name, status);
                    f = 1;
                }
                ran += r;
                skipped += s;
                failed += f;
                std::fflush(stdout);
            }
        });
    }
    for (std::thread& t : workers) t.join();
    std::printf("%d run, %d skipped, %d failed checks\n", ran, skipped, failed);
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    using namespace gt4r::test;
    Options opt;
    if (!parse(argc, argv, opt)) return 2;
    // A line per test even into a pipe (a -j run's batches, CI). MSVC has no line buffering (_IOLBF means full buffering
    // there, and a size of 0 aborts), so Windows writes unbuffered.
#if defined(_WIN32)
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
    std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
#endif
    const std::vector<size_t> tests = chosen(opt);
    if (opt.list) {
        for (size_t i : tests) std::printf("%s\n", registry()[i].name);
        return 0;
    }
    // The tests' folders (temp_directory_path() / "gt4r-...") under a folder of this run's own, so
    // two runs at once (two worktrees' suites) never share one; taken away at the end.
    namespace fs = std::filesystem;
    std::error_code ec;
#if defined(_WIN32)
    const fs::path own = fs::temp_directory_path(ec) / ("gt4r-tests-" + std::to_string(_getpid()));
#else
    const fs::path own = fs::temp_directory_path(ec) / ("gt4r-tests-" + std::to_string(getpid()));
#endif
    const bool made = !ec && fs::create_directories(own, ec) && !ec;
    if (made) {
#if defined(_WIN32)
        _putenv_s("TMP", own.string().c_str()), _putenv_s("TEMP", own.string().c_str());
#else
        setenv("TMPDIR", own.c_str(), 1);
#endif
    }
    if (const int jobs = std::min(opt.jobs, int(tests.size())); jobs > 1) {
        const int rc = run_parallel(argv[0], tests, jobs);
        if (made) fs::remove_all(own, ec);
        return rc;
    }
    int ran = 0, skipped = 0;
    for (size_t i : tests) {
        const TestCase& t = registry()[i];
        const int before = failures();
        try {
            t.fn();
            ++ran;
            std::printf("%s %s\n", failures() == before ? "ok  " : "FAIL", t.name);
        } catch (const Skip& s) {
            ++skipped;
            std::printf("skip %s (%s)\n", t.name, s.reason);
        } catch (const std::exception& e) {
            ++ran;
            ++failures();
            std::printf("FAIL %s: %s\n", t.name, e.what());
        }
    }
    std::printf("%d run, %d skipped, %d failed checks\n", ran, skipped, failures());
    if (made) fs::remove_all(own, ec);
    return failures() ? 1 : 0;
}
