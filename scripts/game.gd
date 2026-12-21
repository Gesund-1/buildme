extends Node2D

const SAVE_FILE := "user://runevale_save.json"
const AUTOSAVE_INTERVAL := 5.0
const SKILL_LEVELS := [1, 5, 10, 20]
const SKILL_COOLDOWNS := [2.5, 5.0, 9.0, 18.0]
const SKILL_MP := [8, 14, 22, 35]
const ENEMY_NAMES := ["Slime", "Goblin", "Wolf", "Skeleton", "Bat", "Orc", "Wisp", "Mimic", "Golem", "Wyvern", "Dark Knight", "Specter", "Troll", "Lich", "Spider", "Bandit", "Harpy", "Elemental", "Minotaur", "Demon", "Frost Beast", "Sand Worm", "Vampire", "Ancient Dragon", "Rift Guardian"]
const BOSS_NAMES := ["Forest Tyrant", "Goblin King", "Bone Lord", "Storm Wyvern", "Iron Golem", "Abyss Witch", "Frost Colossus", "Demon Prince", "Eclipse Dragon", "Rift Overlord"]
const ENEMY_COLORS := [Color("#66d875"),Color("#d5a34a"),Color("#a5a5a5"),Color("#d9e2e8"),Color("#8b71e8"),Color("#b87546"),Color("#70e9ff"),Color("#b77c43"),Color("#7c8795"),Color("#d76b56"),Color("#536080"),Color("#a8b5df"),Color("#8d654d"),Color("#a04fe0"),Color("#d5a5b9"),Color("#bd765e"),Color("#e6c9f4"),Color("#e58a3c"),Color("#c7a96b"),Color("#c84c5b"),Color("#a1dff7"),Color("#c3b77c"),Color("#a33b63"),Color("#d94a35"),Color("#673bd1")]
const BOSS_COLORS := [Color("#9e3e3e"),Color("#d4a32b"),Color("#c7d4df"),Color("#4d89e8"),Color("#687787"),Color("#8b42b8"),Color("#7fc8e8"),Color("#b64242"),Color("#3e2d78"),Color("#6b26c9")]

var data: Dictionary
var rng := RandomNumberGenerator.new()
var autosave_clock := 0.0
var player_pos := Vector2(640, 390)
var enemies: Array[Dictionary] = []
var current_wave := 1
var wave_target := 5
var skill_cd := [0.0, 0.0, 0.0, 0.0]
var attack_cd := 0.0
var paused := false
var game_started := false
var dead := false
var joystick_origin := Vector2(115, 590)
var joystick_vec := Vector2.ZERO
var joystick_active := false
var lang := "id"
var ui: CanvasLayer
var arena: Control
var hpbar: ProgressBar
var mpbar: ProgressBar
var expbar: ProgressBar
var status: Label
var stat_text: Label
var wave_text: Label
var skill_buttons: Array[Button] = []
var menu_overlay: Panel
var home_overlay: Panel
var settings_overlay: Panel
var profile_overlay: Panel
var inventory_overlay: Panel
var profile_name_edit: LineEdit
var music_slider: HSlider
var sfx_slider: HSlider
var language_select: OptionButton
var avatar_select: OptionButton
var stage_select: OptionButton

func _ready():
	rng.randomize()
	_load_save()
	_create_ui()
	_show_home()
	queue_redraw()

func _process(delta):
	autosave_clock += delta
	if autosave_clock >= AUTOSAVE_INTERVAL:
		autosave_clock = 0
		_save_data()
	if not game_started or paused or dead:
		return
	for i in range(4):
		skill_cd[i] = maxf(0.0, skill_cd[i] - delta)
	attack_cd = maxf(0.0, attack_cd - delta)
	player_pos += joystick_vec * 220.0 * delta
	player_pos.x = clampf(player_pos.x, 35, 1245)
	player_pos.y = clampf(player_pos.y, 140, 670)
	_update_enemies(delta)
	_update_hud()
	_update_skill_buttons()
	queue_redraw()

func _input(event):
	if not game_started or paused or dead: return
	if event is InputEventScreenTouch:
		if event.position.x < 330 and event.position.y > 390:
			joystick_active = event.pressed
			if event.pressed:
				joystick_origin = event.position
				joystick_vec = Vector2.ZERO
			else:
				joystick_vec = Vector2.ZERO
	elif event is InputEventScreenDrag and joystick_active and event.position.x < 360 and event.position.y > 360:
		joystick_vec = (event.position - joystick_origin).limit_length(75.0) / 75.0
	elif event is InputEventKey and event.pressed:
		if event.keycode == KEY_A: joystick_vec.x = -1
		if event.keycode == KEY_D: joystick_vec.x = 1
		if event.keycode == KEY_W: joystick_vec.y = -1
		if event.keycode == KEY_S: joystick_vec.y = 1
		if event.keycode == KEY_SPACE: _attack()
		if event.keycode == KEY_ESCAPE: _toggle_pause()

func _default_data() -> Dictionary:
	return {"profile_name":"Adventurer","avatar":"Male","language":"id","music":0.65,"sfx":0.8,
	"level":1,"exp":0,"hp":100,"max_hp":100,"mp":50,"max_mp":50,"coins":0,"shards":0,
	"inventory":{"Potion":5,"Mana Potion":3,"Rift Shard":0,"Wood":0,"Iron Ore":0},
	"weapon":"Training Sword","weapon_level":1,"magic":"Spark","stage":1,"wave":1,
	"difficulty":"Normal","completed":{"Normal":0,"Hard":0,"Extreme":0},"best_stage":1}

func _load_save():
	data = _default_data()
	if FileAccess.file_exists(SAVE_FILE):
		var f = FileAccess.open(SAVE_FILE, FileAccess.READ)
		if f:
			var parsed = JSON.parse_string(f.get_as_text())
			if parsed is Dictionary:
				data.merge(parsed, true)
	lang = str(data.get("language","id"))

func _save_data():
	var f = FileAccess.open(SAVE_FILE, FileAccess.WRITE)
	if f:
		f.store_string(JSON.stringify(data, "\t"))

func _create_ui():
	ui = CanvasLayer.new()
	add_child(ui)
	var root = Control.new()
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	ui.add_child(root)
	arena = root
	# Header status block
	var header = _panel(root, Rect2(12,10,430,124), Color("#18233de8"))
	stat_text = _label(header, "", 17, Vector2(14,8), Vector2(390,28))
	hpbar = _bar(header, Vector2(14,38), Vector2(390,20), Color("#e84d58"))
	mpbar = _bar(header, Vector2(14,64), Vector2(390,20), Color("#438ce8"))
	expbar = _bar(header, Vector2(14,90), Vector2(390,20), Color("#e8c44d"))
	wave_text = _label(root, "", 23, Vector2(510,16), Vector2(360,40), Color("#ffdf89"))
	status = _label(root, "Kalahkan semua musuh dalam wave.", 18, Vector2(430,90), Vector2(480,32))
	# right action/menu rail
	_make_button(root,"Profile",Vector2(1115,14),Vector2(150,48),_open_profile)
	_make_button(root,"Settings",Vector2(1115,68),Vector2(150,48),_open_settings)
	_make_button(root,"Inventory",Vector2(1115,122),Vector2(150,48),_open_inventory)
	_make_button(root,"Magic",Vector2(1115,176),Vector2(150,48),_show_magic)
	_make_button(root,"Pause / Play",Vector2(1115,230),Vector2(150,48),_toggle_pause)
	_make_button(root,"Menu",Vector2(1115,284),Vector2(150,48),_toggle_menu)
	_make_button(root,"ATTACK",Vector2(1030,540),Vector2(190,150),_attack)
	_make_button(root,"ATTACH",Vector2(900,555),Vector2(115,70),_attach)
	_make_button(root,"Potion",Vector2(900,475),Vector2(115,65),_use_hp_potion)
	_make_button(root,"Mana",Vector2(900,400),Vector2(115,65),_use_mp_potion)
	for i in range(4):
		var b = _make_button(root,"Skill %d • Lv.%d" % [i+1,SKILL_LEVELS[i]],Vector2(340+i*145,590),Vector2(135,90),_use_skill.bind(i))
		skill_buttons.append(b)
	# touch joystick base and center are painted by _draw
	menu_overlay = _panel(root,Rect2(370,190,540,360),Color("#101a30f5"))
	menu_overlay.visible = false
	_label(menu_overlay,"PAUSE / MENU",24,Vector2(20,12))
	_make_button(menu_overlay,"Lanjut",Vector2(20,60),Vector2(240,52),_toggle_pause)
	_make_button(menu_overlay,"Save sekarang",Vector2(280,60),Vector2(240,52),_save_data)
	_make_button(menu_overlay,"Home",Vector2(20,125),Vector2(240,52),_show_home)
	_make_button(menu_overlay,"Restart tingkat",Vector2(280,125),Vector2(240,52),_restart_stage)
	_make_button(menu_overlay,"Export Save",Vector2(20,190),Vector2(240,52),_export_save)
	_make_button(menu_overlay,"Import Save",Vector2(280,190),Vector2(240,52),_import_save)
	home_overlay = _panel(root,Rect2(280,135,720,450),Color("#111b30f7"))
	home_overlay.visible = false
	_label(home_overlay,"RUNEVALE: ENDLESS RIFT",30,Vector2(30,20),Vector2(650,50),Color("#f5d58c"))
	_label(home_overlay,"Pixel fantasy action RPG • pilih avatar dan mulai petualangan",17,Vector2(30,76),Vector2(650,35))
	_make_button(home_overlay,"Mulai / Lanjut",Vector2(30,135),Vector2(300,70),_start_game)
	_make_button(home_overlay,"Pilih Karakter",Vector2(360,135),Vector2(300,70),_open_profile)
	_make_button(home_overlay,"Pengaturan",Vector2(30,225),Vector2(300,70),_open_settings)
	_make_button(home_overlay,"Import / Export Data",Vector2(360,225),Vector2(300,70),_open_menu)
	_make_button(home_overlay,"Keluar ke Home",Vector2(30,315),Vector2(300,70),_show_home)
	settings_overlay = _panel(root,Rect2(300,140,680,440),Color("#111b30f7"))
	settings_overlay.visible = false
	_label(settings_overlay,"SETTINGS",26,Vector2(20,12))
	_label(settings_overlay,"Bahasa",17,Vector2(25,60))
	language_select = OptionButton.new()
	language_select.position = Vector2(140,55); language_select.size = Vector2(200,42)
	language_select.add_item("Indonesia"); language_select.add_item("English")
	language_select.item_selected.connect(_change_language)
	settings_overlay.add_child(language_select)
	_label(settings_overlay,"Music volume",17,Vector2(25,115))
	music_slider = HSlider.new(); music_slider.position=Vector2(170,110); music_slider.size=Vector2(440,40); music_slider.min_value=0; music_slider.max_value=1; music_slider.step=0.05; music_slider.value=float(data.music); music_slider.value_changed.connect(_set_music); settings_overlay.add_child(music_slider)
	_label(settings_overlay,"Sound effects",17,Vector2(25,170))
	sfx_slider = HSlider.new(); sfx_slider.position=Vector2(170,165); sfx_slider.size=Vector2(440,40); sfx_slider.min_value=0; sfx_slider.max_value=1; sfx_slider.step=0.05; sfx_slider.value=float(data.sfx); sfx_slider.value_changed.connect(_set_sfx); settings_overlay.add_child(sfx_slider)
	_make_button(settings_overlay,"Tutup",Vector2(430,340),Vector2(200,55),_close_overlays)
	profile_overlay = _panel(root,Rect2(350,170,580,380),Color("#111b30f7"))
	profile_overlay.visible=false
	_label(profile_overlay,"PROFILE & AVATAR",24,Vector2(20,12))
	_label(profile_overlay,"Nama",17,Vector2(25,65))
	profile_name_edit=LineEdit.new(); profile_name_edit.position=Vector2(130,58); profile_name_edit.size=Vector2(400,42); profile_name_edit.text=str(data.profile_name); profile_overlay.add_child(profile_name_edit)
	_label(profile_overlay,"Avatar",17,Vector2(25,125))
	avatar_select=OptionButton.new(); avatar_select.position=Vector2(130,118); avatar_select.size=Vector2(220,42); avatar_select.add_item("Cowok"); avatar_select.add_item("Cewek"); avatar_select.select(0 if data.avatar=="Male" else 1); profile_overlay.add_child(avatar_select)
	_make_button(profile_overlay,"Simpan Profile",Vector2(25,245),Vector2(250,55),_save_profile)
	_make_button(profile_overlay,"Tutup",Vector2(300,245),Vector2(230,55),_close_overlays)
	inventory_overlay = _panel(root,Rect2(350,170,580,380),Color("#111b30f7"))
	inventory_overlay.visible=false
	_label(inventory_overlay,"INVENTORY / ITEM",24,Vector2(20,12))
	_make_button(inventory_overlay,"Gunakan Potion",Vector2(25,70),Vector2(250,55),_use_hp_potion)
	_make_button(inventory_overlay,"Gunakan Mana Potion",Vector2(300,70),Vector2(250,55),_use_mp_potion)
	_make_button(inventory_overlay,"Upgrade Senjata (50 coins)",Vector2(25,140),Vector2(525,55),_upgrade_weapon)
	_make_button(inventory_overlay,"Tutup",Vector2(300,245),Vector2(230,55),_close_overlays)

func _panel(parent: Control, rect: Rect2, color: Color) -> Panel:
	var p=Panel.new(); p.position=rect.position; p.size=rect.size
	var style=StyleBoxFlat.new(); style.bg_color=color; style.border_color=Color("#7086b5"); style.set_border_width_all(2); style.set_corner_radius_all(8)
	p.add_theme_stylebox_override("panel",style); parent.add_child(p); return p

func _label(parent: Control, text_value: String, size: int, pos: Vector2, dims: Vector2=Vector2(500,30), color: Color=Color.WHITE) -> Label:
	var l=Label.new(); l.text=text_value; l.position=pos; l.size=dims; l.add_theme_font_size_override("font_size",size); l.add_theme_color_override("font_color",color); parent.add_child(l); return l

func _bar(parent: Control, pos: Vector2, dims: Vector2, fill: Color) -> ProgressBar:
	var b=ProgressBar.new(); b.position=pos; b.size=dims; b.min_value=0; b.max_value=100; b.show_percentage=false
	var bg=StyleBoxFlat.new(); bg.bg_color=Color("#252e44"); bg.set_corner_radius_all(4)
	var fg=StyleBoxFlat.new(); fg.bg_color=fill; fg.set_corner_radius_all(4)
	b.add_theme_stylebox_override("background",bg); b.add_theme_stylebox_override("fill",fg); parent.add_child(b); return b

func _make_button(parent: Control, caption: String, pos: Vector2, dims: Vector2, call: Callable) -> Button:
	var b=Button.new(); b.text=caption; b.position=pos; b.size=dims; b.add_theme_font_size_override("font_size",16)
	var normal=StyleBoxFlat.new(); normal.bg_color=Color("#263a61"); normal.border_color=Color("#91b8ed"); normal.set_border_width_all(2); normal.set_corner_radius_all(8)
	b.add_theme_stylebox_override("normal",normal); b.add_theme_stylebox_override("hover",normal); b.pressed.connect(call); parent.add_child(b); return b

func _update_hud():
	stat_text.text="%s  •  Lv.%d  •  %s  •  %s" % [str(data.profile_name),int(data.level),str(data.avatar),str(data.weapon)]
	hpbar.max_value=float(data.max_hp); hpbar.value=float(data.hp)
	mpbar.max_value=float(data.max_mp); mpbar.value=float(data.mp)
	expbar.max_value=maxf(100.0,float(data.level)*100); expbar.value=float(data.exp)
	wave_text.text="Stage %d/50   Wave %d/3   %s" % [int(data.stage),current_wave,str(data.difficulty)]

func _update_skill_buttons():
	for i in range(4):
		if int(data.level)<SKILL_LEVELS[i]:
			skill_buttons[i].text="Skill %d • Locked Lv.%d" % [i+1,SKILL_LEVELS[i]]
		elif skill_cd[i]>0:
			skill_buttons[i].text="Skill %d • %.1fs" % [i+1,skill_cd[i]]
		else:
			skill_buttons[i].text="Skill %d • Ready" % [i+1]

func _start_game():
	_close_overlays()
	game_started=true; paused=false; dead=false; current_wave=int(data.get("wave",1))
	data.hp=maxi(1,int(data.hp)); data.mp=maxi(0,int(data.mp))
	_spawn_wave(); status.text="Lawan semua musuh. Boss hadir di wave 3."
	_update_hud()

func _show_home():
	game_started=false; paused=true; dead=false
	_close_overlays()
	home_overlay.visible=true
	status.text="Home • petualangan siap dimulai"
	queue_redraw()

func _spawn_wave():
	enemies.clear()
	var count=4+current_wave*2
	if current_wave==3: count=1
	for n in range(count):
		var boss=current_wave==3
		var idx=(int(data.stage)*3+n+current_wave)%ENEMY_NAMES.size()
		var name_value=BOSS_NAMES[(int(data.stage)-1)%BOSS_NAMES.size()] if boss else ENEMY_NAMES[idx]
		var color_value=BOSS_COLORS[(int(data.stage)-1)%BOSS_COLORS.size()] if boss else ENEMY_COLORS[idx]
		var base_hp=45+int(data.stage)*8+int(data.level)*3
		if boss: base_hp*=8
		var e={"name":name_value,"boss":boss,"color":color_value,"hp":base_hp,"max_hp":base_hp,"damage":8+int(data.stage)*2+(12 if boss else 0),"pos":Vector2(rng.randf_range(430,850),rng.randf_range(250,540)),"hit_timer":rng.randf_range(0.5,1.4),"size":28 if not boss else 65}
		enemies.append(e)
	status.text="Wave %d: %d musuh" % [current_wave,enemies.size()]
	queue_redraw()

func _update_enemies(delta):
	for e in enemies:
		var ep:Vector2=e.pos
		var direction=(player_pos-ep).normalized()
		var speed=35.0 if not e.boss else 22.0
		if ep.distance_to(player_pos)>55:
			e.pos=ep+direction*speed*delta
		e.hit_timer=float(e.hit_timer)-delta
		if ep.distance_to(player_pos)<65 and float(e.hit_timer)<=0:
			e.hit_timer=1.2 if not e.boss else 0.85
			data.hp=maxi(0,int(data.hp)-int(e.damage))
			if data.hp<=0: _player_died(); return
	if enemies.is_empty():
		_wave_cleared()

func _attack():
	if not game_started or paused or dead or attack_cd>0: return
	attack_cd=0.35
	_damage_target(20+int(data.level)*3+int(data.weapon_level)*5,"Basic attack")

func _attach():
	if not game_started or paused or dead: return
	status.text="Attach: target terkunci."
	_attack()

func _use_skill(index:int):
	if not game_started or paused or dead: return
	if int(data.level)<SKILL_LEVELS[index]:
		status.text="Skill terbuka di Level %d." % SKILL_LEVELS[index]; return
	if skill_cd[index]>0: status.text="Cooldown %.1f detik." % skill_cd[index]; return
	if int(data.mp)<SKILL_MP[index]: status.text="MP tidak cukup."; return
	data.mp-=SKILL_MP[index]; skill_cd[index]=SKILL_COOLDOWNS[index]
	_damage_target((35+int(data.level)*5)*(index+1),"Skill %d" % (index+1))
	_update_hud()

func _damage_target(dmg:int, source:String):
	if enemies.is_empty(): return
	var target_index=0
	var nearest=99999.0
	for i in range(enemies.size()):
		var d=player_pos.distance_to(enemies[i].pos)
		if d<nearest: nearest=d; target_index=i
	var e=enemies[target_index]
	if nearest>240: status.text="Target jauh. Dekati monster dengan analog."; return
	e.hp=int(e.hp)-dmg
	status.text="%s • %s menerima %d damage." % [source,str(e.name),dmg]
	if int(e.hp)<=0:
		var xp=30 if not e.boss else 250
		var coins=8 if not e.boss else 100
		data.exp=int(data.exp)+xp; data.coins=int(data.coins)+coins
		data.shards=int(data.shards)+(1 if e.boss else 0)
		data.inventory["Rift Shard"]=int(data.inventory.get("Rift Shard",0))+(1 if e.boss else 0)
		enemies.remove_at(target_index)
		_check_level_up()
		if enemies.is_empty(): _wave_cleared()
	queue_redraw()

func _check_level_up():
	while int(data.exp)>=int(data.level)*100:
		data.exp-=int(data.level)*100; data.level+=1
		data.max_hp+=12; data.max_mp+=6
		data.hp=data.max_hp; data.mp=data.max_mp
		status.text="LEVEL UP! Level %d" % int(data.level)

func _wave_cleared():
	if not game_started or dead: return
	if current_wave<3:
		current_wave+=1; data.wave=current_wave
		data.hp=mini(int(data.max_hp),int(data.hp)+15); data.mp=mini(int(data.max_mp),int(data.mp)+10)
		_spawn_wave()
	else:
		var difficulty=str(data.difficulty)
		data.completed[difficulty]=maxi(int(data.completed.get(difficulty,0)),int(data.stage))
		data.best_stage=maxi(int(data.best_stage),int(data.stage))
		data.coins=int(data.coins)+int(data.stage)*25
		data.inventory["Potion"]=int(data.inventory.get("Potion",0))+1
		if int(data.stage)>=50:
			if difficulty=="Normal": data.difficulty="Hard"
			elif difficulty=="Hard": data.difficulty="Extreme"
			else: data.difficulty="Extreme"
			data.stage=1
			status.text="50 stage tuntas! Kesulitan sekarang %s." % str(data.difficulty)
		else:
			data.stage+=1; status.text="Stage clear! Stage %d terbuka." % int(data.stage)
		current_wave=1; data.wave=1
		_save_data(); _spawn_wave()
	_update_hud()

func _player_died():
	dead=true; game_started=false; paused=true; enemies.clear()
	status.text="Kamu gugur • kembali ke Home. Progress tersimpan."
	_save_data()
	home_overlay.visible=true
	for child in home_overlay.get_children():
		if child is Label and child.text=="RUNEVALE: ENDLESS RIFT":
			child.text="KAMU GUGUR • RUNEVALE"
	queue_redraw()

func _restart_stage():
	dead=false; paused=false; game_started=true
	data.hp=data.max_hp; data.mp=data.max_mp; current_wave=1; data.wave=1
	_close_overlays(); _spawn_wave(); _update_hud()

func _toggle_pause():
	if not game_started: return
	paused=not paused; menu_overlay.visible=paused
	status.text="PAUSE" if paused else "Petualangan dilanjutkan."

func _toggle_menu():
	menu_overlay.visible=not menu_overlay.visible
	paused=menu_overlay.visible

func _open_profile():
	_close_overlays(); profile_overlay.visible=true

func _save_profile():
	var nm=profile_name_edit.text.strip_edges()
	if nm!="": data.profile_name=nm
	data.avatar="Male" if avatar_select.selected==0 else "Female"
	_save_data(); _close_overlays(); _update_hud()

func _open_settings():
	_close_overlays(); settings_overlay.visible=true
	language_select.select(0 if str(data.language)=="id" else 1)
	music_slider.value=float(data.music); sfx_slider.value=float(data.sfx)

func _change_language(index:int):
	data.language="id" if index==0 else "en"
	lang=str(data.language)
	status.text="Bahasa diubah: Indonesia" if lang=="id" else "Language changed: English"
	_save_data()

func _set_music(value:float):
	data.music=value
	AudioServer.set_bus_volume_db(0,linear_to_db(maxf(value,0.001)))
	_save_data()

func _set_sfx(value:float):
	data.sfx=value
	_save_data()

func _open_inventory():
	_close_overlays(); inventory_overlay.visible=true

func _show_magic():
	status.text="Magic: %s • MP dipakai untuk skill." % str(data.magic)

func _use_hp_potion():
	var inv:Dictionary=data.inventory
	if int(inv.get("Potion",0))<=0: status.text="Potion habis."; return
	inv["Potion"]=int(inv["Potion"])-1
	data.hp=mini(int(data.max_hp),int(data.hp)+45)
	_update_hud(); _save_data()

func _use_mp_potion():
	var inv:Dictionary=data.inventory
	if int(inv.get("Mana Potion",0))<=0: status.text="Mana Potion habis."; return
	inv["Mana Potion"]=int(inv["Mana Potion"])-1
	data.mp=mini(int(data.max_mp),int(data.mp)+30)
	_update_hud(); _save_data()

func _upgrade_weapon():
	if int(data.coins)<50: status.text="Coin tidak cukup untuk upgrade."; return
	data.coins-=50; data.weapon_level=int(data.weapon_level)+1
	data.weapon="Rune Sword +%d" % int(data.weapon_level)
	status.text="Senjata berhasil di-upgrade."
	_save_data(); _update_hud()

func _export_save():
	var f=FileAccess.open("user://Runevale-export.json",FileAccess.WRITE)
	if f: f.store_string(JSON.stringify(data,"\t"))
	status.text="Export file: user://Runevale-export.json"

func _import_save():
	var f=FileAccess.open("user://Runevale-export.json",FileAccess.READ)
	if f:
		var parsed=JSON.parse_string(f.get_as_text())
		if parsed is Dictionary:
			data=_default_data(); data.merge(parsed,true)
			lang=str(data.language); _save_data(); _update_hud()
			status.text="Save data berhasil di-import."
	else: status.text="Belum ada file export pada lokasi user://Runevale-export.json"

func _close_overlays():
	menu_overlay.visible=false; home_overlay.visible=false; settings_overlay.visible=false; profile_overlay.visible=false; inventory_overlay.visible=false
	paused=false

func _notification(what):
	if what==NOTIFICATION_APPLICATION_PAUSED or what==NOTIFICATION_WM_CLOSE_REQUEST:
		_save_data()

func _draw():
	# Lightweight pixel-style arena: flat tiles and pixel clusters, no heavy shaders.
	draw_rect(Rect2(0,0,1280,720),Color("#1b3150"))
	draw_rect(Rect2(0,140,1280,580),Color("#315b45"))
	for x in range(0,1280,32):
		for y in range(140,720,32):
			var tint=Color("#38664b") if ((x/32+y/32)%2)==0 else Color("#315b45")
			draw_rect(Rect2(x,y,32,32),tint)
	# distant castle silhouettes
	draw_rect(Rect2(525,190,230,120),Color("#526d9c"))
	draw_rect(Rect2(555,155,35,155),Color("#6f89b4"))
	draw_rect(Rect2(690,145,40,165),Color("#6f89b4"))
	draw_rect(Rect2(610,125,55,185),Color("#8aa3d1"))
	draw_rect(Rect2(620,110,35,25),Color("#e2d6a2"))
	# player pixel sprite
	_draw_character(player_pos,Color("#293e7b"),str(data.avatar)=="Female",false)
	# monsters with individual palettes and hp bars
	for e in enemies:
		var p:Vector2=e.pos
		var sz=float(e.size)
		draw_rect(Rect2(p.x-sz/2,p.y-sz/2,sz,sz),e.color)
		draw_rect(Rect2(p.x-sz/2-3,p.y-sz/2-10,sz+6,5),Color("#271b27"))
		draw_rect(Rect2(p.x-sz/2-3,p.y-sz/2-10,(sz+6)*clampf(float(e.hp)/float(e.max_hp),0,1),5),Color("#e84d58"))
		draw_rect(Rect2(p.x-sz/4,p.y-sz/5,5,5),Color("#f8f3df"))
		draw_rect(Rect2(p.x+sz/5,p.y-sz/5,5,5),Color("#f8f3df"))
		if e.boss:
			draw_rect(Rect2(p.x-sz/2-8,p.y-sz/2-18,sz+16,4),Color("#ffce57"))
	# analog visual ring
	draw_circle(Vector2(145,605),95,Color("#13223c99"))
	draw_circle(Vector2(145,605),68,Color("#7d91b055"))
	draw_circle(Vector2(145,605)+joystick_vec*48,29,Color("#a9c7e8"))
	draw_circle(Vector2(145,605)+joystick_vec*48,22,Color("#526b92"))
	# combat swipe accent
	if attack_cd>0.12:
		draw_arc(player_pos+Vector2(50,0),65,-0.8,0.8,24,Color("#8deaff"),5)

func _draw_character(pos:Vector2, body_color:Color, female:bool, boss:bool):
	var scale=1.0
	# chunky pixel silhouette
	draw_rect(Rect2(pos.x-15,pos.y-34,30,28),Color("#e8c49a"))
	draw_rect(Rect2(pos.x-18,pos.y-40,36,12),Color("#20233f"))
	draw_rect(Rect2(pos.x-15,pos.y-20,30,27),body_color)
	draw_rect(Rect2(pos.x-18,pos.y+5,12,22),Color("#20243a"))
	draw_rect(Rect2(pos.x+6,pos.y+5,12,22),Color("#20243a"))
	draw_rect(Rect2(pos.x+17,pos.y-15,7,34),Color("#c4d9f5"))
	draw_rect(Rect2(pos.x+22,pos.y-25,5,12),Color("#f4e7bd"))
	draw_rect(Rect2(pos.x-9,pos.y-27,5,4),Color("#25283d"))
	draw_rect(Rect2(pos.x+4,pos.y-27,5,4),Color("#25283d"))
	if female: draw_rect(Rect2(pos.x-19,pos.y-34,5,18),Color("#20233f"))

func _open_menu():
	home_overlay.visible = false
	menu_overlay.visible = true
	paused = true
