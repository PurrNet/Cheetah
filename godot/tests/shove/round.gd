## Makes the players, starts a round once everyone is ready, scatters the coins and says who won
class_name Round
extends SimulatedIdentity

enum State { WAITING, PLAYING, OVER }

signal round_over(winner: Shover, coins: int)

@export var player_scene: PackedScene
@export var coin_scene: PackedScene
@export var length := 12
@export var half := 7.0
var state := State.WAITING
var seconds_left := 0
var rounds := 0
var joined := 0
var winner: Shover = null
var winners_coins := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_player_joined)
	Simulated.on(tick, _begin)


func _on_player_joined(player: int) -> void:
	var body := player_scene.instantiate() as Shover
	body.position = Vector3(-4.0 if joined % 2 == 0 else 4.0, 1.1, -3.0 if joined % 4 < 2 else 3.0)
	body.spawn_point = body.position
	body.give_ownership(player)
	add_sibling(body)
	joined += 1


func _begin(_delta: float) -> void:
	if state == State.PLAYING:
		return
	var players := 0
	for body in Simulated.find_all(Shover):
		if not body.ready_to_play:
			return
		players += 1
	if players == 0:
		return
	for body in Simulated.find_all(Shover):
		body.coins = 0
		body.ready_to_play = false
		body.go_home()
	state = State.PLAYING
	rounds += 1
	play()


func play() -> void:
	seconds_left = length
	while seconds_left > 0:
		for i in 2:
			var coin := coin_scene.instantiate() as Coin
			coin.position = Vector3(randf_range(-half, half), 0.6, randf_range(-half, half))
			add_sibling(coin)
		await get_tree().create_timer(1.0).timeout
		seconds_left -= 1
	winner = null
	for body in Simulated.find_all(Shover):
		if winner == null or body.coins > winner.coins:
			winner = body
	winners_coins = winner.coins if winner != null else 0
	for coin in Simulated.find_all(Coin):
		coin.queue_free()
	state = State.OVER
	round_over.emit(winner, winners_coins)
