// 등장인물 그리기 (Cast.h)

#include "stdafx.h"
#include "Cast.h"

#include <cmath>
#include <cstdio>

#include "Renderer.h"
#include "SpriteAtlas.h"

namespace Cast
{

static const float PI_F = 3.14159265f;

// 튜토리얼 Game.cpp 의 상수와 같다. 씬마다 크기가 다르면 같은 사람으로 안 보인다
static const float VILLAGER_CLOTH_GAIN = 1.12f;

static const char* const HAT_IDS[HAT_COUNT] =
{
	"", "official", "cloak", "hunter", "traveler", "merchant", "noble", "pilgrim"
};

static bool g_Loaded;
static int  g_RinoIdle = -1, g_RinoWalk = -1, g_RinoGrat = -1;
static int  g_LadleIdle = -1, g_LadleWalk = -1;
static int  g_TartuIdle = -1, g_TartuWalk = -1, g_TartuSniff = -1;
static int  g_VilIdle = -1, g_VilWalk = -1, g_ClothIdle = -1, g_ClothWalk = -1;
static int  g_Hat[HAT_COUNT];

void Load()
{
	g_Loaded = false;
	if (!SharedSpritesReady()) return;
	SpriteAtlas& s = SharedSprites();
	g_RinoIdle   = s.FindAnim("rino.idle");
	g_RinoWalk   = s.FindAnim("rino.walk");
	g_RinoGrat   = s.FindAnim("rino.gratitude");
	g_LadleIdle  = s.FindAnim("rino_ladle.idle");
	g_LadleWalk  = s.FindAnim("rino_ladle.walk");
	g_TartuIdle  = s.FindAnim("tartu.idle");
	g_TartuWalk  = s.FindAnim("tartu.walk");
	g_TartuSniff = s.FindAnim("tartu.sniff");
	g_VilIdle    = s.FindAnim("villager.idle");
	g_VilWalk    = s.FindAnim("villager.walk");
	g_ClothIdle  = s.FindAnim("villager_cloth.idle");
	g_ClothWalk  = s.FindAnim("villager_cloth.walk");
	char nm[64];
	g_Hat[0] = -1;
	for (int k = 1; k < HAT_COUNT; ++k)
	{
		snprintf(nm, sizeof(nm), "villager_hat.%s", HAT_IDS[k]);
		g_Hat[k] = s.FindAnim(nm);
	}
	g_Loaded = g_RinoIdle >= 0 && g_RinoWalk >= 0 && g_TartuIdle >= 0 && g_VilIdle >= 0 &&
		g_VilWalk >= 0 && g_ClothIdle >= 0 && g_ClothWalk >= 0;
}

bool Ready()
{
	return g_Loaded && SharedSpritesReady();
}

int Anim(const char* name)
{
	return SharedSpritesReady() ? SharedSprites().FindAnim(name) : -1;
}

int Sprite(const char* name)
{
	return SharedSpritesReady() ? SharedSprites().FindSprite(name) : -1;
}

// 걷기 위상 -> 프레임. 발이 땅을 미끄러지지 않게 위상 한 바퀴 = 애니메이션 한 주기
static int WalkFrame(int anim, float phase)
{
	const SpriteAnim& a = SharedSprites().Anim(anim);
	float c = phase / (2.0f * PI_F);
	int k = (int)floorf((c - floorf(c)) * a.frames);
	if (k < 0) k = 0;
	if (k >= a.frames) k = a.frames - 1;
	return k;
}

float DrawRino(Renderer* r, float sx, float sy, float faceX, float faceY,
	bool walking, float walkPhase, float t, float scale, bool ladle)
{
	if (!Ready()) return sy - 80.0f * scale;
	SpriteAtlas& s = SharedSprites();
	int idle = (ladle && g_LadleIdle >= 0) ? g_LadleIdle : g_RinoIdle;
	int walk = (ladle && g_LadleWalk >= 0) ? g_LadleWalk : g_RinoWalk;

	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(faceX, faceY, &flip);
	r->DrawShadow(sx, sy, 32.0f * scale / 0.9f, 14.0f * scale / 0.9f, 0.34f, 0.22f);
	const SpriteFrame& f = walking ? s.AnimFrameIndex(walk, dir, WalkFrame(walk, walkPhase))
		: s.AnimFrameAt(idle, dir, t);
	DrawSpriteFrame(r, f, sx, sy, scale, flip, Col(1.0f, 1.0f, 1.0f));
	return sy + f.oy * scale;
}

float DrawRinoGratitude(Renderer* r, float sx, float sy, float faceX, float faceY,
	float t, float scale)
{
	if (!Ready()) return sy - 80.0f * scale;
	if (g_RinoGrat < 0) return DrawRino(r, sx, sy, faceX, faceY, false, 0.0f, t, scale, false);
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(faceX, faceY, &flip);
	r->DrawShadow(sx, sy, 32.0f * scale / 0.9f, 14.0f * scale / 0.9f, 0.34f, 0.22f);
	const SpriteFrame& f = SharedSprites().AnimFrameAt(g_RinoGrat, dir, t);
	DrawSpriteFrame(r, f, sx, sy, scale, flip, Col(1.0f, 1.0f, 1.0f));
	return sy + f.oy * scale;
}

void DrawTartu(Renderer* r, float sx, float sy, float dirX, float dirY,
	bool moving, bool sniff, float t, float scale)
{
	if (!Ready()) return;
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(dirX, dirY, &flip);
	r->DrawShadow(sx, sy, 24.0f * scale, 10.0f * scale, 0.30f, 0.24f);
	int anim = moving ? g_TartuWalk : ((sniff && g_TartuSniff >= 0) ? g_TartuSniff : g_TartuIdle);
	if (anim < 0) anim = g_TartuIdle;
	DrawSpriteFrame(r, SharedSprites().AnimFrameAt(anim, dir, t), sx, sy, scale, flip,
		Col(1.0f, 1.0f, 1.0f));
}

static float Gain(float c)
{
	c *= VILLAGER_CLOTH_GAIN;
	return c > 1.0f ? 1.0f : c;
}

float DrawVillager(Renderer* r, float sx, float sy, float faceX, float faceY,
	bool walking, float walkPhase, float t, const Col& cloth, int hat, float scale)
{
	if (!Ready()) return sy - 80.0f * scale;
	SpriteAtlas& s = SharedSprites();
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(faceX, faceY, &flip);
	r->DrawShadow(sx, sy, 30.0f * scale / 0.9f, 14.0f * scale / 0.9f, 0.34f, 0.22f);

	int body = walking ? g_VilWalk : g_VilIdle;
	int clothAnim = walking ? g_ClothWalk : g_ClothIdle;
	int k;
	if (walking) k = WalkFrame(body, walkPhase);
	else
	{
		const SpriteAnim& an = s.Anim(body);
		k = ((int)floorf(t * an.fps)) % an.frames;
		if (k < 0) k = 0;
	}
	const SpriteFrame& fb = s.AnimFrameIndex(body, dir, k);
	DrawSpriteFrame(r, fb, sx, sy, scale, flip, Col(1.0f, 1.0f, 1.0f));
	DrawSpriteFrame(r, s.AnimFrameIndex(clothAnim, dir, k), sx, sy, scale, flip,
		Col(Gain(cloth.r), Gain(cloth.g), Gain(cloth.b)));
	float top = sy + fb.oy * scale;

	int ha = (hat > 0 && hat < HAT_COUNT) ? g_Hat[hat] : -1;
	if (ha >= 0)
	{
		// 모자는 기본 자세로 한 장만 구웠다. 이 프레임의 머리가 움직인 만큼 옮긴다
		const SpriteFrame& fh = s.AnimFrameIndex(ha, dir, 0);
		float dx = (fb.ax - fh.ax) * scale;
		float dy = (fb.ay - fh.ay) * scale;
		if (flip) dx = -dx;
		DrawSpriteFrame(r, fh, sx + dx, sy + dy, scale, flip, Col(1.0f, 1.0f, 1.0f));
		float ht = sy + dy + fh.oy * scale;
		if (ht < top) top = ht;
	}
	return top;
}

void DrawAnimAt(Renderer* r, int anim, float sx, float sy, float dirX, float dirY,
	float t, float scale, const Col& tint)
{
	if (anim < 0 || !SharedSpritesReady()) return;
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(dirX, dirY, &flip);
	if (SharedSprites().Anim(anim).dirs < 5) { dir = 0; flip = false; }
	DrawSpriteFrame(r, SharedSprites().AnimFrameAt(anim, dir, t), sx, sy, scale, flip, tint);
}

void DrawHearth(Renderer* r, float sx, float sy, float t, float scale, float heat, bool steam)
{
	static int hearth = -2, cauldron = -2;
	if (hearth == -2 || cauldron == -2)
	{
		hearth = Sprite("pot_hearth");
		cauldron = Sprite("pot_cauldron");
	}
	const float k = scale;
	r->DrawShadow(sx + 3.0f * k, sy + 3.0f * k, 58.0f * k, 26.0f * k, 0.30f, 0.24f);
	if (hearth >= 0) DrawStatic(r, hearth, sx, sy, k, false, Col(1.0f, 1.0f, 1.0f));
	r->DrawEllipse(sx, sy - 6.0f * k, 54.0f * k, 26.0f * k,
		Fade(Col(1.0f, 0.66f, 0.30f), 0.16f + sinf(t * 6.1f) * 0.04f * heat));
	r->DrawFlame(sx, sy - 13.0f * k, 26.0f * k, 30.0f * k, t, 0.6f + 0.4f * heat, 1.0f);
	if (cauldron >= 0) DrawStatic(r, cauldron, sx, sy, k, false, Col(1.0f, 1.0f, 1.0f));
	if (steam) DrawSteam(r, sx, sy - 36.0f * k, t, 22.0f * k, 62.0f * k, 0.34f);
}

void DrawSteam(Renderer* r, float sx, float sy, float t, float width, float rise, float alpha)
{
	for (int i = 0; i < 5; ++i)
	{
		float u = t * 0.75f + i * 0.62f;
		float up = u - floorf(u);
		float a = (1.0f - up) * alpha;
		float wob = sinf(u * 3.2f + i) * width * 0.4f;
		r->DrawEllipse(sx + wob, sy - up * rise,
			width * (0.7f + up), width * (0.62f + up * 0.9f),
			Fade(Col(1.0f, 0.97f, 0.90f), a));
	}
}

void DrawStatic(Renderer* r, int sprite, float sx, float sy, float scale, bool flip,
	const Col& tint)
{
	if (sprite < 0 || !SharedSpritesReady()) return;
	DrawSpriteFrame(r, SharedSprites().Frame(sprite), sx, sy, scale, flip, tint);
}

} // namespace Cast
