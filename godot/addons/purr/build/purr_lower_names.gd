## Which texts have one of many names in them, as String.contains says of each name: what the lowering asks of every script about
## all classes or all functions of the match, without going through them all for each script.
@tool
class_name PurrLowerNames
extends RefCounted

const FEW := 64   # so many are asked for each by itself, which is quicker than looking at each word of a text

var _all: Array
var _word := RegEx.create_from_string("\\w+")
var _names := {}   # those that are one word: one is in a text where it is in one of the text's words
var _more := []    # ...and the others (`Shop.Door`)
var _sizes := {}   # how long those of _names are
var _known := {}   # a word: whether one of _names is in it


func _init(names: Array) -> void:
	_all = names
	if names.size() <= FEW:
		return
	for name: String in names:
		var word := _word.search(name)
		if word != null and word.get_string() == name:
			_names[name] = true
			_sizes[name.length()] = true
		else:
			_more.append(name)


func any_in(text: String) -> bool:
	if _all.size() <= FEW:
		return _all.any(func(name: String) -> bool: return text.contains(name))
	return _word.search_all(text).any(func(m: RegExMatch) -> bool: return _is_in(m.get_string())) \
		or _more.any(func(name: String) -> bool: return text.contains(name))


func _is_in(word: String) -> bool:
	if not _known.has(word):
		_known[word] = _names.has(word) or _sizes.keys().any(func(size: int) -> bool:
			return range(word.length() - size + 1).any(func(at: int) -> bool: return _names.has(word.substr(at, size))))
	return _known[word]
