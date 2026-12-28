class_name Door
extends Area3D

signal opened

var open = false


# Called when the node enters the scene tree for the first time.
func _ready():
    # Walking in opens it
    body_entered.connect(_on_walked_in)


## Opens it for good
func _on_walked_in(_body):
    open = true
    opened.emit()


func _ring():
    $Bell.play()
