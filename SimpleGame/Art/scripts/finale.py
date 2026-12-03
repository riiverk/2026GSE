# -----------------------------------------------------------------------------
# finale.py — 3막(북부 숲)·엔딩·타이틀용 에셋
#
#   python3 finale.py [이름 ...]      이름을 주면 그것만 (기본: 전부)
#   GG_STAGE=model                   굽기 전 형태만 한 장에 모아 미리보기
#
# 북부 숲 소품 — 기획서의 "대비 지점". 창백한 푸른빛 + 회색 목재 + 붉은 베리.
#   birch       자작나무. 흰 껍질에 검은 눈, 성긴 연노랑 잎
#   snowpine    눈 얹힌 전나무. 바늘잎은 푸른 기, 단마다 눈 모자
#   hut         은둔 요리사의 통나무 오두막. 회색 통나무, 눈 지붕, 등불 창
#   stump       그루터기 + 작은 버섯
#   frostbush   서리 앉은 덤불 + 붉은 베리
# 가게
#   shop_sign   리노의 가게 간판 (솥과 국자 문양). 글자는 엔진이 얹는다
# 요리 (쿼터뷰 아이콘 + 음식 사진식 클로즈업)
#   dish_first  리노의 첫 메뉴 「편력의 파이」 — 진엔딩. 여정에서 모은 재료
#   dish_memory 어머니의 맛, 황혼꿀새 수프 — 잡는 엔딩. 클로즈업만
#
# 소품은 props.py 와 같은 방식: 소품마다 텍스처를 따로 굽고 원점(발)에서 찍는다.
# -----------------------------------------------------------------------------
import sys, os, math, random, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
import ggcommon as G
from ggcommon import mball, mell, mcap, lin
import env as E

STAGE = os.environ.get('GG_STAGE', 'all')
ONLY = [a for a in sys.argv[1:]]
random.seed(23)

G.reset(samples=48)
G.light_rig()


def lumpy(ob, amp, freq=9.0, seed=0.0):
	c = Vector((0, 0, 0))
	for v in ob.data.vertices:
		c += v.co
	c /= max(1, len(ob.data.vertices))
	G.deform(ob, lambda p: p + (p - c).normalized() * amp *
		(math.sin(p.x * freq + seed) * math.sin(p.y * freq * 1.1 + seed * 2) *
		math.sin(p.z * freq * 0.9 + seed * 3)))


def mat(name, base, base2, **kw):
	return G.proc_mat(name, lin(base), lin(base2), **kw)


def snow_mat(n):
	return mat(n + '_snow', (0.95, 0.97, 1.0), (0.84, 0.89, 0.96), var_scale=5, var_amt=0.5,
		rough=0.55, macro=('noise', 18.0, 4.0), macro_amt=0.6, cavity=0.15, normal_strength=0.6,
		micro=('noise', 200.0, 3.0), bump_strength=0.15, sss=0.3, sss_radius=(0.5, 0.6, 0.9),
		height_scale=0.006)


def grey_wood(n):
	return mat(n + '_logs', (0.62, 0.60, 0.58), (0.46, 0.45, 0.45), var_scale=6, var_amt=0.7,
		rough=0.85, macro=('grain', 18.0, 'X'), macro_amt=0.9, cavity=0.35, normal_strength=1.0,
		micro=('noise', 140.0, 5.0), bump_strength=0.25, height_scale=0.012)


# =============================================================================
# 북부 숲 소품
# =============================================================================

def p_birch(n):
	BARK = mat(n + '_bark', (0.93, 0.92, 0.88), (0.80, 0.79, 0.76), var_scale=6, var_amt=0.5,
		rough=0.7, macro=('cells', 7.0, 4.0), macro_amt=1.0, cavity=0.75, normal_strength=0.6,
		micro=('wave', 60.0, 4.0, 'Z'), bump_strength=0.2, height_scale=0.006)
	LEAF = mat(n + '_leaf', (0.86, 0.80, 0.42), (0.66, 0.70, 0.36), var_scale=3, var_amt=0.9,
		rough=0.6, macro=('pebbles', 18.0), macro_amt=1.0, cavity=0.45, normal_strength=1.3,
		micro=('noise', 120.0, 3.0), bump_strength=0.2, sheen=0.4, sss=0.2,
		sss_radius=(0.5, 0.5, 0.2), height_scale=0.03)
	tr = G.cylinder(n + '_trunk', 0.06, 0.035, 1.9, (0, 0, 0.95), seg=14)
	G.deform(tr, lambda p: p + Vector((0.04 * math.sin(p.z * 2.2), 0.03 * math.sin(p.z * 1.7), 0)))
	tr.data.materials.append(BARK)
	obs = [tr]
	for (a, z, l) in ((40, 1.15, 0.35), (200, 1.35, 0.30), (310, 1.55, 0.25)):
		r = math.radians(a)
		br = G.cylinder(n + '_branch', 0.018, 0.010, l, (math.cos(r) * l * 0.4,
			math.sin(r) * l * 0.4, z + 0.08), (0, 55, a), seg=8)
		br.data.materials.append(BARK)
		obs.append(br)
	for (x, y, z, r) in ((0.0, 0.0, 1.95, 0.30), (0.22, 0.08, 1.62, 0.24), (-0.20, -0.06, 1.70, 0.25),
			(0.06, -0.20, 1.45, 0.20), (-0.08, 0.20, 1.40, 0.19), (0.12, 0.10, 2.15, 0.18)):
		b = G.ico(n + '_crown', r, (x, y, z), (1, 1, 0.9), sub=3)
		lumpy(b, 0.035, 16.0, x * 13 + z)
		b.data.materials.append(LEAF)
		obs.append(b)
	return obs


def p_snowpine(n):
	BARK = grey_wood(n)
	ND = mat(n + '_needle', (0.20, 0.34, 0.33), (0.14, 0.25, 0.27), var_scale=4, var_amt=0.8,
		rough=0.75, macro=('wave', 40.0, 6.0, 'Z'), macro_amt=0.9, cavity=0.4,
		normal_strength=1.2, micro=('noise', 160.0), bump_strength=0.2, sheen=0.2,
		height_scale=0.015)
	SN = snow_mat(n)
	tr = G.cylinder(n + '_trunk', 0.08, 0.05, 0.62, (0, 0, 0.31), seg=12)
	tr.data.materials.append(BARK)
	obs = [tr]
	for k, (r, z, h) in enumerate(((0.50, 0.38, 0.66), (0.40, 0.86, 0.58), (0.28, 1.28, 0.52),
			(0.15, 1.62, 0.36))):
		c = G.cylinder(n + '_tier', r, 0.0, h, (0, 0, z + h / 2), seg=28, caps=True)
		G.subsurf(c, 1)
		G.deform(c, lambda p, z=z, k=k: p + Vector((0, 0, -0.06 * max(0.0,
			math.sin(math.atan2(p.y, p.x) * 9 + k)) * (1.0 if p.z < z + 0.05 else 0.0))))
		lumpy(c, 0.025, 14.0, k)
		c.data.materials.append(ND)
		obs.append(c)
		# 눈 모자: 단 윗면에 납작하게 얹는다
		cap = G.cylinder(n + '_snow', r * 0.62, 0.0, h * 0.42, (0, 0, z + h * 0.70), seg=24)
		G.subsurf(cap, 1)
		lumpy(cap, 0.02, 12.0, k + 3)
		cap.data.materials.append(SN)
		obs.append(cap)
	base = G.sphere(n + '_drift', 1.0, (0, 0, 0.0), (0.40, 0.40, 0.05), seg=24, rings=10)
	lumpy(base, 0.02, 10.0, 1.0)
	base.data.materials.append(SN)
	obs.append(base)
	return obs


def p_hut(n):
	M = E.mats_common(n)
	LOG = grey_wood(n)
	SN = snow_mat(n)
	GLOW = G.simple_mat(n + '_glow', lin((1.0, 0.74, 0.38)), rough=0.5,
		emission=(lin((1.0, 0.66, 0.30)), 6.0))
	obs = []
	W, D, H = 1.6, 1.3, 0.95
	# 통나무 벽: 가로로 쌓고 모서리에서 엇갈려 튀어나오게
	k = 0
	z = 0.08
	while z < H:
		for (ax, L, off) in (('X', W + 0.16, D / 2), ('Y', D + 0.16, W / 2)):
			for s in (1, -1):
				if ax == 'X':
					lg = G.cylinder(n + '_log', 0.075, 0.075, L, (0, s * off, z), (0, 90, 0), seg=12)
				else:
					lg = G.cylinder(n + '_log', 0.075, 0.075, L, (s * off, 0, z), (90, 0, 0), seg=12)
				lumpy(lg, 0.006, 20.0, k)
				lg.data.materials.append(LOG)
				obs.append(lg)
				k += 1
		z += 0.14
	# 박공 지붕 + 눈
	for s in (1, -1):
		rf = G.box(n + '_roof', (W + 0.5, 0.95, 0.08), (0, s * 0.38, H + 0.30), (-s * 38, 0, 0))
		G.bevel(rf, 0.02, 2)
		rf.data.materials.append(M['wood'])
		obs.append(rf)
		sn = G.box(n + '_roofsnow', (W + 0.46, 0.92, 0.09), (0, s * 0.40, H + 0.37), (-s * 38, 0, 0))
		G.bevel(sn, 0.04, 3)
		lumpy(sn, 0.015, 9.0, s)
		sn.data.materials.append(SN)
		obs.append(sn)
	# 박공 벽 (양 끝 삼각). 지붕 아래 빈틈을 막는다
	import bmesh
	for sx in (1, -1):
		bm = bmesh.new()
		x0, x1 = sx * (W / 2 - 0.04), sx * (W / 2 + 0.04)
		tri = [(-D / 2 - 0.05, H - 0.02), (D / 2 + 0.05, H - 0.02), (0.0, H + 0.62)]
		va = [bm.verts.new((x0, y, z)) for (y, z) in tri]
		vb = [bm.verts.new((x1, y, z)) for (y, z) in tri]
		bm.faces.new(va[::-1]); bm.faces.new(vb)
		for i in range(3):
			j = (i + 1) % 3
			bm.faces.new((va[i], va[j], vb[j], vb[i]))
		g = G.obj_from_bm(n + '_gable', bm, smooth=False)
		g.data.materials.append(LOG)
		obs.append(g)
	# 굴뚝
	ch = G.box(n + '_chimney', (0.22, 0.22, 0.75), (-0.42, 0.30, H + 0.55))
	G.bevel(ch, 0.02, 2)
	ch.data.materials.append(M['stone'])
	obs.append(ch)
	chs = G.box(n + '_chsnow', (0.26, 0.26, 0.06), (-0.42, 0.30, H + 0.94))
	G.bevel(chs, 0.03, 3)
	chs.data.materials.append(SN)
	obs.append(chs)
	# 문 (카메라 쪽 +X 면), 창 둘
	dr = G.box(n + '_door', (0.06, 0.36, 0.62), (W / 2 + 0.07, 0.25, 0.36))
	G.bevel(dr, 0.015, 2)
	dr.data.materials.append(M['wood'])
	obs.append(dr)
	for (x, y, face) in ((W / 2 + 0.06, -0.32, 'X'), (0.25, -D / 2 - 0.06, 'Y')):
		if face == 'X':
			win = G.box(n + '_win', (0.04, 0.30, 0.26), (x, y, 0.55))
			fr = G.box(n + '_frame', (0.05, 0.36, 0.32), (x - 0.01, y, 0.55))
		else:
			win = G.box(n + '_win', (0.30, 0.04, 0.26), (x, y, 0.55))
			fr = G.box(n + '_frame', (0.36, 0.05, 0.32), (x, y + 0.01, 0.55))
		win.data.materials.append(GLOW)
		fr.data.materials.append(M['wood'])
		obs += [fr, win]
	# 장작더미
	for i in range(6):
		lg = G.cylinder(n + '_firewood', 0.05, 0.05, 0.36,
			(0.55 + (i % 3) * 0.105, -D / 2 - 0.16, 0.05 + (i // 3) * 0.09), (90, 0, 0), seg=10)
		lg.data.materials.append(M['bark'])
		obs.append(lg)
	drift = G.sphere(n + '_drift', 1.0, (0, 0, 0.0), (1.25, 1.05, 0.07), seg=32, rings=10)
	lumpy(drift, 0.02, 7.0, 2.0)
	drift.data.materials.append(SN)
	obs.insert(0, drift)
	return obs


def p_stump(n):
	M = E.mats_common(n)
	RING = mat(n + '_rings', (0.78, 0.66, 0.50), (0.62, 0.50, 0.36), var_scale=4, var_amt=0.6,
		rough=0.8, macro=('wave', 40.0, 2.0, 'Z'), macro_amt=0.8, cavity=0.3,
		normal_strength=0.7, height_scale=0.004)
	CAP = mat(n + '_cap', (0.78, 0.30, 0.22), (0.92, 0.50, 0.30), var_scale=8, var_amt=0.6,
		rough=0.4, coat=0.4, macro=('noise', 20.0), macro_amt=0.4, normal_strength=0.4,
		height_scale=0.003)
	STALK = G.simple_mat(n + '_stalk', lin((0.92, 0.88, 0.80)), rough=0.6)
	st = G.cylinder(n + '_trunk', 0.24, 0.20, 0.30, (0, 0, 0.15), seg=20)
	lumpy(st, 0.015, 14.0, 1.0)
	st.data.materials.append(M['bark'])
	top = G.cylinder(n + '_top', 0.195, 0.195, 0.02, (0, 0, 0.30), seg=20)
	top.data.materials.append(RING)
	obs = [st, top]
	for (x, y, s) in ((0.24, -0.08, 1.0), (0.26, 0.06, 0.7), (-0.05, -0.25, 0.8)):
		sk = G.cylinder(n + '_stalk', 0.018 * s, 0.014 * s, 0.07 * s, (x, y, 0.035 * s), seg=8)
		sk.data.materials.append(STALK)
		cp = G.sphere(n + '_mcap', 0.045 * s, (x, y, 0.075 * s), (1.0, 1.0, 0.55), seg=14, rings=7)
		cp.data.materials.append(CAP)
		obs += [sk, cp]
	return obs


def p_frostbush(n):
	LEAF = mat(n + '_leaf', (0.26, 0.40, 0.40), (0.42, 0.56, 0.58), var_scale=3, var_amt=0.8,
		rough=0.65, macro=('pebbles', 16.0), macro_amt=1.0, cavity=0.45, normal_strength=1.4,
		micro=('noise', 120.0, 3.0), bump_strength=0.2, sheen=0.5, height_scale=0.03,
		top=(0.30, 0.44, lin((0.74, 0.82, 0.88))))
	BER = G.simple_mat(n + '_berry', lin((0.80, 0.10, 0.14)), rough=0.25, coat=0.8)
	obs = []
	for (x, y, z, r) in ((-0.12, 0.04, 0.16, 0.21), (0.13, -0.04, 0.18, 0.23),
			(0.02, 0.12, 0.28, 0.20), (0.0, -0.15, 0.13, 0.16)):
		b = G.ico(n + '_leaf', r, (x, y, z), (1, 1, 0.85), sub=3)
		lumpy(b, 0.03, 18.0, x * 10)
		b.data.materials.append(LEAF)
		obs.append(b)
	for k in range(12):
		a = random.uniform(-1.4, 2.4); z = random.uniform(0.10, 0.36)
		be = G.sphere(n + '_berry', 0.026, (0.27 * math.cos(a), -0.25 * abs(math.sin(a)) - 0.02, z),
			seg=10, rings=6)
		be.data.materials.append(BER)
		obs.append(be)
	return obs


def p_shop_sign(n):
	M = E.mats_common(n)
	BOARD = mat(n + '_board', (0.62, 0.42, 0.24), (0.48, 0.31, 0.17), var_scale=7, var_amt=0.6,
		rough=0.6, macro=('grain', 22.0, 'X'), macro_amt=0.8, cavity=0.25, normal_strength=0.8,
		micro=('noise', 150.0), bump_strength=0.15, coat=0.3, height_scale=0.008)
	GOLD = mat(n + '_gold', (0.94, 0.74, 0.34), (1.0, 0.86, 0.50), var_scale=10, var_amt=0.3,
		rough=0.25, metallic=0.9, macro=('noise', 30.0), macro_amt=0.3, normal_strength=0.3,
		height_scale=0.002)
	obs = []
	post = G.cylinder(n + '_post', 0.06, 0.05, 1.9, (0, 0, 0.95), seg=12)
	post.data.materials.append(M['wood'])
	foot = G.cylinder(n + '_foot', 0.16, 0.13, 0.10, (0, 0, 0.05), seg=16)
	foot.data.materials.append(M['stone'])
	arm = G.box(n + '_arm', (0.06, 0.75, 0.06), (0, -0.34, 1.78))
	arm.data.materials.append(M['iron'])
	brace = G.box(n + '_brace', (0.03, 0.45, 0.03), (0, -0.18, 1.62), (40, 0, 0))
	brace.data.materials.append(M['iron'])
	obs += [post, foot, arm, brace]
	for y in (-0.52, -0.16):
		ch = G.cylinder(n + '_chain', 0.008, 0.008, 0.16, (0, y, 1.68), seg=6)
		ch.data.materials.append(M['iron'])
		obs.append(ch)
	# 판: YZ 평면 (카메라에서 비스듬히 보인다)
	bd = G.box(n + '_plate', (0.06, 0.62, 0.38), (0, -0.34, 1.40))
	G.bevel(bd, 0.03, 3)
	bd.data.materials.append(BOARD)
	obs.append(bd)
	# 문양: 솥 + 국자 (판 앞면 +X 쪽으로 돋을새김)
	pot = G.sphere(n + '_emb_pot', 1.0, (0.04, -0.34, 1.37), (0.025, 0.11, 0.08), seg=20, rings=10)
	pot.data.materials.append(GOLD)
	rim = G.box(n + '_emb_rim', (0.03, 0.25, 0.022), (0.045, -0.34, 1.45))
	rim.data.materials.append(GOLD)
	lad = G.box(n + '_emb_ladle', (0.025, 0.022, 0.20), (0.045, -0.26, 1.50), (-30, 0, 0))
	lad.data.materials.append(GOLD)
	for s in (1, -1):
		st = G.sphere(n + '_emb_steam', 0.022, (0.045, -0.34 + s * 0.04, 1.53 + 0.03 * (s + 1)),
			(0.8, 1.0, 1.4), seg=10, rings=6)
		st.data.materials.append(GOLD)
		obs.append(st)
	obs += [pot, rim, lad]
	return obs


PROPS = [
	('birch', p_birch), ('snowpine', p_snowpine), ('hut', p_hut), ('stump', p_stump),
	('frostbush', p_frostbush), ('shop_sign', p_shop_sign),
]


# =============================================================================
# 요리
# =============================================================================

def build_pie():
	"""리노의 첫 메뉴 — 편력의 파이. 테라코타 접시에 격자 크러스트, 틈으로 베리 조림과
	밤 멧돼지 고기가 보인다. 위에 미식핵 금빛 설탕 결정, 로즈마리."""
	M = E.mats_common('pie')
	GLAZE = mat('pie_dishglaze', (0.86, 0.47, 0.28), (0.94, 0.86, 0.70), var_scale=4,
		var_amt=0.0, rough=0.2, macro=('noise', 12.0, 3.0), macro_amt=0.3, cavity=0.05,
		normal_strength=0.3, coat=0.8, coat_rough=0.04, height_scale=0.004)
	CRUST = mat('pie_crust', (0.90, 0.64, 0.32), (0.70, 0.42, 0.18), var_scale=7, var_amt=0.9,
		rough=0.55, macro=('pebbles', 26.0), macro_amt=0.8, cavity=0.35, normal_strength=0.9,
		micro=('noise', 180.0, 4.0), bump_strength=0.2, coat=0.35, coat_rough=0.2,
		height_scale=0.006)
	FILL = mat('pie_fill', (0.62, 0.08, 0.14), (0.82, 0.20, 0.16), var_scale=12, var_amt=0.8,
		rough=0.12, macro=('pebbles', 30.0), macro_amt=1.0, cavity=0.3, normal_strength=0.8,
		sss=0.4, sss_radius=(0.8, 0.2, 0.1), coat=0.8, coat_rough=0.04, height_scale=0.008)
	MEAT = mat('pie_meat', (0.58, 0.34, 0.20), (0.44, 0.24, 0.13), var_scale=20, var_amt=0.7,
		rough=0.35, coat=0.4, macro=('grain', 60.0, 'X'), macro_amt=0.8, cavity=0.3,
		normal_strength=0.8, height_scale=0.005)
	SUGAR = G.simple_mat('pie_core', lin((1.0, 0.84, 0.40)), rough=0.1, coat=1.0,
		emission=(lin((1.0, 0.76, 0.30)), 1.6))
	HERB = mat('pie_herb', (0.25, 0.45, 0.16), (0.18, 0.34, 0.12), var_scale=20, var_amt=0.6,
		rough=0.4, sss=0.2, coat=0.3)
	BERRY = G.simple_mat('pie_berry', lin((0.72, 0.06, 0.12)), rough=0.15, coat=1.0)
	parts = []
	prof = [(0.0, 0.0), (0.24, 0.0), (0.27, 0.02), (0.32, 0.07), (0.345, 0.10), (0.35, 0.11),
		(0.335, 0.115), (0.32, 0.09), (0.27, 0.04), (0.0, 0.035)]
	plate = G.lathe('pie_plate', prof, seg=56, close_bottom=False)
	G.subsurf(plate, 1)
	plate.data.materials.append(GLAZE)
	parts.append(plate)
	fill = G.sphere('pie_filling', 1.0, (0, 0, 0.08), (0.30, 0.30, 0.05), seg=48, rings=14)
	G.deform(fill, lambda p: p + Vector((0, 0, 0.006 * math.sin(p.x * 50) * math.sin(p.y * 45))))
	fill.data.materials.append(FILL)
	parts.append(fill)
	for k in range(7):
		a = random.uniform(0, 2 * math.pi); r = random.uniform(0.05, 0.22)
		ch = G.box('pie_meat', (0.05, 0.045, 0.035), (r * math.cos(a), r * math.sin(a), 0.11),
			(random.uniform(-20, 20), random.uniform(-20, 20), random.uniform(0, 90)))
		G.bevel(ch, 0.01, 2)
		ch.data.materials.append(MEAT)
		parts.append(ch)
	# 테두리 크러스트 (꼬은 띠)
	rim = G.torus('pie_rim', 0.30, 0.035, (0, 0, 0.12), seg=64, ring=12)
	G.deform(rim, lambda p: p + Vector((0, 0, 0.008 * math.sin(math.atan2(p.y, p.x) * 22))))
	rim.data.materials.append(CRUST)
	parts.append(rim)
	# 격자
	for k in range(5):
		o = -0.20 + k * 0.10
		L = 2.0 * math.sqrt(max(0.0, 0.30 ** 2 - o * o))
		for rot in (0, 90):
			if rot == 0:
				st = G.box('pie_lat', (L, 0.045, 0.018), (0, o, 0.135 + (k % 2) * 0.006))
			else:
				st = G.box('pie_lat', (0.045, L, 0.018), (o, 0, 0.140 - (k % 2) * 0.006))
			G.bevel(st, 0.008, 2)
			G.deform(st, lambda p: p + Vector((0, 0, 0.012 * math.cos(p.x * 6) * math.cos(p.y * 6))))
			st.data.materials.append(CRUST)
			parts.append(st)
	# 위 장식: 베리 몇 알, 미식핵 결정, 로즈마리
	for k in range(6):
		a = k * 1.05 + 0.3
		be = G.sphere('pie_berry', 0.024, (0.12 * math.cos(a), 0.12 * math.sin(a), 0.165),
			seg=12, rings=8)
		be.data.materials.append(BERRY)
		parts.append(be)
	for k in range(5):
		cr = G.ico('pie_core', 0.022, (random.uniform(-0.08, 0.08), random.uniform(-0.08, 0.08),
			0.17), (1.0, 1.0, 0.8), sub=1)
		cr.data.materials.append(SUGAR)
		parts.append(cr)
	rs = G.cylinder('pie_rosemary', 0.006, 0.004, 0.2, (-0.05, 0.12, 0.17), (90, 0, -30), seg=6)
	rs.data.materials.append(M['wood'])
	parts.append(rs)
	for k in range(9):
		t = -0.08 + k * 0.02
		for s in (1, -1):
			nd = G.sphere('pie_needle', 0.013, (-0.05 + t * math.cos(math.radians(-30)),
				0.12 + t * math.sin(math.radians(-30)), 0.175), (0.25, 1.0, 0.18),
				(0, s * 40, -30 + s * 30), seg=6, rings=4)
			nd.data.materials.append(HERB)
			parts.append(nd)
	# 잘라 낸 한 조각: 접시 앞에 단면이 보이게
	wedge = G.cylinder('pie_slice', 0.16, 0.16, 0.08, (0.36, -0.30, 0.04), seg=3)
	wedge.rotation_euler = (0, 0, math.radians(15))
	G.bake_transform(wedge)
	G.bevel(wedge, 0.01, 2)
	wedge.data.materials.append(CRUST)
	sl_f = G.cylinder('pie_slice_fill', 0.13, 0.13, 0.05, (0.37, -0.31, 0.045), seg=3)
	sl_f.rotation_euler = (0, 0, math.radians(15))
	G.bake_transform(sl_f)
	sl_f.data.materials.append(FILL)
	parts += [wedge, sl_f]
	return G.join(parts, 'DishFirst')


def build_soup():
	"""어머니의 맛 — 황혼꿀새 수프. 흰 자기 그릇, 맑은 금빛 국물, 위에 벌집 모양 크리스프와
	빛나는 꿀 방울. 아름답지만 그릇 하나뿐인, 조용한 요리."""
	PORC = mat('soup_porcelain', (0.96, 0.95, 0.92), (0.90, 0.90, 0.88), var_scale=4,
		var_amt=0.2, rough=0.12, coat=0.9, coat_rough=0.03, macro=('noise', 10.0), macro_amt=0.2,
		normal_strength=0.2, height_scale=0.002)
	BROTH = mat('soup_broth', (0.98, 0.70, 0.22), (1.0, 0.82, 0.40), var_scale=5, var_amt=0.5,
		rough=0.05, macro=('noise', 8.0, 2.0), macro_amt=0.3, normal_strength=0.2, sss=0.6,
		sss_radius=(1.0, 0.6, 0.2), coat=1.0, coat_rough=0.02,
		emission=(lin((1.0, 0.66, 0.24)), 0.35), height_scale=0.002)
	COMB = mat('soup_comb', (1.0, 0.80, 0.34), (0.90, 0.62, 0.22), var_scale=6, var_amt=0.5,
		rough=0.3, macro=('cells', 22.0, 6.0), macro_amt=1.0, cavity=0.5, normal_strength=1.2,
		coat=0.6, sss=0.4, sss_radius=(1.0, 0.6, 0.2), height_scale=0.006)
	DROP = G.simple_mat('soup_drop', lin((1.0, 0.80, 0.36)), rough=0.05, coat=1.0,
		emission=(lin((1.0, 0.72, 0.30)), 2.5))
	LILAC = G.simple_mat('soup_petal', lin((0.70, 0.56, 0.86)), rough=0.4, sss=0.3)
	parts = []
	prof = [(0.0, 0.0), (0.10, 0.0), (0.11, 0.02), (0.16, 0.05), (0.23, 0.11), (0.27, 0.16),
		(0.285, 0.18), (0.275, 0.185), (0.26, 0.16), (0.21, 0.10), (0.0, 0.08)]
	bowl = G.lathe('soup_bowl', prof, seg=64, close_bottom=False)
	G.subsurf(bowl, 1)
	bowl.data.materials.append(PORC)
	plate = G.lathe('soup_saucer', [(0.0, 0.0), (0.34, 0.0), (0.38, 0.02), (0.385, 0.03),
		(0.37, 0.03), (0.0, 0.012)], seg=64, close_bottom=False)
	G.subsurf(plate, 1)
	plate.data.materials.append(PORC)
	broth = G.sphere('soup_broth', 1.0, (0, 0, 0.15), (0.255, 0.255, 0.012), seg=48, rings=10)
	broth.data.materials.append(BROTH)
	parts += [plate, bowl, broth]
	comb = G.cylinder('soup_combcrisp', 0.075, 0.075, 0.02, (0.02, 0.0, 0.17), seg=6)
	G.bevel(comb, 0.006, 2)
	comb.data.materials.append(COMB)
	parts.append(comb)
	for k in range(7):
		a = k * 0.9 + 0.4; r = 0.15 + 0.03 * (k % 2)
		d = G.sphere('soup_drop', 0.013 + 0.005 * (k % 3), (r * math.cos(a), r * math.sin(a), 0.158),
			(1.0, 1.0, 0.6), seg=12, rings=6)
		d.data.materials.append(DROP)
		parts.append(d)
	for k in range(3):
		p = G.sphere('soup_petal', 0.022, (-0.08 + k * 0.03, 0.08 - k * 0.02, 0.165),
			(1.0, 0.6, 0.2), (0, 0, k * 50), seg=10, rings=5)
		p.data.materials.append(LILAC)
		parts.append(p)
	return G.join(parts, 'DishMemory')


def closeup(out_dir, name, dist=1.75, loc=(0.04, -1.30, 1.18), samples=200):
	s = bpy.context.scene
	old = s.cycles.samples
	s.cycles.samples = samples
	cd = bpy.data.cameras.new('Close_' + name)
	cam = bpy.data.objects.new('CloseCam_' + name, cd)
	G.link(cam)
	cd.lens = 60
	cd.dof.use_dof = True
	cd.dof.aperture_fstop = 3.5
	cd.dof.focus_distance = dist
	cam.location = loc
	cam.rotation_euler = (math.radians(47), 0, 0)
	s.camera = cam
	s.render.resolution_x = 512
	s.render.resolution_y = 512
	G.render_sprite(out_dir, name)
	s.cycles.samples = old


# =============================================================================
# 실행
# =============================================================================
DISHES = ['dish_first', 'dish_memory']
names = ONLY or ([p[0] for p in PROPS] + DISHES)
props = [p for p in PROPS if p[0] in names]

out_dir = G.ensure_dir(os.path.join(G.ROOT, 'renders', 'finale'))
meta_path = os.path.join(out_dir, 'meta.json')
meta = json.load(open(meta_path)) if (ONLY and os.path.exists(meta_path)) else \
	dict(asset='finale', scale=G.SCALE, statics=[])


def put(name, canvas, pivot, **extra):
	meta['statics'] = [s for s in meta['statics'] if s['name'] != name]
	d = dict(name=name, canvas=list(canvas), pivot=list(pivot))
	d.update(extra)
	meta['statics'].append(d)


built = []
for name, fn in props:
	ob = G.join(fn(name), name)
	built.append((name, ob))

if STAGE == 'model':
	extra = []
	if 'dish_first' in names:
		extra.append(('dish_first', build_pie()))
	if 'dish_memory' in names:
		extra.append(('dish_memory', build_soup()))
	for i, (name, ob) in enumerate(built + extra):
		ob.location = (i * 1.25, i * 1.25, 0)
	G.iso_camera(1500, 520, 90, 400, scale=1.6)
	G.render_sprite(os.path.join(G.ROOT, 'preview'), 'finale_model')
	sys.exit(0)

for name, ob in built:
	ob.location = (0, 0, 0)
	G.smart_uv(ob, margin=0.004)
	G.bake_asset_textures(ob, name, res=1024 if name == 'hut' else 512)

for name, ob in built:
	for _, o in built:
		o.hide_render = (o is not ob)
	canvas, pivot = G.auto_canvas([ob])
	G.iso_camera(canvas[0], canvas[1], pivot[0], pivot[1])
	bpy.context.scene.frame_set(1)
	G.render_sprite(out_dir, name)
	put(name, canvas, pivot)
	print('[finale]', name, canvas, pivot)
for _, o in built:
	o.hide_render = True

for dn, builder in (('dish_first', build_pie), ('dish_memory', build_soup)):
	if dn not in names:
		continue
	ob = builder()
	G.smart_uv(ob, margin=0.004)
	G.bake_asset_textures(ob, dn, res=1024)
	ob.hide_render = False
	if dn == 'dish_first':
		canvas, pivot = G.auto_canvas([ob])
		G.iso_camera(canvas[0], canvas[1], pivot[0], pivot[1])
		bpy.context.scene.frame_set(1)
		G.render_sprite(out_dir, 'dish_first_icon')
		put('dish_first_icon', canvas, pivot)
	closeup(out_dir, dn + '_closeup')
	put(dn + '_closeup', (512, 512), (256, 256), ui=True)
	ob.hide_render = True
	print('[finale]', dn)

G.write_sprite_meta(out_dir, meta)
if not ONLY:
	for o in bpy.data.objects:
		o.hide_render = False
	for i, (name, ob) in enumerate(built):
		ob.location = ((i % 4) * 2.4, -(i // 4) * 2.4, 0)
	G.save_blend('finale')
print('[finale] done')
