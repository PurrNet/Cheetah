// Where a call can stand in GDScript, for effects.mjs.
import { effects } from "../../effects.mjs";

const tabs = text => text.replace(/^(?=.)/gm, "\t");
const source = places => `enum Kind { NONE, ONE, TWO, THREE }
class Cell:
	var a := 0
	var b := 0
	func sum(more: int) -> int:
		return a + b * 2 + more
var trace := 0
var n := 0
var r := 0
var s := ""
var b := false
var f := 0.0
var kind := Kind.NONE
var at := Vector3.ZERO
var spot := Vector2i.ZERO
var list: Array[int] = []
var map: Dictionary[int, int] = {}
var cell: Cell = Cell.new()
var age := 0
var shots := 0
var open := false
var marks: Array[int] = []
var other: It = null
var near: It = null
var wide: int:
	get:
		return shots * 2
func bump(k: int) -> int:
	trace = trace % 10000000 * 10 + k
	n += 1
	return k
func fire(k: int) -> bool:
	bump(k)
	return k % 2 == 1
func text(k: int) -> String:
	bump(k)
	return "n" + str(k)
func which(k: int) -> Kind:
	bump(k)
	return (k % 4) as Kind
func part(k: int) -> float:
	bump(k)
	return k * 0.5
func place(k: int) -> Vector3:
	bump(k)
	return Vector3(k, k + 1, 0)
func pick(k: int) -> It:
	bump(k)
	return self
func found(k: int) -> It:
	bump(k)
	return self if k % 2 == 1 else null
func mix(x: int, y: int, z: int = 3) -> int:
	return x * 100 + y * 10 + z
func raise(by: int, more: int = 2) -> int:
	age += by
	return age + more
func is_size(size: int) -> bool:
	return shots == size
${places.map(({ name, members, lines }) => `${members && members + "\n"}func go_${name}() -> int:\n${tabs(lines)}\n\treturn r`).join("\n")}
func reset() -> void:
	trace = 0
	n = 0
	r = 0
	s = ""
	b = false
	f = 0.0
	kind = Kind.NONE
	at = Vector3.ZERO
	spot = Vector2i.ZERO
	list = [5, 6, 7]
	map = {1: 10, 2: 20, 3: 30}
	cell.a = 0
	cell.b = 0
	age = 2
	shots = 3
	open = false
	marks = [6, 5, 4]
	other = null
	near = self
func tell(called: String, got: int) -> void:
	print(called, " ", trace, " ", n, " ", got, " ", r, " [", s, "] ", b, " ", int(f * 8), " ", int(kind), " ", int(at.x), " ", int(at.y), " ", spot.x, " ", spot.y)
	print(called, " ", cell.a, " ", cell.b, " ", age, " ", shots, " ", open, " ", other == null)
	var all := list.size()
	for x in list:
		all = (all * 11 + x) % 99991
	var some := marks.size()
	for x in marks:
		some = (some * 11 + x) % 99991
	var pairs := map.size()
	for i in 20:
		pairs = (pairs * 11 + (map[i] if map.has(i) else 0)) % 99991
	print(called, " ", all, " ", some, " ", pairs)
func go() -> void:
${places.map(({ name }) => `\treset()\n\ttell("${name}", go_${name}())`).join("\n")}
`;

const calls = {
    int: ["bump(@)", "n", "trace", "age", "self.shots"],
    plain: ["n"],
    bool: ["fire(@)", "n > 1", "open"],
    text: ["text(@)", "s"],
    kind: ["which(@)"],
    float: ["part(@)", "f"],
    vector: ["place(@)", "at"],
    gate: ["pick(@)", "self"],
    found: ["found(@)"],
    line: ["bump(@)", "n += 1", "r = bump(@)"],
};

// What the calls change, and an object that no call gives
const reads = { int: ["trace", "1"], plain: ["self.trace", "list[n % 3]", "self.list[n % 3]", "near.age", "self.near.age", "near.marks[n % 3]", "cell.a"], bool: ["(trace != 1)"], text: ["(\"n%d\" % trace)"], float: ["(trace * 0.5)"], vector: ["Vector3(trace, n, 0)"], gate: ["near", "self.near", "(near if n == 0 else near.other)"], found: ["near"] };

const nothing = { found: "found(@ * 2)" };

const shows = {
    int: "r = #int",
    plain: "r = #plain",
    bool: "b = #bool",
    text: "s = #text",
    kind: "kind = #kind",
    float: "f = #float",
    vector: "at = #vector",
    gate: "r = #gate.age",
    found: "r = 1 if #found == null else 2",
};

const places = {
    int: [
        "#int + #int", "#int - #int * #int", "-#int", "~#int", "#int / #int", "#int << (#int & 3)", "(#int)", "int(#int * 0.5)", "int(#float)", "#int ** 2",
        "#int if #bool else #int", "mix(#int, #int)", "mix(#int, #int, #int)", "self.mix(#int, #int)", "list[#int % 3]", "map[#int % 3 + 1]", "map.get(#int, #int)",
        "#gate.age", "#gate.raise(#int)", "#gate.raise(#int, #int)", "#gate.wide", "#gate.marks[#int % 3]", "#gate.marks.size()", "#gate.cell.a", "cell.sum(#int)", "#gate.cell.sum(#int)", "#gate.spot.x",
        "int(#vector.x)", "int(Vector3(#int, #int, #int).y)", "Vector2i(#int, #int).y", "int((#vector + #vector).x)", "int(#vector.dot(#vector))", "int(#vector.lerp(#vector, #float).x)", "int(#vector.distance_squared_to(#vector))",
        "#text.length()", "#text.find(#text)", "(\"4\" + str(#int)).to_int()", "int(#kind)", "maxi(#int, #int)", "mini(#int, #int)", "absi(#int)", "clampi(#int, #int, #int + 9)", "signi(#int)", "posmod(#int, 3)", "wrapi(#int, 0, #int)", "roundi(#float)", "max(#int, #int)", "min(#int, #int, #int)", "abs(#int)",
        "[#int, #int].size()", "[#int, #int][1]", "{#int: #int}.size()", "list.find(#int)", "list.count(#int)", "list.reduce(func(x: int, y: int) -> int: return x + y, #int)", "list.filter(func(x: int) -> bool: return x > #int).size()", "list.map(func(x: int) -> int: return x + #int)[0]", "list.slice(#int % 3).size()", "list.max() + #int", "list.pop_back() + #int", "list.pop_at(#int % 3)", "list.front() + #int",
        "(#int as int)", "(#gate as It).age", "(#found if #bool else self).age", "?#gate.call(\"bump\", #int)", "?bump.call(#int)", "list.find(#int, #int % 2)", "list.bsearch(#int)", "(1 if map.erase(#int) else 2)", "(n * 10 + list.map(func(x: int) -> int: return #int)[0] + n)",
    ],
    bool: [
        "#bool and #bool", "#bool or #bool", "not #bool", "#int > #int", "#int == #int", "#bool if #bool else #bool", "#bool == #bool", "#int in list", "#int in [#int, #int]", "#int not in map", "#text in #text", "#found == null", "#found != null", "#found is It", "#gate == self", "is_instance_valid(#found)", "#gate.is_size(#int)",
        "#text == #text", "#text.contains(#text)", "#text.begins_with(\"n\")", "#text.is_empty()", "(#text + #text).is_empty()", "(#text + str(#int)).contains(#text)", "(#text + #text).length() > #int", "#kind == Kind.TWO", "list.has(#int)", "map.has(#int)", "map.erase(#int)", "list.any(func(x: int) -> bool: return x == #int)", "list.all(func(x: int) -> bool: return x > #int)", "#gate.marks.has(#int)", "#vector == #vector", "#vector.is_equal_approx(#vector)", "is_equal_approx(#float, #float)", "bool(#int)", "[#int, #int] == [1, 2]", "#gate.marks.is_empty()",
    ],
    text: [
        "#text + #text", "#text + str(#int)", "str(#int)", "str(#int, #text)", "\"%d\" % #int", "\"%d-%s\" % [#int, #text]", "\"%03d\" % #int", "?\"{0} {1}\".format([#int, #int])", "#text.substr(#int % 2)", "#text.to_upper()", "#text.replace(\"n\", #text)", "?\",\".join([#text, #text])", "(#text if #bool else #text)", "#text.strip_edges()", "#text[#int % 2]", "?#text.lpad(#int)", "?#text.repeat(#int)", "?#text.left(#int)", "Kind.keys()[#int % 4]", "?String.num_int64(#int)", "?#text.pad_zeros(#int)",
    ],
    kind: ["(#int % 4) as Kind", "#kind if #bool else #kind"],
    float: ["#float + #float", "#float * #int", "-#float", "lerpf(#float, #float, #float)", "clampf(#float, #float, 9.0)", "sqrt(#float * 0.0)", "#vector.y", "#vector.length() * 0.0", "minf(#float, #float)", "move_toward(#float, #float, #float)", "float(#int)", "snappedf(#float, 0.5)", "remap(#float, 0.0, 1.0, 0.0, #float)"],
    vector: ["Vector3(#float, #float, #float)", "#vector + #vector", "-#vector", "#vector * #float", "#vector * #vector", "#vector if #bool else #vector", "#vector.move_toward(#vector, #float)", "#gate.at", "#vector.cross(#vector)", "Vector3(#int, 0, 0)", "#vector.clamp(#vector, #vector + Vector3.ONE * 1e9)", "#vector.clamp(Vector3.ONE * -1e9, #vector)", "(#vector + Vector3.UP * #float)", "Vector3.ONE * #float", "#vector.abs()"],
    gate: ["(#gate if #bool else #gate)"],
    found: ["(#found if #bool else null)", "#gate.other"],
    line: [
        "bump(#int)", "bump(@) + #int", "pick(@)", "-place(@) * #float", "int(#float * part(@))", "[bump(@), #int]", "var x := #int\nvar y := #int\nr = x * 10 + y", "var x := #vector\nr = int(x.y)", "const C = 4\nr = C + #int", "r = n + #int + n", "r = self.n + #int * 10 + self.n",
        "r -= #int", "r *= #int", "r <<= #int % 3", "s += str(#int)", "n += #int", "f += #float", "at += #vector", "at.x = #float", "at.x += #float", "spot = Vector2i(#int, #int)", "spot.y = #int",
        "list[#int % 3] = #int", "list[#int % 3] += #int", "map[#int] = #int", "map[#int % 3 + 1] += #int", "list = [#int, #int]", "map = {#int: #int, 9: #int}",
        "#gate.age = #int", "#gate.age += #int", "#gate.shots = #int", "#gate.at.x = #float", "#gate.at = #vector", "#gate.marks[#int % 3] = #int", "#gate.marks[n % 3] = #int", "#gate.marks.append(#int)", "#gate.raise(#int)", "#gate.other = #found", "#gate.open = #bool", "#gate.cell.a = #int", "cell.a = #int", "cell.b += #int",
        "age += raise(#int)", "#gate.age += #gate.raise(#int)", "age = age * 10 + raise(#int)", "r = age + raise(#int) + age", "list[n % 3] = #int", "list[n % 3] += #int", "map[n + 1] = #int", "map[n + 1] += #int", "(self if n == 0 else other).age += #int", "(self if n == 0 else other).age = #int", "(#gate if #bool else #gate).age += #int",
        "if #bool:\n\tr = 1\nelse:\n\tr = 2", "if #bool:\n\tpass", "if #bool:\n\tpass\nelse:\n\tr = #int", "if #bool:\n\tr = 1\nelif #bool:\n\tr = 2\nelse:\n\t#line", "if #bool: #line\nelse: #line", "if #found:\n\tr = 1\nelse:\n\tr = #int", "if not #found:\n\t#line",
        "while n < 4 and #bool:\n\tn += 1", "while #bool:\n\tr += 1\n\tn += 1\n\tif r > 1 or n > 20:\n\t\tbreak", "while n < 3:\n\tn += 1\n\t#line",
        "for i in #int % 5 + 1:\n\tr += i", "for i in range(#int % 5):\n\tr += i", "for i in range(#int % 5, #int % 4 + 5):\n\tr += i", "for i in range(#int % 5, #int % 4 + 5, #int):\n\tr += i", "for i in 2:\n\tr += #int", "for i in 3:\n\tif #bool:\n\t\tcontinue\n\t#line", "for x in #gate.marks:\n\tr += x", "for x in #gate.marks:\n\tpass", "for x in [#int, #int]:\n\tr = r * 2 + x", "for x in marks:\n\tr += x * #int", "for x in list.filter(func(x: int) -> bool: return x > #int):\n\tr += x", "for k in map:\n\tr += k * map[k] + #int", "for c in #text:\n\tr += c.length()", "for i in range(#int % 5):\n\tpass",
        "match #int:\n\t1:\n\t\tr = #int\n\t_:\n\t\tr = #int", "match #int:\n\t_:\n\t\tpass", "match #plain:\n\t0 when #bool:\n\t\tr = 5\n\t_:\n\t\tr = 6", "match #plain:\n\t1 when #bool:\n\t\tr = 4\n\tvar q:\n\t\tr = q + #int", "match #plain:\n\tvar q when #bool:\n\t\tr = q + 1\n\t0:\n\t\tr = 2", "match #kind:\n\tKind.ONE, Kind.TWO:\n\t\t#line", "match #text:\n\t\"n1\":\n\t\tr = 1\n\t\"n2\":\n\t\tr = 2", "match [#int, #int]:\n\t[1, 2]:\n\t\t#line\n\t_:\n\t\tr = 4", "match #plain:\n\t0, 1:\n\t\t#line\n\t2:\n\t\tr = 3", "match #int:\n\tvar q:\n\t\tr = q",
        "match #plain:\n\t0 when not #bool:\n\t\tr = 5\n\t0:\n\t\tr = #int\n\t_:\n\t\tr = 9", "match #plain:\n\tvar q when not #bool:\n\t\tr = q\n\tvar q:\n\t\tr = q * 10 + #int", "match #plain:\n\t_ when not #bool:\n\t\tr = 5\n\t_:\n\t\tr = #int", "match [#plain, #int]:\n\t[0, 1] when #bool:\n\t\tr = 5\n\t[0, 1]:\n\t\tr = 6\n\t_:\n\t\tr = 7", "match #plain:\n\t_:\n\t\tr = 5\n\t0 when #bool:\n\t\tr = 6",
        "match #gate.age:\n\t2 when #gate.raise(#int) > 99:\n\t\tr = 5\n\t2:\n\t\tr = 6\n\tvar q:\n\t\tr = q", "var g := #gate\nmatch g.age:\n\t2 when g.raise(#int) > 99:\n\t\tr = 5\n\t2:\n\t\tr = 6\n\tvar q:\n\t\tr = q", "match #gate.age:\n\tvar q when #gate.raise(#int) > 99:\n\t\tr = 5\n\tvar q:\n\t\tr = q * 10 + age", "var call_it := func() -> bool: return #bool\nmatch #plain:\n\t0 when not call_it.call():\n\t\tr = 5\n\t0:\n\t\tr = 6\n\t_:\n\t\tr = 7",
        "return #int", "if #bool:\n\treturn #int\nreturn #int", "for i in 3:\n\tif #bool:\n\t\treturn #int",
        "list.append(#int)", "list.push_back(#int)", "list.push_front(#int)", "list.insert(#int % 3, #int)", "list.remove_at(#int % 3)", "list.erase(#int)", "list.append_array(#gate.marks)", "list.append_array([#int, #int])", "list.resize(#int)", "list.resize(3 + #int)", "list.fill(#int)", "list.sort_custom(func(x: int, y: int) -> bool: return x > y)", "list.reverse()", "#gate.marks.sort()", "#gate.marks.reverse()", "#gate.marks.clear()", "#gate.marks.pop_back()", "list.assign(#gate.marks)", "list.assign([#int])", "list.pop_front()", "list += [#int]", "list = #gate.marks.duplicate()", "list = #gate.marks.slice(#int % 3)", "list.erase(5 if #bool else 6)",
        "map.erase(#int)", "map.merge({#int: #int})", "map.merge({#int: #int}, #bool)", "map.clear()", "map.get_or_add(#int, #int)", "?map.set(#int, #int)", "map.assign({#int: #int})", "?map.sort()", "?list.set(#int % 3, #int)", "?#gate.set(\"age\", #int)", "?r = #gate.get(\"age\")",
        "var made: Array[int] = []\nmade.resize(#int)\nr = made.size()", "var made: Array[int] = [#int, #int]\nr = made[1]", "var made := {#int: #int}\nr = made.size()", "var made := {\"a\": #int, \"b\": #int}\nr = made.size()", "var made := Vector3(#int, #int, #int)\nr = int(made.z)", "var made := Cell.new()\nmade.a = #int\nr = made.a", "var made: Array[Vector2i] = [Vector2i(#int, #int)]\nr = made[0].y",
        "var made := [#int, #int]", "var made: Array[int] = [#int, #int]", "var made := {#int: #int}", "[#int, #int]", "{#int: #int}", "var made := Vector3(#int, #int, 0)", "Vector3(#int, #int, 0)",
        "s = \"a\uFDD0\uE0001\uFDD1b\" + #text", "s = \"a\\uFDD0\\uE000b\\uFDD1\" + #text", "?s = \"a\\u00021\\u0003b\" + #text",
        "pass", "var late: int\nlate = #int\nr = late", "var never := #int", "var kept := #bool\nif kept:\n\tr = 1", "bump(#int); bump(#int)", "var x: int = #int; r = x", "assert(#bool or true)", "assert(#int > 0, text(#int))",
        "var call_it := func(x: int) -> int: return x + #int\nr = call_it.call(#int) + call_it.call(2)", "var call_it := func() -> int: return #int\nr = call_it.call() + call_it.call()", "var call_it := func() -> int: return #int\nlist.resize(call_it.call())", "var call_it := func() -> void: bump(#int)\ncall_it.call()\ncall_it.call()", "var call_it := func(x: int) -> void:\n\tr += x\n\t#line\ncall_it.call(#int)", "var call_it := bump\nr = call_it.call(#int)", "?bump.call(#int)", "?bump.bind(#int).call()", "?bump.callv([#int])", "var call_it := func() -> int: return #int\nr = n * 10 + call_it.call() + n", "list.filter(func(x: int) -> bool: return #bool)", "list.map(func(x: int) -> int: return #int)", "list.any(func(x: int) -> bool: return #bool)", "list.all(func(x: int) -> bool: return #bool)", "list.reduce(func(x: int, y: int) -> int: return x + #int, 0)",
        "if r > 1:\n\t#line", "var x := #int if #bool else #int\nr = x", "b = #bool or #bool and #bool", "r = [#int, n, #int][1]", "?print_verbose(#int)",
        ["?func held_~(k: int) -> Array[int]:\n\tbump(k)\n\treturn list", "held_~(#int)[#int % 3] += #int"], ["?func held_~(k: int) -> Array[int]:\n\tbump(k)\n\treturn list", "held_~(#int)[#int % 3] = #int"], ["func held_~(k: int) -> Array[int]:\n\tbump(k)\n\treturn list", "r = held_~(#int)[#int % 3] + held_~(#int).size()"], ["?func held_~(k: int) -> Array[int]:\n\tbump(k)\n\treturn list", "held_~(#int).append(#int)"], ["?func held_~(k: int) -> Dictionary[int, int]:\n\tbump(k)\n\treturn map", "held_~(#int)[#int % 3 + 1] += #int"], ["?func held_~(k: int) -> Dictionary[int, int]:\n\tbump(k)\n\treturn map", "held_~(#int)[#int] = #int"],
        ["func named_~(k: int) -> String:\n\ts = \"n\" + str(k)\n\treturn s", "r = s.find(named_~(#int))"], ["func move_~(k: int) -> Vector3:\n\tat.x += k\n\treturn at", "r = int(at.dot(move_~(#int)))"], ["func move_~(k: int) -> Vector3:\n\tat.x += k\n\treturn at", "at += move_~(#int)"],
        ["var half_~: int:\n\tget:\n\t\treturn #int", "r = half_~ + half_~"], ["?var half_~: int:\n\tset(value):\n\t\tr = value + #int", "half_~ = #int"], ["func once_~(x: int) -> int:\n\treturn x * #int", "r = once_~(#int) + once_~(#int)"], ["func do_~() -> void:\n\tif #bool:\n\t\treturn\n\t#line", "do_~()\ndo_~()"], ["func ask_~() -> bool:\n\treturn #bool and #bool", "while n < 5 and ask_~():\n\tn += 1"],
        ["?func opt_~(x: int, y: int = bump(7)) -> int:\n\treturn x - y", "r = opt_~(#int) + opt_~(#int, #int)"], ["func deep_~(x: int) -> int:\n\tif x == 0:\n\t\treturn #int\n\treturn deep_~(x - 1) + #int", "r = deep_~(2)"], ["func both_~() -> Vector2i:\n\treturn Vector2i(#int, #int)", "r = both_~().y"], ["?func none_~() -> void:\n\treturn bump_~()\nfunc bump_~() -> void:\n\tbump(#int)", "none_~()"], ["static func twice_~(x: int) -> int:\n\treturn x + x", "r = twice_~(#int)"], ["func some_~() -> Array[int]:\n\treturn [#int, #int]", "r = some_~()[1]"], ["func none_~(x: int) -> void:\n\tpass", "none_~(#int)"], ["func list_~(of: Array[int]) -> int:\n\treturn of.size()", "r = list_~([#int, #int])"], ["func text_~(what: String) -> void:\n\ts = what", "text_~(\"%d %s\" % [#int, #text])"],
    ],
};

export default effects({ places, calls, reads, nothing, shows, source, comment: "#" });
