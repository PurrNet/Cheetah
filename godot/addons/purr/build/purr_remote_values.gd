## The match's values in the Inspector while the game plays (Remote, in the Scene dock), the editor's side: a value
## changed there goes to the game, which has the match changed (runtime/purr_inspected.gd). While they can't be changed, the
## match's values are read only, and why is above them.
@tool
extends EditorInspectorPlugin

const NAME := PurrInspected.NAME

var debugger: EditorDebuggerPlugin
var _consoles := {}   # A session's id: its ScriptEditorDebugger
var _shown := {}      # ...and what its game last told of the node looked at: [its path, the match's fields, why they're fixed]
var _looked := {}     # ...and the node it was last asked about


## Hears the changes made in a session's Inspector. `tab` is one of ours in it: Godot gives a session's own controls no other way
func follow(session_id: int, tab: Control) -> void:
	var at: Node = tab
	while at != null and not at.is_class("ScriptEditorDebugger"):
		at = at.get_parent()
	var hears := false
	for inspector in at.find_children("*", "EditorDebuggerInspector", true, false) if at != null else []:
		if inspector.has_signal(&"objects_edited"):
			inspector.connect(&"objects_edited", _edited.bind(session_id))
			hears = true
	if hears:
		_consoles[session_id] = at
	else:
		push_warning("Purr: values changed in the Inspector while the game plays don't go into the match in Godot %s. Use another version of Godot for that." % Engine.get_version_info().string)


func _edited(property: String, values: Dictionary, part: String, session_id: int) -> void:
	_send(session_id, "changed", [property, _by_id(values), part])


# A value whose nodes are sent by their ids: the Inspector has a stand-in for each, and a message would tell the stand-in's own id
static func _by_id(v: Variant) -> Variant:
	if v is EncodedObjectAsID:
		return {PurrInspected.OBJECT: v.object_id}
	if v is Array:
		return v.map(_by_id)
	if v is Dictionary:
		var out := {}
		for k in v:
			out[_by_id(k)] = _by_id(v[k])
		return out
	return v


func _send(session_id: int, what: String, data: Array) -> void:
	var session := debugger.get_session(session_id)
	if session != null and session.is_active():
		session.send_message(NAME + ":" + what, data)


## What a game says
func heard(message: String, data: Array, session_id: int) -> bool:
	match message.trim_prefix(NAME + ":"):
		"ready":
			_shown.erase(session_id)
			_looked.erase(session_id)
		"shown":
			_shown[session_id] = data
		"refused":
			push_warning("Purr: " + str(data[0]))
			EditorInterface.get_editor_toaster().push_toast(str(data[0]), EditorToaster.SEVERITY_WARNING)
		_:
			return false
	return true


## Asks the game whose session is the one open about the node at `path`, "" for none any more: what it told of it, [] for nothing yet
func look(path: String) -> Array:
	for session_id: int in _consoles:
		var console: Control = _consoles[session_id]
		var here: bool = path != "" and is_instance_valid(console) and (not console.get_parent() is TabContainer or console.get_parent().get_current_tab_control() == console)
		var now := path if here else ""
		if _looked.get(session_id, "") != now:
			_looked[session_id] = now
			_shown.erase(session_id)
			_send(session_id, "look", [now])
		if here:
			return _shown.get(session_id, [])
	return []


func _can_handle(object: Object) -> bool:
	return object != null and object.get_class() == "EditorDebuggerRemoteObjects"


func _parse_begin(object: Object) -> void:
	if object.get(&"Node/path") is String or object.get(&"Node/path") is NodePath:
		add_custom_control(_Note.new(self, str(object.get(&"Node/path"))))


## Above a played node's values: why the match's can't be changed now, nothing while they can
class _Note extends Label:
	var _of: EditorInspectorPlugin
	var _path: String
	var _wait := 0.0
	var _locked: Array[EditorProperty] = []

	func _init(of: EditorInspectorPlugin = null, path := "") -> void:
		_of = of
		_path = path
		autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		visible = false

	func _exit_tree() -> void:
		if _of != null:
			_of.look("")

	func _process(delta: float) -> void:
		_wait -= delta
		if _wait > 0.0 or _of == null:
			return
		_wait = 0.1
		var told: Array = _of.look(_path)
		var why: String = told[2] if told.size() == 3 and told[0] == _path else ""
		var fields: PackedStringArray = told[1] if why != "" else PackedStringArray()
		visible = not fields.is_empty()
		text = "These values can't be changed now: " + why if visible else ""
		var inspector := get_parent()
		while inspector != null and not inspector is EditorInspector:
			inspector = inspector.get_parent()
		if inspector == null:
			return
		for one in _locked:
			if is_instance_valid(one) and not String(one.get_edited_property()).trim_prefix("Members/") in fields:
				one.read_only = false
		_locked = _locked.filter(func(one: Variant) -> bool: return is_instance_valid(one) and one.read_only)
		if fields.is_empty():
			return
		for one: EditorProperty in inspector.find_children("*", "EditorProperty", true, false):
			if not one.read_only and String(one.get_edited_property()).trim_prefix("Members/") in fields:
				one.read_only = true
				_locked.append(one)
