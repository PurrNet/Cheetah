// Where a call can stand in GDScript that makes a node of a scene, gives it what it has, and adds it or frees it, for
// effects.mjs. The scenes are SCENES, which gdscript.mjs puts in the project.
import { effects } from "../../effects.mjs";

const tabs = text => text.replace(/^(?=.)/gm, "\t");

// Two scenes whose roots differ in what they have
export const UNIT = `class_name SameUnit
extends SimulatedIdentity
@export var hp := 3
var target: SimulatedIdentity
var marks: Array[int] = []
func raise(by: int) -> int:
	hp += by
	return hp
func with(by: int) -> SameUnit:
	hp += by
	return self
`;
const scene = more => `[gd_scene load_steps=2 format=3]\n[ext_resource type="Script" path="res://same_unit.gd" id="1"]\n[node name="Unit" type="Node3D"]\nscript = ExtResource("1")\n${more}`;
export const SCENES = {
    same_one: scene(""),
    same_two: scene("transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 6, 0)\nhp = 5\n"),
};

const source = places => `const ONE := preload("res://same_one.tscn")
const TWO := preload("res://same_two.tscn")
var trace := 0
var n := 0
var r := 0
var had := 0
var base: SameUnit = null
var kept: SameUnit = null
var units: Array[SameUnit] = []
var by_id: Dictionary[int, SameUnit] = {}
var scenes: Array[PackedScene] = [ONE, TWO]
var next: PackedScene = ONE
func bump(k: int) -> int:
	trace = trace % 10000000 * 10 + k
	n += 1
	return k
func fire(k: int) -> bool:
	bump(k)
	return k % 2 == 1
func part(k: int) -> float:
	bump(k)
	return k * 0.5
func place(k: int) -> Vector3:
	bump(k)
	return Vector3(k, k + 1, 0)
func pick(k: int) -> SameUnit:
	bump(k)
	return base
func found(k: int) -> SameUnit:
	bump(k)
	return base if k % 2 == 1 else null
func scene(k: int) -> PackedScene:
	bump(k)
	return ONE if k % 2 == 1 else TWO
${places.map(({ name, members, lines }) => `${members && members + "\n"}func go_${name}() -> int:\n${tabs(lines)}\n\treturn r`).join("\n")}
func reset() -> void:
	var first := ONE.instantiate() as SameUnit
	first.hp = 1
	add_child(first)
	base = first
	had = get_child_count()
	trace = 0
	n = 0
	r = 0
	kept = null
	units.clear()
	by_id.clear()
	next = ONE
func told(unit: SameUnit) -> int:
	return unit.hp % 9973 * 1000 + int(unit.position.x * 2.0) * 100 + int(unit.position.y * 2.0) * 10 + roundi(unit.rotation.y * 20.0) + (7 if unit.target != null else 0)
func tell(called: String, got: int) -> void:
	print(called, " ", trace, " ", n, " ", got, " ", r, " ", units.size(), " ", by_id.size(), " ", kept == null)
	var ours := 0
	for i in range(had, get_child_count()):
		var unit := get_child(i) as SameUnit
		if unit != null:
			ours += told(unit) + unit.get_child_count() * 100000
	var its := 0
	for i in base.get_child_count():
		var unit := base.get_child(i) as SameUnit
		if unit != null:
			its += told(unit) + unit.get_child_count() * 100000
	print(called, " ", get_child_count() - had, " ", ours, " ", base.get_child_count(), " ", its, " ", base.hp)
func go() -> void:
${places.map(({ name }) => `\treset()\n\ttell("${name}", go_${name}())`).join("\n")}
`;

const calls = {
    int: ["bump(@)", "n", "trace"],
    bool: ["fire(@)", "n > 1"],
    float: ["part(@)"],
    vector: ["place(@)"],
    node: ["pick(@)", "base", "self"],
    found: ["found(@)"],
    scene: ["scene(@)", "ONE", "next"],
    unit: ["(#scene.instantiate() as SameUnit)"],
    line: ["bump(@)", "r = r * 10 + bump(@)"],
};

const nothing = { found: "found(@ * 2)" };

const shows = {
    int: "var shown := ONE.instantiate() as SameUnit\nshown.hp = #int\nadd_child(shown)",
    bool: "var shown := ONE.instantiate() as SameUnit\nadd_child(shown, #bool)",
    scene: "var shown := #scene.instantiate() as SameUnit\nadd_child(shown)",
    unit: "add_child(#unit)",
    node: "var shown := ONE.instantiate() as SameUnit\n#node.add_child(shown)",
    vector: "var shown := ONE.instantiate() as SameUnit\nshown.position = #vector\nadd_child(shown)",
};

const made = "var a := #scene.instantiate() as SameUnit\n";
const places = {
    int: ["#int + #int", "maxi(#int, #int)", "#int if #bool else #int", "#found.hp if #bool else #int", "base.raise(#int)"],
    bool: ["#bool and #bool", "#bool or #bool", "not #bool", "#int > #int", "#found != null"],
    vector: ["Vector3(#float, 0, #float)", "#vector + #vector", "#vector * #float"],
    scene: ["(#scene if #bool else #scene)", "scenes[#int % 2]", "load(\"res://same_two.tscn\")"],
    line: [
        // Added at once
        "?add_child((#scene.instantiate() as SameUnit).with(#int))",         "add_child(#unit)", "add_child(#unit, #bool)", "#node.add_child(#unit)", "#node.add_child(#unit, #bool)", "?#node.add_child(#scene.instantiate())", "base.add_sibling(#unit)", "#node.add_child(#unit, #bool, Node.INTERNAL_MODE_DISABLED)", "base.add_sibling(#unit, #bool)", "pick(@).add_sibling(#unit, #bool)",
        // Kept, and added after it is given what it has
        made + "add_child(a)", made + "#node.add_child(a)", made + "#node.add_child(a, #bool)", made + "pick(@).add_sibling(a)", made + "pick(@).add_sibling(a, #bool)",
        made + "a.hp = #int\nadd_child(a)", made + "a.hp += #int\n#node.add_child(a, #bool)", made + "a.hp = #int\na.hp *= #int\na.hp -= n\nadd_child(a)", made + "a.position = #vector\nadd_child(a)", made + "a.position.x = #float\na.position.y += #float\n#node.add_child(a)",
        made + "a.rotation = Vector3(0, #float * 0.1, 0)\nadd_child(a)", made + "a.rotation.y = #float * 0.1\n#node.add_child(a, #bool)", made + "a.position = #vector\na.rotation.y = #float * 0.1\na.hp = #int\n#node.add_child(a)", made + "a.position += #vector * #float\nadd_child(a)", made + "a.rotate_y(#float * 0.1)\nadd_child(a)", made + "a.translate(#vector)\nadd_child(a)",
        made + "a.target = #node\nadd_child(a)", made + "a.target = #found\n#node.add_child(a)", "?" + made + "a.marks = [#int, #int]\na.marks.append(#int)\nadd_child(a)\nr = a.marks.size()", "?" + made + "a.marks.append(#int)\na.hp = a.marks[0] + #int\nadd_child(a)",
        made + "a.raise(#int)\nadd_child(a)", made + "r = a.raise(#int) + #int\n#node.add_child(a)", made + "a.with(#int).hp += #int\nadd_child(a)", made + "a.with(#int).with(#int)\n#node.add_child(a)",
        "var a: SameUnit = #scene.instantiate()\na.hp = #int\nadd_child(a)", "?var a: SameUnit\na = #scene.instantiate()\na.hp = #int\n#node.add_child(a)", "var from := #scene\nbump(@)\nvar a := from.instantiate() as SameUnit\nadd_child(a)",
        ["?func ready_~(by: int) -> SameUnit:\n\tvar unit := #scene.instantiate() as SameUnit\n\tunit.hp = by + #int\n\treturn unit", "var a := ready_~(#int)\na.hp += #int\n#node.add_child(a)"], ["?func put_~(unit: SameUnit, by: int) -> void:\n\tunit.hp += by\n\tadd_child(unit)", "put_~(#unit, #int)"],
        ["func made_~(by: int) -> SameUnit:\n\tvar unit := #scene.instantiate() as SameUnit\n\tunit.hp = by + #int\n\tadd_child(unit)\n\treturn unit", "var a := made_~(#int)\na.hp += #int"],
        // Given more once it is added
        made + "add_child(a)\na.hp = #int", made + "#node.add_child(a)\na.hp += #int\na.position = #vector", made + "add_child(a)\na.raise(#int)\nr = a.hp + #int", made + "#node.add_child(a)\na.position.x = #float\na.rotation.y = #float * 0.1", made + "add_child(a)\nr = a.with(#int).hp", made + "a.hp = #int\nadd_child(a)\na.hp += #int\nr = a.hp",
        made + "bump(@)\nadd_child(a)\nr = get_child_count() - had + #int", made + "r = 1 if a.get_parent() == self else 2\n#node.add_child(a, #bool)\nr += 1 if a.get_parent() == base else 2",
        // Kept where the match keeps things, before and after
        made + "kept = a\nadd_child(a)", "?" + made + "kept = a\nkept.hp = #int\n#node.add_child(kept, #bool)", made + "add_child(a)\nkept = a\nkept.hp += #int", made + "units.append(a)\na.hp = #int\nadd_child(a)", made + "by_id[#int] = a\na.hp = #int\n#node.add_child(a)", "?units.append(#unit)\nadd_child(units[#int * 0])", "?kept = #unit\nkept.hp = #int\nadd_child(kept, #bool)", "?kept = #unit\npick(@).add_child(kept)\nkept.raise(#int)",
        // One under another
        made + "var c := #unit\nc.hp = #int\na.add_child(c, #bool)\nadd_child(a)", made + "add_child(a)\nvar c := #unit\na.add_child(c, #bool)\nc.hp = #int", made + "add_child(a)\na.add_child(#unit, #bool)", made + "var c := #unit\na.target = c\nadd_child(a)\n#node.add_child(c)", made + "var c := #unit\nadd_child(c)\na.hp = #int\nc.hp = #int\nadd_child(a)", made + "add_child(a)\na.add_sibling(#unit, #bool)",
        // Added on one way, and freed or left on another
        made + "a.hp = #int\nif #bool:\n\treturn n\n#node.add_child(a, #bool)", made + "if #bool:\n\ta.hp = #int\n\t#node.add_child(a)\nr = #int", "?" + made + "if #bool:\n\tpick(@).add_sibling(a, #bool)\n\treturn n\na.raise(#int)\nif #bool:\n\treturn n + 1\n#node.add_child(a)", made + "for i in 3:\n\tif i == #int % 3:\n\t\t#node.add_child(a, #bool)\n\t\tbreak\n\ta.hp += #int",
                "?" + made + "if #bool:\n\tadd_child(a)\nelse:\n\ta.queue_free()", "?" + made + "if #bool:\n\ta.queue_free()\nelse:\n\ta.hp = #int\n\t#node.add_child(a, #bool)", "?" + made + "a.hp = #int\nif #bool:\n\ta.queue_free()\n\treturn n\nadd_child(a)", "?" + made + "a.hp = #int\nif #bool:\n\ta.free()\n\treturn n\n#node.add_child(a)", "?" + made + "a.hp = #int\na.queue_free()", "?" + made + "a.raise(#int)\na.free()", "?#unit.queue_free()", "?#scene.instantiate().free()",
        made + "if #bool:\n\ta.hp = #int\n\tadd_child(a)\nelse:\n\ta.position = #vector\n\t#node.add_child(a)", made + "if #bool:\n\tadd_child(a)\nelif #bool:\n\tpick(@).add_child(a, #bool)\nelse:\n\tpick(@).add_sibling(a)", made + "if #bool and #bool:\n\ta.hp += #int\na.hp += #int\nadd_child(a)", made + "#line\nif #bool:\n\t#line\n\tadd_child(a)\n\treturn n\na.hp = #int\n#node.add_child(a)",
        "?" + made + "match #int % 3:\n\t0:\n\t\ta.queue_free()\n\t\treturn n\n\t1:\n\t\ta.hp = #int\n\t\tadd_child(a)\n\t_:\n\t\tpick(@).add_child(a, #bool)", made + "match #int % 2:\n\t0:\n\t\ta.hp = #int\n\t_:\n\t\ta.position = #vector\nadd_child(a)", "?" + made + "if #bool:\n\tkept = a\n\tadd_child(a)\nelse:\n\ta.queue_free()\nr = #int", made + "add_child(a)\nif #bool:\n\tr = a.hp\nelse:\n\tr = #int",
        "?" + made + "var on := #found\nif on != null:\n\ton.add_child(a, #bool)\nelse:\n\ta.queue_free()", made + "if #found == null:\n\tadd_child(a)\nelse:\n\tbase.add_child(a, #bool)",
        // In a loop
        "for i in #int % 3:\n\tadd_child(#unit)", "for i in 2:\n\tvar a := #scene.instantiate() as SameUnit\n\ta.hp = i + #int\n\t#node.add_child(a, #bool)", "?for i in 3:\n\tvar a := #scene.instantiate() as SameUnit\n\tif i == #int % 3:\n\t\ta.queue_free()\n\t\tcontinue\n\ta.hp = #int\n\tadd_child(a)", "?for i in 3:\n\tvar a := #scene.instantiate() as SameUnit\n\tif #int % 3 == i:\n\t\t#node.add_child(a)\n\t\tbreak\n\ta.free()", "for one in scenes:\n\tvar a := one.instantiate() as SameUnit\n\ta.hp += #int\n\tadd_child(a, #bool)", "while n < 3:\n\tn += 1\n\t#node.add_child(#unit, #bool)", made + "for i in 2:\n\ta.hp += #int\nadd_child(a)", made + "for i in 2:\n\tif i == #int % 2:\n\t\tadd_child(a)\nr = #int",
        "?for i in 2:\n\tunits.append(#unit)\nfor unit in units:\n\tunit.hp = #int\n\tadd_child(unit)",
        // The scene itself
        "next = #scene\nadd_child(next.instantiate() as SameUnit)", "next = #scene if #bool else null\nif next != null:\n\tadd_child(next.instantiate() as SameUnit, #bool)", "if #scene == ONE:\n\tr = #int", "next = null\nif next == null and #bool:\n\tnext = #scene\nif next:\n\tadd_child(next.instantiate() as SameUnit)", "var from: PackedScene\nif #bool:\n\tfrom = #scene\nif not from:\n\treturn #int\nadd_child(from.instantiate() as SameUnit)", ["func from_~(k: int) -> PackedScene:\n\tif k % 2 == #int % 2:\n\t\treturn null\n\treturn #scene", "next = from_~(#int)\nmatch next:\n\tnull:\n\t\tr = #int\n\tONE:\n\t\tr = 1\nif next != null:\n\t#node.add_child(next.instantiate() as SameUnit, #bool)"], "?scenes[#int % 2].instantiate().queue_free()",
        // As it may not stand
        "?#unit", "?#scene.instantiate()", "?" + made + "r = #int",
    ],
};

export default effects({ places, calls, nothing, shows, source, names: ["A", "B"], comment: "#" });
