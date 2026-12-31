#pragma once

// The menu tests on layouts made up here: a runtime without files, and calls, members and natives of its script.

#include "gt4r/menu/runtime.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace {

inline gt4r::menu::FileReader no_files() {
    return [](const std::string&) -> std::optional<gt4r::Bytes> { return std::nullopt; };
}

using gt4r::script::Value;
inline Value call(gt4r::script::Vm& vm, const Value& of, const char* method, std::vector<Value> args = {}) { return vm.call(vm.attribute(of, method), args); }
inline void assign(gt4r::script::Vm& vm, const Value& of, const char* member, const Value& v) { vm.member(of, member)->set(vm, v); }
inline Value native(std::function<Value(gt4r::script::Vm&, gt4r::script::Args)> fn) {
    return gt4r::script::Vm::native("test", [fn](gt4r::script::Vm& vm, const Value&, gt4r::script::Args a) { return fn(vm, a); });
}

} // namespace
