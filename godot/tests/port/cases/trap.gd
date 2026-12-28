extends Area3D

var _sprung = false


func _on_body_entered(_body):
	if not _sprung:
		_sprung = true
		$Snap.play()
