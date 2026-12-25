class_name VaultRules
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(func(v: Vault): return v.spawned, _hide)


static func _hide(v: Vault) -> void:
	var group := Visibility.create_group(Audience.only(v.owner_id))
	var everyone := Visibility.create_group(Audience.all)
	if v.reverse:
		Visibility.set_component(v, Slip, group)
		Visibility.set_component(v, Vault, Audience.none)
		Visibility.set_group(v, everyone)
	else:
		Visibility.set_group(v, everyone)
		Visibility.set_component(v, Vault, Audience.none)
		Visibility.set_component(v, Slip, group)
	Visibility.reset_component(v, Vault)
