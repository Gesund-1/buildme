extends Node2D

const WORLD := Vector2(2400, 1700)
const PLAYER_SPEED := 220.0
const SHELTER := Vector2(1200, 850)

var player := SHELTER + Vector2(0, 120)
var hp := 100.0
var hunger := 100.0
var thirst := 100.0
var stamina := 100.0
var bag := {"wood": 0, "food": 2, "water": 2, "scrap": 0}
var zombies: Array[Dictionary] = []
var loot: Array[Dictionary] = []
var move_touch := Vector2.ZERO
var attack_cd := 0.0
var day := 1
var elapsed := 0.0
var dead := false
var hud: Label
var msg: Label
var bag_label: Label
var bag_panel: Panel
var touch_dir := {"up":false,"down":false,"left":false,"right":false}

func _ready():
    randomize()
    for i in range(20):
        var p = Vector2(randf_range(80, WORLD.x-80), randf_range(80, WORLD.y-80))
        if p.distance_to(SHELTER) > 260:
            zombies.append({"p":p,"hp":60.0,"speed":randf_range(55,82),"hit":0.0})
    for i in range(55):
        var p = Vector2(randf_range(60, WORLD.x-60), randf_range(60, WORLD.y-60))
        if p.distance_to(player) > 100:
            loot.append({"p":p,"kind":["wood","food","water","scrap"].pick_random(),"n":randi_range(1,2)})
    var cam = Camera2D.new()
    cam.position = player
    cam.position_smoothing_enabled = true
    cam.position_smoothing_speed = 5
    add_child(cam)
    cam.make_current()
    _make_ui()
    _update_hud()

func _make_ui():
    var layer = CanvasLayer.new()
    add_child(layer)
    var root = Control.new()
    root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    root.mouse_filter = Control.MOUSE_FILTER_IGNORE
    layer.add_child(root)

    var title = Label.new()
    title.text = "LAST SHELTER  /  DAY 01"
    title.position = Vector2(16,10)
    title.add_theme_font_size_override("font_size",19)
    root.add_child(title)

    hud = Label.new()
    hud.position = Vector2(16,40)
    hud.add_theme_font_size_override("font_size",14)
    root.add_child(hud)

    msg = Label.new()
    msg.position = Vector2(16,112)
    msg.add_theme_color_override("font_color",Color("#f2d28a"))
    msg.add_theme_font_size_override("font_size",15)
    root.add_child(msg)

    bag_panel = Panel.new()
    bag_panel.position = Vector2(16,150)
    bag_panel.size = Vector2(210,145)
    bag_panel.visible = false
    root.add_child(bag_panel)
    bag_label = Label.new()
    bag_label.position = Vector2(12,10)
    bag_panel.add_child(bag_label)

    _button(root,"▲",Vector2(78,-160),Vector2(58,52),"up",true,false)
    _button(root,"▼",Vector2(78,-48),Vector2(58,52),"down",true,false)
    _button(root,"◀",Vector2(18,-104),Vector2(58,52),"left",true,false)
    _button(root,"▶",Vector2(138,-104),Vector2(58,52),"right",true,false)
    _button(root,"ATTACK",Vector2(-150,-118),Vector2(132,56),"attack",false,true)
    _button(root,"PICK UP",Vector2(-150,-54),Vector2(132,46),"pickup",false,true)
    _button(root,"BAG",Vector2(-290,-54),Vector2(126,46),"bag",false,true)
    _button(root,"EAT / DRINK",Vector2(-290,-108),Vector2(126,46),"consume",false,true)

    var hint = Label.new()
    hint.text = "WASD/ARROWS MOVE  |  SPACE ATTACK  |  E PICKUP  |  I BAG  |  F EAT"
    hint.position = Vector2(16,-26)
    hint.anchor_top = 1
    hint.anchor_bottom = 1
    hint.add_theme_font_size_override("font_size",10)
    root.add_child(hint)

func _button(root, text, pos, size, action, hold, right):
    var b = Button.new()
    b.text = text
    b.position = pos
    b.size = size
    if right:
        b.anchor_left = 1
        b.anchor_right = 1
        b.anchor_top = 1
        b.anchor_bottom = 1
    elif pos.y < 0:
        b.anchor_top = 1
        b.anchor_bottom = 1
    b.add_theme_font_size_override("font_size",14 if text.length()>2 else 21)
    root.add_child(b)
    if hold:
        b.button_down.connect(func(): touch_dir[action] = true)
        b.button_up.connect(func(): touch_dir[action] = false)
    else:
        b.pressed.connect(func(): _action(action))

func _unhandled_key_input(e):
    if e is InputEventKey and e.pressed and not e.echo:
        match e.keycode:
            KEY_SPACE: _attack()
            KEY_E: _pickup()
            KEY_I: _toggle_bag()
            KEY_F: _consume()
            KEY_R:
                if dead: get_tree().reload_current_scene()

func _process(delta):
    if dead: return
    elapsed += delta
    if elapsed >= 180:
        elapsed = 0
        day += 1
    attack_cd = maxf(0,attack_cd-delta)
    var d = Vector2.ZERO
    if Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP) or touch_dir.up: d.y -= 1
    if Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN) or touch_dir.down: d.y += 1
    if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT) or touch_dir.left: d.x -= 1
    if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT) or touch_dir.right: d.x += 1
    if d.length() > 0:
        player += d.normalized()*PLAYER_SPEED*delta
        stamina = maxf(0,stamina-5*delta)
    else:
        stamina = minf(100,stamina+9*delta)
    player.x = clampf(player.x,25,WORLD.x-25)
    player.y = clampf(player.y,25,WORLD.y-25)
    hunger = maxf(0,hunger-0.20*delta)
    thirst = maxf(0,thirst-0.32*delta)
    if hunger <= 0 or thirst <= 0: hp -= 2.5*delta
    if player.distance_to(SHELTER) < 170: hp = minf(100,hp+2*delta)
    _update_zombies(delta)
    if hp <= 0:
        dead = true
        msg.text = "YOU DIED - PRESS R TO RESTART"
    _update_hud()
    queue_redraw()

func _update_zombies(delta):
    for z in zombies:
        var diff = player-z.p
        var dist = diff.length()
        if dist < 620 and dist > 28:
            z.p += diff.normalized()*z.speed*delta
        if dist < 44:
            z.hit -= delta
            if z.hit <= 0:
                hp -= 7
                z.hit = 1.1

func _action(a):
    match a:
        "attack": _attack()
        "pickup": _pickup()
        "bag": _toggle_bag()
        "consume": _consume()

func _attack():
    if dead or attack_cd > 0: return
    attack_cd = 0.5
    var idx = -1
    var nearest = 115.0
    for i in range(zombies.size()):
        var dist = player.distance_to(zombies[i].p)
        if dist < nearest:
            nearest = dist
            idx = i
    if idx < 0:
        msg.text = "No zombie in melee range."
        return
    zombies[idx].hp -= 32
    if zombies[idx].hp <= 0:
        loot.append({"p":zombies[idx].p,"kind":"scrap","n":1})
        zombies.remove_at(idx)
        msg.text = "Zombie eliminated. Scrap dropped."
    else:
        msg.text = "Hit! Keep moving."

func _pickup():
    var idx = -1
    var near = 82.0
    for i in range(loot.size()):
        var dist = player.distance_to(loot[i].p)
        if dist < near:
            near = dist
            idx = i
    if idx < 0:
        msg.text = "No item nearby."
        return
    var item = loot[idx]
    bag[item.kind] = int(bag.get(item.kind,0))+item.n
    loot.remove_at(idx)
    msg.text = "Collected %s x%d" % [item.kind,item.n]
    _update_hud()

func _consume():
    if bag.food > 0 and hunger < 96:
        bag.food -= 1
        hunger = minf(100,hunger+40)
        msg.text = "Food consumed."
    elif bag.water > 0 and thirst < 96:
        bag.water -= 1
        thirst = minf(100,thirst+45)
        msg.text = "Water consumed."
    else:
        msg.text = "No need or no supplies."
    _update_hud()

func _toggle_bag():
    bag_panel.visible = not bag_panel.visible
    _update_hud()

func _update_hud():
    if hud:
        hud.text = "HP %d   HUNGER %d   THIRST %d   STAMINA %d\\nWOOD %d  FOOD %d  WATER %d  SCRAP %d  |  ZOMBIES %d" % [roundi(hp),roundi(hunger),roundi(thirst),roundi(stamina),bag.wood,bag.food,bag.water,bag.scrap,zombies.size()]
    if bag_label:
        bag_label.text = "BACKPACK\\n\\nWOOD: %d\\nFOOD: %d\\nWATER: %d\\nSCRAP: %d\\n\\nHeal inside shelter." % [bag.wood,bag.food,bag.water,bag.scrap]

func _draw():
    draw_rect(Rect2(Vector2.ZERO,WORLD),Color("#354638"),true)
    for x in range(0,int(WORLD.x),96):
        draw_line(Vector2(x,0),Vector2(x,WORLD.y),Color(0.7,0.8,0.65,0.07))
    for y in range(0,int(WORLD.y),96):
        draw_line(Vector2(0,y),Vector2(WORLD.x,y),Color(0.7,0.8,0.65,0.07))
    draw_rect(Rect2(0,790,WORLD.x,120),Color("#56594c"),true)
    draw_rect(Rect2(SHELTER-Vector2(120,110),Vector2(240,220)),Color("#8b7957"),true)
    draw_rect(Rect2(SHELTER-Vector2(75,75),Vector2(150,150)),Color("#344438"),true)
    draw_rect(Rect2(SHELTER-Vector2(145,135),Vector2(290,270)),Color(0.4,0.8,0.4,0.15),false,4)
    draw_string(ThemeDB.fallback_font,SHELTER+Vector2(-75,-150),"SAFE SHELTER",HORIZONTAL_ALIGNMENT_LEFT,-1,18,Color("#d6e5a9"))
    for i in range(75):
        var p = Vector2(fposmod(i*173+71,WORLD.x),fposmod(i*257+119,WORLD.y))
        if p.distance_to(SHELTER)>190:
            draw_circle(p,14,Color("#263c2e"))
            draw_circle(p-Vector2(3,4),8,Color("#496448"))
    for item in loot:
        var c = Color("#c99b55")
        match item.kind:
            "food": c=Color("#d7a45b")
            "water": c=Color("#65b8c7")
            "scrap": c=Color("#b0b6a7")
        draw_circle(item.p,9,c)
        draw_circle(item.p,3,Color("#f2e5c5"))
    for z in zombies:
        draw_circle(z.p+Vector2(0,5),15,Color(0.08,0.1,0.08,0.45))
        draw_circle(z.p,13,Color("#9b5d4e"))
        draw_circle(z.p+Vector2(-4,-3),3,Color("#e4c7a2"))
        draw_circle(z.p+Vector2(4,-3),3,Color("#e4c7a2"))
    draw_circle(player+Vector2(0,7),17,Color(0.05,0.08,0.06,0.5))
    draw_rect(Rect2(player+Vector2(-10,-15),Vector2(20,29)),Color("#d0b477"),true)
    draw_rect(Rect2(player+Vector2(-7,-12),Vector2(14,17)),Color("#557b70"),true)
    draw_circle(player+Vector2(0,-17),9,Color("#d5b58a"))
    draw_circle(player+Vector2(0,-20),9,Color("#4c5142"))
