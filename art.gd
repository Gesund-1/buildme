extends RefCounted
# Semua ikon dan sprite ada di file ini

const ICONS = {
	"attack": ["......ww", ".....www", "....www.", "y..www..", ".yyww...", "..yy....", ".b.yy...", "b....y.."],
	"s0": ["...r....", "...rr...", "..rrr.r.", ".rryrrr.", ".ryyyrr.", "rryyyyrr", ".ryyyyr.", "..rrrr.."],
	"s1": ["...c....", ".c.c.c..", "..ccc...", "cccwccc.", "..ccc...", ".c.c.c..", "...c....", "........"],
	"s2": ["....yyy.", "...yyy..", "..yyy...", ".yyyyyy.", "...yyy..", "..yy....", ".yy.....", ".y......"],
	"s3": ["......rr", ".....ryr", "....ryr.", "..ooyr..", ".oooo...", "oobooo..", "ooooo...", ".ooo...."],
}
const PAL = {"w":Color("e8eefc"), "y":Color("ffd23f"), "b":Color("8a5a3b"), "r":Color("ff5340"), "c":Color("7fe6ff"), "o":Color("c4703d"), "h":Color("5a3418"), "s":Color("f2c29b"), "e":Color("1b1535"), "u":Color("3366cc"), "k":Color("332a3f")}

static func pix(rows, pal = PAL):
	var img = Image.create(rows[0].length(), rows.size(), false, Image.FORMAT_RGBA8)
	for y in rows.size():
		for x in rows[y].length():
			if pal.has(rows[y][x]):
				img.set_pixel(x, y, pal[rows[y][x]])
	return ImageTexture.create_from_image(img)

static func icon(id):
	return pix(ICONS[id])

static func hero(i):
	var rows = ["...hhhhhh...", "..hhhhhhhh..", "..hssssssh..", "..sessssess.", "..ssssssss..", "...ssssss...", "..uuuuuuuu..", ".suuuyyuuus.", ".suuuuuuuus.", "..uyyyyyyu..", "...uuuuuu...", "...uu..uu...", "...kk..kk..."]
	rows[3] = "..sessssess." if i == 0 else ".hsessssesh."
	if i == 1:
		rows[4] = ".hsssssssssh"
		rows[5] = ".hhssssssshh"
		rows[6] = ".hhuuuuuuhh."
	return pix(rows)

static func monster(kind, col):
	var img = Image.create(16, 16, false, Image.FORMAT_RGBA8)
	var shape = kind % 5
	for y in range(3, 15):
		for x in 16:
			var dx = abs(x - 7.5)
			var dy = abs(y - 9)
			var inside = false
			match shape:
				0: inside = dx * dx + dy * dy < 30
				1: inside = dx < 5 and dy < 5
				2: inside = dx < (y - 2) * 0.55
				3: inside = dx + dy < 7
				4: inside = dx * dx / 50.0 + dy * dy / 14.0 < 1.0
			if inside:
				img.set_pixel(x, y, col if x < 9 else col.darkened(0.25))
	var feats = [[[4,3],[4,2],[3,1]], [[1,7],[0,6],[1,8],[0,5],[2,8]], [[7,2],[7,1],[7,0],[3,4],[2,3]], [[4,15],[5,15],[3,15],[1,12],[2,12]], [[6,3],[5,2],[5,1],[4,0],[5,0]]]
	for p in feats[int(kind / 5) % 5]:
		img.set_pixel(p[0], p[1], col.lightened(0.45))
		img.set_pixel(15 - p[0], p[1], col.lightened(0.45))
	for x in [6, 9]:
		img.set_pixel(x, 8, Color.WHITE)
		img.set_pixel(x, 9, Color.BLACK)
	return ImageTexture.create_from_image(img)
