## GDScript's array and dictionary methods in the match beyond Purr's own (PurrLowerCtx has those): the ones that take
## no function are written in Purr once a type, in the game's `namespace Godot`, with Godot's answers
## (core/variant/array.cpp); the ones that take one (`tags.filter(func(t): return t > 3)`) are Purr's methods that take a
## block, `tags.Where(t) { return t > 3; }`, so nothing is called through a pointer.
@tool
class_name PurrLowerLists
extends RefCounted

## The methods that take a function, and how many values it gets
const TAKES_FUNCTION := {"filter": 1, "map": 1, "any": 1, "all": 1, "find_custom": 1, "reduce": 2, "sort_custom": 2}

const RANGE_TAKES := "`range` takes an end, a start and an end, or a start, an end and a step: `range(0, 10, 2)`."

# The types `==` compares by value, whose lists never have one of another
const VALUES: Array[String] = ["bool", "int", "float", "String", "Vector2", "Vector2i", "Vector3", "Vector3i", "Color", "Quaternion"]

# {T} the element's Purr type, {N} its name in a function's, {R} what gives one or {none} where there is none; {less} whether
# `a` is below `b`
const WRITTEN := {
	"Same": """    bool Same_{N}({T}? a, {T}? b)
    {
        if (a == null || b == null) return (a == null) == (b == null);
        return a! == b!;
    }""",
	"HasOne": """    bool HasOne_{N}(List<{T}> list, {T}? what)
    {
        return what != null && list.Contains(what!);
    }""",
	"FindOne": """    int FindOne_{N}(List<{T}> list, {T}? what, int from)
    {
        if (what == null || from < 0) return -1;
        for (mut int i = from; i < list.count; i++) if (list[i] == what!) return i;
        return -1;
    }""",
	"FindLastOne": """    int FindLastOne_{N}(List<{T}> list, {T}? what, int from)
    {
        if (what == null) return -1;
        mut int at = from < 0 ? from + list.count : from;
        if (at < 0 || at >= list.count) at = list.count - 1;
        for (mut int i = at; i >= 0; i--) if (list[i] == what!) return i;
        return -1;
    }""",
	"CountOne": """    int CountOne_{N}(List<{T}> list, {T}? what)
    {
        mut int n = 0;
        if (what != null) foreach (var one in list) if (one == what!) n += 1;
        return n;
    }""",
	"EraseOne": """    bool EraseOne_{N}(mut List<{T}> list, {T}? what)
    {
        return what != null && list.Remove(what!);
    }""",
	"AppendAll": """    void AppendAll_{N}(mut List<{T}> list, List<{T}> more)
    {
        int count = more.count;
        for (mut int i = 0; i < count; i++) list.Add(more[i]);
    }""",
	"Assign": """    void Assign_{N}(mut List<{T}> list, List<{T}> from)
    {
        while (list.count > from.count) list.RemoveAt(list.count - 1);
        for (mut int i = 0; i < list.count; i++) list[i] = from[i];
        while (list.count < from.count) list.Add(from[list.count]);
    }""",
	"Duplicate": """    List<{T}> Duplicate_{N}(List<{T}> list, bool deep)
    {
        if (!deep) return list.Copy();
        mut List<{T}> own = [];
        foreach (var one in list) own.Add(one.Copy());
        return own;
    }""",
	"Resize": """    void Resize_{N}(mut List<{T}> list, int count)
    {
        while (list.count < count) list.Add({none});
        list.Resize(count);
    }""",
	"PopBack": """    {R} PopBack_{N}(mut List<{T}> list)
    {
        if (list.count == 0) return {none};
        {T} last = list[list.count - 1];
        list.RemoveAt(list.count - 1);
        return last;
    }""",
	"PopFront": """    {R} PopFront_{N}(mut List<{T}> list)
    {
        if (list.count == 0) return {none};
        {T} first = list[0];
        list.RemoveAt(0);
        return first;
    }""",
	"PopAt": """    {R} PopAt_{N}(mut List<{T}> list, int at)
    {
        int from = at < 0 ? at + list.count : at;
        if (from < 0 || from >= list.count) return {none};
        {T} taken = list[from];
        list.RemoveAt(from);
        return taken;
    }""",
	"Fill": """    void Fill_{N}(mut List<{T}> list, {T} value)
    {
        for (mut int i = 0; i < list.count; i++) list[i] = value;
    }""",
	"CountOf": """    int CountOf_{N}(List<{T}> list, {T} what)
    {
        mut int n = 0;
        foreach (var one in list) if (one == what) n += 1;
        return n;
    }""",
	"FindFrom": """    int FindFrom_{N}(List<{T}> list, {T} what, int from)
    {
        if (from < 0) return -1;
        for (mut int i = from; i < list.count; i++) if (list[i] == what) return i;
        return -1;
    }""",
	"Erase": """    void Erase_{N}(mut List<{T}> list, {T} what)
    {
        for (mut int i = 0; i < list.count; i++)
        {
            if (list[i] == what)
            {
                list.RemoveAt(i);
                return;
            }
        }
    }""",
	"FindLast": """    int FindLast_{N}(List<{T}> list, {T} what, int from)
    {
        mut int at = from < 0 ? from + list.count : from;
        if (at < 0 || at >= list.count) at = list.count - 1;   // (as Godot has it: one before the first is the last)
        for (mut int i = at; i >= 0; i--) if (list[i] == what) return i;
        return -1;
    }""",
	"Slice": """    List<{T}> Slice_{N}(List<{T}> list, int begin, int end, int step)
    {
        mut List<{T}> part = [];
        int size = list.count;
        if (size == 0 || step == 0 || (begin < -size && step < 0) || (begin >= size && step > 0)) return part;
        mut int from = Math.Clamp(begin, -size, size - 1);
        if (from < 0) from += size;
        mut int to = Math.Clamp(end, -size - 1, size);
        if (to < 0) to += size;
        while (step > 0 ? from < to : from > to)
        {
            part.Add(list[from]);
            if (step > size || step < -size) break;
            from += step;
        }
        return part;
    }""",
	"Most": """    {T} Most_{N}(List<{T}> list)
    {
        if (list.count == 0) return default;
        mut {T} b = list[0];
        foreach (var a in list) if ({more}) b = a;
        return b;
    }""",
	"Least": """    {T} Least_{N}(List<{T}> list)
    {
        if (list.count == 0) return default;
        mut {T} b = list[0];
        foreach (var a in list) if ({less}) b = a;
        return b;
    }""",
	"Search": """    int Search_{N}(List<{T}> list, {T} b, bool before)
    {
        mut int from = 0;
        mut int to = list.count;
        while (from < to)
        {
            int middle = (from + to) / 2;
            {T} a = list[middle];
            if (({less}) || (!before && a == b)) from = middle + 1;
            else to = middle;
        }
        return from;
    }""",
	"PickRandom": """    {T} PickRandom_{N}(List<{T}> list)
    {
        if (list.count == 0) return {none};
        return list[Random.NextInt(0, list.count)];
    }""",
	"Shuffle": """    void Shuffle_{N}(mut List<{T}> list)
    {
        for (mut int i = list.count - 1; i > 0; i--)
        {
            int other = Random.NextInt(0, i + 1);
            {T} held = list[other];
            list[other] = list[i];
            list[i] = held;
        }
    }""",
}
# {K}, {V} a dictionary's types, {N} their names
const WRITTEN_MAPS := {
	"Merge": """    void Merge_{N}(mut Map<{K}, {V}> map, Map<{K}, {V}> more, bool overwrite)
    {
        foreach (var entry in more) if (overwrite || !map.Has(entry.key)) map[entry.key] = entry.value;
    }""",
	"Duplicate": """    Map<{K}, {V}> Duplicate_{N}(Map<{K}, {V}> map, bool deep)
    {
        mut Map<{K}, {V}> own = map.Copy();
        if (deep) foreach (var entry in map) own[entry.key] = entry.value.Copy();
        return own;
    }""",
	"Refill": """    void Refill_{N}(mut Map<{K}, {V}> map, Map<{K}, {V}> from)
    {
        Map<{K}, {V}> all = from.Copy();
        map.Clear();
        foreach (var entry in all) map[entry.key] = entry.value;
    }""",
	"Merged": """    Map<{K}, {V}> Merged_{N}(Map<{K}, {V}> map, Map<{K}, {V}> more, bool overwrite)
    {
        mut Map<{K}, {V}> both = map.Copy();
        foreach (var entry in more) if (overwrite || !both.Has(entry.key)) both[entry.key] = entry.value;
        return both;
    }""",
	"GetOrAdd": """    {V} GetOrAdd_{N}(mut Map<{K}, {V}> map, {K} key, {V} value)
    {
        if (!map.Has(key)) map[key] = value;
        return map.Get(key) ?? value;
    }""",
	"HasAll": """    bool HasAll_{N}(Map<{K}, {V}> map, List<{K}> keys)
    {
        foreach (var key in keys) if (!map.Has(key)) return false;
        return true;
    }""",
}


# The Purr of `name` for the element type `purr`, written once (a checkout's line ends aren't the text's). "PackedScene":
# a scene's number, where -1 is none
static func _need(ctx: PurrLowerCtx, name: String, purr: String, may := false) -> String:
	var scenes: bool = purr == "PackedScene"
	var of := "scene" if scenes else PurrLowerCtx._mangle_type(purr) + ("_or_null" if may else "")
	var fn := "%s_%s" % [name, of]
	var text: bool = purr == "string"
	ctx.lower._extra_helpers[fn] = WRITTEN[name].replace("\r", "").format({"T": "int" if scenes else purr, "N": of, "R": "int" if scenes else purr + ("?" if may else ""), "none": "-1" if scenes else "null" if may else "default",
		"less": "a.CompareTo(b) < 0" if text else "a < b", "more": "a.CompareTo(b) > 0" if text else "a > b"})
	if purr.begins_with("List<") and " == what" in WRITTEN[name]:   # (an array of packed arrays, which `==` doesn't compare)
		var same := ctx._same_lists(purr.trim_prefix("List<").trim_suffix(">"))
		ctx.lower._extra_helpers[fn] = ctx.lower._extra_helpers[fn].replace("list[i] == what", same + "(list[i], what)").replace("one == what", same + "(one, what)")
	return "Godot." + fn


static func _need_map(ctx: PurrLowerCtx, name: String, key: String, value: String) -> String:
	var both := "%s_%s" % [PurrLowerCtx._mangle_type(key), PurrLowerCtx._mangle_type(value)]
	ctx.lower._extra_helpers["%s_%s" % [name, both]] = WRITTEN_MAPS[name].replace("\r", "").format({"K": key, "V": value, "N": both})
	return "Godot.%s_%s" % [name, both]


## `given.duplicate(deep)` of an array or a dictionary of the type `type`. A deep one has arrays of its own in it, but the same
## objects
static func copied(ctx: PurrLowerCtx, given: String, type: String, deep: String) -> String:
	var of := Array(PurrLower.parse_generic(type).slice(1)).map(ctx.lower.purr_of_ctx)
	if deep == "false" or of.is_empty() or not of[-1].begins_with("List<"):
		return given + ".Copy()"
	return "%s(%s, %s)" % [_need(ctx, "Duplicate", of[0]) if of.size() == 1 else _need_map(ctx, "Duplicate", of[0], of[1]), given, deep]


## `list.name(...)`, a method that takes no function: its Purr and type, [] for one the match hasn't. `value` gives an
## argument as an element
static func method(ctx: PurrLowerCtx, e: Dictionary, list: String, type: String, name: String, texts: PackedStringArray, value: Callable) -> Array:
	var elem: String = PurrLower.parse_generic(type)[1]
	var purr := ctx.lower.purr_of_ctx(elem)
	var own := elem if elem == "PackedScene" else purr   # (for the ones that may give none)
	var n := texts.size()
	const TAKES := {"append_array": [1, 1], "assign": [1, 1], "pop_front": [0, 0], "pop_at": [1, 1], "fill": [1, 1], "count": [1, 1],
		"find": [2, 2], "rfind": [1, 2], "slice": [1, 3], "max": [0, 0], "min": [0, 0], "bsearch": [1, 2], "pick_random": [0, 0],
		"shuffle": [0, 0]}
	if not TAKES.has(name) or purr == "":
		return []
	if n < TAKES[name][0] or n > TAKES[name][1]:
		return ctx._bad_arity(e, "Array." + name, TAKES[name][0 if n < TAKES[name][0] else 1])
	if name in ["max", "min", "bsearch"] and elem not in ["int", "float", "String"]:
		ctx.err(e, "PGD0022", "`%s()` needs an `Array[int]`, `Array[float]` or `Array[String]`. This is `%s`. Loop over it and compare what orders its elements." % [name, type])
		return ["", ""]
	match name:
		"append_array":
			return ["%s(%s, %s)" % [_need(ctx, "AppendAll", purr), list, texts[0]], "void"]
		"assign":
			return ["%s(%s, %s)" % [_need(ctx, "Assign", purr), list, texts[0]], "void"]
		"pop_front":
			return ["%s(%s)" % [_need(ctx, "PopFront", own), list], elem]
		"pop_at":
			return ["%s(%s, %s)" % [_need(ctx, "PopAt", own), list, texts[0]], elem]
		"fill":
			return ["%s(%s, %s)" % [_need(ctx, "Fill", purr), list, value.call(0)], "void"]
		"count":
			return ["%s(%s, %s)" % [_need(ctx, "CountOf", purr), list, value.call(0)], "int"]
		"find":
			return ["%s(%s, %s, %s)" % [_need(ctx, "FindFrom", purr), list, value.call(0), texts[1]], "int"]
		"rfind":
			return ["%s(%s, %s, %s)" % [_need(ctx, "FindLast", purr), list, value.call(0), texts[1] if n > 1 else "-1"], "int"]
		"slice":
			return ["%s(%s, %s, %s, %s)" % [_need(ctx, "Slice", purr), list, texts[0], texts[1] if n > 1 else "2147483647", texts[2] if n > 2 else "1"], type]
		"max":
			return ["%s(%s)" % [_need(ctx, "Most", purr), list], elem]
		"min":
			return ["%s(%s)" % [_need(ctx, "Least", purr), list], elem]
		"bsearch":
			return ["%s(%s, %s, %s)" % [_need(ctx, "Search", purr), list, value.call(0), texts[1] if n > 1 else "true"], "int"]
		"pick_random":
			return ["%s(%s)" % [_need(ctx, "PickRandom", own), list], elem]
	return ["%s(%s)" % [_need(ctx, "Shuffle", purr), list], "void"]


## `list.name(...)` of a data class's objects, `elem`: one that gives null where the array has none, or that is asked for null
static func may_be_null(ctx: PurrLowerCtx, list: String, elem: String, name: String, texts: PackedStringArray) -> Array:
	const GIVEN := {"pop_back": "PopBack", "pop_front": "PopFront", "pop_at": "PopAt"}
	const SOUGHT := {"has": ["HasOne", "bool", ""], "find": ["FindOne", "int", "0"], "rfind": ["FindLastOne", "int", "-1"], "count": ["CountOne", "int", ""], "erase": ["EraseOne", "bool", ""]}
	var purr := ctx.lower.purr_of_ctx(elem)
	var given := ", ".join([list] + Array(texts))
	if GIVEN.has(name):
		return ["%s(%s)" % [_need(ctx, GIVEN[name], purr, true), given], elem + "?"]
	if SOUGHT[name][2] != "" and texts.size() < 2:
		given += ", " + SOUGHT[name][2]
	return ["%s(%s)" % [_need(ctx, SOUGHT[name][0], purr), given], SOUGHT[name][1]]


## `map.name(...)` of a dictionary, as `method`
static func map_method(ctx: PurrLowerCtx, e: Dictionary, map: String, type: String, name: String, args: Array, texts: PackedStringArray, key: Callable, value: Callable) -> Array:
	var g := PurrLower.parse_generic(type)
	var k := ctx.lower.purr_of_ctx(g[1])
	var v := ctx.lower.purr_of_ctx(g[2])
	const TAKES := {"merge": [1, 2], "merged": [1, 2], "get_or_add": [2, 2], "has_all": [1, 1], "assign": [1, 1]}
	if not TAKES.has(name) or k == "" or v == "":
		return []
	if texts.size() < TAKES[name][0] or texts.size() > TAKES[name][1]:
		return ctx._bad_arity(e, "Dictionary." + name, TAKES[name][0 if texts.size() < TAKES[name][0] else 1])
	var given: String = args[0][1]
	if name in ["merge", "merged", "assign"] and not given in [type, "EmptyDictionary"] and not (_is_written(e.args[0]) and ctx.lower.purr_of_ctx(given) == ctx.lower.purr_of_ctx(type)):
		if given != "":   # (what has none was told already)
			ctx.err(e, "PGD0022", "`%s()` takes another `%s`, and this is a `%s`. Put it in a typed local first: `var more: %s = { ... }`." % [name, type, given, type])
		return ["", ""]
	var over := texts[1] if texts.size() > 1 else "false"
	match name:
		"merge":
			return ["%s(%s, %s, %s)" % [_need_map(ctx, "Merge", k, v), map, texts[0], over], "void"]
		"merged":
			return ["%s(%s, %s, %s)" % [_need_map(ctx, "Merged", k, v), map, texts[0], over], type]
		"get_or_add":
			return ["%s(%s, %s, %s)" % [_need_map(ctx, "GetOrAdd", k, v), map, key.call(0), value.call(1)], g[2]]
		"has_all":
			return ["%s(%s, %s)" % [_need_map(ctx, "HasAll", k, v), map, texts[0]], "bool"]
	return ["%s(%s, %s)" % [_need_map(ctx, "Refill", k, v), map, texts[0]], "void"]


## `list.filter(fn)` and the others that take a function: Purr's own method of the list, the function's value in its block,
## which purrc writes as a loop where it's asked
static func with_function(ctx: PurrLowerCtx, e: Dictionary, list: String, type: String, name: String) -> Array:
	var elem: String = PurrLower.parse_generic(type)[1]
	var most: int = 2 if name in ["reduce", "find_custom"] else 1
	if e.args.is_empty() or e.args.size() > most:
		return ctx._bad_arity(e, "Array." + name, 1)
	var fn: Dictionary = e.args[0]
	var at := "%d_%d" % [e.line, e.col]
	var one := "one__" + at
	if name == "sort_custom":
		var less := _block(ctx, fn, name, [["a__" + at, elem], ["b__" + at, elem]])
		return ["%s.Sort(a__%s, b__%s) %s" % [list, at, at, less[0]], "void"] if less[0] != "" else ["", ""]
	var given := [[one, elem]]
	var start := []
	if name == "reduce":   # with no value to start from, it starts with the first element and goes on from the second
		if e.args.size() > 1:
			start = ctx.expr(e.args[1])
			if start[0] == "":
				return ["", ""]
		given.push_front(["sum__" + at, elem if start.is_empty() else start[1]])
	var r := _block(ctx, fn, name, given)
	if not start.is_empty() and start[1] == "int" and r[1] == "float":   # `0` to begin with, and floats added
		given[0][1] = "float"
		start = ["float(%s)" % start[0], "float"]
		r = _block(ctx, fn, name, given)
	if r[0] == "":
		return ["", ""]
	var result: String = {"filter": type, "map": "Array[%s]" % r[1], "any": "bool", "all": "bool", "find_custom": "int", "reduce": given[0][1]}[name]
	var made := ctx.lower.purr_of_ctx(r[1] if name == "map" else given[0][1])
	if made == "":
		ctx.err(fn, "PGD0022", "The match can't hold what this function returns. Return a number, a bool, a String, a vector, an enum or a node.")
		return ["", ""]
	match name:
		"filter":
			return ["%s.Where(%s) %s" % [list, one, r[0]], result]
		"map":
			return ["%s.Select<%s>(%s) %s" % [list, made, one, r[0]], result]
		"any":
			return ["%s.Any(%s) %s" % [list, one, r[0]], result]
		"all":
			return ["%s.All(%s) %s" % [list, one, r[0]], result]
		"find_custom":
			var from := ""
			if e.args.size() > 1:
				from = ctx.expr(e.args[1])[0]
				if not from.is_valid_int() or from.to_int() < 0:   # below 0 Godot finds nothing
					var begins := ctx._kept_ahead(e, from, "int", "from")
					from = "(%s < 0 ? 2147483647 : %s)" % [begins, begins]
				from = ", from: " + from
			return ["%s.FindIndex(%s%s) %s" % [list, one, from, r[0]], result]
	if start.is_empty():
		if e.get("may", false):   # (of a data class: null where the array is empty)
			list = ctx._once(e, list, type, "list") if "(" in list else list
			ctx._put += 1
			var got := ctx._named_once("best__" + at)
			ctx._ahead.append({"text": "mut %s? %s = null;" % [made, got], "line": e.line})
			ctx._ahead_block("if (%s.count > 0)" % list, [], "%s = %s.Reduce(%s, %s) %s;" % [got, list, given[0][0], one, r[0]], e.line)
			return [got, result + "?"]
		return ["%s.Reduce(%s, %s) %s" % [list, given[0][0], one, r[0]], result]
	return ["%s.Fold<%s>(%s, %s, %s) %s" % [list, made, start[0], given[0][0], one, r[0]], result]


# The block that gives what the function `fn` does for these values, and its type; what its value needs ahead of it goes
# in the block
static func _block(ctx: PurrLowerCtx, fn: Dictionary, name: String, given: Array) -> Array:
	var from := ctx._ahead.size()
	var r := _applied(ctx, fn, name, given)
	var first := ""
	for l in ctx._ahead.slice(from):
		first += l.text.strip_edges() + " "
	ctx._ahead.resize(from)
	return ["{ %sreturn %s; }" % [first, r[0]], r[1]] if r[0] != "" else ["", ""]


# What the function `fn` gives for these values ([its Purr, its type] each): a lambda's `return`, or a call of the
# function named
static func _applied(ctx: PurrLowerCtx, fn: Dictionary, name: String, given: Array) -> Array:
	var takes: int = TAKES_FUNCTION[name]
	var names := []
	var value := {}
	if fn.k == "lambda":
		if not fn.has("value"):
			ctx.err(fn, "PGD0022", "The function given to `%s` can be one `return` here. Write a longer one as a function of the script and name it: `%s(my_function)`." % [name, name])
			return ["", ""]
		if fn.params.size() != takes:
			ctx.err(fn, "PGD0022", "The function given to `%s` takes %d value%s." % [name, takes, "" if takes == 1 else "s"])
			return ["", ""]
		for p in fn.params:
			names.append(p.name)
		value = fn.value
	else:
		var args := []
		for i in takes:
			names.append("given__%d" % i)
			args.append({"k": "name", "id": "given__%d" % i, "line": fn.line, "col": fn.col})
		value = {"k": "call", "callee": fn, "args": args, "line": fn.line, "col": fn.col}
	var had := {}
	for i in takes:
		had[names[i]] = [ctx.locals.get(names[i]), ctx.renamed.get(names[i])]
		ctx.locals[names[i]] = given[i][1]
		ctx.renamed[names[i]] = given[i][0]
	var r := ctx._yes(value, true) if name in ["filter", "any", "all", "find_custom", "sort_custom"] else ctx.expr(value)
	ctx._unbind(had)
	return r


# Whether `e` is a dictionary written right there, which is of the type it's wanted as, or an `if else` with one
static func _is_written(e: Dictionary) -> bool:
	e = written(e)
	return e.k == "dictionary" or e.k == "ternary" and (_is_written(e.a) or _is_written(e.b))


## An expression without the brackets around it
static func written(e: Dictionary) -> Dictionary:
	return written(e.e) if e.k in ["paren", "number"] else e


static func is_range(e: Dictionary) -> bool:
	e = written(e)
	return e.k == "call" and e.callee.k == "name" and e.callee.id == "range"


## `what` looked for in `list` (each [its Purr, its type], and `e` and `at` where they're written): the list as Purr
## takes it, or ["", ""] where Godot never finds one there and a problem says so: a list tells an int from a float,
## which `==` doesn't
static func sought(ctx: PurrLowerCtx, at: Dictionary, list: Array, e: Dictionary, what: Array) -> Array:
	var there := written(at)
	var held: String = PurrLower.parse_generic(list[1])[1]
	if there.k != "array":
		if held != "float" and _apart(what[1], held):   # (an `Array[float]` makes the int looked for a float)
			ctx.err(e, "PGD0014", "%s is %s and this list holds %ss%s" % [_named(ctx, e), _a(what[1]), held, _never(ctx, e, what[1], held, _named(ctx, e))])
			return ["", ""]
		return list
	if what[1] == "PlayerID" and held == "int":   # `player in [1, 2]`
		return ["[%s]" % ", ".join(Array(there.texts).map(func(text: String) -> String: return ctx._as_player_id([text, "int"]))), "Array[PlayerID]"]
	for i in there.items.size():
		var type: String = there.types[i]
		if _apart(what[1], type):
			var item: Dictionary = there.items[i]
			ctx.err(item, "PGD0014", "%s is %s and %s is %s%s" % [_named(ctx, e), _a(what[1]), _named(ctx, item).replace("This", "this"), _a(type), _never(ctx, item, type, _plain(what[1]), _named(ctx, e))])
			return ["", ""]
	return list


static func _apart(a: String, b: String) -> bool:
	return _plain(a) != _plain(b) and _plain(a) in VALUES and _plain(b) in VALUES


# An enum's value is an int
static func _plain(type: String) -> String:
	return "int" if type.begins_with("Enum:") else type


static func _a(type: String) -> String:
	return "an int" if _plain(type) == "int" else ("an " if type.left(1) in ["A", "E", "O"] else "a ") + type


# `speed`, `-2.5`, or "This" for what's longer than a name or a number
static func _named(ctx: PurrLowerCtx, e: Dictionary) -> String:
	e = written(e)
	var minus: bool = e.k == "unary" and e.op == "-" and e.e.k == "num"
	var text: String = (e.e if minus else e).text if e.k == "num" or minus else ctx._gd_text(e)
	return "This" if text == "it" else "`%s%s`" % ["-" if minus else "", text]


# How a problem ends that says two types are apart: `e`, of the type `from`, as what the other is, `to`. A number with a
# part that no int has is left, and what's looked for (`name`) is made a float
static func _never(ctx: PurrLowerCtx, e: Dictionary, from: String, to: String, name: String) -> String:
	var pair := [_plain(from), to]
	pair.sort()
	if not pair in [["float", "int"], ["Vector2", "Vector2i"], ["Vector3", "Vector3i"]]:
		return ", so it's never there."
	var said := ", and Godot never finds one as the other in a list%s. Write `%%s`." % (", though `==` does" if to in ["int", "float"] else "")
	e = written(e)
	if e.k == "num":
		if to == "float":
			return said % (e.text + ".0" if e.text.is_valid_int() else "float(%s)" % e.text)
		if float(e.text) == floorf(float(e.text)):
			return said % str(int(float(e.text)))
		return said % ("float(%s)" % _inside(name))
	return said % ("%s(%s)" % [to, _inside(_named(ctx, e))])


static func _inside(name: String) -> String:
	return "..." if name == "This" else name.trim_prefix("`").trim_suffix("`")


## `x in range(1, 5)`: from the start up to the end, which a range leaves out. No list is made
static func in_range(ctx: PurrLowerCtx, e: Dictionary) -> Array:
	var args: Array = written(e.r).args
	if args.is_empty() or args.size() > 3:
		ctx.err(e.r, "PGD0009", RANGE_TAKES)
		return ["", ""]
	var runs := ctx._runs_code(e)
	var values := PackedStringArray()   # what's looked for, then what the range is given, each worked out once and in that order, and a variable alone read last
	for node: Dictionary in [e.l] + args:
		var r := ctx.expr(node)
		if r[0] == "":
			return ["", ""]
		if r[1] == "PlayerID":
			ctx._player_arith_err(node, "range")
			return ["", ""]
		if values.is_empty() and _plain(r[1]) != "int":
			ctx.err(node, "PGD0014", "%s is %s and a `range` holds ints, so it's never there.%s" % [_named(ctx, node), _a(r[1]), " Compare it with the ends: `%s >= 1.0 and %s < 5.0`." % [ctx._gd_text(node), ctx._gd_text(node)] if r[1] == "float" else ""])
			return ["", ""]
		if _plain(r[1]) != "int":
			r = ["int(%s)" % r[0], "int"]
		r = ctx._number(r)
		if "(" in r[0] or (runs and not written(node).k in ["name", "num"]):
			r[0] = ctx._kept_ahead(node, r[0], "int", "ranged")
		values.append("(%s)" % r[0] if " " in r[0] else r[0])
	var x := values[0]
	var from := values[1] if args.size() > 1 else "0"
	var to := values[2] if args.size() > 1 else values[1]
	var step := values[3] if args.size() > 2 else "1"
	var up := "%s >= %s && %s < %s" % [x, from, x, to]
	var down := "%s <= %s && %s > %s" % [x, from, x, to]
	if step == "1":
		return ["(%s)" % up, "bool"]
	if step.is_valid_int() and int(step) == 0:
		ctx.err(args[2], "PGD0009", "A `range` can't have a step of 0.")
		return ["", ""]
	var steps := "%s %% %s == 0" % [x if from == "0" else "(%s - %s)" % [x, from], step]
	if step.is_valid_int():
		return ["(%s && %s)" % [up if int(step) > 0 else down, steps], "bool"]
	return ["((%s > 0 ? %s : %s < 0 && %s) && %s)" % [step, up, step, down, steps], "bool"]
