// The script interpreter on blocks built here, then on the discs' own scripts.

#include "test_framework.h"

#include "gt4r/script/float_text.h"
#include "gt4r/script/vm.h"

#include <bit>
#include <cstdio>
#include <filesystem>
#include <tuple>

using namespace gt4r;
using script::Op;

namespace {

script::Instruction in(Op op, u32 value = 0) {
    script::Instruction i;
    i.op = op, i.value = value, i.line = 1;
    return i;
}
script::Instruction in(Op op, std::string text) {
    script::Instruction i;
    i.op = op, i.text = std::move(text), i.line = 1;
    return i;
}
script::Instruction num(float v) {
    script::Instruction i;
    i.op = Op::FloatConst, i.number = v, i.line = 1;
    return i;
}
// A block's own variable, or (more names) a name in reach.
script::Instruction var(std::vector<std::string> path, u32 slot) {
    script::Instruction i;
    i.op = Op::VariablePush, i.symbols = std::move(path), i.value = slot, i.line = 1;
    return i;
}
script::Instruction name(u32 slot, const std::string& n) { return var({n, n}, slot); }
script::Instruction module(std::vector<std::string> path) {
    script::Instruction i;
    i.op = Op::ModuleDefine, i.symbols = std::move(path), i.line = 1;
    return i;
}
script::Instruction function(Op op, std::string n, std::vector<std::string> params, u32 variables,
                             std::vector<script::Instruction> body) {
    script::Code c;
    c.source = "demo.ad", c.parameters = std::move(params), c.variables = variables, c.stack = 8, c.instructions = std::move(body);
    script::Instruction i;
    i.op = op, i.text = std::move(n), i.body = std::make_shared<const script::Code>(std::move(c)), i.line = 1;
    return i;
}
std::shared_ptr<const script::Code> block(u32 variables, std::vector<script::Instruction> body) {
    script::Code c;
    c.source = "demo.ad", c.variables = variables, c.stack = 16, c.instructions = std::move(body);
    return std::make_shared<const script::Code>(std::move(c));
}

} // namespace

// module demo {
//   class Point : Object { attribute x; attribute y;
//     method __init__(ax, ay) { x = ax; y = ay; }   method sum() { return x + y; } }
//   function twice(v) { return v * 2; }
//   static p = Point(3, 4);   static total = twice(p.sum()) + [10, 20, 30][1];
//   static n = 0;  for (var i = 0; i < 5; i++) n += i;
//   static text = "a" + 1 + "b";   static both = 0 && missing();   static either = 7 || missing();
//   static list = [];  list.push(5);  list.push("x");  [first, second] = list;
// }
TEST(vm_runs_a_block) {
    using I = script::Instruction;
    std::vector<I> point = {
        in(Op::AttributeDefine, "x"), in(Op::AttributeDefine, "y"),
        function(Op::MethodDefine, "__init__", {"ax", "ay"}, 5,
                 {name(3, "x"), var({"ax"}, 0), in(Op::Eval), in(Op::Assign), in(Op::Pop),
                  name(4, "y"), var({"ay"}, 1), in(Op::Eval), in(Op::Assign), in(Op::Pop), in(Op::SetState, 1)}),
        function(Op::MethodDefine, "sum", {}, 3,
                 {name(1, "x"), in(Op::Eval), name(2, "y"), in(Op::Eval), in(Op::BinaryOperator, "+"), in(Op::Pop), in(Op::SetState, 1)}),
        in(Op::SetState, 0)};
    std::vector<I> body = {module({"demo"})};
    I cls;
    cls.op = Op::ClassDefine, cls.text = "Point", cls.symbols = {"Object"};
    body.push_back(cls);
    body.insert(body.end(), point.begin(), point.end());
    auto add = [&](std::vector<I> more) { body.insert(body.end(), more.begin(), more.end()); };
    // A jump whose target is set once the place is reached.
    auto jump = [&](Op op) {
        body.push_back(in(op));
        return body.size() - 1;
    };
    auto lands = [&](size_t at) { body[at].value = u32(body.size()); };
    add({function(Op::FunctionDefine, "twice", {"v"}, 2,
                  {var({"v"}, 0), in(Op::Eval), in(Op::IntConst, 2), in(Op::BinaryOperator, "*"), in(Op::Pop), in(Op::SetState, 1)}),
         // static p = Point(3, 4)
         in(Op::StaticDefine, "p"), name(1, "p"), name(2, "Point"), in(Op::Eval), in(Op::IntConst, 3), in(Op::IntConst, 4), in(Op::Call, 2), in(Op::Eval),
         in(Op::Assign), in(Op::Pop),
         // static total = twice(p.sum()) + [10, 20, 30][1]
         in(Op::StaticDefine, "total"), name(3, "total"), name(4, "twice"), in(Op::Eval), name(1, "p"), in(Op::Eval), in(Op::AttributePush, "sum"), in(Op::Eval),
         in(Op::Call, 0), in(Op::Eval), in(Op::Call, 1), in(Op::Eval), in(Op::IntConst, 10), in(Op::IntConst, 20), in(Op::IntConst, 30), in(Op::ArrayPush, 3),
         in(Op::IntConst, 1), in(Op::BinaryOperator, "[]"), in(Op::Eval), in(Op::BinaryOperator, "+"), in(Op::Assign), in(Op::Pop),
         // static n = 0; for (i = 0; i < 5; i++) n += i
         in(Op::StaticDefine, "n"), name(5, "n"), in(Op::IntConst, 0), in(Op::Assign), in(Op::Pop),
         var({"i"}, 6), in(Op::IntConst, 0), in(Op::Assign), in(Op::Pop)});
    const size_t loop = body.size();
    add({var({"i"}, 6), in(Op::Eval), in(Op::IntConst, 5), in(Op::BinaryOperator, "<")});
    const size_t out = jump(Op::JumpZero);
    add({name(5, "n"), var({"i"}, 6), in(Op::Eval), in(Op::BinaryAssignOperator, "+"), in(Op::Pop),
         var({"i"}, 6), in(Op::UnaryAssignOperator, "@++"), in(Op::Pop), in(Op::Jump, u32(loop))});
    lands(out);
    // static text = "a" + 1 + "b"
    add({in(Op::StaticDefine, "text"), name(7, "text"), in(Op::StringConst, "a"), in(Op::IntConst, 1), in(Op::StringConst, "b"), in(Op::StringPush, 3),
         in(Op::Assign), in(Op::Pop),
         // static both = 0 && missing()   (the call would fail: "missing" is not there)
         in(Op::StaticDefine, "both"), name(8, "both"), in(Op::IntConst, 0)});
    const size_t skip_and = jump(Op::LogicalAnd);
    add({in(Op::Pop), name(9, "missing"), in(Op::Eval), in(Op::Call, 0)});
    lands(skip_and);
    // static either = 7 || missing()
    add({in(Op::Assign), in(Op::Pop), in(Op::StaticDefine, "either"), name(10, "either"), in(Op::IntConst, 7)});
    const size_t skip_or = jump(Op::LogicalOr);
    add({in(Op::Pop), name(9, "missing"), in(Op::Eval), in(Op::Call, 0)});
    lands(skip_or);
    add({in(Op::Assign), in(Op::Pop),
         // static list = []; list.push(5); list.push("x"); [first, second] = list
         in(Op::StaticDefine, "list"), name(11, "list"), in(Op::ArrayPush, 0), in(Op::Assign), in(Op::Pop),
         name(11, "list"), in(Op::Eval), in(Op::AttributePush, "push"), in(Op::Eval), in(Op::IntConst, 5), in(Op::Call, 1), in(Op::Eval), in(Op::Pop),
         name(11, "list"), in(Op::Eval), in(Op::AttributePush, "push"), in(Op::Eval), in(Op::StringConst, "x"), in(Op::Call, 1), in(Op::Eval), in(Op::Pop),
         in(Op::StaticDefine, "first"), in(Op::StaticDefine, "second"),
         name(12, "first"), name(13, "second"), name(11, "list"), in(Op::Eval), in(Op::ListAssign, 2), in(Op::Pop),
         in(Op::StringConst, "done\n"), in(Op::Print, 1), in(Op::Pop),
         // static half = 2.5 * 2
         in(Op::StaticDefine, "half"), name(0, "half"), num(2.5f), in(Op::IntConst, 2), in(Op::BinaryOperator, "*"), in(Op::Assign), in(Op::Pop),
         in(Op::SetState, 0), in(Op::SetState, 0)});

    script::Vm vm;
    vm.run(block(14, body));
    CHECK(vm.lookup("demo::total").kind == script::Kind::Int && vm.lookup("demo::total").i == 34);
    CHECK(vm.lookup("demo::n").i == 10 && vm.lookup("demo::half").f == 5.0f);
    CHECK(vm.lookup("demo::text").as_string() == "a1b");
    CHECK(vm.lookup("demo::both").kind == script::Kind::Int && vm.lookup("demo::both").i == 0 && vm.lookup("demo::either").i == 7);
    CHECK(vm.lookup("demo::first").i == 5 && vm.lookup("demo::second").as_string() == "x");
    CHECK(vm.attribute(vm.lookup("demo::p"), "y").i == 4 && vm.attribute(vm.lookup("demo::list"), "size").i == 2);
    CHECK(vm.lookup("main::demo::Point").kind == script::Kind::Module && vm.lookup("demo::nothing").is_nil());
    CHECK(vm.output.size() == 1 && vm.output[0] == "done\n");
    // A function called from here, and a method through its object.
    const script::Value args[1] = {script::Value::number(1.5f)};
    const script::Value r = vm.call(vm.lookup("demo::twice"), args);
    CHECK(r.kind == script::Kind::Float && r.f == 3.0f);
    CHECK(vm.call(vm.attribute(vm.lookup("demo::p"), "sum"), {}).i == 7);
}

// Version 7's reads: VARIABLE_EVAL and ATTRIBUTE_EVAL are the push and EVAL in one; SOURCE_FILE does nothing.
// module demo { static list = [1, 2, 3]; static count = list.size; static twice = count * 2; }
TEST(vm_runs_version_7_reads) {
    auto as = [](script::Instruction i, Op op) {
        i.op = op;
        return i;
    };
    script::Vm vm;
    vm.run(block(4, {module({"demo"}), in(Op::SourceFile, "../share/util.ad"),
                     in(Op::StaticDefine, "list"), name(0, "list"), in(Op::IntConst, 1), in(Op::IntConst, 2), in(Op::IntConst, 3),
                     in(Op::ArrayPush, 3), in(Op::Assign), in(Op::Pop),
                     in(Op::StaticDefine, "count"), name(1, "count"), as(name(0, "list"), Op::VariableEval), in(Op::AttributeEval, "size"),
                     in(Op::Assign), in(Op::Pop),
                     in(Op::StaticDefine, "twice"), name(2, "twice"), as(name(1, "count"), Op::VariableEval), in(Op::IntConst, 2),
                     in(Op::BinaryOperator, "*"), in(Op::Assign), in(Op::Pop), in(Op::SetState, 0)}));
    CHECK(vm.lookup("demo::count").kind == script::Kind::Int && vm.lookup("demo::count").i == 3);
    CHECK(vm.lookup("demo::twice").i == 6);
}

TEST(vm_operators_and_builtins) {
    script::Vm vm;
    using V = script::Value;
    CHECK(vm.binary("/", V::integer(7), V::integer(2)).i == 3 && vm.binary("/", V::number(7), V::integer(2)).f == 3.5f);
    CHECK(vm.binary("%", V::integer(-7), V::integer(3)).i == -1 && vm.binary("<<", V::integer(1), V::integer(4)).i == 16);
    CHECK(vm.binary("+", V::string("Grid"), V::integer(2)).as_string() == "Grid2");
    CHECK(vm.binary("==", V::string("a"), V::string("a")).i == 1 && vm.binary("!=", V{}, V::integer(0)).i == 1);
    CHECK(vm.binary("==", V::integer(2), V::number(2)).i == 1 && vm.binary("<", V::string("a"), V::string("b")).i == 1);
    CHECK(vm.unary("!", V{}).i == 1 && vm.unary("-@", V::integer(5)).i == -5 && vm.unary("~", V::integer(0)).i == -1);
    bool threw = false;
    try {
        vm.binary("/", V::integer(1), V::integer(0));
    } catch (const script::ScriptError&) {
        threw = true;
    }
    CHECK(threw);
    auto call = [&](const V& of, const char* method, std::vector<V> args) { return vm.call(vm.attribute(of, method), args); };
    CHECK(call(V::string("r_tsukuba"), "substr", {V::integer(0), V::integer(2)}).as_string() == "r_");
    CHECK(call(V::string("1abc"), "at", {V::integer(0)}).i == 49);
    CHECK(call(V::string("%d laps, %s, %.1f"), "format", {V::integer(3), V::string("wet"), V::number(2.25f)}).as_string() == "3 laps, wet, 2.2");
    // The program's own conversion: a whole number with a point before its last digits.
    CHECK(call(V::string("%.1t%%"), "format", {V::integer(123)}).as_string() == "12.3%" && call(V::string("%.2t"), "format", {V::integer(-5)}).as_string() == "-0.05");
    CHECK(call(V::string("%t|%.3t"), "format", {V::integer(42), V::integer(1234567)}).as_string() == "42|1234.567");
    CHECK(call(V::string("a,b,c"), "split", {V::string(",")}).items()->size() == 3);
    // The program's String methods (0x313338, 0x313E20, 0x3131B8): substr's length unsigned, at() nil outside the text,
    // split over a C string.
    CHECK(call(V::string("r_tsukuba"), "substr", {V::integer(2), V::integer(-1)}).as_string() == "tsukuba");
    CHECK(call(V::string(""), "substr", {V::integer(0), V::integer(3)}).as_string().empty());
    CHECK(call(V::string("ab"), "at", {V::integer(2)}).is_nil() && call(V::string("ab"), "at", {V::integer(-1)}).is_nil());
    CHECK(call(V::string("ab"), "at", {}).is_nil());
    CHECK(call(V::string(std::string("a,b\0,c", 7)), "split", {V::string(",")}).items()->size() == 2);
    CHECK(call(V::string("a%cb%d"), "format", {V::integer(0x41), V::integer(5)}).as_string() == "aAb5");
    CHECK(call(V::string("a%cb%d"), "format", {V::integer(0), V::integer(5)}).as_string() == "a"); // ends at the NUL
    CHECK(call(V::integer(12), "toString", {}).as_string() == "12" && call(V::string("42"), "toInt", {}).i == 42);
    const V list = V::array({V::integer(3), V::integer(1), V::integer(2)});
    call(list, "sort", {});
    CHECK(call(list, "join", {V::string("-")}).as_string() == "1-2-3" && call(list, "pop", {}).i == 3 && call(list, "shift", {}).i == 1);
    CHECK(vm.attribute(list, "size").i == 1);
    // sort() with no function and bsearch go by the items' texts, an array's by its items in turn.
    const V codes = V::array({V::integer(9), V::integer(100), V::integer(10)});
    call(codes, "sort", {});
    CHECK(call(codes, "join", {V::string("-")}).as_string() == "10-100-9");
    CHECK(call(codes, "bsearch", {V::integer(100)}).i == 1 && call(codes, "bsearch", {V::string("9")}).i == 2 && call(codes, "bsearch", {V::integer(1)}).i == -1);
    const V pairs = V::array({V::array({V::string("V8"), V::integer(1)}), V::array({V::string("L4"), V::integer(2)}), V::array({V::string("R2"), V::integer(3)})});
    CHECK((*pairs.items())[0].to_string() == "(Array: [2]{V8,1})");
    call(pairs, "sort", {});
    CHECK((*(*pairs.items())[0].items())[1].i == 2 && (*(*pairs.items())[1].items())[1].i == 3 && (*(*pairs.items())[2].items())[1].i == 1);
    // A module's own: defineStatic, defined, name.
    const V root = V::of(script::Kind::Module, vm.root());
    call(root, "defineStatic", {V::string("answer"), V::integer(42)});
    CHECK(vm.lookup("answer").i == 42 && call(root, "defined", {V::string("answer")}).i == 1 && call(root, "defined", {V::string("no")}).i == 0);
    // A native function, and a stand-in for what is not there.
    vm.root()->define("add", script::Vm::native("add", [](script::Vm&, const V&, script::Args a) { return V::integer(a[0].i + a[1].i); }));
    CHECK(call(root, "add", {V::integer(2), V::integer(3)}).i == 5);
    CHECK(vm.attribute(root, "missing").is_nil());
    vm.stub_natives = true;
    const V stub = vm.attribute(root, "missing");
    CHECK(stub.kind == script::Kind::Object && call(stub, "anything", {}).kind == script::Kind::Object && vm.stub_uses.count("missing.anything()"));
    // The program's side asking for a name gets nothing for one that is not there, and makes no stand-in.
    const size_t uses = vm.stub_uses.size();
    CHECK(vm.lookup("nowhere::deeper").is_nil() && vm.lookup("missing").is_nil() && vm.stub_uses.size() == uses);
    // How stand-ins behave (script::StubMode): true while play goes on, false for the check that asks, an error under Fail
    // unless the name is let through.
    {
        struct Mode {
            script::StubMode was = script::stub_mode;
            ~Mode() { script::stub_mode = was; }
        } restore;
        CHECK(stub.truthy() && !vm.unary("!", stub).truthy());
        script::stub_mode = script::StubMode::False;
        CHECK(!stub.truthy() && vm.unary("!", stub).truthy());
        script::stub_mode = script::StubMode::Fail;
        bool failed = false;
        try {
            vm.attribute(root, "unknown");
        } catch (const script::ScriptError& e) {
            failed = std::string(e.what()).find("unknown") != std::string::npos;
        }
        CHECK(failed);
        vm.stub_allowed = [](const std::string& what) { return what.rfind("known", 0) == 0; };
        CHECK(vm.attribute(root, "known").kind == script::Kind::Object && call(vm.attribute(root, "known"), "member", {}).kind == script::Kind::Object);
        vm.stub_allowed = nullptr;
    }
    // A script that never ends stops.
    vm.budget = 1000;
    threw = false;
    try {
        vm.run(block(0, {in(Op::Jump, 0)}));
    } catch (const script::ScriptError&) {
        threw = true;
    }
    CHECK(threw);
}

// The operators on values of two kinds as the program's value classes do them (US v1.01; docs/formats/script.md, "Values
// of two kinds"): the left value's class decides, and it takes the right one's integer, float or text.
TEST(vm_mixed_operators_as_the_program) {
    script::Vm vm;
    using V = script::Value;
    const auto i = [&](const char* op, const V& a, const V& b) {
        const V r = vm.binary(op, a, b);
        return r.kind == script::Kind::Int ? r.i : -999;
    };
    const auto f = [&](const char* op, const V& a, const V& b) {
        const V r = vm.binary(op, a, b);
        return r.kind == script::Kind::Float ? r.f : -999.0f;
    };
    const auto s = [&](const char* op, const V& a, const V& b) { return vm.binary(op, a, b).as_string(); };
    // An integer on the left: the other's integer (a text's strtol, a float truncated, anything else 0); an integer out.
    CHECK(i("<", V::integer(3400), V::string("3395")) == 0 && i(">", V::integer(3400), V::string("3395")) == 1);
    CHECK(i("+", V::integer(5), V::string("12abc")) == 17 && i("+", V::integer(5), V::string("x")) == 5);
    CHECK(i("==", V::integer(5), V::string("5")) == 1 && i("==", V::integer(0), V::string("")) == 1);
    CHECK(i("+", V::integer(1), V::number(2.9f)) == 3 && i("==", V::integer(2), V::number(2.5f)) == 1);
    CHECK(i("*", V::integer(3), V::number(-1.5f)) == -3 && i("/", V::integer(7), V::number(2.0f)) == 3);
    CHECK(i("+", V::integer(4), V::array({V::integer(9)})) == 4 && i("==", V::integer(0), V::array({})) == 1);
    CHECK(i("&", V::integer(6), V::string("3")) == 2 && i(">>", V::integer(-8), V::integer(33)) == -4);
    // A float on the left: the EE's arithmetic with the other's float; comparisons give an integer.
    CHECK(f("+", V::number(0.5f), V::integer(2)) == 2.5f && f("*", V::number(1.5f), V::string("2")) == 3.0f);
    CHECK(i("==", V::number(2.5f), V::integer(2)) == 0 && i("<", V::number(1.5f), V::string("1.75")) == 1);
    CHECK(std::bit_cast<u32>(f("/", V::number(1), V::integer(0))) == 0x7FFFFFFFu); // the EE's divider: +max, no infinity
    CHECK(std::bit_cast<u32>(f("+", V::number(0.1f), V::number(0.2f))) == 0x3E999999u); // chopped (the nearest is ...9A)
    // A text on the left: the other as text (an int "%d", a float "%f" as the program prints it).
    CHECK(s("+", V::string("Grid"), V::integer(2)) == "Grid2" && s("+", V::string("x="), V::number(1.5f)) == "x=1.499999");
    CHECK(i("==", V::string("5"), V::integer(5)) == 1 && i("<", V::string("10"), V::integer(9)) == 1);
    CHECK(s("-", V::string("abcabc"), V::string("b")) == "acabc" && s("-", V::string("abc"), V::string("z")) == "abc");
    // nil: == is both nil.
    CHECK(i("==", V{}, V{}) == 1 && i("==", V::integer(0), V{}) == 0 && i("!=", V::string(""), V{}) == 1);
    // A test (JUMP_ZERO, &&, ||) takes the value's integer.
    CHECK(!V::number(0.5f).truthy() && V::number(-1.0f).truthy() && !V::string("abc").truthy() && V::string("2").truthy());
    CHECK(!V::array({V::integer(1)}).truthy() && !V{}.truthy() && V::integer(-1).truthy());
    CHECK(vm.unary("!", V::number(0.25f)).i == 1);
    // An operator the left value's class does not have, or a nil on the right: hObject's, a member named after the
    // operator, and with none a nil.
    for (const auto& [op, a, b] : std::vector<std::tuple<const char*, V, V>>{{"&", V::number(1), V::integer(1)},
                                                                            {"*", V::string("a"), V::integer(2)},
                                                                            {"<", V::integer(1), V{}},
                                                                            {"+", V::string("a"), V{}},
                                                                            {"<", V::array({}), V::array({})},
                                                                            {"%", V::string("7"), V::integer(2)}})
        CHECK(vm.binary(op, a, b).is_nil());
    CHECK(vm.unary("!", V::string("0")).is_nil() && vm.unary("-@", V::string("5")).is_nil() && vm.unary("~", V::number(1)).is_nil());
    CHECK(vm.unary("!", V::integer(0)).i == 1 && vm.unary("+@", V::number(2)).f == 2.0f);
    // With a nil on the left the console asks through nothing: here the script stops.
    bool threw = false;
    try {
        vm.binary("+", V{}, V::integer(1));
    } catch (const script::ScriptError&) {
        threw = true;
    }
    CHECK(threw);
}

// A text's integer: decimal on US v1.01; the online public test's program also reads "0x" and a hexadecimal digit.
TEST(vm_text_integers_by_program) {
    using V = script::Value;
    script::Vm us, online;
    online.hex_texts = true;
    CHECK(us.integer(V::string("0x10")) == 0 && online.integer(V::string("0x10")) == 16 && online.integer(V::string("0X1p3")) == 1);
    CHECK(online.integer(V::string("0xg1")) == 0 && online.integer(V::string("-0x10")) == 0 && online.integer(V::string("0xFFFFFFFF")) == -1);
    CHECK(online.integer(V::string("42")) == 42 && us.integer(V::string("12abc")) == 12);
    CHECK(online.binary("+", V::integer(1), V::string("0x1F")).i == 32 && us.binary("+", V::integer(1), V::string("0x1F")).i == 1);
    // A text's float: a zero is +0 whatever its sign (the program's atof).
    CHECK(std::bit_cast<u32>(us.binary("*", V::number(1), V::string("-0")).f) == 0u);
}

// STRING_PUSH: each value's text from the empty text, a nil adding nothing; STRING_PUSH 0 is the empty text.
TEST(vm_string_push_as_the_program) {
    using script::Kind;
    script::Vm vm;
    vm.run(block(3, {module({"demo"}),
                     in(Op::StaticDefine, "empty"), name(0, "empty"), in(Op::StringPush, 0), in(Op::Assign), in(Op::Pop),
                     in(Op::StaticDefine, "text"), name(1, "text"), in(Op::StringConst, "a"), in(Op::NilConst), in(Op::IntConst, 7),
                     in(Op::StringPush, 3), in(Op::Assign), in(Op::Pop), in(Op::SetState, 0), in(Op::SetState, 0)}));
    CHECK(vm.lookup("demo::empty").kind == Kind::String && vm.lookup("demo::empty").as_string().empty());
    CHECK(vm.lookup("demo::text").as_string() == "a7");
}

// A call that waits is left and gone on with later, at any depth of calls:
//   function inner() { pause(); return 10; }
//   function outer() { step = 1; pause(); step = 2; return inner() + 1; }
//   function init(page) { return 3; }   // called by the native "open" in its place
//   function opener() { return open() + 1; }
TEST(vm_tasks_wait_and_go_on) {
    using V = script::Value;
    script::Vm vm;
    int waits = 0;
    bool go = false;
    vm.root()->define("pause", script::Vm::native("pause", [&](script::Vm& v, const V&, script::Args) {
        ++waits;
        go = false;
        v.wait([&] { return go; });
        return V{};
    }));
    vm.root()->define("open", script::Vm::native("open", [&](script::Vm& v, const V&, script::Args) {
        v.then_call(v.lookup("init"), {V::integer(1)}, [](script::Vm&, const V& r) { return V::integer(r.i * 2); });
        return V{};
    }));
    vm.run(block(4, {
        in(Op::StaticDefine, "step"),
        function(Op::FunctionDefine, "inner", {}, 2,
                 {name(1, "pause"), in(Op::Eval), in(Op::Call, 0), in(Op::Pop), in(Op::IntConst, 10), in(Op::Pop), in(Op::SetState, 1)}),
        function(Op::FunctionDefine, "outer", {}, 4,
                 {name(1, "step"), in(Op::IntConst, 1), in(Op::Assign), in(Op::Pop),
                  name(2, "pause"), in(Op::Eval), in(Op::Call, 0), in(Op::Pop),
                  name(1, "step"), in(Op::IntConst, 2), in(Op::Assign), in(Op::Pop),
                  name(3, "inner"), in(Op::Eval), in(Op::Call, 0), in(Op::Eval), in(Op::IntConst, 1), in(Op::BinaryOperator, "+"), in(Op::Pop),
                  in(Op::SetState, 1)}),
        function(Op::FunctionDefine, "init", {"page"}, 2, {in(Op::IntConst, 3), in(Op::Pop), in(Op::SetState, 1)}),
        function(Op::FunctionDefine, "opener", {}, 2,
                 {name(1, "open"), in(Op::Eval), in(Op::Call, 0), in(Op::Eval), in(Op::IntConst, 1), in(Op::BinaryOperator, "+"), in(Op::Pop),
                  in(Op::SetState, 1)}),
    }));
    const std::shared_ptr<script::Task> t = vm.start(vm.lookup("outer"), {});
    CHECK(t->state == script::Task::State::Waiting && vm.lookup("step").i == 1 && waits == 1);
    CHECK(t->until && !t->until());
    go = true;
    CHECK(t->until());
    vm.resume(*t);
    CHECK(t->state == script::Task::State::Waiting && vm.lookup("step").i == 2 && waits == 2); // inside inner()
    vm.resume(*t);
    CHECK(t->state == script::Task::State::Done && t->result.i == 11);
    // The same call made from the program's side ends at once: its waits are passed over.
    CHECK(vm.call(vm.lookup("outer"), {}).i == 11 && waits == 4);
    // A native's chained call: the script function runs in the native's place.
    const std::shared_ptr<script::Task> o = vm.start(vm.lookup("opener"), {});
    CHECK(o->state == script::Task::State::Done && o->result.i == 7);
    CHECK(vm.call(vm.lookup("opener"), {}).i == 7 && vm.call(vm.lookup("open"), {}).i == 6);
    // A script error leaves the task failed, and the interpreter usable.
    vm.root()->define("broken", script::Vm::native("broken", [](script::Vm&, const V&, script::Args) -> V { throw script::ScriptError("no"); }));
    const std::shared_ptr<script::Task> bad = vm.start(vm.lookup("broken"), {});
    CHECK(bad->state == script::Task::State::Failed && bad->error == "no");
    CHECK(vm.call(vm.lookup("init"), {}).i == 3);
}

// A variable pushed without EVAL as an argument is the variable itself: the function sets it.
//   function set(out) { *out = 7; }            (VARIABLE_PUSH out, EVAL, 7, ASSIGN)
//   function relay(out) { set(out); }          (the pointer handed on)
//   function caller() { result = 1; relay(&result); other = result + 1; return other; }
TEST(vm_variables_passed_as_themselves) {
    using V = script::Value;
    script::Vm vm;
    V seen;
    vm.root()->define("show", script::Vm::native("show", [&](script::Vm&, const V&, script::Args a) {
        seen = a[0]; // the program's own functions are given the value
        return V{};
    }));
    vm.run(block(2, {
        function(Op::FunctionDefine, "set", {"out"}, 2,
                 {var({"out"}, 0), in(Op::Eval), in(Op::IntConst, 7), in(Op::Assign), in(Op::Pop), in(Op::SetState, 1)}),
        function(Op::FunctionDefine, "relay", {"out"}, 4,
                 {name(2, "set"), in(Op::Eval), var({"out"}, 0), in(Op::Eval), in(Op::Call, 1), in(Op::Pop),
                  name(3, "show"), in(Op::Eval), var({"out"}, 0), in(Op::Eval), in(Op::Call, 1), in(Op::Pop), in(Op::SetState, 1)}),
        function(Op::FunctionDefine, "caller", {}, 4,
                 {var({"result"}, 1), in(Op::IntConst, 1), in(Op::Assign), in(Op::Pop),
                  name(2, "relay"), in(Op::Eval), var({"result"}, 1), in(Op::Call, 1), in(Op::Pop),
                  var({"other"}, 3), var({"result"}, 1), in(Op::Eval), in(Op::IntConst, 1), in(Op::BinaryOperator, "+"), in(Op::Assign), in(Op::Pop),
                  var({"other"}, 3), in(Op::Eval), in(Op::Pop), in(Op::SetState, 1)}),
    }));
    CHECK(vm.call(vm.lookup("caller"), {}).i == 8);
    CHECK(seen.kind == script::Kind::Int && seen.i == 7);
}

// [a, b] = value: a value that is no list goes to the first name, a longer list's rest to the last one, as a list.
TEST(vm_list_assignment_of_other_lengths) {
    script::Vm vm;
    const auto names = [](const char* a, const char* b) {
        return std::vector<script::Instruction>{in(Op::StaticDefine, a), in(Op::StaticDefine, b)};
    };
    std::vector<script::Instruction> body;
    const auto add = [&](std::vector<script::Instruction> more) { body.insert(body.end(), more.begin(), more.end()); };
    add(names("one", "none")), add(names("head", "rest"));
    add({name(1, "one"), name(2, "none"), in(Op::IntConst, 1), in(Op::ListAssign, 2), in(Op::Pop)});
    add({name(3, "head"), name(4, "rest"), in(Op::IntConst, 5), in(Op::IntConst, 6), in(Op::IntConst, 7), in(Op::ArrayPush, 3), in(Op::ListAssign, 2), in(Op::Pop), in(Op::SetState, 0)});
    vm.run(block(5, body));
    CHECK(vm.lookup("one").i == 1 && vm.lookup("none").is_nil());
    CHECK(vm.lookup("head").i == 5 && vm.lookup("rest").items() && vm.lookup("rest").items()->size() == 2 && (*vm.lookup("rest").items())[1].i == 7);
}

// Every script of the discs runs its top level (the program's own classes stood in for), and
// the boot project's course list is what its script builds.
TEST(disc_scripts_run) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        auto loader = [&](const std::string& n) -> std::optional<Bytes> {
            std::string path = n;
            while (!path.empty() && path[0] == '/') path.erase(0, 1);
            const gt3r::Volume::Entry* e = disc->volume().find(path + ".adc");
            if (!e) return std::nullopt;
            return disc->volume().read(*e);
        };
        size_t ran = 0, stopped = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.size() < 4 || e.path.compare(e.path.size() - 4, 4, ".adc") != 0) continue;
            if (script::Script::version_of(disc->volume().read(e)) != 5) continue;
            script::Vm vm(loader);
            vm.stub_natives = true, vm.budget = 5'000'000; // a stand-in's answers can keep a loop going
            try {
                vm.require("/" + e.path.substr(0, e.path.size() - 4));
                ++ran;
            } catch (const script::ScriptError&) {
                ++stopped;
            }
        }
        std::printf("  %s: %zu scripts ran their top level, %zu stopped\n", disc->info().serial.c_str(), ran, stopped);
        CHECK(ran > 0 && stopped * 20 <= ran);
        if (disc->info().game != Game::GT4) continue;
        script::Vm vm(loader);
        vm.stub_natives = true;
        vm.require("/projects/boot/boot");
        const script::Value akasaka = vm.lookup("BootProject::CourseData::akasaka");
        CHECK(akasaka.kind == script::Kind::Object && vm.attribute(akasaka, "code").as_string() == "akasaka");
        CHECK(std::abs(vm.attribute(akasaka, "length").f - 5116.7f) < 0.01f && vm.attribute(akasaka, "has_reverse").i == 1);
        CHECK(vm.lookup("BootProject::openConfirmDialog").kind == script::Kind::Function);
    }
}

// A float as text as the program's printf writes it (US v1.01, 0x57DA20; docs/formats/script.md, "A float as text"): the
// digits cut against its powers of ten, so an exact half comes out one place low; %g's precision is 1 when none is given.
TEST(vm_float_texts_as_the_program) {
    using script::print_double;
    CHECK(print_double("%", 'f', 0.5) == "0.499999" && print_double("%", 'f', 1.0) == "1.000000" && print_double("%", 'f', 0.1f) == "0.100000");
    CHECK(print_double("%.2", 'f', 1.25) == "1.24" && print_double("%.1", 'f', 0.75) == "0.7" && print_double("%.2", 'f', 1234.5677490234375) == "1234.56");
    CHECK(print_double("%", 'f', -0.5) == "-0.499999" && print_double("%", 'f', 0.0) == "0.000000" && print_double("%", 'f', 100.0) == "100.000000");
    CHECK(print_double("%", 'g', 100.0) == "1e+02" && print_double("%", 'g', 22.0) == "2.2e+01" && print_double("%", 'g', 1.5) == "1.4");
    CHECK(print_double("%", 'g', 0.004999999888241291) == "0.0" && print_double("%", 'g', 0.125) == "0.1");
    CHECK(print_double("%8.2", 'f', 2.5) == "    2.49" && print_double("%-8.2", 'f', 2.5) == "2.49    " && print_double("%08.2", 'f', -2.5) == "-0002.49");
    const auto& powers = script::program_powers_of_ten();
    CHECK(powers[324] == 1.0 && powers[325] == 10.0 && powers[323] == 0.1 && powers[318] != 1e-6); // 1e-6 by five divisions is one step high
    script::Vm vm;
    auto call = [&](const script::Value& of, const char* method, std::vector<script::Value> args) { return vm.call(vm.attribute(of, method), args); };
    CHECK(call(script::Value::number(1.25f), "toString", {}).as_string() == "1.249999");
    CHECK(call(script::Value::string("%.2f"), "format", {script::Value::number(0.75f)}).as_string() == "0.74");
}

// The coverage marks (script::Coverage): functions named by their modules and classes, a name defined again kept apart,
// and the marks of a file merged with what it holds.
TEST(vm_coverage_names_and_marks) {
    using I = script::Instruction;
    I cls;
    cls.op = Op::ClassDefine, cls.text = "Point", cls.symbols = {"Object"};
    const std::vector<I> inner = {in(Op::IntConst, 1), in(Op::Pop), in(Op::SetState, 1)};
    const auto top = block(0, {module({"demo"}), cls, function(Op::MethodDefine, "sum", {}, 1, inner), in(Op::SetState, 0),
                               function(Op::FunctionDefine, "twice", {"v"}, 1, {function(Op::FunctionDefine, "inner", {}, 0, inner), in(Op::SetState, 1)}),
                               function(Op::FunctionDefine, "twice", {"v"}, 1, inner), in(Op::SetState, 0)});
    std::vector<std::string> names;
    script::Coverage::walk(*top, [&](const std::string& n, const script::Code&) { names.push_back(n); });
    const std::vector<std::string> want = {"(top)", "demo::Point::sum", "demo::twice", "demo::twice::inner", "demo::twice#2"};
    CHECK(names == want);

    const std::string path = (std::filesystem::temp_directory_path() / "gt4r-test-vm-coverage.txt").string();
    std::remove(path.c_str());
    script::Coverage a, b, both;
    a.merge("/f@00000001", "demo::twice", {1, 0, 0});
    b.merge("/f@00000001", "demo::twice", {0, 0, 1});
    b.merge("/f@00000001", "demo::twice#2", {0, 0});
    CHECK(a.write(path) && b.write(path) && both.read(path));
    CHECK(both.files.size() == 1);
    CHECK((both.files["/f@00000001"]["demo::twice"] == std::vector<u8>{1, 0, 1}));
    CHECK((both.files["/f@00000001"]["demo::twice#2"] == std::vector<u8>{0, 0}));
    std::remove(path.c_str());
    CHECK(script::Coverage::file_key("/f", ByteSpan()) == "/f@811c9dc5");
}
