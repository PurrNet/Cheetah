class_name Caller
extends SimulatedIdentity

# Test-only (purr_godot_heard): sends an event of each kind of field, and writes down each one its own machine hears, as
# predicted and as confirmed (heard_log.gd), and each change of a field. Caller.cs.in is the same in C#.

enum Mood { CALM, LOUD }

signal plain
signal numbers(count: int, part: float, sure: bool)
signal places(flat: Vector2, at: Vector3, turn: Quaternion)
signal words(said: String, mood: Mood)
signal someone(who: Caller)
signal several(list: Array[int])

@export var friend: Caller         # sent as a field
@export var guest: PackedScene     # one is made and leaves in the tick it is named
@export var stray: Caller          # never set: its one use, which nothing tested, is said in Godot's Output (run.cmake)
var strays := 0
var beat := 0
var visiting := false              # a guest
var temper := Mood.CALM
var nearest: Caller
var spot := Vector3.ZERO
var moods: Array[Mood] = []        # a list of each kind, that change seldom beside `beat`
var parts: Array[float] = []
var signs: Array[bool] = []
var spots: Array[Vector3] = []
var rects: Array[Vector4] = []
var tints: PackedColorArray
var counts: PackedInt32Array
var _asked := false


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.local(plain, _plain)
	Simulated.verified(plain, _plain_verified)
	Simulated.local(numbers, _numbers)
	Simulated.verified(numbers, _numbers_verified)
	Simulated.local(places, _places)
	Simulated.local(words, _words)
	Simulated.local(someone, _someone)
	Simulated.verified(someone, _someone_verified)
	Simulated.local(several, _several)
	Simulated.changed_local("beat", _beat_changed)
	Simulated.changed_verified("beat", _beat_confirmed)
	Simulated.changed_local("temper", _temper_changed)
	Simulated.changed_local("nearest", _nearest_changed)
	Simulated.changed_verified("nearest", _nearest_changed)
	Simulated.changed_local("spot", _spot_changed)


func _step(_delta: float) -> void:
	if friend == null:
		return
	beat += 1
	strays += stray.beat
	if beat % 5 == 1:
		numbers.emit(beat, beat * 0.25, beat % 2 == 0)
		plain.emit()
	if beat % 5 == 2:
		places.emit(Vector2(beat, -beat), Vector3(beat, 0.5, -1.0), Quaternion(Vector3.UP, 0.1 * beat))
		friend.numbers.emit(-beat, 1.5, true)
	if beat % 5 == 3:
		words.emit("beat %d" % beat, Mood.LOUD if beat % 2 == 0 else Mood.CALM)
		someone.emit(friend)
		numbers.emit(beat, 0.0, false)
	if beat % 5 == 4:
		var list: Array[int] = [beat, beat + 1]
		several.emit(list)
		plain.emit()
	if beat % 3 == 0:
		temper = Mood.LOUD if temper == Mood.CALM else Mood.CALM
		spot = Vector3(beat, 0.5, 0.0)
		friend.spot = spot
	if beat % 9 == 4:
		moods.append(temper)
		parts.append(beat * 0.1)
		signs.append(beat % 2 == 0)
		spots.append(spot)
		rects.append(Vector4(beat, 0.5, -1.0, spot.x))
		tints.append(Color(beat * 0.01, 0.5, 0.0))
		counts.append(beat)
	if beat % 60 == 59:
		moods.clear()
		parts.clear()
		tints.clear()
	if beat % 7 == 0:
		nearest = friend if nearest == null else null
	if beat % 40 == 10:
		var made := guest.instantiate() as Caller
		made.visiting = true
		add_sibling(made)
	if beat % 40 == 20:
		for other: Caller in Simulated.find_all(Caller):
			if other.visiting:
				someone.emit(other)
				other.plain.emit()
				other.queue_free()
		plain.emit()


func _write(what: String) -> void:
	HeardLog.lines.append("%s %s" % [name, what])


func _plain() -> void:
	_write("plain, of %d" % Simulated.find_all(Caller).size())


func _plain_verified() -> void:
	_write("plain confirmed")


# What isn't raised yet must still be heard when the packet is written again under it
func _numbers(count: int, part: float, sure: bool) -> void:
	_write("numbers %d %s %s" % [count, part, sure])
	if count == 21 or not _asked:
		_asked = true
		Purr.want_event("Godot.Signals.words")


func _numbers_verified(count: int, part: float, sure: bool) -> void:
	_write("numbers %d %s %s confirmed" % [count, part, sure])


func _places(flat: Vector2, at: Vector3, turn: Quaternion) -> void:
	_write("places %s %s %s" % [var_to_str(flat), var_to_str(at), var_to_str(turn)])


func _words(said: String, mood: Mood) -> void:
	_write("words %s %d" % [said, mood])


func _someone(who: Caller) -> void:
	_write("someone %s" % [who.name if who != null else &"nobody"])


func _someone_verified(who: Caller) -> void:
	_write("someone %s confirmed" % [who.name if who != null else &"nobody"])


func _several(list: Array[int]) -> void:
	_write("several %s" % [list])


# (its Echo has a `beat` of its own, whose changes aren't the caller's)
func _beat_changed(was: int, now: int) -> void:
	_write("beat %d to %d" % [was, now])
	if now == 24:
		Purr.want_event("Godot.Signals.places")


func _beat_confirmed(now: int) -> void:
	_write("beat %d confirmed" % now)


func _temper_changed(was: Mood, now: Mood) -> void:
	_write("temper %d to %d" % [was, now])


func _nearest_changed(was: Caller, now: Caller) -> void:
	_write("nearest %s to %s" % [was.name if was != null else &"nobody", now.name if now != null else &"nobody"])


func _spot_changed() -> void:
	_write("spot")
