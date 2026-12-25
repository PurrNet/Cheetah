class_name Market
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(func(lot: Lot): return lot.requested, accept_bid)
	Simulated.on(Simulated.player_left, revoke)


static func accept_bid(player: int, amount: int, lot: Lot, receipt: Receipt) -> void:
	lot.buyer = player
	lot.price = amount
	receipt.amount = amount
	Visibility.set_component(lot, Receipt, Audience.only(player))


static func revoke(player: int, lot: Lot, receipt: Receipt) -> void:
	if lot.buyer == player:
		Visibility.set_component(lot, Receipt, Audience.none)
		receipt.amount = 0
		lot.buyer = 0
