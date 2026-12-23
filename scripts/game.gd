extends Control
const SAVE_PATH := "user://save.json"
const WORLDS := ["Hutan Lumut", "Gua Kristal", "Gurun Bara", "Puncak Beku", "Istana Hampa"]
const MONSTERS := ["Lendir Hijau","Jamur Liar","Serigala Kabut","Lebah Duri","Akar Hidup","Kelelawar Batu","Laba-laba Kristal","Golem Kerikil","Cacing Tambang","Tengkorak Penambang","Kalajengking Pasir","Mumi Pengelana","Kadal Api","Burung Bangkai","Jin Debu","Rubah Salju","Yeti Muda","Roh Es","Ksatria Beku","Pinguin Tombak","Bayangan","Penyihir Hampa","Gargoyle","Pedang Terkutuk","Pengawal Hampa"]
const BOSSES := ["Raja Lendir","Ent Purba","Ratu Laba-laba","Golem Kristal","Firaun Pasir","Naga Bara","Mammoth Es","Ratu Salju","Jenderal Bayangan","Raja Hampa"]
const SKILLS := ["Tebasan Api","Nova Es","Badai Petir","Meteor Langit"]
const REQ := [1,5,10,20]
const COST := [8,15,25,45]
const CD := [4.0,8.0,14.0,40.0]
const MULT := [1.6,1.8,2.5,6.0]
var page="home"
var player_name="Penjaga"
var character="Arka"
var avatar=0
var level=1
var exp=0
var hp=100.0
var mp=50.0
var unlocked=1
var stage=1
var wave=1
var enemies:Array[Dictionary]=[]
var projectiles:Array[Dictionary]=[]
var skill_cd=[0.0,0.0,0.0,0.0]
var inv:Array[Dictionary]=[]
var weapon="Pedang"
var move=Vector2.ZERO
var joy_id=-1
var joy_origin=Vector2.ZERO
var joy_pos=Vector2.ZERO
var attacking=false
var attack_cd=0.0
var wave_wait=0.0
var message=""
var message_time=0.0
var dirty=true
var save_clock=0.0
var paused_battle=false
var difficulty="Normal"
var language="Indonesia"

func _ready():
    load_save()
    set_process(true)
    get_viewport().size_changed.connect(queue_redraw)

func max_hp(): return 100+20*(level-1)
func max_mp(): return 50+6*(level-1)
func attack_power():
    var bonus={"Pedang":0,"Kapak":5,"Tombak":3,"Belati":1,"Tongkat":2}.get(weapon,0)
    return 10+3*(level-1)+bonus
func need_exp(): return 50+25*level+3*level*level
func toast(t): message=t; message_time=2.0

func _process(delta):
    message_time=max(0,message_time-delta)
    save_clock+=delta
    if save_clock>=5:
        save_clock=0
        if dirty: save_game()
    if page=="battle":
        hp=min(max_hp(),hp)
        mp=min(max_mp(),mp+2*delta)
        attack_cd=max(0,attack_cd-delta)
        for i in range(4): skill_cd[i]=max(0,skill_cd[i]-delta)
        player_pos += move*100*delta
        player_pos.x=clamp(player_pos.x,15,465); player_pos.y=clamp(player_pos.y,48,255)
        if attacking and attack_cd<=0: basic_attack(); attack_cd=0.42
        for i in range(enemies.size()-1,-1,-1):
            var e=enemies[i]
            e.pos += (player_pos-e.pos).normalized()*e.speed*delta
            if e.pos.distance_to(player_pos)<14:
                hp-=e.damage*delta
                if hp<=0: die(); return
            enemies[i]=e
        for i in range(projectiles.size()-1,-1,-1):
            var p=projectiles[i]; p.pos+=p.dir*p.speed*delta; p.life-=delta
            var hit=false
            for j in range(enemies.size()-1,-1,-1):
                if p.pos.distance_to(enemies[j].pos)<13:
                    enemies[j].hp-=p.damage; hit=true
                    if enemies[j].hp<=0: kill_enemy(j)
                    break
            if hit or p.life<=0: projectiles.remove_at(i)
            else: projectiles[i]=p
        if enemies.is_empty():
            wave_wait+=delta
            if wave_wait>=3:
                wave_wait=0
                if wave<3: wave+=1; spawn_wave()
                else: complete_stage()
    queue_redraw()

var player_pos=Vector2(240,150)
func start_stage(s):
    stage=clamp(s,1,50); wave=1; hp=max_hp(); mp=max_mp(); enemies.clear(); projectiles.clear(); page="battle"; wave_wait=0; spawn_wave(); dirty=true
func spawn_wave():
    var boss=stage%5==0 and wave==3
    var count=1 if boss else min(16,5+stage+wave*2)
    for i in range(count):
        var a=TAU*float(i)/max(1,count)
        var pos=Vector2(240,150)+Vector2(cos(a),sin(a))*105
        var scale_hp=1.0; var scale_atk=1.0
        if difficulty=="Hard": scale_hp=2.2; scale_atk=1.7
        elif difficulty=="Extreme": scale_hp=4.5; scale_atk=2.8
        var base=30.0*(1+0.18*(stage-1))*scale_hp*(12 if boss else 1)
        enemies.append({"pos":pos,"hp":base,"max_hp":base,"speed":22.0+float(i%7)*2,"damage":6*(1+0.12*(stage-1))*scale_atk,"boss":boss})
    toast((BOSSES[int(stage/5)-1] if boss else "Wave "+str(wave)))
func basic_attack():
    if enemies.is_empty(): return
    var target=enemies[0]; var dist=99999.0
    for e in enemies:
        var d=player_pos.distance_to(e.pos)
        if d<dist: dist=d; target=e
    if dist<190: projectiles.append({"pos":player_pos,"dir":(target.pos-player_pos).normalized(),"speed":260.0,"damage":max(1,attack_power()-1),"life":0.6})
func use_skill(i):
    if level<REQ[i]: toast("Terbuka level "+str(REQ[i])); return
    if skill_cd[i]>0: return
    if mp<COST[i]: toast("MP tidak cukup"); return
    mp-=COST[i]; skill_cd[i]=CD[i]
    if i==0:
        basic_attack()
        if projectiles.size()>0: projectiles[-1].damage=attack_power()*MULT[i]
    else:
        var limit=85.0 if i==1 else 9999.0
        var hits=0
        for j in range(enemies.size()-1,-1,-1):
            if enemies[j].pos.distance_to(player_pos)<=limit and (i!=2 or hits<6):
                enemies[j].hp-=attack_power()*MULT[i]; hits+=1
                if enemies[j].hp<=0: kill_enemy(j)
    toast(SKILLS[i])
func kill_enemy(i):
    var e=enemies[i]
    if e.boss: inv.append({"name":"Perlengkapan Langka","type":"Bahan","rarity":"Langka"})
    enemies.remove_at(i); exp+=6+2*stage
    if randf()<0.12: inv.append({"name":"Ramuan HP","type":"Ramuan","rarity":"Biasa"})
    while level<100 and exp>=need_exp(): exp-=need_exp(); level+=1; hp=max_hp(); mp=max_mp(); toast("Level "+str(level))
    dirty=true
func complete_stage():
    page="result"; exp+=30*stage; unlocked=max(unlocked,min(50,stage+1)); inv.append({"name":"Peti tingkat "+str(stage),"type":"Bahan","rarity":"Biasa"}); dirty=true; save_game()
func die():
    page="home"; hp=max(1,max_hp()*0.25); save_game(); toast("Kalah. Progres tersimpan.")

func _gui_input(event):
    var p=event.position*Vector2(480.0/size.x,270.0/size.y)
    if event is InputEventScreenTouch or event is InputEventMouseButton:
        var pressed=event.pressed
        var id=event.index if event is InputEventScreenTouch else -2
        if pressed: press_at(p,id)
        else:
            if id==joy_id: joy_id=-1; move=Vector2.ZERO
            attacking=false
    elif event is InputEventScreenDrag and event.index==joy_id:
        move=(p-joy_origin).limit_length(40)/40; joy_pos=joy_origin+move*40
    elif event is InputEventMouseMotion and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT) and joy_id==-2:
        move=(p-joy_origin).limit_length(40)/40; joy_pos=joy_origin+move*40
func press_at(p,id):
    if page=="home":
        if Rect2(150,64,180,28).has_point(p): start_stage(min(stage,unlocked))
        elif Rect2(150,100,180,28).has_point(p): page="stages"
        elif Rect2(150,136,180,28).has_point(p): page="inventory"
        elif Rect2(150,172,180,28).has_point(p): page="profile"
        elif Rect2(150,208,180,28).has_point(p): page="settings"
        elif Rect2(10,230,120,28).has_point(p): new_game()
    elif page=="stages":
        if Rect2(8,8,70,26).has_point(p): page="home"
        for i in range(50):
            var r=Rect2(36+(i%10)*41,64+int(i/10)*32,35,25)
            if r.has_point(p) and i+1<=unlocked: start_stage(i+1)
    elif page=="battle":
        if Rect2(435,5,40,25).has_point(p): paused_battle=true; page="pause"; save_game()
        elif p.x<120 and p.y>145: joy_id=id; joy_origin=p; joy_pos=p; move=Vector2.ZERO
        elif p.x>380 and p.y>185: attacking=true; basic_attack()
        elif p.x>300 and p.y>60 and p.y<215: use_skill(clamp(int((p.y-65)/37),0,3))
        elif p.x>395 and p.y>35 and p.y<60: hp=min(max_hp(),hp+max_hp()*0.4)
    elif page=="pause":
        if Rect2(150,100,180,30).has_point(p): page="battle"
        elif Rect2(150,138,180,30).has_point(p): page="inventory"
        elif Rect2(150,176,180,30).has_point(p): page="home"
    elif page in ["inventory","profile","settings","result"]:
        if Rect2(8,8,70,26).has_point(p): page="home"
        elif page=="inventory" and p.y>65:
            var idx=int((p.y-65)/24)
            if idx>=0 and idx<inv.size() and inv[idx].type=="Ramuan": hp=min(max_hp(),hp+max_hp()*0.4); inv.remove_at(idx)
        elif page=="settings":
            if Rect2(110,90,260,30).has_point(p): language="English" if language=="Indonesia" else "Indonesia"
            elif Rect2(110,130,260,30).has_point(p): DisplayServer.clipboard_set(JSON.stringify(save_dict())); toast("Save disalin")
            elif Rect2(110,170,260,30).has_point(p): import_save()
        elif page=="result":
            if Rect2(150,100,180,30).has_point(p): page="home"
            elif Rect2(150,138,180,30).has_point(p): page="stages"
func new_game():
    level=1; exp=0; hp=100; mp=50; unlocked=1; stage=1; inv.clear(); weapon="Pedang"; character="Arka"; player_name="Penjaga"; page="profile"; dirty=true; save_game()

func _draw():
    draw_set_transform(Vector2.ZERO,0,Vector2(size.x/480.0,size.y/270.0))
    draw_rect(Rect2(0,0,480,270),Color("#10182b"))
    match page:
        "home": draw_home()
        "stages": draw_stages()
        "battle": draw_battle()
        "pause": draw_panel("DIJEDA",["LANJUT","INVENTORY","KEMBALI HOME"])
        "inventory": draw_inventory()
        "profile": draw_profile()
        "settings": draw_settings()
        "result": draw_panel("TINGKAT SELESAI",["KEMBALI HOME","PILIH TINGKAT"])
    if message_time>0:
        draw_rect(Rect2(100,8,280,24),Color(0.02,0.02,0.04,0.9)); txt(message,110,24,Color.WHITE,10)
    draw_set_transform(Vector2.ZERO)
func txt(t,x,y,c=Color.WHITE,s=11): draw_string(ThemeDB.fallback_font,Vector2(x,y),str(t),HORIZONTAL_ALIGNMENT_LEFT,-1,s,c)
func btn(x,y,w,h,t,enabled=true):
    draw_rect(Rect2(x,y,w,h),Color("#315477") if enabled else Color("#343b4c")); draw_rect(Rect2(x,y,w,h),Color("#a8c9e8"),false,1)
    draw_string(ThemeDB.fallback_font,Rect2(x,y+4,w,h),t,HORIZONTAL_ALIGNMENT_CENTER,-1,10,Color.WHITE)
func frame(title): draw_rect(Rect2(30,28,420,215),Color("#1d2942")); draw_rect(Rect2(30,28,420,215),Color("#647da6"),false,1); txt(title,45,49,Color("#f5d58b"),13); btn(8,8,70,26,"KEMBALI")
func draw_home():
    txt("MENARA AETHER",142,38,Color("#f5d58b"),22); txt("Fantasy Adventure • Penjaga terakhir",130,55,Color("#b8c9df"),9)
    txt(character+" | "+player_name+" | Lv."+str(level),155,83)
    btn(150,64,180,28,"LANJUTKAN"); btn(150,100,180,28,"PILIH TINGKAT"); btn(150,136,180,28,"INVENTORY"); btn(150,172,180,28,"PROFIL"); btn(150,208,180,28,"SETTING"); btn(10,230,120,28,"MULAI BARU"); txt("Terbuka: "+str(unlocked)+"/50",12,18,Color("#9bb3d4"),9)
func draw_stages():
    frame("PILIH TINGKAT")
    for i in range(50): btn(36+(i%10)*41,64+int(i/10)*32,35,25,str(i+1),i+1<=unlocked)
func draw_battle():
    var col=[Color("#203d35"),Color("#283a57"),Color("#62402c"),Color("#38516b"),Color("#34284d")][int((stage-1)/10)]
    draw_rect(Rect2(0,35,480,235),col)
    txt("TINGKAT "+str(stage)+"  WAVE "+str(wave)+"  MUSUH "+str(enemies.size()),145,17,Color("#f5d58b"),10)
    txt(player_name+" Lv."+str(level),10,15); draw_rect(Rect2(10,22,90,5),Color("#4b2634")); draw_rect(Rect2(10,22,90*hp/max_hp(),5),Color("#e75b62")); draw_rect(Rect2(10,30,90,4),Color("#243d61")); draw_rect(Rect2(10,30,90*mp/max_mp(),4),Color("#5d9de8"))
    for e in enemies:
        draw_circle(e.pos,17 if e.boss else 8,Color("#c45a9b") if e.boss else Color("#d7ef78")); draw_circle(e.pos+Vector2(2,-2),2,Color("#1a2030")); draw_rect(Rect2(e.pos.x-9,e.pos.y-13,18*e.hp/e.max_hp,2),Color("#e85b62"))
    draw_circle(player_pos,9,Color("#4d9ee8")); draw_rect(Rect2(player_pos.x-4,player_pos.y-11,8,4),Color("#dceeff"))
    for p in projectiles: draw_circle(p.pos,3,Color("#ffb45e"))
    draw_circle(Vector2(58,211),32,Color(0.15,0.2,0.28,0.8)); draw_circle(joy_pos if joy_id!=-1 else Vector2(58,211),13,Color("#8eb8df")); draw_circle(Vector2(410,220),29,Color("#b44c48")); txt("SERANG",389,224,Color.WHITE,9)
    for i in range(4):
        var y=75+i*37
        draw_circle(Vector2(335,y),14,Color("#53759a") if level>=REQ[i] else Color("#353c4b"))
        txt(str(i+1),331,y+4)
        if skill_cd[i]>0:
            txt(str(int(ceil(skill_cd[i]))),327,y+4,Color("#ffdf9a"),8)
        elif level<REQ[i]:
            txt("L"+str(REQ[i]),322,y+4,Color.WHITE,8)
    draw_circle(Vector2(420,48),13,Color("#b34b55")); txt("HP",411,52,Color.WHITE,8); btn(435,5,40,25,"||")
func draw_panel(title,labels):
    frame(title)
    for i in range(labels.size()): btn(150,100+i*38,180,30,labels[i])
func draw_inventory():
    frame("INVENTORY "+str(inv.size())+"/30")
    txt("Tap item ramuan untuk memakai",55,60,Color("#a9c4e2"),9)
    for i in range(min(7,inv.size())): txt(str(i+1)+". "+inv[i].name+" ["+inv[i].rarity+"]",55,83+i*22)
    if inv.is_empty(): txt("Belum ada item. Kalahkan monster untuk mendapat loot.",55,100,Color("#b5c2d4"),9)
    txt("Senjata: "+weapon,55,220,Color("#f5d58b"),10)
func draw_profile():
    frame("PROFIL PENJAGA"); txt("Karakter: "+character+" (Arka / Kirana)",90,85); txt("Nama: "+player_name+" (maks. 12 huruf)",90,110); txt("Level: "+str(level)+"  EXP: "+str(exp)+"/"+str(need_exp()),90,135); txt("HP "+str(int(hp))+" / "+str(max_hp())+"    MP "+str(int(mp))+" / "+str(max_mp()),90,160); txt("Avatar pixel "+str(avatar+1)+"/8",90,185)
func draw_settings():
    frame("SETTING"); txt("Bahasa: "+language+" (tap untuk ganti)",110,85); txt("Musik dan efek suara: pengaturan lokal",110,112); btn(110,130,260,30,"EKSPOR SAVE KE CLIPBOARD"); btn(110,170,260,30,"IMPOR SAVE DARI CLIPBOARD")
func save_dict(): return {"version":1,"name":player_name,"character":character,"avatar":avatar,"level":level,"exp":exp,"hp":hp,"mp":mp,"unlocked":unlocked,"stage":stage,"inventory":inv,"weapon":weapon,"difficulty":difficulty,"language":language}
func save_game():
    var data=JSON.stringify(save_dict()); var tmp=SAVE_PATH+".tmp"
    var f=FileAccess.open(tmp,FileAccess.WRITE)
    if f: f.store_string(data); f.close(); if FileAccess.file_exists(SAVE_PATH): DirAccess.copy_absolute(SAVE_PATH,"user://save.bak"); DirAccess.rename_absolute(tmp,SAVE_PATH); dirty=false
func load_save():
    var path=SAVE_PATH if FileAccess.file_exists(SAVE_PATH) else "user://save.bak"
    if not FileAccess.file_exists(path): return
    var d=JSON.parse_string(FileAccess.get_file_as_string(path))
    if typeof(d)!=TYPE_DICTIONARY or d.get("version",0)!=1: return
    player_name=str(d.get("name","Penjaga")).substr(0,12); character=d.get("character","Arka"); avatar=int(d.get("avatar",0)); level=clamp(int(d.get("level",1)),1,100); exp=int(d.get("exp",0)); hp=float(d.get("hp",max_hp())); mp=float(d.get("mp",max_mp())); unlocked=clamp(int(d.get("unlocked",1)),1,50); stage=clamp(int(d.get("stage",1)),1,50); inv=d.get("inventory",[]); weapon=d.get("weapon","Pedang"); difficulty=d.get("difficulty","Normal"); language=d.get("language","Indonesia"); dirty=false
func import_save():
    var d=JSON.parse_string(DisplayServer.clipboard_get())
    if typeof(d)!=TYPE_DICTIONARY or d.get("version",0)!=1 or not d.has("level") or not d.has("unlocked"): toast("Kode save tidak valid"); return
    player_name=str(d.get("name","Penjaga")).substr(0,12); level=clamp(int(d.level),1,100); exp=max(0,int(d.get("exp",0))); unlocked=clamp(int(d.unlocked),1,50); inv=d.get("inventory",[]); save_game(); toast("Data berhasil diimpor")
func _notification(what):
    if what==NOTIFICATION_APPLICATION_PAUSED or what==NOTIFICATION_WM_CLOSE_REQUEST: save_game()
