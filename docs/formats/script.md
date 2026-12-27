# Scripts: `.adc`

Code: `src/gt4r/script/adc.*` (the files), `src/gt4r/script/vm.*` (the interpreter);
`gt4tool adc`, `gt4tool run`. The game's menus, game flow and settings are
script programs: the program file holds an interpreter and the classes the scripts drive
(`menu::MSound`, `menu::MGame`, ...). The US disc has 493 compiled scripts: 488 of bytecode
version 5, which all read (484,273 instructions, 4,653 functions), and five leftover files of
versions 1 to 3 under `script/primitive/`. The online public test's disc (SCUS-97436) has 612:
557 of version 7 (its own), 50 of version 5 and the five leftovers; versions 5 and 7 read
(570,025 instructions, 6,136 functions).

| Where | Files | What |
|---|---|---|
| `projects/GT4Application.adc` | 1 | The program's main script: loads the modules and the configuration |
| `projects/<name>/<name>.adc` | 40 | A menu project each (`boot`, `arcade`, `gtmode`, `option`, `race`, ...) |
| `config/*.adc` | 46 | Settings by build and show (`config-subaru`, `course`, ...) |
| `usedcar/*.adc` | 400 | The used-car lists by week |
| `script/` | 6 | `MenuClassDefine` and the leftovers |

## Layout

```
"ADCH", three digits of version ("005"), 0
a block of code
```

A block (a file's top level, or a function's body):

```
name     the source file ("MenuClassDefine.ad"): u16 length, the bytes
u32      parameters, then their names
u32      variable slots: the parameters, one spare, then every name the block uses
u32      value-stack entries the block needs
u32      instructions
each:    u32 source line, u8 opcode, operands
```

A *name* is `u16 length` and the bytes; a *path* is `u32 count` and that many names (a
variable's path lists each part and then the whole: `menu`, `MManager`, `menu::MManager`).

## Instructions

The opcodes are numbered in the alphabetical order of the classes that build them in the
program (`mArrayPush` ... `mVariablePush`, read from the loader's dispatch).

| # | Instruction | Operands |
|---|---|---|
| 0 | `ARRAY_PUSH` | u32 |
| 1 | `ASSIGN` | |
| 2 | `ATTRIBUTE_DEFINE` | name |
| 3 | `ATTRIBUTE_PUSH` | name |
| 4 | `BINARY_ASSIGN_OPERATOR` | name: the operator (`+=`) |
| 5 | `BINARY_OPERATOR` | name: the operator (`+`, `==`) |
| 6 | `CALL` | u32 arguments |
| 7 | `CLASS_DEFINE` | name, path: the base class |
| 8 | `EVAL` | |
| 9 | `FLOAT_CONST` | f32 |
| 10 | `FUNCTION_DEFINE` | name, a block |
| 11 | `IMPORT` | path: the module, name |
| 12 | `INT_CONST` | u32 |
| 13, 14, 15 | `JUMP`, `JUMP_NOT_ZERO`, `JUMP_ZERO` | u32: an instruction's number in the block |
| 16 | `LIST_ASSIGN` | u32 |
| 17 | `LOCAL_DEFINE` | name, u32 variable slot |
| 18, 19 | `LOGICAL_AND`, `LOGICAL_OR` | u32: an instruction's number |
| 20 | `METHOD_DEFINE` | name, a block |
| 21 | `MODULE_DEFINE` | path |
| 22, 23, 24 | `NIL_CONST`, `NOP`, `POP` | |
| 25 | `PRINT` | u32 |
| 26 | `REQUIRE` | |
| 27 | `SET_STATE` | u8 |
| 28 | `STATIC_DEFINE` | name |
| 29 | `STRING_CONST` | name: the string |
| 30 | `STRING_PUSH` | u32 |
| 31 | `THROW` | |
| 32 | `TRY_CATCH` | u32 |
| 33, 34 | `UNARY_ASSIGN_OPERATOR`, `UNARY_OPERATOR` | name: the operator |
| 35 | `UNDEF` | path |
| 36 | `VARIABLE_PUSH` | path, u32 variable slot |

Checked on every version 5 script of the disc: each block reads exactly the number of
instructions it gives, and a file ends where its top block does.

### Version 7

The online public test's scripts keep version 5's layout, block and instructions 0 to 36 with
one change, and add three (checked the same way on its 557 version 7 files):

| # | Instruction | Operands | Effect |
|---|---|---|---|
| 3 | `ATTRIBUTE_PUSH` | path: one name, or a scope's (`RaceType`, `car`, `RaceType::car`, only on the online page); the attribute is its last name before the whole | as in version 5 |
| 37 | `ATTRIBUTE_EVAL` | as `ATTRIBUTE_PUSH` | `ATTRIBUTE_PUSH` then `EVAL` |
| 38 | `VARIABLE_EVAL` | path, u32 variable slot | `VARIABLE_PUSH` then `EVAL` |
| 39 | `SOURCE_FILE` | name: a source file (`../share/page_util.ad`) | the source the following lines come from; nothing else |

A version 5 file with an opcode above 36 is not read.

What else its scripts ask that the retail discs' do not:

- A class's `new(...)` makes an object of it, as calling the class does (`http.new()`).
- A string's `beginWith(text)`: 1 when it starts with the text (`GetProductCode().beginWith("SCES")`).
- `MenuClassDefine` registers its prototypes with `MManager.registerPrimitives` (retail's `registerPrototypes`) and
  registers eight more classes: `MColorInterpolator`, `MComponent`, `MCompositeActor`, `MFaceColorInterpolator`,
  `MModelViewFace`, `MSBox`, `MScalarInterpolator`, `MVectorInterpolator`. Of these only `MComponent` is in its pages
  ([menu.md](menu.md) "The online public test's shared panels").
- `menu::MSystem`: `GetMusicRegionCode()` (its `config-beta` picks the music lists by `"us"`, `"uk"`, `"jp"`: the disc's
  region code), `GetProductCode()` (the disc's product code, `SCUS-97436`), `IsNetworkEnable()` (its application script
  makes `MNetwork()` only when it answers true; retail's always makes it: true).
- `MOption.entrance_addr`, `entrance_port`: the network options' entrance server. Kept with the options; nothing connects
  to it, and its program holds no address of its own.
- `menu::MHttp` (its network pages' `share/http.ad`: `setProxyByNetConf`, `getXml(url)`, `postXml(url, arg)`): here a
  client that connects nowhere, every request answering nil, as on a console with no connection.
- `TextFace.localized_text_page`: the page whose texts a face's key is looked up in, as a module path
  (`"GTmodeProject::Template"`).
- Names spelled otherwise: `GTmodeProject::getViolatedRegulation` (retail's `getViolatedRegulatoin`), and arcade's paint
  in `ArcadeProject::CarRoot::last_color_index` (retail's `current_col`).

No script on the discs has `LOCAL_DEFINE`, `THROW`, `TRY_CATCH` or `UNDEF`.

## What the instructions do

The interpreter keeps, per call, a stack of values and the block's variable slots; a module
stack (which module definitions land in); and one register for the last value popped, which
is what a function returns. A value is nil, an int (32 bits), a float (32 bits), a string, an
array, an object, a module or class, or a function (the program's `hNil`, `hInt`, `hFloat`,
`hString`, `hArray`, `hObject`, `hModule`, `hClass`, `h...Function`); there is no map and no
boolean (comparisons give the ints 0 and 1).

Read from the program's instruction classes (each one's "execute" is slot 9 of its vtable) and
from how the compiler uses them; then checked two ways: a count of pushes and pops along every
path of every block of the disc never goes below zero nor above the stack size the block
declares, and the interpreter runs the scripts themselves.

| Instruction | Effect |
|---|---|
| `VARIABLE_PUSH` | Pushes a *reference* to a variable. One name: the block's own variable (made on first use, kept in its slot). A path: a name in reach, looked up once and kept in the slot: the object's own attributes and methods in a method, what `IMPORT` brought, then each module from the current one outward to `main`; the path's further parts are members (`main`, `menu`, `MSound`) |
| `ATTRIBUTE_PUSH` | Pops an object, pushes a reference to its member of that name. `value` of a number, a string or nil that `EVAL` just read from a variable is the variable itself: `count.value = 3` assigns `count` (numbers are objects in the program) |
| `EVAL` | Replaces a reference on top of the stack with its value. A variable that holds a pointer (below) gives the pointer |
| `ASSIGN` | Pops a value and a reference, stores, pushes the value |
| `LIST_ASSIGN n` | `[a, b] = list`: pops the list and n references, stores an element in each, pushes the list. A value that is no list counts as a list of itself; a name past the list's end becomes nil; when the list is longer, the last name gets a list of the rest |
| `POP` | Pops a value into the result register |
| `CALL n` | Pops n arguments and the callee, pushes the call's result. Calling a class makes an object (its attributes nil), runs its `__init__` method and gives the object. A call of the program's that waits (below) holds the script there |
| `INT_CONST`, `FLOAT_CONST`, `STRING_CONST`, `NIL_CONST` | Push the constant |
| `ARRAY_PUSH n` | Pops n values, pushes an array of them |
| `STRING_PUSH n` | Pops n values, pushes them joined as text: each one's text (its class's `toString`), a nil adding nothing (nil is an empty slot of the program's stack, which mStringPush passes over: 0x503748 in SCUS-97436). `STRING_PUSH 0` pushes the empty text (Spec II's scripts write `""` so) |
| `PRINT n` | Pops n values and writes them; pushes nil |
| `BINARY_OPERATOR` | Pops two values, pushes the result: the left value's operator on the right one (below). `[]` gives a reference: an array's element (assigning past the end grows the array), or an object's or module's member by name (`page["open"]`; nil for a widget that has nothing of that name) |
| `UNARY_OPERATOR` | `!`, `-@`, `+@`, `~` on the top value |
| `BINARY_ASSIGN_OPERATOR` | `a += b`: pops the value and the reference, stores, pushes the result |
| `UNARY_ASSIGN_OPERATOR` | `@++`, `@--` push the value before; `++@`, `--@` the value after |
| `JUMP`, `JUMP_ZERO`, `JUMP_NOT_ZERO` | The conditional ones pop the value they test: its integer (below), 0 or not |
| `LOGICAL_AND`, `LOGICAL_OR` | `a && b`: when the top value settles the result it stays and the jump is taken; otherwise the `POP` that follows drops it and `b` is evaluated |
| `MODULE_DEFINE` | Enters a module: the one of that name in reach, or a new one in the current module. A path names nested ones (`BootProject`, `MovieRoot`, `Mpeg`) |
| `CLASS_DEFINE` | Enters a class of the current module, with its base class |
| `SET_STATE 0` | Leaves the module or class entered last; at a file's top, ends it |
| `SET_STATE 1` | Returns (the result register holds the value: `return x` is `x`, `POP`, `SET_STATE 1`) |
| `FUNCTION_DEFINE`, `METHOD_DEFINE` | Define the function in the current module or class. A method runs with its object: the object's attributes are names in reach |
| `STATIC_DEFINE` | A variable of the current module |
| `ATTRIBUTE_DEFINE` | An attribute every object of the current class gets |
| `IMPORT` | Brings one name of a module, or all (`*`), in reach of the block and of the module's other functions (Prologue's `onLoad` imports `MMovieFace` for its pages) |
| `REQUIRE` | Pops a name. `menu`, `gt4app`: one of the program's own modules, filled into the current module. `/config/course`: a script file (`config/course.adc`), run in the current module; a bare name is a file beside the one running. Names are in any case (`us_carlist` for `US_carlist.adc`) |

## Values of two kinds

`gt4r_diff <disc> script` checks the program's value classes in the interpreter. It compares their operators on ints, floats
and texts and each value's integer and float with ours. All 30,670 cases match on US v1.01, Japan v1.05 and the online
public test. Japan uses the US slots with its own class tables (hInt 0x66B1D8, hFloat 0x66ADB0, hString 0x66C2B8).
The online public test's operators use slots 25 to 53.

An operator is a slot of the left value's vtable (22 to 49, in the order `+ - * / % ** == != > >= < <= ! || && -@ +@ ++@
--@ @++ @-- & | ^ << >> ~ []`: the table at 0x619CA8 the loader reads an operator's name into, 0x30B358); the
`BINARY_ASSIGN_OPERATOR`s (`+=`) are the same operators. Nil is a null value: when either side is nil, nil's operators
answer, and its `==` is true when both are nil (`!=` the opposite). An operator a value's class does not have (a text's
`* / % **` and bit operators, a float's bit operators, an object's arithmetic and order), and nil's other operators, are
hObject's (0x30ADA0; 0x4F3DE0 on the online public test): the left value's class is asked for a member named after the
operator, and with none the result is nil, so `5 + nil` and `"a" * 2` are nil. With a nil on the left the console asks
through nothing (here: the script stops). An object, an array, a module or a function has `==` and `!=` of its own: the
same value or not (❓ here two arrays' `+` joins them; no script was seen to ask it).

| Left | Right side taken as | Operators |
|---|---|---|
| int (hInt 0x2FCA50...) | its integer | all but `[]`; an int: 32-bit wrapping, `/` and `%` truncate, by 0 the console traps (here: the script stops), shifts by the low 5 bits, `>>` arithmetic; `**` is powf of the two as floats, truncated (❓ our host's powf; no script on the discs uses `**`) |
| float (hFloat 0x2F7D48...) | its float | `+ - * /` the EE's (chopped, no infinity: a division by 0 is ±max), `%` fmodf (0x57D788: the left when it is the smaller, a zero of its sign by 0, else the exact remainder), comparisons as the FPU compares (+0 = −0); no bit operators |
| text (hString 0x3124F8...) | its text | `+` joins, `-` takes out the first place the right text is found (the left text when it is not there), `== != < <= > >=` compare the bytes |

A value's integer (vtable slot 11, +0x58): an int's own; a float's truncated (cvt.w.s, saturating); a text's strtol base 10
(64 bits, the low 32 kept: "12abc" is 12, " 42" 42, "0x10" 0); any other value's 0. On the online public test's program
(SCUS-97436, slot 13, 0x4FB050; Gran Turismo 4 Spec II runs on it) a text of `0x` or `0X` and a hexadecimal digit is the
hexadecimal digits after it, by strtol base 16 ("0x10" is 16, "0X1p3" 1, "0xFFFFFFFF" −1); others as on US v1.01. Its float (slot 12): an int converted
(cvt.s.w); a text's atof (0x5A2F70), decimal only ("0x10", "inf" and "nan" are 0; a number followed by an `e` with no
digits is 0: "1e" is 0; a zero is +0 whatever its sign: "-0" is +0), the double made a float by chopping (0x57FA48: "0.1" is 0x3DCCCCCC, not the nearest ...CD; past
the largest float the exponent 255 is an ordinary one); any other value's 0. Its text (slot 3): an int's `%d`, a float's
`%f` (below).

So the left side decides: `5 + "12"` is 17 and `"5" + 12` is "512"; `2 == 2.5` is 1 and `2.5 == 2` is 0; `1 + 0.5` is 1.

**A test** (`JUMP_ZERO`, `JUMP_NOT_ZERO`, `LOGICAL_AND`, `LOGICAL_OR`; 0x31C858...) is the value's integer: a float between
−1 and 1, a text that does not start with a number, and every array, object, module and function are false. `!` is the
int's or the float's integer being 0; `-@` and `+@` are an int's and a float's, `~` an int's; on other values each is
hObject's, a nil (mUnaryOperator 0x3207C8). On nil the console calls through nothing (here: `!` is 1, the others stop).
(On the console nil's integer is read through a null pointer; here nil is false.)

`gt4tool script-ops <disc>` counts the operators the disc's scripts use (no `**`; 803 `!`) and lists their float formats;
`gt4tool script-ops <disc> sweep` runs the script functions the Car database's pages call (the dealers' spec sheet, the
tune shops' parts, every event's regulations) on every car: no script error on the four discs (722 / 730 / 711 cars, about
100,000 regulation checks each; Prologue's 83 cars have no events). With `GT4R_VM_NOTES=<file>` (or `script::mixed_notes`)
the interpreter counts the places where an operator or a test meets kinds a native of ours giving another kind than the
program's would explain (an int times a fraction, an int against a text, a test of a float or an object).

**Lenient paths.** `GT4R_VM_LENIENT=<file>` (or `script::lenient_trace`) counts, by script position ("file:line what
[the program's function running]"), every place where ours answers a case the program's code does not plainly define or
that was not compared with it: a name asked of nil, a call of what is no function, a stand-in, an operator on two kinds
(a text taken as a number and how: all of it a number, an empty text, a number with more after it, no number), a float made
an int, a division by 0, a shift of 32 or more, an int that wraps, a test of nil, a text or an object, `!` of what is no
number, an element outside an array, a list assigned to more or fewer names, a nil, an array or an object joined as
text, `format` and `build` given too few, too many or other kinds of arguments, `at`, `substr` and `erase` outside the
text or array, a sort with equal keys or a compare function that contradicts itself, a native's arguments read as a kind
they are not or missing (`arg_int`, `arg_number`, `arg_text`), the kinds of the arguments each of the program's
functions was given, a script function given more or fewer arguments than it names, and every script error. The counts
are written to the file at the run's end; off, each place costs one test.

**A float as text** (`script/float_text.*`). `toString`, `STRING_PUSH`, a text's `+` (`%f`) and `format` (`%f %e %E %g
%G`) print the float made a double (0x57FB50: exact; exponent 0 is 0, exponent 255 an ordinary one) through the program's
own sprintf (0x57DA20; the formatter 0x57DE48), which does not round:

- *Its powers of ten* (0x6CCBD8): 633 doubles, 10^-324 to 10^308. 10^k (k > 0) is 10^(k-1) times 10, 10^-k is
  10^-(k-1) divided by 10, each rounded to the nearest, so most negative powers are a step or more above the nearest
  double to the power (10^-6 is ...8E, not ...8D; 300 of the 324 are off, and 240 of the 308 positive ones).
- *The first digit's power*: the table's largest entry not above the value, by halving (low 0, high 633, starting at
  316; the doubles' bits compared as whole numbers; equal stops). Zero is 10^0.
- *The digits*, from that power down, one per power: the value and each power as 53-bit whole numbers with their binary
  exponents; what is left is shifted to the power's exponent (none when its exponent is the smaller: the digit is 0), the
  digit is the times the power goes out of it, and the rest is shifted back up to 53 bits. Exact, and cut: 0.5 is 4 x 0.1
  and 0.0999... left, so `%f` of 0.5 is "0.499999", `%.2f` of 1.25 "1.24", `%.1f` of 0.75 "0.7"; 0.1f (0.100000001...) is
  "0.100000".
- *How many*: `%f` the whole part's digits (one when below 1) and the precision (6 when none given, 0 for a point alone);
  `%e` one and the precision. Never past 10^-323.
- *%g*: the precision is 1 when none or 0 is given. With the first digit's power below -4 or not below the precision it is
  `%e` (`%G`: `%E`) without the zeros at the end (and without the point when nothing is left after it, unless `#`);
  otherwise `%f` with that precision as its number of decimals: `%g` of 100 is "1e+02", of 22 "2.2e+01", of 1.5 "1.4",
  of 0.005 "0.0".
- *After the digits*, zeros to the full length: `%f` the whole digits, the point and the precision, plus one more when
  the precision is 0 (`%.0f` of 5 is "50"; `%#.0f` adds the byte left in the digits' buffer where the point would be, from
  whatever the program printed before: here a point); `%e` likewise, one digit, the point, the precision (`%.0e` of 5 is "50e+00").
- *The exponent*: the letter, its sign, and two digits (three from 100).
- *The sign*: `-` for a negative (also -0), else `+` with the flag `+`, else a space with the flag ` `. A width pads with
  spaces before, or after with `-`; with `0` zeros after the sign (`0` wins over `-`).

`gt4r_diff <disc> script` runs the program's conversion and sprintf on 449 floats (exponent 255 and the smallest among
them) in 24 conversions against ours ("float texts": 10,776 of 10,776 equal) and its table against ours ("powers of
ten"). The discs' scripts have one float format, `"%.2f"` (option's `setupSliderFloat` of the Pane's Zoom and Aspect
sliders).

A compiled statement can leave a value behind on the stack (an expression whose result is not
used and not popped), so the stack is the call's own and is dropped with it.

**A variable passed as itself.** Where the source gives a variable and not its value (an
"out" argument: the caller's `result` that the function sets), the compiled code pushes the
variable and leaves the `EVAL` out. As an argument of a script function, or as the right side
of an assignment to a variable, such a push is a *pointer* to the variable: reading it gives
the variable's value, and `VARIABLE_PUSH p`, `EVAL`, value, `ASSIGN` sets the variable it
points to (the memory card code's `resultRef`). The program's own functions are given values.

## Calls that wait

The program runs scripts on threads: a script that calls `context.sync(seconds)` stops there
while the pictures go on, and one that opens a dialog waits inside the call for the answer
([menu.md](menu.md), "Scripts wait"). The interpreter has no threads; a call is a *task*
(`Vm::start`, `Vm::resume`): the frames of the script functions it is in, kept as data, so a
function of the program's can ask to wait (`Vm::wait(until, then)`) and the task is taken up
again where it stopped, any number of calls deep. A function of the program's can also hand
over to a script function and go on with its result (`Vm::then_call`). `Vm::call` runs a call
to its end, passing over the waits (the tools and tests that want an answer at once).

## Built-in members

The names are the program's (the tables its value classes register); what each does is
written from how the scripts use it, not yet compared with the program's own code:

| Of | Members |
|---|---|
| Any value | `toString()`, `toInt()`, `toFloat()` |
| String | `size`, `at(i)` (the character's code; nil outside the text), `substr(from, length)` (a negative length: the rest; none: the text), `split(separator)` (to a NUL), `format(...)` (each argument by its own kind into one vsprintf, 0x315918, ❓ here a conversion given another kind converts the value, no script was seen to; the text ends at a NUL: a `%c` of 0 ends it), `build(...)`, `upcase()`, `downcase()`, `beginWith(text)`, `endWith(text)` |
| Array | `size`, `push(v)`, `pop()`, `shift()`, `unshift(v)`, `erase(i)`, `join(separator)`, `sort(compare)`, `bsearch(value)` |
| Module | `name`, `defined(name)`, `defineStatic(name, value)`, `removeStatic(name)`, `clearStatic()`, `load(file)` (runs a script beside its own in the module); a class's `new(...)` |

`format` takes C's conversions and one of the program's own: `%t` writes a whole number with
a point before its last digits, as many as the precision (`"%.1t"` of 123 is `12.3`, of 5
`0.5`; the program's 0x493918, US v1.01). The menus give tenths and hundredths this way
(`"%.2t%s/%s%s"`: a torque, its unit, the engine speed, its unit).

`build` puts the n-th argument, as text, in place of each `{n}` (the program splits the text at
`{` and `}`, 0x315B78): `"{0} Race No. {1}"`. ❓ A mark with no such argument is left as it is.

`Array(n)` makes an array of n nils. `sort()` with no function compares the items' texts (the
program's `StringCompare`, 0x64E058 in SCUS-97436): 10 stands before 9, and arrays of
`[key, item]` go by their keys' texts, since an array's text is `(Array: [2]{key,item})`, cut
short past 128 characters. Either way the order is the program's introsort, which does not keep
equal items in place. `bsearch(value)` looks in an array sorted so for the value's text and gives
the index of the first match it meets, or -1.

`Math` has `sin`, `cos`, `tan` and `atan` of a number in radians.

Not written: the array's `pack`, `move`; `Path`, `Time`, `FileIO`, `Thread`, `ThreadGroup`, `Exception`, `System`.

## What the scripts ask of the program

`gt4tool run <disc>` runs every script's top level with stand-ins for the program's own
classes and counts what is asked of them: 485 of the 488 scripts run to their end (three need
a real answer: the configuration file's name, the region code, a widget's children). The main
script loads the program's `menu` and `gt4app` modules into `menu`, makes
`menu::MSound()`, `MNetwork()`, `MShell()`, `MGame()`, runs `/script/MenuClassDefine` (which
registers the widget classes with `menu::MManager().registerClass`) and the configuration
script `menu::MGame::getConfigScriptFile()` names. A menu project's script fills the module
of its name (`BootProject`) with a module per page and widget, holding the event functions
(`onInitialize`, `onKeyPress`, `onCancel`, ...) the program calls.

The program's classes the menus use (the widgets, the actors, the game's state) are in
[menu.md](menu.md) ("Running"). The program registers 199 classes with the interpreter, each
with its attributes, methods and static functions by name (US v1.01: a method through
0x2F3818, an attribute's getter and setter through 0x2F3860, a static function through
0x3068A8, a constructor through 0x306780, the base class through 0x2F3A30).

## Stand-ins

A name of the program's that nothing here provides (a class, a member, a module, a script file) can be a *stand-in*
(`script::Stub`): any member of it is another, calling it gives another, and the interpreter counts what was asked of it
(`Vm::stub_uses`; `gt4tool menu-run <disc> <project> ... stubs`). A stand-in is not the program's answer: a test of one
cannot be right on purpose, so a flow that reaches one may take a path the original never takes. How they behave is
`script::stub_mode`, for the whole process (`GT4R_STUBS`):

| Mode | A stand-in | Use |
|---|---|---|
| `record` | tests true; counted | play (the default) |
| `false` | tests false (`!` of it true); counted | a check of how much a flow leans on them |
| `fail` | a script error, unless `menu/stand_ins.cpp` lists its name with the reason it may stay | the checks |

The program's side asking a script for a name (`Vm::lookup`: a page module, a script function) gets nil for one that is not
there and makes no stand-in. `GT4R_STUB_LOG=<file>` appends each menu runtime's stand-ins to a file when it ends.

`disc_menu_reaches_only_known_stand_ins` runs long flows on every Gran Turismo 4 disc given and fails on a stand-in the list
does not have: the title and arcade to a race (strict), Gran Turismo mode with a car bought, then every place of the map
(the course lists, Photo Travel, four nations' dealers, the tuner cars, the three used car lots, the event halls, missions,
endurance, the licenses, the replay theater and the music's slide show run, GT Auto), the car's maker's tune shop (a part
bought and fitted), Home's garage, photo lab, diary, status, options, trade and save; and, without a console's card, a first
boot through the name entry to the title. Korea's disc runs with Korea's lists (`KR_carlist`). The online public test's title
comes up on Online (its network pages, not part of these flows): the strict flow goes down to Arcade first.

What the flows reach, by disc (Prologue's and the Analyzer's from the whole suite run with `GT4R_STUB_LOG`, before the fixes below):

| | US 1.01 | Japan (SCPS-17001) | Korea (SCKA-30001) | Prologue |
|---|---|---|---|---|
| `menu::MEyetoy` (13 names: the camera, `connected`) | yes | yes | yes | |
| `menu::MBox` (MenuClassDefine's grid box) | | | | yes |
| `MGame::getVersionBranch` (the options' build) | | | | yes |
| `MGame::setLoadingMode` (the loading pictures) | | | | yes: known |
| `RaceCourseMapFace.display_span`, `display_main_point` (the Analyzer's course map) | yes | | | |
| `load US_carlist`, then `InitData`, `CarData`, `PresentData`, `PresentTimeData` (about 200 names) | | | read as region `us` | |
| `SelectBox.dummyProgress` (ours: the tune shop's lookup) | yes | yes | yes | |
| left | none | none | none | `MGame::setLoadingMode` |

The whole suite (all four discs, `GT4R_STUB_LOG`) reaches three more, on the known list with their reasons:
`menu::MMemorycardProgress` (Prologue's card progress bar), `MOption.language_for_unit` (arcade's options; ours registers it
for Japan's program only, ❓ the other programs' `MOption` not read), `MActivateEvent.can_focus` (❓ the script that asks it is
not traced). Korea read as `us` also reaches the car lists above.

- `MEyetoy` is the USB camera; the Nike One 2022 (`nike_one_04`) is given only through it. Gran Turismo mode's NationRoot
  opens it on the USA dealers page and offers the Nike dealer when it is `connected` (or the car is already won). Choosing
  the dealer runs `check_camera` ("now checking USB Camera", up to 180 pictures of `update_camera` until `connected`), then
  "USB Camera found. Go to next phase" and the T-shirt page, EyetoyRoot. That page gives its camera face (`EyetoyFace`) a
  `processor`, an `MGTShirt` recognizer, and turns its `recognizing` on; the program calls the face's
  `onGTShirtRecognized(context, x, y, w, h)` when it sees the GT T-shirt. The script takes it once nothing has been pressed
  for 4 seconds (`time_after_last_input > 4`), turns `recognizing` off and runs `getting_action`: the logos, "you got a
  car", `game.setCarAvailable`, `garage.addNewCar` and `calendar.putPresentCarEvent` of the car, then its OK.
  The stand-in tested true, so the dealer showed, but what the page did with a stand-in camera was not the program's.
  Ours (`game_natives.cpp`): the camera is always connected (a camera face's `device` is one too) and always sees the
  shirt (`step_eyetoy_face`: each picture while `recognizing`), so every player gets the car through the game's own pages.
- `MBox` is Prologue's name for the class the later programs call `MMBox`; now registered.
- Prologue's options page lines up its pages by `MGame.getVersionBranch()`: `"subaru"` or `"subaru-tms"` (the show
  builds) Network, LAN, Screen, Sound, Load, Save; `"prologue"` (or coming from the prologue project) Screen, Game, Sound,
  Pad, Default. A stand-in compared is a stand-in, which tested true, so Prologue's options had the show build's pages.
  Prologue's program answers `"prologue"` (SCPS-15055 v1.01: 0x113FB8, registered by 0x126860); ours now too.
- Prologue's `MGame.setLoadingMode("capture" | "default")` sets the program's loading pictures; the app shows its own
  loading and the value is not used. On the known list.
- The Analyzer's script sets its course map's `display_span` and `display_main_point` (0 or 1); now that widget's
  attributes (the map is not drawn).
- Korea's disc has `KR_carlist`, not `US_carlist`: read as region `us` its arcade course categories are empty and Gran
  Turismo mode's car lists are stand-ins. Read as `kr` nothing is a stand-in. Korea's newer `gtmode` (the auto-save
  functions `autoSave`, `autoSaveImpl`, `clearAutoSaveDisabled`, `makeEnable`, `hasPrevCar`, the `CarViewRoot` page) is
  script code; what it asks of the program (`MMemoryCardManager.clearAutoSaveDisabled`, `isAutoSaveDisabled`) is written.
- The tune shop's lookup asked the select box for `dummyProgress` as a member, which made a stand-in where the page was
  not loaded; it looks the name up first now.

The known list (`menu/stand_ins.cpp`) has these four. The official online service's classes (MNetwork's account and lobby, MHttp,
MDnas, ...), the printer and the program's own checks listed under "missing" in [../RULES_AUDIT.md](../RULES_AUDIT.md) are
not reached by these flows; one that is reached goes on the list with its reason, or is written.

## Where our side names the scripts

The program's side is keyed on the scripts' names in these places. The pages, the script functions and statics and the
answers' texts are checked on the US, Japanese and Korean discs (`disc_menu_script_names_we_use_are_on_each_disc`; the
title's `Save` in the flows above): all are on all three, but for one text (below). The other texts and the events are not
checked.

| Kind | Names | Where |
|---|---|---|
| Projects, pages | boot's `CheckRoot` (its sound, no console card), labomode's `ReplayTheaterRoot` (the replay sequences), arcade's `TopRoot` and its `Save` (the saves page, no console card), gtmode's `TopRoot` and `HomeRoot` (the page a loaded game opens on), arcade's `CourseRoot` and gtmode's `EventCourseRoot` and `CourseEntryRoot` (the course built ahead) | `runtime.cpp`, `game_natives.cpp` |
| Script functions and statics | `StartProject`, `last_strap`, `TopProject`, `setNextDemo`, `DemonstrationFiles`, `MpegRoot`, `DemonstrationSlideNum`; gtmode's `TuningApplyRoot` (`ScrollBox::SelectBox::dummyProgress`, `getPartsCondition`, `set_parts_consistent`), `EventCourseRoot::last_select_race`, `openProgressDialog`, `setProgress`, `closeProgressDialog`, `getPartsShopName`, `getPartsName`, `getViolatedRegulatoin`, `getRaceEventRecordStatistics`, `EventData::AllEvents`, `EventData::PhotoStageList`, `getEventLevelByRaceCode`, `isChampionship`, `extractSubRaceCode`, `wonRace`, `PresentData`, `PresentRoot::makeColumn`, `NationData`, `DealerData`; arcade's `MakerData`, `MakerRoot`, `GameRoot::set_enemy_cars`, `current_game`, `current_crs`, `current_car`, `current_col`; option's `KeyconfigRoot::port`, `peripheral` | `game_natives.cpp`, `car_database.cpp`, `mod_car_lists.cpp`, `save_editor*.cpp`, `game_progress.cpp`, `game_demo.cpp`, `game_replays.cpp`, `app/screen_*.cpp` |
| Texts (a page's module and a message's key) | the card questions answered without a card: BootProject's `CheckRoot`, `EntryRoot`, `ExplainRoot`, gtmode's `StatusRoot`, arcade's `TopRoot`, `MemoryCard` (about 60 keys); the card texts reworded in English; the save editor's and Car database's names (`NationRoot`, `TuningRoot`, `EventHallRoot`, `MissionRoot`, `SettingRoot`, ...) | `no_card.cpp`, `save_editor*.cpp`, `car_database.cpp` |
| Script events beyond the common ones | `onPopupOpen`, `onPopupClosed`, `onStepChanged`, `onValueDisabled`, `onLoggerAnalyzeFinish`, `onLoggerMenu`, `onLoggerPopup`, `onPhotoViewDisable`, `onFocusOff`, `onEnter`, `onLeave`, `onSceneViewFinish`, `onMovieFinish`, `onStreamFinish` | the widget classes, `logger.cpp`, `photo_natives.cpp`, `app/` |

Japan's disc has no `MemoryCard` text `different_card_retry?_2`, so that answer never applies there. The names of a class's
own parts (`popup`, `clip`, `space`, `vbox`, `pinch`, the arrows) are the program's widget classes', not the scripts'.

❓ `TRY_CATCH` and the instructions no script uses; the other built-ins compared with the
program; `Thread` and `ThreadGroup` as the scripts could use them themselves.
