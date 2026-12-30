class_name ListsInPlace
extends SimulatedIdentity
# Lists written right where they're read, and `in range(...)`, each answer added to `said`. lists_in_place.answers has
# them, and is held to both sides: lower_cases.gd runs this file in Godot, and purrc_e2e_godot_lists_in_place runs its
# lowered Purr. A function one side of an `in` calls changes what the other reads, which tells the order

enum Mood { WANDER, CHASE = 3, REST }

var said: Array[int] = []
var hp := 2
var speed := 2.5
var team := "red"
var place := Vector3.UP
var cell := Vector2i(3, 4)
var mood := Mood.CHASE
var tags: Array[int] = [5, 6]
var hand := Hand.new()


class Hand:
	var cards: Array[int] = [3, 1, 2]


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	finds()
	moods()
	reads()
	order()
	ranges()
	lasts()
	matched()
	handed()


func add(yes: bool) -> void:
	said.append(1 if yes else 0)


func hurt() -> int:
	hp += 1
	return hp


func grown() -> Array[int]:
	hp += 1
	return tags


func longer() -> int:
	tags.append(9)
	return 0


func replaced() -> int:
	tags = [7, 8]
	return 0


func beside(a: int, b: int) -> int:
	return a * 10 + b


func finds() -> void:
	add(hp in [1, 2])
	add(hp in [3, 4])
	add(hp not in [3, 4])
	add(not hp in ([1, 2]))
	add(speed in [1.0, 2.5])
	add(team in ["red", "blue"])
	add(place in [Vector3.ZERO, Vector3.UP])
	add(cell in [Vector2i(3, 4)])
	add(true in [hp > 5, speed > 1.0])
	add([1, 2].has(hp))
	said.append([4, hp, 2].find(2))
	said.append([2, hp, 3].count(2))
	if hp in [7] or hp in [2] and team in ["red"]:
		add(true)
	elif hp in [2]:
		add(false)
	said.append(10 if hp in [1, 2] else 20)
	while hp in [2, 3, 4]:
		hp += 1
	said.append(hp)
	hp = 2


func moods() -> void:
	add(mood in [Mood.CHASE, Mood.REST])
	add(mood in [3, 4])
	add(mood in [0, Mood.REST])
	add(hp + 1 in [Mood.CHASE, Mood.REST])
	add(4 in [Mood.WANDER, 4])
	said.append([Mood.WANDER, 7][1] + [Mood.REST, 7][0])


func reads() -> void:
	said.append([10, 20, 30][hp])
	said.append(int([1.0, 2.0][0] / 2 * 10))
	said.append(int([hp, 0.5][1] * 10))
	said.append([1, 2, 3].size())
	said.append([4, 9, hp].max())
	said.append([3, hp].back())
	for n in [hp, 5]:
		said.append(n)
	for n in (range(3, 5)):
		said.append(n)
	for n in ([hp, 6]):
		said.append(n)


func order() -> void:
	add(hp in [hurt(), 9])
	said.append(hp)
	add(hurt() in [hp, 9])
	add(hurt() in [5, 6])
	add(hp in [hp, hurt()])
	add(speed > 9.0 and hp in [hurt()])
	said.append(hp)
	add(speed > 1.0 and hp + 1 in [hurt()])
	said.append(hp)
	if speed > 9.0:
		add(true)
	elif hp in [hurt()]:
		add(true)
	else:
		said.append(hp)
	while hp + 1 in [hurt()] and hp < 11:
		said.append(hp)
	hp = 2


func ranges() -> void:
	add(hp in range(3))
	add(hp in range(2))
	add(hp in range(2, 4))
	add(hp not in range(3, 5))
	add(not hp in range(0, 3))
	add(mood in range(3, 5))
	add(hp in range(0, 10, 2))
	add(hp in range(1, 10, 2))
	add(hp in range(8, 0, -3))
	add(hp in range(8, 2, -3))
	add(hp in range(9, 0, -3))
	add(-4 in range(-10, 0, 3))
	add(-5 in range(-10, 0, 3))
	for step in [1, 2, 3, -1, -4]:
		add(hp in range(1, 6, step))
		add(hp in range(6, 1, step))
	add(hp in range(tags.size() + 1))
	add(hp & 1 in range(5 & 3))
	add(hp + 1 in range(3 if speed > 1.0 else 9))
	add(hp in range(hurt()))
	add(hurt() in range(hp, hurt()))
	said.append(hp)
	add(hp in range(4) and hp in range(hurt(), 9))
	said.append(hp)

# The last of a list a call gives: the list is asked for once, after what stands left of it, and by a guard only where its
# pattern takes the value
func lasts() -> void:
	hp = 2
	tags = [1, 2, 3, 4, 5]
	said.append(tags.pop_front() * 10 + tags.slice(0, 2).back())
	said.append(beside(tags.pop_front(), tags.slice(0, 2).back()))
	said.append({tags.pop_front(): tags.slice(0, 1).back()}[3])
	match [hp * 10, grown().back()]:
		[20, 5]:
			add(true)
		_:
			add(false)
	match hp:
		1 when grown().back() > 0:
			add(false)
		2, 3 when grown().back() > 9:
			add(false)
		4 when hp > 0 or grown().back() > 0:
			said.append(hp)
	for i in 3:
		match i:
			1 when grown().back() > 9:
				add(false)
	said.append(hp)
	said.append([tags, [7, 8]][hurt() % 2].back())
	said.append(hp)


# A `when` may change the list that's matched. `match` has the list itself: what's put in it counts for the patterns below,
# and another list the field is given instead doesn't
func matched() -> void:
	tags = [1, 2, 3]
	match tags:
		[1, ..] when longer() > 0:
			said.append(1)
		[_, _, _, _]:
			said.append(2)
		_:
			said.append(3)
	tags = [1, 2, 3]
	match tags:
		[1, ..] when replaced() > 0:
			said.append(4)
		[_, _, _]:
			said.append(5)
		_:
			said.append(6)


# A list handed beside what changes it meanwhile is one that both have: what's taken from it is gone for both. Another that
# the field is given instead is not
func handed() -> void:
	var list: Array[int] = [3, 1, 2]
	said.append(sizes(list, sorted(drawn(list))))
	said.append(sizes(hand.cards, sorted(drawn(hand.cards))))
	hand.cards.append(5)
	said.append(sizes(hand.cards, sorted(dealt())))
	hand.cards = [1, 2, 3]
	said.append(sizes(hand.cards, sorted(list.filter(func(card: int) -> bool: return card + dealt().size() > 1))))
	said.append(hand.cards.size())
	inside()


func sizes(a: Array[int], b: Array[int]) -> int:
	return a.size() * 10 + b.size()


func sorted(list: Array[int]) -> Array[int]:
	list.sort()
	return list


func drawn(list: Array[int]) -> Array[int]:
	return [list.pop_back(), list.pop_back()]


func dealt() -> Array[int]:
	hand.cards = [4, 6, 5, 7]
	return [8]


var hands: Array[Hand] = []
var seats: Dictionary[int, Hand] = {}


# The same of a list in another's element, one an `if else` picks and one a function gives back. Where the call moves the
# elements or puts another there, the one handed is still the one that was there before
func inside() -> void:
	hands = [Hand.new(), Hand.new()]
	hands[0].cards.append(4)
	said.append(sizes(hands[0].cards, sorted(drawn(hands[0].cards))))
	said.append(sizes(hands[1].cards if hp > 0 else tags, sorted(drawn(hands[1].cards))))
	said.append(sizes(hands[0].cards, sorted(turned(hands))))
	said.append(sizes(hands[0].cards, sorted(renewed())))
	for one in hands:
		said.append(sizes(one.cards, sorted(drawn(one.cards))))
	said.append(sizes(held(), sorted(drawn(hand.cards))))
	seats = {1: Hand.new(), 2: Hand.new()}
	said.append(sizes(seats[1].cards, sorted(drawn(seats[1].cards))))
	said.append(sizes(seats[2].cards, sorted(unseated())))
	said.append(seats.size())
	var near: Dictionary[int, Node] = {}
	near.merge({1: self})
	near.merge({2: self, 3: self} if hp > 0 else {})
	said.append(near.size())


func held() -> Array[int]:
	return hand.cards


func turned(list: Array[Hand]) -> Array[int]:
	list.reverse()
	return [1]


func renewed() -> Array[int]:
	var all := hands
	all[0] = Hand.new()
	return [1]


func unseated() -> Array[int]:
	seats.erase(2)
	return [1]
