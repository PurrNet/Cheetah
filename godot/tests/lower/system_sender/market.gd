class_name Market
extends SimulatedSystem


#@on(Lot.requested)
static func accept_bid(player: int, amount: int, lot: Lot, receipt: Receipt) -> void:
	lot.buyer = player
	lot.price = amount
	receipt.amount = amount
	Visibility.set_component(lot, Receipt, Audience.only(player))


#@on(Simulated.player_left)
static func revoke(player: int, lot: Lot, receipt: Receipt) -> void:
	if lot.buyer == player:
		Visibility.set_component(lot, Receipt, Audience.none)
		receipt.amount = 0
		lot.buyer = 0
