class_name Look
extends SimulatedInput

var fire := false


#@should_predict
func sees(player: int) -> bool:
	return player == 1
