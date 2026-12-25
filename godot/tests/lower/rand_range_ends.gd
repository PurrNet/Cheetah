class_name RandEnds
extends SimulatedIdentity

# randi_range(from, to) as Godot's: both ends included, at int's top and bottom too, either way round, each value as
# likely. Two numbers known at build time are one Random.NextInt; others are Godot.RandRangeInt. The e2e test
# godot_rand_ends (compiler/tests/e2e/godot_rand_ends_test.c) runs this file's .purr and counts 64 rolls of each

var top := 0
var below_top := 0
var bottom := 0
var above_bottom := 0
var swapped_low := 0
var swapped_high := 0
var swapped_out := 0
var whole_negative := 0
var whole_positive := 0
var known_low := 0
var known_high := 0
var lo := 3
var hi := 1


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	for i in 64:
		var high := randi_range(2147483646, 2147483647)
		if high == 2147483647:
			top += 1
		if high == 2147483646:
			below_top += 1
		var low := randi_range(-2147483647, -2147483647 - 1)
		if low == -2147483647 - 1:
			bottom += 1
		if low == -2147483647:
			above_bottom += 1
		var swapped := randi_range(lo, hi)
		if swapped == 1:
			swapped_low += 1
		elif swapped == 3:
			swapped_high += 1
		elif swapped != 2:
			swapped_out += 1
		var whole := randi_range(-2147483647 - 1, 2147483647)
		if whole < 0:
			whole_negative += 1
		else:
			whole_positive += 1
		var known := randi_range(6, 4)   # put in order at build time
		if known == 4:
			known_low += 1
		elif known == 6:
			known_high += 1
