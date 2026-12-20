extends Node2D

const WORLD_SIZE := Vector2(2600, 1900)
const PLAYER_SPEED := 235.0
const ZOMBIE_SPEED := 74.0
const INTERACT_DISTANCE := 78.0

var player_pos := Vector2(1280, 940)
var player_hp := 100.0
var hunger := 100.0
var thirst := 100.0
var stamina := 100.0
var inventory := {"wood": 0, "food": 2, "water": 2, "scrap": 0}
var zombies: Array[Dictionary] = []
var pickups: Array[Dictionary] = []
var held := {"up": false, "down": false, "left": false, "right": false}
var attack_cooldown := 0.0
var day_time := 0.0
var day_number := 1
var game_over := false
var hud: Label
var inventory_label: Label
var message_label: Label
var health_bar: ProgressBar
var hunger_bar: ProgressBar
var thirst_bar: ProgressBar
var inventory_panel: PanelContainer
var attack_button: Button

func _ready() -> void:
	seed(721)
	_setup_world()
	_setup_ui()
	var camera := Camera2D.new()
	camera.position = player_pos
	camera.position_smoothing_enabled = true
	camera.position_smoothing_speed = 5.0
	add_child(camera)
	camera.make_current()

func _setup_world() -> void:
	for i in range(16):
		var p := Vector2(randf_range(180, WORLD_SIZE.x - 180), randf_range(160, WORLD_SIZE.y - 160))
		if p.distance_to(player_pos) > 320:
			zombies.append({"pos": p, "hp": 55.0, "speed": randf_range(55.0, 88.0), "hit": 0.0})
	for i in range(38):
		var p := Vector2(randf_range(90, WORLD_SIZE.x - 90), randf_range(90, WORLD_SIZE.y - 90))
		if p.distance_to(player_pos) > 120:
			var kind := ["wood", "food", "water", "scrap"][randi_range(0, 3)]
			pickups.append({"pos": p, "kind": kind, "amount": randi_range(1, 3)})

func _setup_ui() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	var root := Control.new()
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	layer.add_child(root)

	var title := Label.new()
	title.text = "LAST SHELTER  //  DAY 01"
	title.position = Vector2(18, 12)
	title.add_theme_font_size_override("font_size", 19)
	title.add_theme_color_override("font_color", Color("#d9e6ce"))
	root.add_child(title)

	hud = Label.new()
	hud.position = Vector2(18, 42)
	hud.add_theme_font_size_override("font_size", 15)
	hud.add_theme_color_override("font_color", Color("#c5d3bd"))
	root.add_child(hud)

	message_label = Label.new()
	message_label.position = Vector2(18, 112)
	message_label.add_theme_font_size_override("font_size", 16)
	message_label.add_theme_color_override("font_color", Color("#f4d58a"))
	root.add_child(message_label)

	inventory_panel = PanelContainer.new()
	inventory_panel.position = Vector2(18, 150)
	inventory_panel.custom_minimum_size = Vector2(230, 130)
	inventory_panel.visible = false
	root.add_child(inventory_panel)
	inventory_label = Label.new()
	inventory_label.add_theme_font_size_override("font_size", 16)
	inventory_label.text = "BACKPACK"
	inventory_panel.add_child(inventory_label)

	_add_button(root, "▲", Vector2(82, -158), Vector2(58, 52), "up", true)
	_add_button(root, "▼", Vector2(82, -48), Vector2(58, 52), "down", true)
	_add_button(root, "◀", Vector2(20, -103), Vector2(58, 52), "left", true)
	_add_button(root, "▶", Vector2(144, -103), Vector2(58, 52), "right", true)

	var attack := _add_button(root, "ATTACK", Vector2(-154, -112), Vector2(132, 58), "attack", false)
	attack.anchor_left = 1.0
	attack.anchor_right = 1.0
	attack_button = attack
	var pickup := _add_button(root, "PICK UP", Vector2(-154, -48), Vector2(132, 48), "pickup", false)
	pickup.anchor_left = 1.0
	pickup.anchor_right = 1.0
	var bag := _add_button(root, "BAG", Vector2(-292, -48), Vector2(126, 48), "bag", false)
	bag.anchor_left = 1.0
	bag.anchor_right = 1.0
	var eat := _add_button(root, "EAT / DRINK", Vector2(-292, -104), Vector2(126, 48), "eat", false)
	eat.anchor_left = 1.0
	eat.anchor_right = 1.0

	var hint := Label.new()
	hint.text = "WASD / ARROWS: MOVE     SPACE: ATTACK     E: PICK UP     I: BAG     F: EAT"
	hint.position = Vector2(18, -28)
	hint.anchor_top = 1.0
	hint.anchor_bottom = 1.0
	hint.add_theme_font_size_override("font_size", 11)
	hint.add_theme_color_override("font_color", Color(0.75, 0.82, 0.72, 0.75))
	root.add_child(hint)

func _add_button(parent: Control, caption: String, offset: Vector2, size: Vector2, action: String, hold: bool) -> Button:
	var b := Button.new()
	b.text = caption
	b.position = offset
	b.size = size
	if offset.x < 0 and caption in ["ATTACK", "PICK UP", "BAG", "EAT / DRINK"]:
		b.anchor_top = 1.0
		b.anchor_bottom = 1.0
	b.add_theme_font_size_override("font_size", 14 if caption.length() > 2 else 22)
	b.add_theme_color_override("font_color", Color("#f1f1dc"))
	b.add_theme_stylebox_override("normal", _button_style(Color("#26372e")))
	b.add_theme_stylebox_override("hover", _button_style(Color("#3b5545")))
	b.add_theme_stylebox_override("pressed", _button_style(Color("#657b50")))
	b.mouse_filter = Control.MOUSE_FILTER_STOP
	parent.add_child(b)
	if hold:
		b.button_down.connect(_set_held.bind(action, true))
		b.button_up.connect(_set_held.bind(action, false))
	else:
		b.pressed.connect(_perform_action.bind(action))
	return b

func _button_style(color: Color) -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = color
	s.border_color = Color("#71836a")
	s.set_border_width_all(2)
	s.set_corner_radius_all(9)
	s.content_margin_left = 6
	s.content_margin_right = 6
	return s

func _set_held(action: String, value: bool) -> void:
	if held.has(action):
		held[action] = value

func _perform_action(action: String) -> void:
	match action:
		"attack": _attack()
		"pickup": _pickup_nearby()
		"bag": _toggle_bag()
		"eat": _consume()

func _unhandled_key_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		match event.keycode:
			KEY_SPACE: _attack()
			KEY_E: _pickup_nearby()
			KEY_I: _toggle_bag()
			KEY_F: _consume()

func _process(delta: float) -> void:
	if game_over:
		return
	day_time += delta
	if day_time >= 180.0:
		day_time = 0.0
		day_number += 1
	attack_cooldown = maxf(0.0, attack_cooldown - delta)
	var direction := Vector2.ZERO
	if Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP) or held.up: direction.y -= 1
	if Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN) or held.down: direction.y += 1
	if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT) or held.left: direction.x -= 1
	if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT) or held.right: direction.x += 1
	if direction.length() > 0.0:
		player_pos += direction.normalized() * PLAYER_SPEED * delta
		stamina = maxf(0.0, stamina - 4.0 * delta)
	else:
		stamina = minf(100.0, stamina + 8.0 * delta)
	player_pos.x = clampf(player_pos.x, 40, WORLD_SIZE.x - 40)
	player_pos.y = clampf(player_pos.y, 40, WORLD_SIZE.y - 40)
	hunger = maxf(0.0, hunger - 0.22 * delta)
	thirst = maxf(0.0, thirst - 0.34 * delta)
	if hunger <= 0 or thirst <= 0:
		player_hp -= 2.5 * delta
	if player_pos.distance_to(Vector2(1280, 940)) < 150:
		player_hp = minf(100.0, player_hp + 1.8 * delta)
	_update_zombies(delta)
	if player_hp <= 0:
		game_over = true
		message_label.text = "YOU DIED  //  Shelter lost. Press R to restart."
	_update_hud()
	queue_redraw()

func _update_zombies(delta: float) -> void:
	for z in zombies:
		var diff: Vector2 = player_pos - z.pos
		var dist := diff.length()
		if dist < 570 and dist > 25:
			z.pos += diff.normalized() * float(z.speed) * delta
		if dist < 43:
			z.hit = float(z.hit) - delta
			if z.hit <= 0:
				player_hp -= 7.0
				z.hit = 1.15

func _attack() -> void:
	if game_over or attack_cooldown > 0: return
	attack_cooldown = 0.48
	var target_index := -1
	var nearest := 112.0
	for i in range(zombies.size()):
		var d: float = player_pos.distance_to(zombies[i].pos)
		if d < nearest:
			nearest = d
			target_index = i
	if target_index >= 0:
		zombies[target_index].hp -= 30.0
		if zombies[target_index].hp <= 0:
			var drop_pos: Vector2 = zombies[target_index].pos
			pickups.append({"pos": drop_pos, "kind": "scrap", "amount": 1})
			zombies.remove_at(target_index)
			_show_message("Zombie eliminated. Scrap dropped.")
		else:
			_show_message("Hit! Keep your distance.")
	else:
		_show_message("No zombie in melee range.")

func _pickup_nearby() -> void:
	var index := -1
	var nearest := INTERACT_DISTANCE
	for i in range(pickups.size()):
		var d: float = player_pos.distance_to(pickups[i].pos)
		if d < nearest:
			nearest = d
			index = i
	if index == -1:
		_show_message("Nothing nearby to collect.")
		return
	var item: Dictionary = pickups[index]
	var kind: String = item.kind
	inventory[kind] = int(inventory.get(kind, 0)) + int(item.amount)
	pickups.remove_at(index)
	_show_message("Collected %s x%d" % [kind, item.amount])
	_update_hud()

func _consume() -> void:
	if int(inventory.food) > 0 and hunger < 95:
		inventory.food -= 1
		hunger = minf(100.0, hunger + 38.0)
		_show_message("You ate food. Hunger restored.")
	elif int(inventory.water) > 0 and thirst < 95:
		inventory.water -= 1
		thirst = minf(100.0, thirst + 42.0)
		_show_message("You drank water. Thirst restored.")
	else:
		_show_message("No need or no food/water available.")
	_update_hud()

func _toggle_bag() -> void:
	inventory_panel.visible = not inventory_panel.visible
	_update_hud()

func _show_message(text: String) -> void:
	message_label.text = text

func _update_hud() -> void:
	if hud:
		hud.text = "HP %d   HUNGER %d   THIRST %d   STAMINA %d\nWOOD %d   FOOD %d   WATER %d   SCRAP %d   |   ZOMBIES %d" % [roundi(player_hp), roundi(hunger), roundi(thirst), roundi(stamina), inventory.wood, inventory.food, inventory.water, inventory.scrap, zombies.size()]
	if inventory_label:
		inventory_label.text = "BACKPACK\n\nWOOD       %d\nFOOD         %d\nWATER      %d\nSCRAP       %d\n\nShelter: restore HP near the green safe zone." % [inventory.wood, inventory.food, inventory.water, inventory.scrap]

func _input(event: InputEvent) -> void:
	if game_over and event is InputEventKey and event.pressed and event.keycode == KEY_R:
		get_tree().reload_current_scene()

func _draw() -> void:
	# Ground and subtle tile grid.
	draw_rect(Rect2(Vector2.ZERO, WORLD_SIZE), Color("#354638"), true)
	for x in range(0, int(WORLD_SIZE.x), 96):
		draw_line(Vector2(x, 0), Vector2(x, WORLD_SIZE.y), Color(0.65, 0.72, 0.57, 0.07), 1.0)
	for y in range(0, int(WORLD_SIZE.y), 96):
		draw_line(Vector2(0, y), Vector2(WORLD_SIZE.x, y), Color(0.65, 0.72, 0.57, 0.07), 1.0)
	# Ruined roads and shelter.
	draw_rect(Rect2(0, 870, WORLD_SIZE.x, 135), Color("#55594b"), true)
	draw_rect(Rect2(1150, 780, 260, 320), Color("#53644a"), true)
	draw_rect(Rect2(1170, 800, 220, 280), Color("#8a7958"), true)
	draw_rect(Rect2(1210, 840, 140, 200), Color("#344438"), true)
	draw_rect(Rect2(1138, 768, 284, 344), Color(0.45, 0.8, 0.42, 0.16), false, 4.0)
	draw_string(ThemeDB.fallback_font, Vector2(1168, 750), "SAFE SHELTER", HORIZONTAL_ALIGNMENT_LEFT, -1, 18, Color("#d5e5a9"))
	# Trees and debris as fixed environmental marks.
	for i in range(85):
		var px := fposmod(float(i * 173 + 71), WORLD_SIZE.x)
		var py := fposmod(float(i * 257 + 119), WORLD_SIZE.y)
		if Vector2(px, py).distance_to(Vector2(1280, 940)) > 190:
			draw_circle(Vector2(px, py), 15, Color("#263c2e"))
			draw_circle(Vector2(px - 3, py - 4), 9, Color("#476347"))
	for item in pickups:
		var c := Color("#c99b55")
		match item.kind:
			"food": c = Color("#d7a45b")
			"water": c = Color("#65b8c7")
			"scrap": c = Color("#aeb4a5")
		draw_circle(item.pos, 10, c)
		draw_circle(item.pos, 4, Color("#f1e4bd"))
	for z in zombies:
		var p: Vector2 = z.pos
		draw_circle(p + Vector2(0, 5), 15, Color(0.08, 0.1, 0.08, 0.45))
		draw_circle(p, 13, Color("#9b5d4e"))
		draw_circle(p + Vector2(-4, -3), 3, Color("#e4c7a2"))
		draw_circle(p + Vector2(4, -3), 3, Color("#e4c7a2"))
	# Player.
	draw_circle(player_pos + Vector2(0, 7), 17, Color(0.05, 0.08, 0.06, 0.45))
	draw_rect(Rect2(player_pos + Vector2(-10, -15), Vector2(20, 29)), Color("#d0b477"), true)
	draw_rect(Rect2(player_pos + Vector2(-7, -12), Vector2(14, 17)), Color("#557b70"), true)
	draw_circle(player_pos + Vector2(0, -17), 9, Color("#d5b58a"))
	draw_circle(player_pos + Vector2(0, -20), 9, Color("#4c5142"))
