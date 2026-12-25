## GDScript's array and dictionary methods in the match beyond Purr's own (PurrLowerCtx has those): the ones that take
## no function are written in Purr once a type, in the game's `namespace Godot`, with Godot's answers
## (core/variant/array.cpp); the ones that take one (`tags.filter(func(t): return t > 3)`) are Purr's methods that take a
## block, `tags.Where(t) { return t > 3; }`, so nothing is called through a pointer.
@tool
class_name PurrLowerLists
extends RefCounted

## The methods that take a function, and how many values it gets
const TAKES_FUNCTION := {"filter": 1, "map": 1, "any": 1, "all": 1, "find_custom": 1, "reduce": 2, "sort_custom": 2}

# {T} the element's Purr type, {N} its name in a function's; {less} whether `a` is below `b`
const WRITTEN := {
	"AppendAll": """    void AppendAll_{N}(mut List<{T}> list, List<{T}> more)
    {
        foreach (var one in more) list.Add(one);
    }""",
	"PopFront": """    {T} PopFront_{N}(mut List<{T}> list)
    {
        if (list.count == 0) return default;
        {T} first = list[0];
        list.RemoveAt(0);
        return first;
    }""",
	"PopAt": """    {T} PopAt_{N}(mut List<{T}> list, int at)
    {
        int from = at < 0 ? at + list.count : at;
        if (from < 0 || from >= list.count) return default;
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
	"FindLast": """    int FindLast_{N}(List<{T}> list, {T} what, int from)
    {
        for (mut int i = Math.Min(from < 0 ? from + list.count : from, list.count - 1); i >= 0; i--) if (list[i] == what) return i;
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
        if (list.count == 0) return default;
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
	"Merged": """    Map<{K}, {V}> Merged_{N}(Map<{K}, {V}> map, Map<{K}, {V}> more, bool overwrite)
    {
        mut Map<{K}, {V}> both = map;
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


# The Purr of `name` for the element type `purr`, written once (a checkout's line ends aren't the text's)
static func _need(ctx: PurrLowerCtx, name: String, purr: String) -> String:
	var fn := "%s_%s" % [name, PurrLowerCtx._mangle_type(purr)]
	var text: bool = purr == "string"
	ctx.lower._extra_helpers[fn] = WRITTEN[name].replace("\r", "").format({"T": purr, "N": PurrLowerCtx._mangle_type(purr),
		"less": "a.CompareTo(b) < 0" if text else "a < b", "more": "a.CompareTo(b) > 0" if text else "a > b"})
	return "Godot." + fn


static func _need_map(ctx: PurrLowerCtx, name: String, key: String, value: String) -> String:
	var both := "%s_%s" % [PurrLowerCtx._mangle_type(key), PurrLowerCtx._mangle_type(value)]
	ctx.lower._extra_helpers["%s_%s" % [name, both]] = WRITTEN_MAPS[name].replace("\r", "").format({"K": key, "V": value, "N": both})
	return "Godot.%s_%s" % [name, both]


## `list.name(...)`, a method that takes no function: its Purr and type, [] for one the match hasn't. `value` gives an
## argument as an element
static func method(ctx: PurrLowerCtx, e: Dictionary, list: String, type: String, name: String, texts: PackedStringArray, value: Callable) -> Array:
	var elem: String = PurrLower.parse_generic(type)[1]
	var purr := ctx.lower.purr_of_ctx(elem)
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
			return ["%s = %s" % [list, texts[0]], "void"]
		"pop_front":
			return ["%s(%s)" % [_need(ctx, "PopFront", purr), list], elem]
		"pop_at":
			return ["%s(%s, %s)" % [_need(ctx, "PopAt", purr), list, texts[0]], elem]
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
			return ["%s(%s)" % [_need(ctx, "PickRandom", purr), list], elem]
	return ["%s(%s)" % [_need(ctx, "Shuffle", purr), list], "void"]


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
	if name in ["merge", "merged", "assign"] and args[0][1] not in [type, "EmptyDictionary"]:
		if args[0][1] != "":   # (what has none was told already)
			ctx.err(e, "PGD0022", "`%s()` takes another `%s`, and this is a `%s`. Put it in a typed local first: `var more: %s = { ... }`." % [name, type, args[0][1], type])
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
	return ["%s = %s" % [map, texts[0]], "void"]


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
	var r := ctx.expr(value)
	if name in ["filter", "any", "all", "find_custom", "sort_custom"]:
		r = ctx._truth(r, true)
	ctx._unbind(had)
	return r
