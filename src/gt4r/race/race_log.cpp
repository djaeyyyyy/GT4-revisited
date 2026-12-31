#include "gt4r/race/race_log.h"

#include <cstring>

namespace gt4r::race {

namespace {

u32 bits_of(float v) {
    u32 x;
    std::memcpy(&x, &v, 4);
    return x;
}

// The same input, bit for bit (a NaN steering command equal to itself), with the same pad frame.
bool same(const CarInput& a, const PadRecord& pa, const CarInput& b) {
    if (bits_of(a.steer) != bits_of(b.steer) || bits_of(a.throttle) != bits_of(b.throttle) || bits_of(a.brake) != bits_of(b.brake) ||
        bits_of(a.steer_angle) != bits_of(b.steer_angle))
        return false;
    if (a.handbrake != b.handbrake || a.shift_up != b.shift_up || a.shift_down != b.shift_down || a.reverse != b.reverse ||
        a.computer != b.computer || a.shift_lock != b.shift_lock || a.control != b.control)
        return false;
    if ((a.pad != nullptr) != (b.pad != nullptr)) return false;
    return !b.pad || pa.bytes == b.pad->bytes;
}

constexpr u8 kHandbrake = 1, kShiftUp = 2, kShiftDown = 4, kReverse = 8, kComputer = 16, kPad = 32;

} // namespace

void ByteWriter::f(float v) { u32v(bits_of(v)); }

void ByteReader::need(size_t n) const {
    if (at + n > d.size()) throw FormatError("race log: the bytes end early");
}
u8 ByteReader::u8v() {
    need(1);
    return d[at++];
}
u16 ByteReader::u16v() {
    need(2);
    const u16 v = u16(d[at] | d[at + 1] << 8);
    at += 2;
    return v;
}
u32 ByteReader::u32v() {
    need(4);
    const u32 v = rd32(d, at);
    at += 4;
    return v;
}
float ByteReader::f() {
    const u32 x = u32v();
    float v;
    std::memcpy(&v, &x, 4);
    return v;
}
ByteSpan ByteReader::bytes(size_t n) {
    need(n);
    const ByteSpan s = d.subspan(at, n);
    at += n;
    return s;
}
std::string ByteReader::str(size_t limit) {
    const u32 n = u32v();
    if (n > limit) throw FormatError("race log: a text too long");
    const ByteSpan s = bytes(n);
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

void LogWriter::op(LogOp kind, const ByteWriter& payload) {
    if (payload.b.size() > 0xFFFF) throw FormatError("race log: an operation too large");
    log_.u8v(u8(kind));
    log_.u16v(u16(payload.b.size()));
    log_.bytes(payload.b);
}

void LogWriter::step(std::span<const CarInput> inputs, bool hold, bool player_by_computer, u32 hold_left) {
    if (inputs.size() > 32) throw FormatError("race log: more than 32 cars");
    if (last_.size() < inputs.size()) last_.resize(inputs.size());
    u32 changed = 0;
    for (size_t i = 0; i < inputs.size(); ++i)
        if (!same(last_[i].first, last_[i].second, inputs[i])) changed |= 1u << i;
    ByteWriter& p = step_payload_;
    p.b.clear();
    p.u8v(u8((hold ? 1 : 0) | (player_by_computer ? 2 : 0)));
    p.u32v(hold_left);
    p.u8v(u8(inputs.size()));
    p.u32v(changed);
    for (size_t i = 0; i < inputs.size(); ++i) {
        if (!(changed >> i & 1)) continue;
        const CarInput& in = inputs[i];
        p.f(in.steer), p.f(in.throttle), p.f(in.brake), p.f(in.steer_angle);
        p.u8v(u8((in.handbrake ? kHandbrake : 0) | (in.shift_up ? kShiftUp : 0) | (in.shift_down ? kShiftDown : 0) | (in.reverse ? kReverse : 0) |
                 (in.computer ? kComputer : 0) | (in.pad ? kPad : 0)));
        p.u8v(in.shift_lock), p.u8v(in.control);
        if (in.pad) p.bytes(in.pad->bytes);
        last_[i].first = in;
        last_[i].first.pad = in.pad ? &last_[i].second : nullptr;
        if (in.pad) last_[i].second = *in.pad;
    }
    op(LogOp::Step, p);
    ++steps_;
}

LogOp LogReader::next(ByteReader& payload) {
    const u8 kind = r_.u8v();
    if (kind < u8(LogOp::Step) || kind > u8(LogOp::SetGearbox)) throw FormatError("race log: an operation not known");
    const u16 n = r_.u16v();
    payload = ByteReader{r_.bytes(n)};
    return LogOp(kind);
}

LogSweep sweep_log(ByteSpan log) {
    LogSweep out;
    LogReader reader(log);
    const LoggedStep* last = nullptr;
    while (!reader.done()) {
        ByteReader p;
        const LogOp op = reader.next(p);
        if (op == LogOp::Step) {
            last = &reader.step(p);
            if (!p.done()) throw FormatError("race log: a step's bytes overlong");
            ++out.steps;
            continue;
        }
        if (op == LogOp::SetPlayer || op == LogOp::SetEquipment || op == LogOp::SetCondition || op == LogOp::SetBspecBook)
            out.setup_mutations.emplace_back(op, Bytes(p.d.begin(), p.d.end()));
    }
    // The reader has already carried unchanged inputs forward. Copy just the final set, including its pads,
    // while the reader still owns them. A log can also contain only setup operations.
    if (last) {
        out.hold = last->hold, out.player_by_computer = last->player_by_computer, out.hold_left = last->hold_left;
        out.cars = u8(last->inputs.size());
        out.last.resize(last->inputs.size());
        for (size_t i = 0; i < last->inputs.size(); ++i) {
            auto& [input, pad] = out.last[i];
            input = last->inputs[i];
            if (input.pad) {
                pad = *input.pad;
                input.pad = &pad;
            }
        }
    }
    return out;
}

void LogWriter::resume_from(ByteSpan log, u32 steps) {
    const LogSweep sweep = sweep_log(log);
    if (sweep.steps != steps) throw FormatError("race log: the record's steps disagree with its log");
    resume_from(log, sweep);
}

void LogWriter::resume_from(ByteSpan log, const LogSweep& sweep) {
    if (sweep.last.size() > 32 || sweep.cars != sweep.last.size())
        throw FormatError("race log: the sweep's car count is inconsistent");
    log_.b.assign(log.begin(), log.end());
    last_ = sweep.last;
    for (auto& [input, pad] : last_) input.pad = input.pad ? &pad : nullptr; // (the copies moved)
    steps_ = sweep.steps;
}

bool LogWriter::matches_sweep(ByteSpan log) const {
    const LogSweep sweep = sweep_log(log);
    if (sweep.steps != steps_ || sweep.last.size() != last_.size()) return false;
    for (size_t i = 0; i < last_.size(); ++i)
        if (!same(sweep.last[i].first, sweep.last[i].second, last_[i].first)) return false;
    return true;
}

const LoggedStep& LogReader::step(ByteReader& p) {
    const u8 flags = p.u8v();
    step_.hold = flags & 1, step_.player_by_computer = (flags & 2) != 0;
    step_.hold_left = p.u32v();
    const size_t cars = p.u8v();
    if (cars > 32) throw FormatError("race log: more than 32 cars");
    const u32 changed = p.u32v();
    if (step_.inputs.size() < cars) {
        step_.inputs.resize(cars), step_.pads.resize(cars), has_pad_.resize(cars);
        for (size_t i = 0; i < cars; ++i) step_.inputs[i].pad = has_pad_[i] ? &step_.pads[i] : nullptr; // (the pads moved)
    }
    step_.inputs.resize(cars);
    for (size_t i = 0; i < cars; ++i) {
        if (!(changed >> i & 1)) continue;
        CarInput& in = step_.inputs[i];
        in.steer = p.f(), in.throttle = p.f(), in.brake = p.f(), in.steer_angle = p.f();
        const u8 b = p.u8v();
        in.handbrake = b & kHandbrake, in.shift_up = b & kShiftUp, in.shift_down = b & kShiftDown, in.reverse = b & kReverse;
        in.computer = b & kComputer;
        in.shift_lock = p.u8v(), in.control = p.u8v();
        has_pad_[i] = (b & kPad) != 0;
        if (has_pad_[i]) {
            const ByteSpan pad = p.bytes(step_.pads[i].bytes.size());
            std::copy(pad.begin(), pad.end(), step_.pads[i].bytes.begin());
        }
        in.pad = has_pad_[i] ? &step_.pads[i] : nullptr;
    }
    return step_;
}

} // namespace gt4r::race
