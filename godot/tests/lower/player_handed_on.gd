class_name Relay
extends SimulatedIdentity

# A player handed from field to field, each read before the one it's given from: known a step at a time, however many

var twelfth := 0
var eleventh := 0
var tenth := 0
var ninth := 0
var eighth := 0
var seventh := 0
var sixth := 0
var fifth := 0
var fourth := 0
var third := 0
var second := 0
var first := 0


#@simulate
func _run(_delta: float) -> void:
	twelfth = eleventh
	eleventh = tenth
	tenth = ninth
	ninth = eighth
	eighth = seventh
	seventh = sixth
	sixth = fifth
	fifth = fourth
	fourth = third
	third = second
	second = first


#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	first = player
