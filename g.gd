extends Node

const PATH = "user://save.json"
var d = {}
var dirty = false
var t = 0.0
var music = AudioStreamPlayer.new()
var track = ""

func defaults():
	return {"name":"", "avatar":0, "hero":0, "lv":1, "xp":0, "diff":0, "unlocked":1, "pot_hp":3, "pot_mp":3, "gems":0, "weapons":[[0,0,0]], "weapon":0, "music":0.6, "sfx":0.8, "lang":"id"}

func _ready():
	d = defaults()
	add_child(music)
	for p in [PATH, PATH + ".bak"]:
		if FileAccess.file_exists(p) and apply(FileAccess.get_file_as_string(p)):
			break
	dirty = false

func apply(text):
	var p = JSON.parse_string(text)
	if not p is Dictionary or not p.has("lv"):
		return false
	var n = defaults()
	for k in n:
		if not p.has(k):
			continue
		if n[k] is int and p[k] is float:
			n[k] = int(p[k])
		elif typeof(n[k]) == typeof(p[k]):
			n[k] = p[k]
	var w = []
	for x in n.weapons:
		if x is Array and x.size() == 3 and w.size() < 30:
			w.append([clampi(int(x[0]), 0, 4), clampi(int(x[1]), 0, 3), clampi(int(x[2]), 0, 10)])
	n.weapons = w if w.size() > 0 else [[0,0,0]]
	n.weapon = clampi(n.weapon, 0, n.weapons.size() - 1)
	n.unlocked = clampi(n.unlocked, 1, 50)
	n.lv = clampi(n.lv, 1, 100)
	d = n
	dirty = true
	return true

func save():
	if FileAccess.file_exists(PATH):
		DirAccess.copy_absolute(PATH, PATH + ".bak")
	var f = FileAccess.open(PATH + ".tmp", FileAccess.WRITE)
	if f == null:
		return
	f.store_string(JSON.stringify(d))
	f.close()
	DirAccess.rename_absolute(PATH + ".tmp", PATH)
	dirty = false

func _process(delta):
	t += delta
	if t >= 5.0:
		t = 0.0
		if dirty:
			save()

func _notification(what):
	if what == NOTIFICATION_APPLICATION_PAUSED or what == NOTIFICATION_WM_CLOSE_REQUEST:
		if dirty:
			save()

func s(id, en):
	return id if d.lang == "id" else en

func tone(notes, dur, loop = false):
	var n = int(22050 * dur)
	var b = PackedByteArray()
	b.resize(n * notes.size() * 2)
	var i = 0
	for hz in notes:
		for j in n:
			var v = 0.2 * (1.0 - float(j) / n)
			if fmod(hz * j / 22050.0, 1.0) > 0.5:
				v = -v
			if hz == 0:
				v = 0.0
			b.encode_s16(i, int(v * 32767))
			i += 2
	var w = AudioStreamWAV.new()
	w.format = AudioStreamWAV.FORMAT_16_BITS
	w.mix_rate = 22050
	w.data = b
	if loop:
		w.loop_mode = AudioStreamWAV.LOOP_FORWARD
		w.loop_end = n * notes.size()
	return w

func sfx(notes, dur = 0.06):
	if d.sfx <= 0:
		return
	var p = AudioStreamPlayer.new()
	add_child(p)
	p.stream = tone(notes, dur)
	p.volume_db = linear_to_db(d.sfx)
	p.finished.connect(p.queue_free)
	p.play()

func play_music(id):
	var songs = {"home":[262,330,392,330,294,349,440,349], "battle":[220,0,220,262,294,262,196,0], "boss":[110,117,110,147,110,117,165,156]}
	music.volume_db = linear_to_db(max(d.music * 0.5, 0.0001))
	if id != track:
		track = id
		music.stream = tone(songs[id], 0.25, true)
		music.play()
