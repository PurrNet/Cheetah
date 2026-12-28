extends Pickup

var value = 5

func _ready():
	super()
	value = 10

func _process(delta):
	super(delta)
	position.y += sin(delta)
