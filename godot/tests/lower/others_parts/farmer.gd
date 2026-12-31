class_name Farmer
extends SimulatedIdentity

class Tool:
	var uses := 0

var gold := 0
var bag: Dictionary[String, int] = {}
var recent: Array[int] = []
var tool := Tool.new()
