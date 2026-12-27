// gt4tool script-coverage: which of a disc's script functions ran, from the marks GT4R_VM_COVERAGE=<file> collects
// (script::Coverage), and against another disc which of them are new or changed.
//
//   gt4tool script-coverage <disc> <marks file> [base=<disc>] [all] [path.adc ...]
//
// Without paths: every script of the disc that differs from the base disc's (every script without a base). Each function
// is compared with the base disc's function of the same name, leaving out what only the compiler changes: line numbers,
// variable slots, the block's slot and stack counts. Printed per function: new, changed or same (same only with `all`), the
// instructions run of all, for a changed one also of those that differ from the base's, and the source lines of the
// instructions never run (for a changed function, of the differing ones).

#include "gt4r/disc/disc.h"
#include "gt4r/script/adc.h"
#include "gt4r/script/vm.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace gt4r::tool {

namespace {

using script::Code;
using script::Coverage;
using script::Instruction;
using script::Op;

// An instruction as the source gives it: no line, no variable slot.
std::string normal(const Instruction& in) {
    std::string s = script::op_name(in.op);
    const bool slot = in.op == Op::VariablePush || in.op == Op::VariableEval || in.op == Op::LocalDefine;
    if (!slot) s += " " + std::to_string(in.value);
    char b[32];
    std::snprintf(b, sizeof b, " %g", double(in.number));
    s += b;
    for (const std::string& x : in.symbols) s += " " + x;
    s += " |" + in.text;
    if (in.body) {
        s += " (";
        for (const std::string& p : in.body->parameters) s += p + ",";
        s += ")";
    }
    return s;
}

// For each instruction of `b`: whether it has a match in `a` (a longest common subsequence of the normal forms).
std::vector<u8> matched(const Code& a, const Code& b) {
    const size_t n = a.instructions.size(), m = b.instructions.size();
    std::vector<std::string> x(n), y(m);
    for (size_t i = 0; i < n; ++i) x[i] = normal(a.instructions[i]);
    for (size_t j = 0; j < m; ++j) y[j] = normal(b.instructions[j]);
    std::vector<std::vector<u32>> t(n + 1, std::vector<u32>(m + 1, 0));
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;) t[i][j] = x[i] == y[j] ? t[i + 1][j + 1] + 1 : std::max(t[i + 1][j], t[i][j + 1]);
    std::vector<u8> out(m, 0);
    for (size_t i = 0, j = 0; i < n && j < m;) {
        if (x[i] == y[j]) out[j] = 1, ++i, ++j;
        else if (t[i + 1][j] >= t[i][j + 1]) ++i;
        else ++j;
    }
    return out;
}

bool same(const Code& a, const Code& b) {
    if (a.parameters != b.parameters || a.instructions.size() != b.instructions.size()) return false;
    for (size_t i = 0; i < a.instructions.size(); ++i)
        if (normal(a.instructions[i]) != normal(b.instructions[i])) return false;
    return true;
}

std::string line_ranges(std::set<u32> lines) {
    std::string out;
    for (auto it = lines.begin(); it != lines.end();) {
        const u32 from = *it;
        u32 to = from;
        while (++it != lines.end() && *it <= to + 1) to = *it;
        out += (out.empty() ? "" : ",") + std::to_string(from) + (to != from ? "-" + std::to_string(to) : "");
    }
    return out;
}

struct Parsed {
    Bytes data;
    std::shared_ptr<Code> code;
    std::map<std::string, const Code*> functions;
    std::vector<std::string> order;
};

std::unique_ptr<Parsed> parse(Disc& disc, const std::string& path) {
    const gt3r::Volume::Entry* e = disc.volume().find(path);
    if (!e) return nullptr;
    auto p = std::make_unique<Parsed>();
    p->data = disc.volume().read(*e);
    const int v = script::Script::version_of(p->data);
    if (v != 5 && v != 7) return nullptr;
    p->code = std::make_shared<Code>(script::Script::parse(p->data).code);
    Coverage::walk(*p->code, [&](const std::string& name, const Code& c) {
        p->functions[name] = &c;
        p->order.push_back(name);
    });
    return p;
}

} // namespace

int cmd_script_coverage(Disc& disc, const std::vector<std::string>& args) {
    if (args.empty()) {
        std::fprintf(stderr, "usage: gt4tool script-coverage <disc> <marks file> [base=<disc>] [all] [path.adc ...]\n");
        return 1;
    }
    Coverage marks;
    if (!marks.read(args[0])) {
        std::fprintf(stderr, "error: cannot read %s\n", args[0].c_str());
        return 1;
    }
    // The marks by the contents' hash: the path a script was asked for by can differ from the disc's.
    std::map<std::string, const std::map<std::string, std::vector<u8>>*> by_hash;
    for (const auto& [file, functions] : marks.files)
        if (const size_t at = file.rfind('@'); at != std::string::npos) by_hash[file.substr(at + 1)] = &functions;
    std::unique_ptr<Disc> base;
    bool all = false;
    std::vector<std::string> paths;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i].rfind("base=", 0) == 0) base = Disc::open(args[i].substr(5));
        else if (args[i] == "all") all = true;
        else paths.push_back(args[i]);
    }
    if (paths.empty())
        for (const gt3r::Volume::Entry& e : disc.volume().entries()) {
            if (e.path.size() < 4 || e.path.compare(e.path.size() - 4, 4, ".adc") != 0) continue;
            if (base) {
                const gt3r::Volume::Entry* b = base->volume().find(e.path);
                if (b && base->volume().read(*b) == disc.volume().read(e)) continue;
            }
            paths.push_back(e.path);
        }
    size_t total_new = 0, total_changed = 0, never = 0, partly = 0;
    for (const std::string& path : paths) {
        std::unique_ptr<Parsed> ours;
        try {
            ours = parse(disc, path);
        } catch (const std::exception& e) {
            std::printf("%s: %s\n", path.c_str(), e.what());
            continue;
        }
        if (!ours) continue;
        std::unique_ptr<Parsed> theirs;
        if (base) try {
                theirs = parse(*base, path);
            } catch (const std::exception&) {
            }
        const std::string hash = Coverage::file_key("", ours->data).substr(1);
        const auto found = by_hash.find(hash);
        const auto* ran = found != by_hash.end() ? found->second : nullptr;
        size_t n_new = 0, n_changed = 0;
        std::string body;
        for (const std::string& name : ours->order) {
            const Code& c = *ours->functions[name];
            const Code* old = nullptr;
            if (theirs)
                if (const auto it = theirs->functions.find(name); it != theirs->functions.end()) old = it->second;
            const bool is_new = base && !old;
            const bool is_changed = old && !same(*old, c);
            if (!is_new && !is_changed && !all) continue;
            (is_new ? n_new : n_changed) += is_new || is_changed;
            std::vector<u8> marks_of(c.instructions.size(), 0);
            if (ran)
                if (const auto it = ran->find(name); it != ran->end() && it->second.size() == marks_of.size()) marks_of = it->second;
            const std::vector<u8> kept = is_changed ? matched(*old, c) : std::vector<u8>(c.instructions.size(), 0);
            size_t run = 0, differing = 0, differing_run = 0;
            std::set<u32> lines;
            for (size_t i = 0; i < c.instructions.size(); ++i) {
                run += marks_of[i];
                const bool differs = !kept[i];
                differing += differs, differing_run += differs && marks_of[i];
                // Lines a block's own bookkeeping holds (a function's definition, the source's name) are left out.
                const Op op = c.instructions[i].op;
                if (!marks_of[i] && differs && c.instructions[i].line && op != Op::SourceFile && op != Op::FunctionDefine && op != Op::MethodDefine)
                    lines.insert(c.instructions[i].line);
            }
            if (!run) ++never;
            else if (!lines.empty()) ++partly;
            char b[160];
            std::snprintf(b, sizeof b, "  %-7s %5zu/%-5zu", is_new ? "new" : is_changed ? "changed" : "same", run, c.instructions.size());
            body += b;
            if (is_changed) {
                std::snprintf(b, sizeof b, " differing %4zu/%-4zu", differing_run, differing);
                body += b;
            } else {
                body += std::string(20, ' ');
            }
            body += " " + name;
            if (run && !lines.empty()) body += "  not run: " + line_ranges(lines);
            body += "\n";
        }
        total_new += n_new, total_changed += n_changed;
        std::printf("%s: %zu new, %zu changed%s\n%s", path.c_str(), n_new, n_changed, ran ? "" : " (no marks)", body.c_str());
    }
    std::printf("%zu new, %zu changed; never run %zu, partly run %zu\n", total_new, total_changed, never, partly);
    return 0;
}

} // namespace gt4r::tool
