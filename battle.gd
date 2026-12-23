extends Node2D

signal ask_pause
signal done(win)
const Art = preload("res://art.gd")
# [level terbuka, MP, cooldown, pengali]
const SKILLS = [[1,8,4.0,1.6], [5,15,8.0,1.8], [10,25,14.0,2.5], [20,45,40.0,6.0]]
# [pengali damage, jeda, jangkauan]
const WTYPE = [[1.0,0.4,38], [1.5,0.65,36], [1.1,0.5,54], [0.7,0.22,30], [0.9,0.55,120]]
const BOSSES = ["Raja Lendir", "Ent Purba", "Ratu Laba-laba", "Golem Kristal", "Firaun Pasir", "Naga Bara", "Mammoth Es", "Ratu Salju", "Jenderal Bayangan", "Raja Hampa"]
const GROUND = [Color("24462e"), Color("2b2a4a"), Color("6b512c"), Color("3d5f7a"), Color("2a1b38")]

var stage = 1
var paused = false
var pos = Vector2(240, 135)
var face = Vector2.RIGHT
var hp = 0.0
var mp = 0.0
var cd = [0.0, 0.0, 0.0, 0.0]
var atk_cd = 0.0
var foes = []
var shots = []
var fx = []
var wave = 0
var joy_id = -1
var joy_from = Vector2.ZERO
var joy = Vector2.ZERO
var atk_id = -1
var hero_tex
var icons = []

func _ready():
	hero_tex = Art.hero(G.d.hero)
	for id in ["attack", "s0", "s1", "s2", "s3"]:
		icons.append(Art.icon(id))
	hp = max_hp()
	mp = max_mp()
	pos = view() / 2
	next_wave()

func view():
	return get_viewport_rect().size

func max_hp():
	return 100.0 + 20 * (G.d.lv - 1)

func max_mp():
	return 50.0 + 6 * (G.d.lv - 1)

func attack_power():
	var w = G.d.weapons[G.d.weapon]
	return (10 + 3 * (G.d.lv - 1) + (6 + G.d.lv) * [1.0,1.3,1.7,2.3][w[1]] * (1 + 0.1 * w[2])) * WTYPE[w[0]][0]

func scale_of(table):
	var k = G.d.diff
	return table[k] if k < 3 else table[2] * (1 + 0.25 * (k - 2))

func total_waves():
	return 3

func next_wave():
	wave += 1
	var boss = stage % 5 == 0 and wave == 3
	G.play_music("boss" if boss else "battle")
	if boss:
		spawn(int(stage / 5) - 1, true)
	else:
		for i in min(5 + int(stage / 8) + wave, 14):
			spawn(int((stage - 1) / 10) * 5 + randi() % 5, false)

func spawn(kind, boss):
	var v = view()
	var p = Vector2(randf_range(20, v.x - 20), randf_range(50, v.y - 20))
	if p.distance_to(pos) < 100:
		p.x = fposmod(p.x + v.x / 2, v.x)
	var life = 30 * (1 + 0.18 * (stage - 1)) * scale_of([1.0,2.2,4.5]) * (12 if boss else 1)
	var col = Color.from_hsv(fmod(kind * 0.137 + (0.5 if boss else 0.0), 1.0), 0.65, 0.95)
	foes.append({"p":p, "k":kind, "boss":boss, "hp":life, "max":life, "atk":6 * (1 + 0.12 * (stage - 1)) * scale_of([1.0,1.7,2.8]), "tex":Art.monster(kind + (7 if boss else 0), col), "cd":randf_range(1.0, 2.5), "slow":0.0, "t":randf() * 3, "n":0})

func hurt_player(a):
	var def = 2 + (G.d.lv - 1)
	var dmg = max(a - def * 0.5, a * 0.25)
	hp -= dmg
	G.sfx([110], 0.08)
	fx.append({"p":pos, "r":10.0, "t":0.2, "c":Color(1, 0.2, 0.2, 0.6)})

func hit(f, mult):
	var dmg = attack_power() * mult
	if randf() < 0.05:
		dmg *= 1.5
	f.hp -= dmg
	fx.append({"p":f.p - Vector2(8, 10), "t":0.5, "txt":str(int(dmg))})

func attack():
	if atk_cd > 0:
		return
	var w = WTYPE[G.d.weapons[G.d.weapon][0]]
	atk_cd = w[1]
	var best = null
	for f in foes:
		if best == null or pos.distance_to(f.p) < pos.distance_to(best.p):
			best = f
	if best == null or pos.distance_to(best.p) > w[2] + (16 if best.boss else 0):
		return
	face = pos.direction_to(best.p)
	for f in foes:
		if f == best or (w[2] < 100 and pos.distance_to(f.p) < w[2] and face.dot(pos.direction_to(f.p)) > 0.5):
			hit(f, 1.0)
	fx.append({"p":best.p, "r":9.0, "t":0.12, "c":Color(1, 1, 1, 0.8)})
	G.sfx([330, 220], 0.03)

func cast(i):
	var k = SKILLS[i]
	if G.d.lv < k[0] or mp < k[1] or cd[i] > 0:
		return
	mp -= k[1]
	cd[i] = k[2]
	G.sfx([[440,660,880], [988,784,659], [1200,300,1200], [150,110,80]][i], 0.09)
	var list = foes.duplicate()
	list.sort_custom(func(a, b): return pos.distance_squared_to(a.p) < pos.distance_squared_to(b.p))
	if i == 2:
		list = list.slice(0, 6)
	for f in list:
		var to = f.p - pos
		if i == 0 and (to.length() > 150 or face.dot(to.normalized()) < 0.6):
			continue
		if i == 1:
			if to.length() > 85:
				continue
			f.slow = 3.0
		hit(f, k[3])
		var c = [Color(1,0.4,0.1,0.7), Color(0.4,0.9,1,0.7), Color(1,0.9,0.2,0.8), Color(1,0.3,0.1,0.8)][i]
		fx.append({"p":f.p, "r":[14.0,12.0,10.0,26.0][i], "t":0.35, "c":c})

func drink(key):
	if G.d[key] <= 0:
		return
	G.d[key] -= 1
	G.dirty = true
	if key == "pot_hp":
		hp = min(hp + max_hp() * 0.4, max_hp())
	else:
		mp = min(mp + max_mp() * 0.4, max_mp())
	G.sfx([523, 659])

func drop(min_rarity):
	if G.d.weapons.size() >= 30:
		G.d.gems += 5
		return
	var r = randf()
	var q = 0 if r < 0.7 else (1 if r < 0.92 else (2 if r < 0.99 else 3))
	G.d.weapons.append([randi() % 5, max(q, min_rarity), 0])

func gain(x):
	G.d.xp += int(x * scale_of([1.0,1.8,3.0]))
	while G.d.lv < 100 and G.d.xp >= need():
		G.d.xp -= need()
		G.d.lv += 1
		hp = max_hp()
		mp = max_mp()
		G.sfx([523,659,784,1047], 0.08)
	G.dirty = true

func need():
	return 50 + 25 * G.d.lv + 3 * G.d.lv * G.d.lv

func buttons():
	var v = view()
	var a = v - Vector2(48, 48)
	return [[a, 30.0], [a + Vector2(-68, 12), 21.0], [a + Vector2(-58, -38), 21.0], [a + Vector2(-20, -68), 21.0], [a + Vector2(24, -68), 21.0], [a + Vector2(-118, 20), 16.0], [a + Vector2(-156, 20), 16.0], [Vector2(v.x - 26, 24), 18.0]]

func _input(e):
	if paused:
		return
	if e is InputEventScreenTouch:
		if e.pressed:
			var b = buttons()
			for i in b.size():
				if e.position.distance_to(b[i][0]) <= b[i][1]:
					if i == 0:
						atk_id = e.index
					elif i < 5:
						cast(i - 1)
					elif i < 7:
						drink("pot_hp" if i == 5 else "pot_mp")
					else:
						release()
						ask_pause.emit()
					return
			if e.position.x < view().x / 2:
				joy_id = e.index
				joy_from = e.position
		elif e.index == joy_id:
			joy_id = -1
			joy = Vector2.ZERO
		elif e.index == atk_id:
			atk_id = -1
	elif e is InputEventScreenDrag and e.index == joy_id:
		joy = ((e.position - joy_from) / 30.0).limit_length(1.0)

func release():
	joy_id = -1
	atk_id = -1
	joy = Vector2.ZERO

func _notification(what):
	if what == NOTIFICATION_APPLICATION_PAUSED and not paused:
		release()
		ask_pause.emit()

func _process(delta):
	if paused:
		return
	var v = view()
	if joy.length() > 0.1:
		face = joy.normalized()
		pos = (pos + joy * 95 * delta).clamp(Vector2(10, 46), v - Vector2(10, 10))
	atk_cd -= delta
	if atk_id >= 0:
		attack()
	for i in 4:
		cd[i] = max(cd[i] - delta, 0.0)
	mp = min(mp + 2 * delta, max_mp())
	var summon = []
	for f in foes:
		f.t += delta
		f.cd -= delta
		f.slow -= delta
		var spd = 28.0 + f.k % 5 * 4
		if not f.boss and f.k % 5 == 2 and fmod(f.t, 3.0) > 2.4:
			spd *= 3
		if f.slow > 0:
			spd *= 0.4
		if f.boss and f.hp < f.max / 2:
			spd *= 1.5
		var reach = 26.0 if f.boss else 13.0
		if f.p.distance_to(pos) > reach:
			f.p += f.p.direction_to(pos) * spd * delta
		if f.cd <= 0:
			f.cd = 1.5
			if f.boss:
				f.n += 1
				f.cd = 1.6 if f.hp < f.max / 2 else 2.6
				var pattern = f.n % 3 if f.k == 9 else f.k % 3
				if pattern == 0 or f.n % 2 == 0:
					shots.append({"p":pos, "v":Vector2.ZERO, "t":0.8, "atk":f.atk * 1.8, "r":32.0})
				elif pattern == 1:
					for j in 10:
						shots.append({"p":f.p, "v":Vector2.from_angle(j * TAU / 10) * 80, "t":4.0, "atk":f.atk, "r":4.0})
				else:
					summon.append(int(f.k / 2) * 5)
			elif f.p.distance_to(pos) <= reach + 2:
				hurt_player(f.atk)
			elif f.k % 5 == 4:
				shots.append({"p":f.p, "v":f.p.direction_to(pos) * 90, "t":3.0, "atk":f.atk, "r":3.0})
	for k in summon:
		if foes.size() < 14:
			spawn(k, false)
			spawn(k + 1, false)
	for s in shots.duplicate():
		s.t -= delta
		s.p += s.v * delta
		var area = s.v == Vector2.ZERO
		if (area and s.t <= 0) or not area:
			if s.p.distance_to(pos) < s.r + 5:
				hurt_player(s.atk)
				s.t = 0.0
		if s.t <= 0:
			shots.erase(s)
	for f in foes.duplicate():
		if f.hp <= 0:
			foes.erase(f)
			gain((6 + 2 * stage) * (8 if f.boss else 1))
			if randf() < 0.3:
				G.d.gems += 1
			if randf() < 0.08:
				G.d["pot_hp" if randf() < 0.5 else "pot_mp"] += 1
			if f.boss:
				drop(1)
			elif randf() < 0.03:
				drop(0)
	for x in fx.duplicate():
		x.t -= delta
		if x.has("txt"):
			x.p.y -= 20 * delta
		if x.t <= 0:
			fx.erase(x)
	queue_redraw()
	if hp <= 0:
		paused = true
		G.sfx([330,262,196,131], 0.18)
		done.emit.call_deferred(false)
	elif foes.is_empty():
		if wave < total_waves():
			shots.clear()
			next_wave()
		else:
			paused = true
			gain(30 * stage)
			G.d.gems += 3
			G.d.pot_hp += 1
			G.d.pot_mp += 1
			G.sfx([523,659,784,1047,1047], 0.12)
			done.emit.call_deferred(true)

func text(p, t, size = 9, col = Color.WHITE):
	draw_string(ThemeDB.fallback_font, p, t, HORIZONTAL_ALIGNMENT_LEFT, -1, size, col)

func bar(p, w, ratio, col):
	draw_rect(Rect2(p, Vector2(w, 5)), Color(0, 0, 0, 0.6))
	draw_rect(Rect2(p, Vector2(w * clampf(ratio, 0, 1), 5)), col)

func _draw():
	var v = view()
	var g = GROUND[int((stage - 1) / 10)]
	draw_rect(Rect2(Vector2.ZERO, v), g)
	for i in 60:
		draw_rect(Rect2(Vector2(fmod(i * 97.0, v.x), fmod(i * 53.0, v.y)), Vector2(3, 3)), g.lightened(0.12))
	for s in shots:
		draw_circle(s.p, s.r, Color(1, 0.15, 0.15, 0.35) if s.v == Vector2.ZERO else Color(1, 0.5, 0.9))
	for f in foes:
		var z = 52.0 if f.boss else 22.0
		draw_texture_rect(f.tex, Rect2(f.p - Vector2(z, z) / 2, Vector2(z, z)), false, Color(0.6, 0.8, 1) if f.slow > 0 else Color.WHITE)
		bar(f.p - Vector2(z / 2, z / 2 + 5), z, f.hp / f.max, Color("e0453a"))
		if f.boss:
			text(f.p - Vector2(30, z / 2 + 8), BOSSES[f.k])
	draw_texture_rect(hero_tex, Rect2(pos - Vector2(12, 13), Vector2(24, 26)), false)
	for x in fx:
		if x.has("txt"):
			text(x.p, x.txt, 10, Color("ffe36e"))
		else:
			draw_circle(x.p, x.r, x.c)
	bar(Vector2(10, 8), 110, hp / max_hp(), Color("e0453a"))
	bar(Vector2(10, 16), 110, mp / max_mp(), Color("3d8bff"))
	bar(Vector2(10, 24), 110, float(G.d.xp) / need(), Color("ffd23f"))
	text(Vector2(10, 40), "%s Lv %d  HP %d  MP %d" % [G.d.name, G.d.lv, max(hp, 0), mp])
	text(Vector2(v.x / 2 - 50, 14), G.s("Tingkat %d  Wave %d/3  Musuh %d", "Stage %d  Wave %d/3  Foes %d") % [stage, wave, foes.size()])
	if joy_id >= 0:
		draw_circle(joy_from, 32, Color(1, 1, 1, 0.15))
		draw_circle(joy_from + joy * 30, 13, Color(1, 1, 1, 0.45))
	else:
		draw_circle(Vector2(56, v.y - 56), 32, Color(1, 1, 1, 0.1))
	var b = buttons()
	for i in b.size():
		var p = b[i][0]
		var r = b[i][1]
		draw_circle(p, r, Color(0, 0, 0, 0.5))
		if i < 5:
			draw_texture_rect(icons[i], Rect2(p - Vector2(r, r) * 0.6, Vector2(r, r) * 1.2), false)
		if i > 0 and i < 5:
			if G.d.lv < SKILLS[i - 1][0]:
				draw_circle(p, r, Color(0, 0, 0, 0.7))
				text(p + Vector2(-11, 3), "Lv %d" % SKILLS[i - 1][0])
			elif cd[i - 1] > 0:
				draw_circle(p, r, Color(0, 0, 0, 0.6))
				text(p + Vector2(-5, 4), str(ceili(cd[i - 1])), 12)
	text(b[5][0] + Vector2(-10, 3), "HP %d" % G.d.pot_hp, 8)
	text(b[6][0] + Vector2(-10, 3), "MP %d" % G.d.pot_mp, 8)
	text(b[7][0] + Vector2(-5, 4), "II", 13)
