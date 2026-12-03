# -----------------------------------------------------------------------------
# honeybird.py — 황혼꿀새 (포획 등급 9, 미식 등급 별 셋, 3막의 "마지막 한 마리")
#
# 리노가 찾는 맛의 핵심 재료. 상단의 남획으로 북부 숲 호숫가에 한 마리만 남았다.
# 현실의 새를 닮지 않게: 몸은 꿀 한 방울처럼 둥글고 아래로 무겁다. 등은 해 질
# 녘 보랏빛, 배는 호박색 꿀빛. 머리에 벌집 육각 볏, 꼬리는 끝이 빛나는 긴 깃 셋.
# 볏과 꼬리 끝은 블룸 임계값 위로 발광시킨다 — 어두운 숲에서 먼저 눈에 띈다.
#
# 애니메이션
#   idle    숨쉬기, 볏과 꼬리가 느리게 흔들림
#   fly     날갯짓 루프. 몸은 0.35 BU 떠 있다 (엔진이 위로 더 띄워 날려 보낸다)
#   caught  빙글 돌며 작아지고 빛이 되어 사라짐 (잡는 엔딩)
# -----------------------------------------------------------------------------
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
import ggcommon as G
from ggcommon import mball, mell, mcap, lin

STAGE = os.environ.get('GG_STAGE', 'all')

G.reset(samples=40)
G.light_rig()
G.MATTE = 1.0

CZ = 0.30          # 몸 중심 높이
FLY_UP = 0.35      # 날 때 몸이 뜨는 높이

BODY = G.proc_mat('honeybird_body', lin((0.95, 0.62, 0.20)), lin((0.99, 0.80, 0.36)),
	var_scale=3.0, var_amt=0.5, rough=0.30, rough_var=0.08,
	macro=('noise', 10.0, 3.0, 0.45), macro_amt=0.5, cavity=0.10, normal_strength=0.45,
	micro=('noise', 220.0, 3.0), bump_strength=0.08,
	sss=0.45, sss_radius=(0.9, 0.5, 0.15), coat=0.6, coat_rough=0.06,
	top=(CZ + 0.04, CZ + 0.24, lin((0.42, 0.30, 0.56))), height_scale=0.006)
WING = G.proc_mat('honeybird_wing', lin((0.46, 0.33, 0.60)), lin((0.86, 0.56, 0.30)),
	var_scale=8.0, var_amt=0.7, rough=0.55, macro=('wave', 34.0, 3.0, 'X'), macro_amt=0.8,
	cavity=0.3, normal_strength=0.9, micro=('noise', 180.0), bump_strength=0.12, sheen=0.4,
	height_scale=0.006)
CREST = G.proc_mat('honeybird_crest', lin((1.0, 0.78, 0.26)), lin((1.0, 0.90, 0.52)),
	var_scale=6.0, var_amt=0.4, rough=0.20, macro=('cells', 26.0, 6.0), macro_amt=1.0,
	cavity=0.45, normal_strength=1.0, sss=0.5, sss_radius=(1.0, 0.6, 0.2), coat=0.7,
	emission=(lin((1.0, 0.72, 0.30)), 0.55), height_scale=0.004)
TAIL = G.proc_mat('honeybird_tail', lin((0.46, 0.32, 0.60)), lin((0.52, 0.36, 0.64)),
	var_scale=2.0, var_amt=0.3, rough=0.4, macro=('wave', 60.0, 2.0, 'Y'), macro_amt=0.6,
	cavity=0.2, normal_strength=0.6, sheen=0.5,
	top=(CZ + 0.08, CZ + 0.20, lin((1.0, 0.80, 0.34))),
	emission=(lin((1.0, 0.66, 0.24)), 0.35), height_scale=0.004)
BEAK = G.proc_mat('honeybird_beak', lin((0.36, 0.22, 0.20)), lin((0.52, 0.34, 0.26)),
	var_scale=10, var_amt=0.4, rough=0.35, coat=0.5, macro=('noise', 40.0), macro_amt=0.3,
	normal_strength=0.3, height_scale=0.002)
EYE = G.simple_mat('honeybird_eye', lin((0.10, 0.06, 0.10)), rough=0.1, coat=1.0)
SHINE = G.simple_mat('honeybird_shine', (1, 1, 1), rough=0.2, emission=((1, 1, 1), 2.5))
BLUSH = G.simple_mat('honeybird_blush', lin((1.0, 0.56, 0.48)), rough=0.4)

# ---- 몸: 꿀방울. 아래가 무겁고 위로 갈수록 좁아진다 ----
body = G.metaball('honeybird_body', [
	mell((0, 0.02, CZ - 0.02), (0.20, 0.21, 0.17)),
	mell((0, -0.04, CZ + 0.12), (0.14, 0.14, 0.13)),       # 머리
	mell((0, 0.14, CZ + 0.02), (0.10, 0.12, 0.09)),        # 엉덩이 (꼬리 뿌리)
], resolution=0.010)
body.data.materials.append(BODY)

# ---- 볏: 육각 기둥 다섯을 부채꼴로 ----
crest = []
for k in range(5):
	a = math.radians(-36 + k * 18)
	h = 0.11 + 0.05 * (1.0 - abs(k - 2) / 2.0)
	c = G.cylinder('hb_crest', 0.042, 0.032, h * 1.3, (0, 0, 0), seg=6)
	G.bevel(c, 0.006, 2)
	c.rotation_euler = (math.radians(-18), a, 0)
	c.location = (math.sin(a) * 0.05, -0.02, CZ + 0.24 + h * 0.45)
	G.bake_transform(c)
	c.data.materials.append(CREST)
	crest.append(c)

# ---- 꼬리: 긴 깃 셋, 끝이 동그랗게 부푼다 ----
tail = []
for k, ang in enumerate((-30, 0, 30)):
	f = G.metaball('hb_tail', [
		mcap((0, 0.16, CZ + 0.02), (0, 0.30, CZ + 0.09), 0.026),
		mcap((0, 0.30, CZ + 0.09), (0, 0.50, CZ + 0.19), 0.036),
	], resolution=0.007)
	f.rotation_euler = (0, 0, math.radians(ang))
	f.location = (0, 0, 0)
	G.bake_transform(f)
	f.data.materials.append(TAIL)
	tail.append(f)

# ---- 날개: 납작한 물방울 둘 ----
wings = []
for s in (1, -1):
	w = G.metaball('hb_wing', [
		mell((s * 0.19, 0.04, CZ + 0.04), (0.05, 0.12, 0.10)),
		mell((s * 0.22, 0.10, CZ + 0.00), (0.035, 0.09, 0.06)),
	], resolution=0.007)
	w.data.materials.append(WING)
	wings.append(w)

# ---- 부리·발 ----
beak = G.sphere('hb_beak', 1.0, (0, -0.19, CZ + 0.10), (0.032, 0.05, 0.026), seg=16, rings=8)
G.deform(beak, lambda p: Vector((p.x * (1.0 - 0.5 * max(0.0, -(p.y + 0.19) / 0.05)), p.y, p.z)))
beak.data.materials.append(BEAK)
feet = G.metaball('hb_feet', [
	mcap((0.06, 0.0, CZ - 0.16), (0.07, -0.02, 0.03), 0.016),
	mcap((-0.06, 0.0, CZ - 0.16), (-0.07, -0.02, 0.03), 0.016),
	mell((0.07, -0.05, 0.018), (0.03, 0.045, 0.016)),
	mell((-0.07, -0.05, 0.018), (0.03, 0.045, 0.016)),
], resolution=0.006)
feet.data.materials.append(BEAK)

# ---- 얼굴 ----
face = []


def stick(name, mat, x, z, size, push):
	p, n = G.raycast_place(body, (x, -1.0, z), (0, 1, 0), push)
	ob = G.sphere(name, 1.0, (0, 0, 0), size, seg=18, rings=9)
	ob.rotation_mode = 'QUATERNION'
	ob.rotation_quaternion = Vector((0, -1, 0)).rotation_difference(n)
	ob.location = p
	G.bake_transform(ob)
	ob.data.materials.append(mat)
	face.append(ob)


for s in (1, -1):
	stick('hb_eye', EYE, 0.065 * s, CZ + 0.15, (0.026, 0.012, 0.034), 0.0)
	stick('hb_shine', SHINE, 0.058 * s, CZ + 0.165, (0.009, 0.004, 0.010), 0.010)
	stick('hb_blush', BLUSH, 0.10 * s, CZ + 0.09, (0.024, 0.006, 0.013), 0.0)

if STAGE == 'model':
	G.iso_camera(420, 420, 210, 340, scale=6)
	G.render_sprite(os.path.join(G.ROOT, 'preview', 'hb_model'), 'iso')
	sys.exit(0)

# ---- 리그 ----
# (name, head, tail, parent, deform, roll, connect)
bones = [
	('root', (0, 0, 0), (0, 0.15, 0), None, False, 0, False),
	('body', (0, 0, CZ - 0.18), (0, 0, CZ + 0.05), 'root', True, 0, False),
	('head', (0, -0.03, CZ + 0.05), (0, -0.03, CZ + 0.24), 'body', True, 0, False),
	('crest', (0, -0.02, CZ + 0.22), (0, -0.02, CZ + 0.36), 'head', True, 0, False),
	('tail', (0, 0.14, CZ + 0.02), (0, 0.48, CZ + 0.17), 'body', True, 0, False),
	('wing.L', (0.15, 0.02, CZ + 0.10), (0.24, 0.10, CZ - 0.04), 'body', True, 0, False),
	('wing.R', (-0.15, 0.02, CZ + 0.10), (-0.24, 0.10, CZ - 0.04), 'body', True, 0, False),
	('foot.L', (0.065, 0.0, CZ - 0.16), (0.07, -0.03, 0.0), 'root', True, 0, False),
	('foot.R', (-0.065, 0.0, CZ - 0.16), (-0.07, -0.03, 0.0), 'root', True, 0, False),
]
arm = G.make_armature('Honeybird_Rig', bones)
G.skin(body, arm, ['body', 'head', 'tail'], power=6)
G.skin(beak, arm, only='head')
for o in crest:
	G.skin(o, arm, only='crest')
for o in tail:
	G.skin(o, arm, only='tail')
G.skin(wings[0], arm, only='wing.L')
G.skin(wings[1], arm, only='wing.R')
G.skin(feet, arm, ['foot.L', 'foot.R'], power=8, side_split=True)
for f in face:
	G.skin(f, arm, only='head')

hb = G.join([body, beak, feet] + crest + tail + wings, 'Honeybird')
fc = G.join(face, 'Honeybird_Face')
G.bind(hb, arm)
G.bind(fc, arm)

# ---- 애니메이션 ----
TAU = 2 * math.pi
sin, cos = math.sin, math.cos

# 날개 뼈는 바깥 아래로 뻗어 있다. 뼈 로컬 Z 축 회전이 몸 앞뒤 축에 가까워
# 위아래로 퍼덕이는 동작이 된다 (부호는 좌우 반대).
IDLE = G.anim_fn(arm, 'honeybird_idle', 1, 25, 1, {
	'body': lambda t: dict(scale=(1 + 0.025 * sin(t * TAU), 1 + 0.025 * sin(t * TAU),
		1 - 0.03 * sin(t * TAU))),
	'head': lambda t: dict(rot=(5 * sin(t * TAU), 0, 8 * sin(t * TAU * 0.5 + 0.3))),
	'crest': lambda t: dict(rot=(6 * sin(t * TAU + 0.8), 0, 5 * cos(t * TAU))),
	'tail': lambda t: dict(rot=(4 * sin(t * TAU + 1.4), 0, 9 * sin(t * TAU + 0.2))),
	'wing.L': lambda t: dict(rot=(0, 0, 4 * sin(t * TAU))),
	'wing.R': lambda t: dict(rot=(0, 0, -4 * sin(t * TAU))),
})


def flap(t):
	return sin(t * TAU)


FLY = G.anim_fn(arm, 'honeybird_fly', 31, 47, 1, {
	'root': lambda t: dict(loc=(0, 0, 0)),
	'body': lambda t: dict(loc=(0, FLY_UP + 0.03 * sin(t * TAU + 1.2), 0),
		rot=(-10 + 4 * sin(t * TAU), 0, 0)),
	'head': lambda t: dict(rot=(8 + 3 * sin(t * TAU + 0.5), 0, 0)),
	'crest': lambda t: dict(rot=(-14 * sin(t * TAU + 0.9), 0, 0)),
	'tail': lambda t: dict(rot=(-18 + 10 * sin(t * TAU + 1.6), 0, 0)),
	'wing.L': lambda t: dict(rot=(0, 0, 70 * flap(t) + 20), scale=(1.0, 1.25, 1.0)),
	'wing.R': lambda t: dict(rot=(0, 0, -70 * flap(t) - 20), scale=(1.0, 1.25, 1.0)),
	'foot.L': lambda t: dict(loc=(0, -FLY_UP, 0), rot=(-40, 0, 0)),
	'foot.R': lambda t: dict(loc=(0, -FLY_UP, 0), rot=(-40, 0, 0)),
})


def caught_body(t):
	e = t * t * (3 - 2 * t)
	sc = 1.0 - 0.75 * e
	return dict(loc=(0, 0.12 * e, 0), rot=(0, 720 * e, 0), scale=(sc, sc, sc))


CAUGHT = G.anim_fn(arm, 'honeybird_caught', 101, 125, 1, {
	'body': caught_body,
	'wing.L': lambda t: dict(rot=(0, 0, 40 * t)),
	'wing.R': lambda t: dict(rot=(0, 0, -40 * t)),
	'foot.L': lambda t: dict(scale=(max(0.01, 1 - t * 1.3),) * 3),
	'foot.R': lambda t: dict(scale=(max(0.01, 1 - t * 1.3),) * 3),
})

arm.animation_data.action = None
G.reset_pose(arm)
bpy.context.view_layer.update()

G.smart_uv(hb, margin=0.004)
G.bake_asset_textures(hb, 'honeybird', res=512)

# ---- 포획 발광 (101~125 구간만) ----
for nm in ('honeybird_body', 'honeybird_wing', 'honeybird_tail', 'honeybird_crest'):
	m = bpy.data.materials[nm]
	b = m.node_tree.nodes.get('BSDF') or m.node_tree.nodes.get('Principled BSDF')
	base = b.inputs['Emission Strength'].default_value
	b.inputs['Emission Color'].default_value = (1.0, 0.86, 0.55, 1.0)
	for f, v in ((1, base), (100, base), (101, base), (107, 0.6), (114, 1.6), (119, 4.0),
			(125, 9.0)):
		b.inputs['Emission Strength'].default_value = v
		b.inputs['Emission Strength'].keyframe_insert('default_value', frame=f)

# 3배로 굽는다 (타르투처럼). 엔진이 1.5배 안팎으로 크게 그려도 흐려지지 않게
HB_SCALE = 3
CANVAS = (360, 450)
PIVOT = (180, 375)

if STAGE == 'anim':
	G.iso_camera(CANVAS[0], CANVAS[1], PIVOT[0], PIVOT[1], scale=HB_SCALE)
	for act, frames in ((IDLE, (1, 13)), (FLY, (31, 35, 39, 43)), (CAUGHT, (101, 113, 124))):
		G.use_action(arm, act)
		for f in frames:
			bpy.context.scene.frame_set(f)
			G.render_sprite(os.path.join(G.ROOT, 'preview', 'hb_anim'), '%s_%03d' % (act.name, f))
	sys.exit(0)

anims = [
	('idle', IDLE, [1, 5, 9, 13, 17, 21], 6, 1),
	('fly', FLY, [31, 33, 35, 37, 39, 41, 43, 45], 14, 1),
	('caught', CAUGHT, [101, 104, 107, 110, 113, 116, 119, 122], 10, 0),
]
G.use_action(arm, IDLE)
G.render_character(arm, arm, 'honeybird', CANVAS, PIVOT, anims, scale=HB_SCALE)
arm.animation_data.action = IDLE
bpy.context.scene.frame_set(1)
G.save_blend('honeybird')
print('[honeybird] done')
