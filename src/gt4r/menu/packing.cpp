// The boxes' packing as the program runs it every picture (docs/formats/menu.md "Boxes"): the
// size request bottom up (part of a composite's update, slot 96), the allocation top down (part
// of its draw, slot 97). A widget takes part in its box's packing when it is no face (`is_face`
// 0; the face classes are faces), is visible and its `packing` equals the box's. Four kinds of
// box place their children: HBox / VBox in a line (mDBox), FBox each by itself in the box (also a
// page, a ScaleBar, an OptionMenu, a SliderBar), MBox in a grid of `column` columns; any other
// composite only gives each child the size it asks for. Faces keep their rectangle as fractions
// of their parent's, so they follow a box that grows.
//
// The online public test packs by sides instead ("Boxes of the online public test"): a child says
// whether it is packed (`packable`), which side of the box it is put against (`pack_side`), how it
// takes the room left on each axis (`pack_type_x/y`) and its pads (`pack_pad_*`).

#include "gt4r/menu/runtime_internal.h"

#include <algorithm>
#include <map>
#include <vector>

namespace gt4r::menu {

using script::Value;

namespace {

enum class BoxKind { None, Line, Free, Grid, Sides, Single };

BoxKind kind_of(const LiveWidget& w, bool by_sides = false) {
    if (by_sides) {
        if (w.is("FBox") || w.is("RootWindow") || w.is("ScrollWindow")) return BoxKind::Sides;
        if (w.is("SBox") || w.is("ScaleBar") || w.is("OptionMenu") || w.is("SliderBar")) return BoxKind::Single;
    }
    if (w.is("HBox") || w.is("VBox")) return BoxKind::Line;
    if (w.is("FBox") || w.is("RootWindow") || w.is("ScaleBar") || w.is("OptionMenu") || w.is("SliderBar")) return BoxKind::Free;
    if (w.is("MBox")) return BoxKind::Grid;
    return BoxKind::None;
}

bool packing(const LiveWidget& w) { return w.data.number("packing") != 0; }
float num(const LiveWidget& w, const char* name, float fallback = 0) { return w.data.has(name) ? w.data.number(name) : fallback; }
bool flag(const LiveWidget& w, const char* a, const char* b) { return num(w, a) != 0 || num(w, b) != 0; }

// By sides: a box packs its children and is packed by its own unless the layout says not (0x3578B8); a page and a
// scroll window only when it says so (0x3ABD58, 0x43DB90), and any other widget is packed only when it says so.
bool packs_unasked(const LiveWidget& w) {
    const BoxKind k = kind_of(w, true);
    return k != BoxKind::None && !w.is("RootWindow") && !w.is("ScrollWindow");
}
bool packs_children(const LiveWidget& w) { return kind_of(w, true) != BoxKind::None && num(w, "pack_children", packs_unasked(w)) != 0; }
bool packable(const LiveWidget& w) { return num(w, "packable", packs_unasked(w)) != 0; }

// `pack_type_x/y`: not given any of the room left, in its middle, at its start, at its end, or filling it.
enum PackType { kKeep = 0, kMiddle = 1, kStart = 2, kEnd = 3, kFill = 4 };
enum PackSide { kTop = 0, kLeft = 1, kRight = 2, kBottom = 3 };
// The share of the room left that goes before the widget (0x3D5E00, 0x3D5FB0).
float share_before(int type) { return type == kStart ? 0.0f : type == kEnd ? 1.0f : 0.5f; }

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
};
// A widget's rectangle; without one, the prototype's size (the disc's
// script/Prototypes.mwidget: a page 640 x 480, a window 128 x 128).
Box rect_of(const LiveWidget& w) {
    if (const std::optional<Rect> g = w.data.rect("geometry")) return {g->x, g->y, g->w, g->h};
    if (w.is("RootWindow") || w.is("Project")) return {0, 0, 640, 480};
    if (w.is("ColorWindow")) return {0, 0, 100, 100};
    return is_face(w) ? Box{} : Box{0, 0, 128, 128};
}
void put(LiveWidget& w, const Box& b) {
    const std::optional<Rect> g = w.data.rect("geometry");
    if (g && g->x == b.x && g->y == b.y && g->w == b.w && g->h == b.h) return;
    w.set_property("x", Value::number(b.x)), w.set_property("y", Value::number(b.y));
    w.set_property("w", Value::number(b.w)), w.set_property("h", Value::number(b.h));
}

// A face follows its parent's size: its rectangle scales when the parent's changes (the
// program keeps it as fractions of the parent, 0x268478, and multiplies them by the parent's
// size whenever the rectangle is read, 0x25B578).
void follow(LiveWidget& c, const LiveWidget& parent) {
    if (!is_face(c) || !c.data.rect("geometry")) return;
    if (num(c, "packable") != 0 && packs_children(parent)) return; // (its box places it)
    const Box pb = rect_of(parent);
    if (!c.data.has("pack_pw")) {
        c.set_property("pack_pw", Value::number(pb.w)), c.set_property("pack_ph", Value::number(pb.h));
        return;
    }
    const float ow = c.data.number("pack_pw"), oh = c.data.number("pack_ph");
    if (ow == pb.w && oh == pb.h) return;
    Box b = rect_of(c);
    if (ow > 0) b.x *= pb.w / ow, b.w *= pb.w / ow;
    if (oh > 0) b.y *= pb.h / oh, b.h *= pb.h / oh;
    put(c, b);
    c.set_property("pack_pw", Value::number(pb.w)), c.set_property("pack_ph", Value::number(pb.h));
}

struct Pads {
    float l, r, t, b;
};
// `border_width` sets both pads of its axis; a `pad_*` (by sides `inner_pad_*`) its own side.
Pads pads_of(const LiveWidget& w, bool by_sides) {
    const float bw = num(w, "border_width"), bh = num(w, "border_height");
    if (by_sides) return {num(w, "inner_pad_left", bw), num(w, "inner_pad_right", bw), num(w, "inner_pad_top", bh), num(w, "inner_pad_bottom", bh)};
    return {num(w, "pad_left", bw), num(w, "pad_right", bw), num(w, "pad_top", bh), num(w, "pad_bottom", bh)};
}

// How a child takes the room its box has left, by either set of names.
struct Fit {
    bool expand_x, expand_y, fill_x, fill_y, at_end;
    float before_x, before_y; // the share of the room before it, when it does not fill it
    Pads pad;                 // around it
    int side;
};

struct Packer {
    bool by_sides = false;
    std::map<const LiveWidget*, Box> request; // a widget's asked size (its +0x4C, +0x50)
    struct LineInfo {
        int count = 0, expanding = 0;
        float widest = 0; // the longest child's place along the line
    };

    bool takes_part(const LiveWidget& box, const LiveWidget& c) const {
        if (by_sides) return c.visible() && packable(c) && packs_children(box);
        return !is_face(c) && c.visible() && packing(box) == packing(c);
    }
    Fit fit_of(const LiveWidget& c) const {
        if (!by_sides)
            return {flag(c, "pack_expand_x", "x_expand"), flag(c, "pack_expand_y", "y_expand"), flag(c, "pack_fill_x", "x_fill"), flag(c, "pack_fill_y", "y_fill"),
                    num(c, "pack_end") != 0 || num(c, "pack_reverse") != 0, 0.5f, 0.5f, {0, 0, 0, 0}, kTop};
        const int tx = int(num(c, "pack_type_x")), ty = int(num(c, "pack_type_y")), side = int(num(c, "pack_side"));
        return {tx != kKeep, ty != kKeep, tx == kFill, ty == kFill, side == kRight || side == kBottom, share_before(tx), share_before(ty),
                {num(c, "pack_pad_left"), num(c, "pack_pad_right"), num(c, "pack_pad_top"), num(c, "pack_pad_bottom")}, side};
    }
    // Puts a child at its place, on the axes it lets its box set (by sides `pack_allocate_x/y/w/h`).
    void place(LiveWidget& c, Box b) const {
        b.w = std::max(b.w, 0.0f), b.h = std::max(b.h, 0.0f);
        if (by_sides) {
            const Box was = rect_of(c);
            if (num(c, "pack_allocate_x", 1) == 0) b.x = was.x;
            if (num(c, "pack_allocate_y", 1) == 0) b.y = was.y;
            if (num(c, "pack_allocate_w", 1) == 0) b.w = was.w;
            if (num(c, "pack_allocate_h", 1) == 0) b.h = was.h;
        }
        put(c, b);
    }
    std::map<const LiveWidget*, LineInfo> lines;

    // What a child asks of its box (0x263B80): its size, or with `packing` its request on the
    // axes it allocates (`pack_allocate_x/y`, on by default), at least its minimum.
    // By sides (0x3CE288): its own size (the layout's, or the last a script gave it as its size or its minimum), at
    // least its request, on the axes it allocates (`pack_allocate_w/h`, on by default); else its size as it is.
    Box asked(LiveWidget& c) {
        Box b = rect_of(c);
        if (by_sides) {
            if (!packable(c)) return b;
            if (!c.data.has("pack_bw")) c.set_property("pack_bw", Value::number(b.w)), c.set_property("pack_bh", Value::number(b.h));
            const auto r = request.find(&c);
            if (num(c, "pack_allocate_w", 1) != 0) b.w = std::max(num(c, "pack_bw"), r == request.end() ? 0.0f : r->second.w);
            if (num(c, "pack_allocate_h", 1) != 0) b.h = std::max(num(c, "pack_bh"), r == request.end() ? 0.0f : r->second.h);
            return b;
        }
        if (packing(c)) {
            const Box r = request[&c];
            if (num(c, "pack_allocate_x", 1) != 0) b.w = r.w;
            if (num(c, "pack_allocate_y", 1) != 0) b.h = r.h;
            b.w = std::max(b.w, num(c, "minimum_width")), b.h = std::max(b.h, num(c, "minimum_height"));
        }
        return b;
    }

    // The size request, bottom up.
    void update(LiveWidget& w) {
        if (w.is("TextFace")) {
            float tw = 0, th = 0;
            if (text_measure().measure) text_measure().measure(w, tw, th);
            request[&w] = {0, 0, tw, th};
            return;
        }
        if (w.children.empty() || !w.visible()) return;
        for (const auto& c : w.children) update(*c);
        const BoxKind k = kind_of(w, by_sides);
        if (k == BoxKind::None) return;
        const Pads p = pads_of(w, by_sides);
        Box& r = request[&w];
        if (k == BoxKind::Line) {
            const bool across = w.is("HBox");
            float along = 0, side = 0;
            LineInfo& li = lines[&w];
            li = {};
            for (const auto& c : w.children) {
                if (!takes_part(w, *c)) continue;
                const Box a = asked(*c);
                const Fit f = fit_of(*c);
                const float aw = a.w + f.pad.l + f.pad.r, ah = a.h + f.pad.t + f.pad.b;
                if (li.count) along += num(w, "spacing");
                along += across ? aw : ah, side = std::max(side, across ? ah : aw), li.widest = std::max(li.widest, across ? aw : ah);
                li.expanding += across ? f.expand_x : f.expand_y;
                ++li.count;
            }
            if (by_sides && num(w, "homogeneous") != 0 && li.count) along = li.widest * float(li.count) + num(w, "spacing") * float(li.count - 1);
            if (across) r.w = along + p.l + p.r, r.h = side + p.t + p.b;
            else r.w = side + p.l + p.r, r.h = along + p.t + p.b;
        } else if (k == BoxKind::Sides) {
            request_by_sides(w, r);
            r.w += p.l + p.r, r.h += p.t + p.b;
        } else if (k == BoxKind::Free || k == BoxKind::Single) {
            float mw = 0, mh = 0;
            for (const auto& c : w.children)
                if (takes_part(w, *c)) {
                    const Box a = asked(*c);
                    const Pads cp = fit_of(*c).pad;
                    mw = std::max(mw, a.w + cp.l + cp.r), mh = std::max(mh, a.h + cp.t + cp.b);
                }
            r.w = mw + p.l + p.r, r.h = mh + p.t + p.b;
        } else {
            const int columns = int(num(w, "column", 2));
            const float cs = num(w, "column_spacing"), rs = num(w, "row_spacing");
            int n = 0, rows = 0;
            float row_w = 0, row_h = 0, max_w = 0, total_h = 0;
            for (const auto& c : w.children) {
                if (!takes_part(w, *c)) continue;
                const Box a = asked(*c);
                if (n > 0) row_w += cs;
                row_w += a.w, row_h = std::max(row_h, a.h), ++n;
                if (n == columns) {
                    max_w = std::max(max_w, row_w);
                    if (rows > 0) total_h += rs;
                    total_h += row_h, n = 0, row_h = row_w = 0, ++rows;
                }
            }
            if (n > 0) {
                max_w = std::max(max_w, row_w);
                if (rows > 0) total_h += rs;
                total_h += row_h;
            }
            r.w = max_w + p.l + p.r, r.h = total_h + p.t + p.b;
        }
    }

    // What a box packing by sides asks (0x3F7018): its children put against their sides one after another, the space
    // between the sides grown for each as far as it needs.
    void request_by_sides(LiveWidget& w, Box& r) {
        float left = 0, top = 0, right = 0, bottom = 0, total_w = 0, total_h = 0;
        for (const auto& cp : w.children) {
            if (!takes_part(w, *cp)) continue;
            const Box a = asked(*cp);
            const Fit f = fit_of(*cp);
            const float cw = a.w + f.pad.l + f.pad.r, ch = a.h + f.pad.t + f.pad.b;
            if (right < left + cw) total_w += left + cw - right, right = left + cw;
            if (bottom < top + ch) total_h += top + ch - bottom, bottom = top + ch;
            if (f.side == kTop) top += ch;
            else if (f.side == kLeft) left += cw;
            else if (f.side == kRight) right -= cw;
            else if (f.side == kBottom) bottom -= ch;
        }
        r.w = total_w, r.h = total_h;
    }

    // What the children from each one on take together, in the request's space (0x3F7360), and how many of them share
    // the room left on each axis: from the last child back.
    struct SidesInfo {
        std::map<const LiveWidget*, Box> rest; // w, h
        int share_x = 0, share_y = 0;
    };
    SidesInfo sides_info(LiveWidget& w, float total_w, float total_h) {
        struct Edges {
            float x0, y0, x1, y1;
        };
        std::vector<LiveWidget*> order;
        std::vector<Edges> at;
        Edges in{0, 0, total_w, total_h};
        for (const auto& cp : w.children) {
            if (!takes_part(w, *cp)) continue;
            const Box a = asked(*cp);
            const Fit f = fit_of(*cp);
            const float cw = a.w + f.pad.l + f.pad.r, ch = a.h + f.pad.t + f.pad.b;
            const float x = f.side == kRight ? in.x1 - cw : in.x0, y = f.side == kBottom ? in.y1 - ch : in.y0;
            order.push_back(cp.get()), at.push_back({x, y, x + cw, y + ch});
            if (f.side == kTop) in.y0 += ch;
            else if (f.side == kLeft) in.x0 += cw;
            else if (f.side == kRight) in.x1 -= cw;
            else if (f.side == kBottom) in.y1 -= ch;
        }
        SidesInfo out;
        Edges all{0, 0, 0, 0};
        for (size_t i = order.size(); i-- > 0;) {
            const Edges& e = at[i];
            all = i + 1 == order.size() ? e : Edges{std::min(all.x0, e.x0), std::min(all.y0, e.y0), std::max(all.x1, e.x1), std::max(all.y1, e.y1)};
            out.rest[order[i]] = {0, 0, all.x1 - all.x0, all.y1 - all.y0};
            const Fit f = fit_of(*order[i]);
            if (f.side == kLeft || f.side == kRight) {
                out.share_x += f.expand_x;
                if (out.share_y == 0) out.share_y = f.expand_y;
            } else {
                if (out.share_x == 0) out.share_x = f.expand_x;
                out.share_y += f.expand_y;
            }
        }
        return out;
    }

    // Places the children against their sides (0x3F76C8). A child on the right or at the bottom that fills the room
    // keeps the place its asked size gives it, as the program has it.
    void draw_by_sides(LiveWidget& w, const Box& self, const Pads& p, const Box& r) {
        SidesInfo info = sides_info(w, r.w - p.l - p.r, r.h - p.t - p.b);
        float left = p.l, top = p.t, right = self.w - p.r, bottom = self.h - p.b;
        for (const auto& cp : w.children) {
            LiveWidget& c = *cp;
            if (takes_part(w, c)) {
                const Box a = asked(c), rest = info.rest[&c];
                const Fit f = fit_of(c);
                const bool row = f.side == kLeft || f.side == kRight;
                const float cw = a.w + f.pad.l + f.pad.r, ch = a.h + f.pad.t + f.pad.b;
                float ex = right - left - (row ? rest.w : cw), ey = bottom - top - (row ? ch : rest.h);
                if (row && info.share_x > 0) ex /= float(info.share_x);
                if (!row && info.share_y > 0) ey /= float(info.share_y);
                if (!f.expand_x) ex = 0;
                if (!f.expand_y) ey = 0;
                Box b{0, 0, f.fill_x ? a.w + ex : a.w, f.fill_y ? a.h + ey : a.h};
                if (f.side == kRight) b.x = right - a.w - f.pad.r - (f.fill_x ? 0.0f : ex * (1 - f.before_x));
                else b.x = left + f.pad.l + (f.fill_x ? 0.0f : ex * f.before_x);
                if (f.side == kBottom) b.y = bottom - a.h - f.pad.b - (f.fill_y ? 0.0f : ey * (1 - f.before_y));
                else b.y = top + f.pad.t + (f.fill_y ? 0.0f : ey * f.before_y);
                if (f.side == kTop) top += ch + ey;
                else if (f.side == kLeft) left += cw + ex;
                else if (f.side == kRight) right -= cw + ex;
                else if (f.side == kBottom) bottom -= ch + ey;
                if (row) info.share_x -= f.expand_x;
                else info.share_y -= f.expand_y;
                place(c, b);
            }
            child_draw(c, w);
        }
    }

    // Each child by itself in the whole box (an SBox and the bars, 0x438F60).
    void draw_single(LiveWidget& w, const Box& self, const Pads& p) {
        const float rw = self.w - p.l - p.r, rh = self.h - p.t - p.b;
        for (const auto& cp : w.children) {
            LiveWidget& c = *cp;
            if (takes_part(w, c)) {
                const Box a = asked(c);
                const Fit f = fit_of(c);
                const float ex = rw - (a.w + f.pad.l + f.pad.r), ey = rh - (a.h + f.pad.t + f.pad.b);
                const float bx = f.expand_x ? f.before_x : f.side == kRight ? 1.0f : 0.0f, by = f.expand_y ? f.before_y : f.side == kBottom ? 1.0f : 0.0f;
                place(c, {f.fill_x ? p.l : p.l + ex * bx + f.pad.l, f.fill_y ? p.t : p.t + ey * by + f.pad.t, f.fill_x ? rw : a.w, f.fill_y ? rh : a.h});
            }
            child_draw(c, w);
        }
    }

    // A child takes the size it asks for (0x263C40; by sides 0x35C7F0: a box in a widget that packs nothing).
    void to_request(LiveWidget& c, const LiveWidget& parent) {
        if (by_sides) {
            if (c.visible() && packs_children(c) && !packs_children(parent)) {
                const Box a = asked(c);
                put(c, {a.x, a.y, a.w, a.h});
            }
            return;
        }
        if (is_face(c) || !c.visible() || !packing(c)) return;
        Box b = rect_of(c);
        const Box a = asked(c);
        b.w = a.w, b.h = a.h;
        put(c, b);
    }

    void child_draw(LiveWidget& c, const LiveWidget& parent) {
        follow(c, parent);
        draw(c);
    }

    // The allocation, top down.
    void draw(LiveWidget& w) {
        if (!w.visible()) return;
        const BoxKind k = kind_of(w, by_sides);
        const Box self = rect_of(w), r = request[&w];
        const Pads p = pads_of(w, by_sides);
        if (by_sides && k != BoxKind::None && !packs_children(w)) {
            for (const auto& cp : w.children) to_request(*cp, w), child_draw(*cp, w);
        } else if (k == BoxKind::Sides) {
            draw_by_sides(w, self, p, r);
        } else if (k == BoxKind::Single) {
            draw_single(w, self, p);
        } else if (k == BoxKind::Line) {
            const bool across = w.is("HBox");
            const float ps = across ? p.l : p.t, pe = across ? p.r : p.b, cs = across ? p.t : p.l, ce = across ? p.b : p.r;
            const LineInfo li = lines[&w];
            const float extra = li.expanding > 0 ? ((across ? self.w : self.h) - (across ? r.w : r.h)) / float(li.expanding) : 0.0f;
            const float room = (across ? self.h : self.w) - (cs + ce), gap = li.count >= 2 ? num(w, "spacing") : 0.0f;
            float front = ps, back = (across ? self.w : self.h) - pe;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c, w);
                if (takes_part(w, c)) {
                    const Box cb = by_sides ? asked(c) : rect_of(c);
                    const Fit f = fit_of(c);
                    const float pad0 = across ? f.pad.l : f.pad.t, pads = across ? f.pad.l + f.pad.r : f.pad.t + f.pad.b;
                    const float cpad0 = across ? f.pad.t : f.pad.l, cpads = across ? f.pad.t + f.pad.b : f.pad.l + f.pad.r;
                    float cm = across ? cb.w : cb.h, cc = across ? cb.h : cb.w, om = 0, oc = 0;
                    if (by_sides && num(w, "homogeneous") != 0) cm = li.widest - pads;
                    float slot = cm + pads;
                    if (across ? f.expand_x : f.expand_y) {
                        slot += extra;
                        if (across ? f.fill_x : f.fill_y) cm += extra;
                        else om = extra * (across ? f.before_x : f.before_y);
                    }
                    if (across ? f.expand_y : f.expand_x) {
                        if (across ? f.fill_y : f.fill_x) cc = room - cpads;
                        else oc = (room - cc - cpads) * (across ? f.before_y : f.before_x);
                    }
                    float pos;
                    if (f.at_end) pos = back - slot + om, back -= slot + gap;
                    else pos = front + om, front += slot + gap;
                    pos += pad0, oc += cs + cpad0;
                    place(c, across ? Box{pos, oc, cm, cc} : Box{oc, pos, cc, cm});
                }
                child_draw(c, w);
            }
        } else if (k == BoxKind::Free) {
            const float ew = self.w - r.w, eh = self.h - r.h;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c, w);
                if (takes_part(w, c)) {
                    Box b = rect_of(c);
                    float ox = 0, oy = 0;
                    if (flag(c, "pack_expand_x", "x_expand")) {
                        b.x = p.l;
                        if (flag(c, "pack_fill_x", "x_fill")) b.w += ew;
                        else ox = ew * 0.5f;
                    }
                    if (flag(c, "pack_expand_y", "y_expand")) {
                        b.y = p.t;
                        if (flag(c, "pack_fill_y", "y_fill")) b.h += eh;
                        else oy = eh * 0.5f;
                    }
                    put(c, {b.x + ox, b.y + oy, std::max(b.w, 0.0f), std::max(b.h, 0.0f)});
                }
                child_draw(c, w);
            }
        } else if (k == BoxKind::Grid) {
            const int columns = int(num(w, "column", 2));
            std::map<int, float> col_w, row_h;
            std::map<int, bool> col_ex, row_ex;
            int col = 0, row = 0;
            row_h[0] = 0;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                if (!takes_part(w, c)) continue;
                if (col == columns) ++row, row_h[row] = 0, col = 0;
                if (row == 0) col_w[col] = 0, col_ex[col] = false;
                const Box a = asked(c);
                col_w[col] = std::max(col_w[col], a.w), row_h[row] = std::max(row_h[row], a.h);
                if (fit_of(c).expand_x) col_ex[col] = true;
                if (fit_of(c).expand_y) row_ex[row] = true;
                ++col;
            }
            const int rows = col == columns ? row + 1 : row; // as the program counts them
            int ncex = 0, nrex = 0;
            for (int i = 0; i < col; ++i) ncex += col_ex[i];
            for (int i = 0; i < rows; ++i) nrex += row_ex[i];
            const float ew = ncex > 0 ? (self.w - r.w) / float(ncex) : 0.0f, eh = nrex > 0 ? (self.h - r.h) / float(nrex) : 0.0f;
            const float cgap = col >= 2 ? num(w, "column_spacing") : 0.0f, rgap = rows >= 2 ? num(w, "row_spacing") : 0.0f;
            float y = p.t, front = p.l, back = self.w - p.r;
            col = 0, row = 0;
            for (const auto& cp : w.children) {
                LiveWidget& c = *cp;
                to_request(c, w);
                if (takes_part(w, c)) {
                    const Box cb = by_sides ? asked(c) : rect_of(c);
                    const Fit f = fit_of(c);
                    float cw = cb.w, ch = cb.h, cellw = col_w[col], cellh = row_h[row], ox = 0, oy = 0;
                    if (col_ex[col]) {
                        cellw += ew;
                        if (f.fill_x) cw = cellw;
                        else ox = (cellw - cw) * f.before_x;
                    }
                    if (row_ex[row]) {
                        cellh += eh;
                        if (f.fill_y) ch = cellh;
                        else oy = (cellh - ch) * f.before_y;
                    }
                    float x;
                    if (f.at_end) x = back - cellw + ox, back -= cellw + cgap;
                    else x = front + ox, front += cellw + cgap;
                    place(c, {x, y + oy, cw, ch});
                    if (++col == columns) back = self.w - p.r, y += cellh + rgap, col = 0, front = p.l, ++row;
                }
                child_draw(c, w);
            }
        } else {
            for (const auto& cp : w.children) {
                to_request(*cp, w);
                child_draw(*cp, w);
            }
        }
    }
};

} // namespace

// The faces' fractions are of their parent's size as it was before any packing (the
// program's load, 0x268478): noted when the page is made, before its scripts run; a copy of a
// widget keeps them.
void note_face_sizes(LiveWidget& w) {
    for (const auto& c : w.children) {
        if (is_face(*c) && c->data.rect("geometry") && !c->data.has("pack_pw")) {
            const Box pb = rect_of(w);
            c->set_property("pack_pw", Value::number(pb.w)), c->set_property("pack_ph", Value::number(pb.h));
        }
        note_face_sizes(*c);
    }
}

// A widget's size set: its faces (and theirs) take their share of it at once, so a script reads
// a face's new size on its next line (the license page's information text: its box made as tall
// as the text, then the text's height read for how far it scrolls).
void faces_follow(LiveWidget& w) {
    for (const auto& c : w.children)
        if (is_face(*c)) follow(*c, w), faces_follow(*c);
}

bool packs_by_sides(const Widget& layout) {
    if (layout.has("packable")) return true;
    for (const Widget& c : layout.children())
        if (packs_by_sides(c)) return true;
    const Property* component = layout.find("project_component");
    return component && std::any_of(component->widgets.begin(), component->widgets.end(), packs_by_sides);
}

void pack_page(LiveWidget& page, bool by_sides) {
    note_face_sizes(page); // (widgets made since)
    Packer p;
    p.by_sides = by_sides;
    p.update(page);
    p.draw(page);
}

} // namespace gt4r::menu
