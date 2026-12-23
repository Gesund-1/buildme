extends Node

const Art = preload("res://art.gd")
const Battle = preload("res://battle.gd")
const WEAPONS = [["Pedang","Sword"], ["Kapak","Axe"], ["Tombak","Spear"], ["Belati","Dagger"], ["Tongkat","Staff"]]
const RARITY = [["Biasa","Common"], ["Langka","Rare"], ["Epik","Epic"], ["Legendaris","Legendary"]]
var ui = Control.new()
var battle = null
var stage = 1

func _ready():
	var layer = CanvasLayer.new()
	layer.layer = 2
	add_child(layer)
	layer.add_child(ui)
	ui.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	ui.mouse_filter = Control.MOUSE_FILTER_IGNORE
	if G.d.name == "":
		create()
	else:
		home()

func clear():
	for c in ui.get_children():
		c.queue_free()

func page(title, items, cols = 1):
	clear()
	var bg = ColorRect.new()
	bg.color = Color(0.07, 0.06, 0.14, 0.94)
	ui.add_child(bg)
	bg.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	var sc = ScrollContainer.new()
	ui.add_child(sc)
	sc.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	sc.offset_left = 30
	sc.offset_right = -30
	sc.offset_top = 6
	var v = VBoxContainer.new()
	v.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	sc.add_child(v)
	var l = Label.new()
	l.text = title
	l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	v.add_child(l)
	var grid = GridContainer.new()
	grid.columns = cols
	v.add_child(grid)
	for it in items:
		var b = Button.new()
		b.text = it[0]
		b.custom_minimum_size.y = 32
		b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		b.mouse_filter = Control.MOUSE_FILTER_PASS
		if it[1] == null:
			b.disabled = true
		else:
			b.pressed.connect(it[1])
		if it.size() > 2:
			b.icon = it[2]
			b.expand_icon = true
		grid.add_child(b)
	return v

func create():
	var v = page("MENARA AETHER", [["Arthur", func(): pick(0), Art.hero(0)], ["Aria", func(): pick(1), Art.hero(1)]], 2)
	var e = LineEdit.new()
	e.placeholder_text = G.s("Ketik nama, lalu pilih karakter", "Type a name, then pick a hero")
	e.max_length = 12
	e.text = G.d.name
	e.text_changed.connect(func(x): G.d.name = x)
	v.add_child(e)

func pick(i):
	G.d.hero = i
	if G.d.name.strip_edges() == "":
		G.d.name = "Arthur" if i == 0 else "Aria"
	G.save()
	home()

func home():
	if battle:
		battle.queue_free()
		battle = null
	G.play_music("home")
	var mode = ["Normal", "Hard", "Extreme"][min(G.d.diff, 2)]
	if G.d.diff > 2:
		mode += " +%d" % (G.d.diff - 2)
	page("%s  Lv %d  |  %s" % [G.d.name, G.d.lv, mode], [
		[G.s("Main: pilih tingkat", "Play: select stage"), stages, Art.monster(G.d.avatar * 3, Color.from_hsv(G.d.avatar / 8.0, 0.6, 0.9))],
		["Inventory", inventory],
		[G.s("Setting dan profil", "Settings and profile"), settings],
		[G.s("Mulai baru", "New game"), func(): page(G.s("Hapus semua progres?", "Erase all progress?"), [[G.s("Batal", "Cancel"), home], [G.s("Ya, hapus", "Yes, erase"), reset]])]])

func reset():
	var old = G.d
	G.d = G.defaults()
	for k in ["music", "sfx", "lang"]:
		G.d[k] = old[k]
	G.save()
	create()

func stages():
	var items = []
	for i in range(1, 51):
		var n = i
		items.append([str(i) + ("*" if i % 5 == 0 else ""), (func(): start(n)) if i <= G.d.unlocked else null])
	items.append([G.s("Kembali", "Back"), home])
	page(G.s("Pilih tingkat (* = bos)", "Select stage (* = boss)"), items, 10)

func start(n):
	stage = n
	clear()
	if battle:
		battle.queue_free()
	battle = Battle.new()
	battle.stage = n
	battle.ask_pause.connect(pause)
	battle.done.connect(finish)
	add_child(battle)

func pause():
	battle.paused = true
	page("PAUSE", [[G.s("Lanjut", "Resume"), resume], [G.s("Kembali ke Home", "Back to Home"), home]])

func resume():
	clear()
	battle.paused = false

func finish(win):
	G.save()
	var msg = G.s("Kamu kalah. Coba lagi dari wave 1.", "Defeated. Retry from wave 1.")
	if win:
		msg = G.s("Tingkat %d selesai!", "Stage %d cleared!") % stage
		if stage == 50 and G.d.unlocked == 50:
			G.d.diff += 1
			G.d.unlocked = 1
			msg = G.s("Semua tamat! Kesulitan naik.", "All cleared! Difficulty up.")
		elif stage == G.d.unlocked:
			G.d.unlocked += 1
		G.save()
	battle.queue_free()
	battle = null
	var items = [["Home", home]]
	if win:
		items.append([G.s("Tingkat berikutnya", "Next stage"), func(): start(min(stage + 1, G.d.unlocked))])
	page(msg, items)

func inventory():
	var items = []
	for i in G.d.weapons.size():
		var w = G.d.weapons[i]
		var n = i
		var label = "%s %s +%d" % [G.s(WEAPONS[w[0]][0], WEAPONS[w[0]][1]), G.s(RARITY[w[1]][0], RARITY[w[1]][1]), w[2]]
		items.append([("> " if i == G.d.weapon else "") + label, func(): equip(n)])
	items.append([G.s("Tempa senjata dipakai (10 kristal)", "Upgrade equipped (10 gems)"), upgrade])
	items.append([G.s("Kembali", "Back"), home])
	page(G.s("Ramuan HP %d  MP %d  Kristal %d", "HP potion %d  MP %d  Gems %d") % [G.d.pot_hp, G.d.pot_mp, G.d.gems], items)

func equip(i):
	G.d.weapon = i
	G.dirty = true
	inventory()

func upgrade():
	var w = G.d.weapons[G.d.weapon]
	if G.d.gems >= 10 and w[2] < 10:
		G.d.gems -= 10
		w[2] += 1
		G.dirty = true
		G.sfx([523, 784])
	inventory()

func settings():
	page("Setting", [
		["%s: %d%%" % [G.s("Musik", "Music"), round(G.d.music * 100)], func(): volume("music")],
		["%s: %d%%" % [G.s("Efek suara", "Sound"), round(G.d.sfx * 100)], func(): volume("sfx")],
		["Bahasa / Language: " + G.d.lang.to_upper(), language],
		[G.s("Profil: nama dan karakter", "Profile: name and hero"), create],
		["Avatar %d" % (G.d.avatar + 1), avatar, Art.monster(G.d.avatar * 3, Color.from_hsv(G.d.avatar / 8.0, 0.6, 0.9))],
		[G.s("Ekspor data (salin kode)", "Export data (copy code)"), export_data],
		[G.s("Impor data (dari clipboard)", "Import data (from clipboard)"), import_data],
		[G.s("Kembali", "Back"), home]])

func volume(k):
	G.d[k] = 0.0 if G.d[k] >= 0.99 else min(G.d[k] + 0.25, 1.0)
	G.dirty = true
	G.play_music("home")
	G.sfx([660])
	settings()

func language():
	G.d.lang = "en" if G.d.lang == "id" else "id"
	G.dirty = true
	settings()

func avatar():
	G.d.avatar = (G.d.avatar + 1) % 8
	G.dirty = true
	settings()

func export_data():
	DisplayServer.clipboard_set(Marshalls.utf8_to_base64(JSON.stringify(G.d)))
	page(G.s("Kode disalin. Simpan di catatan.", "Code copied. Keep it in your notes."), [["OK", settings]])

func import_data():
	var ok = G.apply(Marshalls.base64_to_utf8(DisplayServer.clipboard_get().strip_edges()))
	if ok:
		G.save()
	page(G.s("Data berhasil diimpor", "Data imported") if ok else G.s("Kode tidak valid", "Invalid code"), [["OK", settings]])
