// 3막 북부 숲과 엔딩 (Finale.h). 화면에 보이는 한글이 많아 UTF-8 BOM.

#include "stdafx.h"
#include "Finale.h"

#include <vector>
#include <cmath>
#include <cstdio>
#include <cwchar>

#include "Renderer.h"
#include "Actor.h"
#include "SceneGraph.h"
#include "Cast.h"
#include "SpriteAtlas.h"
#include "Story.h"
#include "World.h"
#include "Profiler.h"

namespace Finale
{

// -----------------------------------------------------------------------------
// 설정
// -----------------------------------------------------------------------------

static const float TILE_W = 72.0f;
static const float TILE_H = 36.0f;
static const float PI_F = 3.14159265f;

// 공터: 월드 원 하나 + 얼어붙은 호수 + 오두막. 좌표는 타일 단위
static const float CLEAR_X = 11.0f, CLEAR_Y = 11.0f, CLEAR_R = 8.6f;
static const float POND_X = 13.2f, POND_Y = 5.4f, POND_R = 2.6f;
static const float HUT_X = 5.6f, HUT_Y = 11.8f;
static const float HERMIT_X = 7.2f, HERMIT_Y = 12.6f;
static const float BIRD_X = 10.4f, BIRD_Y = 6.7f;      // 호숫가 그루터기 위 (얼음 밖)
static const float START_X = 13.4f, START_Y = 15.0f;      // 남쪽 길로 들어와 서는 곳
static const float PORTAL_X = 14.6f, PORTAL_Y = 17.4f;    // 남쪽 길 — 밤나무 숲으로

static const float PLAYER_SPEED = 3.8f;     // 눈길이라 마을보다 느리다
static const float TALK_DIST = 1.9f;
static const float BIRD_DIST = 2.2f;
static const float RINO_SCALE = 0.9f;
static const float BIRD_SCALE = 1.25f;      // 3배로 구웠다 — 커도 선명하다

// 북부 숲만 차갑다 (기획서 7.1). 바탕은 해 질 녘 푸른 회색
static const Col C_BACK  (0.40f, 0.46f, 0.55f);
static const Col C_SNOW  (0.90f, 0.93f, 0.98f);
static const Col C_SNOW2 (0.76f, 0.82f, 0.90f);
static const Col C_PATH  (0.70f, 0.74f, 0.82f);

static const Col UI_TEXT(0.97f, 0.94f, 0.88f);
static const Col UI_DIM (0.74f, 0.69f, 0.60f);
static const Col UI_GOLD(1.00f, 0.86f, 0.55f);
static const Col UI_ICE (0.78f, 0.88f, 1.00f);

static Renderer* R = 0;
static int SCR_W = 1280;
static int SCR_H = 720;

// -----------------------------------------------------------------------------
// 진행
// -----------------------------------------------------------------------------

enum Stage
{
	F_ARRIVE = 0,   // 오두막을 찾는다
	F_TALKED,       // 진실을 들었다 — 호숫가로
	F_CHOOSING,     // 선택 창
	F_RELEASING,    // 꿀새가 날아간다
	F_CATCHING,     // 꿀새가 빛이 된다
	F_DONE
};

static int   g_Stage;
static int   g_Result;
static float g_Time;
static float g_StageT;
static bool  g_Key[256];
static int   g_ChoiceSel;
static int   g_Travel = -1;     // 남쪽 길을 밟았다 — 밤나무 숲으로
static bool  g_Visited;         // 처음 들어올 때만 도착 대사

struct Line
{
	const wchar_t* who;
	const wchar_t* l1;
	const wchar_t* l2;
};
static std::vector<Line> g_Lines;
static size_t g_LineIdx;
static int    g_After;     // 대사가 끝나면

enum { AFTER_NONE = 0, AFTER_TALKED };

static void Say(const wchar_t* who, const wchar_t* l1, const wchar_t* l2 = 0)
{
	Line l = { who, l1, l2 };
	g_Lines.push_back(l);
}

static bool DialogOpen()
{
	return g_LineIdx < g_Lines.size();
}

static void IsoToScreen(float wx, float wy, float* sx, float* sy)
{
	*sx = (wx - wy) * TILE_W * 0.5f;
	*sy = (wx + wy) * TILE_H * 0.5f;
}

static float Hash(int x, int y)
{
	unsigned int h = (unsigned int)(x * 374761393 + y * 668265263);
	h = (h ^ (h >> 13)) * 1274126177u;
	return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

// -----------------------------------------------------------------------------
// 충돌 — 공터 원 안, 호수 밖, 오두막·나무 밖
// -----------------------------------------------------------------------------

struct Blocker
{
	float x, y, r;
};
static std::vector<Blocker> g_Blockers;

static bool Walkable(float x, float y)
{
	float dx = x - CLEAR_X, dy = y - CLEAR_Y;
	if (dx * dx + dy * dy > CLEAR_R * CLEAR_R) return false;
	dx = x - POND_X; dy = y - POND_Y;
	if (dx * dx + dy * dy < (POND_R + 0.15f) * (POND_R + 0.15f)) return false;
	if (fabsf(x - HUT_X) < 1.05f && fabsf(y - HUT_Y) < 0.95f) return false;
	for (size_t i = 0; i < g_Blockers.size(); ++i)
	{
		const Blocker& b = g_Blockers[i];
		dx = x - b.x; dy = y - b.y;
		if (dx * dx + dy * dy < b.r * b.r) return false;
	}
	return true;
}

// =============================================================================
// Actor
// =============================================================================

// 눈 덮인 땅, 밟힌 길, 얼어붙은 호수. 한 장으로 그린다
class GroundActor : public Actor
{
public:
	GroundActor()
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_ground");
		SetProfile(prof);
		SetLayer(LAYER_GROUND);
		SetBounds(1400.0f, 1400.0f, 400.0f, 1200.0f);
	}

protected:
	virtual void OnRender(const RenderContext& rc, float sx, float sy)
	{
		// sx, sy 는 월드 원점의 화면 위치
		float cx, cy;
		IsoToScreen(CLEAR_X, CLEAR_Y, &cx, &cy);
		cx += sx; cy += sy;
		const float kx = TILE_W * 0.70710678f * 2.0f;   // 월드 반지름 1 -> 화면 가로 폭
		const float ky = kx * 0.5f;

		// 숲 바닥 (공터 밖) — 어둡고 푸른 눈
		R->DrawEllipse(cx, cy, (CLEAR_R + 7.0f) * kx, (CLEAR_R + 7.0f) * ky,
			Shade(C_SNOW2, 0.78f), Shade(C_SNOW2, 0.70f));
		// 공터
		R->DrawEllipse(cx, cy, (CLEAR_R + 1.2f) * kx, (CLEAR_R + 1.2f) * ky,
			Shade(C_SNOW2, 0.95f), Shade(C_SNOW2, 0.88f));
		R->DrawEllipse(cx, cy + 6.0f, CLEAR_R * kx, CLEAR_R * ky, C_SNOW, Shade(C_SNOW, 0.95f));

		// 눈 결 — 얼룩 몇 장
		for (int i = 0; i < 40; ++i)
		{
			float a = Hash(i, 3) * 2.0f * PI_F;
			float r = sqrtf(Hash(i, 7)) * CLEAR_R * 0.92f;
			float wx = CLEAR_X + cosf(a) * r, wy = CLEAR_Y + sinf(a) * r;
			float px, py;
			IsoToScreen(wx, wy, &px, &py);
			float s = 0.6f + Hash(i, 11) * 1.4f;
			R->DrawEllipse(px + sx, py + sy, 60.0f * s, 22.0f * s,
				Fade(Hash(i, 13) > 0.5f ? Col(1.0f, 1.0f, 1.0f) : C_SNOW2, 0.35f));
		}

		// 밟힌 길: 들어온 곳 -> 오두막, 오두막 -> 호숫가
		static const float PATH[][2] = {
			{ 15.0f, 17.6f }, { 13.6f, 15.6f }, { 11.8f, 14.4f }, { 9.8f, 13.6f }, { 8.2f, 13.0f },
			{ 9.4f, 11.4f }, { 10.2f, 9.6f }, { 10.8f, 7.8f }, { 11.2f, 7.0f } };
		for (int i = 0; i < 9; ++i)
		{
			float px, py;
			IsoToScreen(PATH[i][0], PATH[i][1], &px, &py);
			R->DrawEllipse(px + sx, py + sy, 92.0f, 40.0f, Fade(C_PATH, 0.55f));
		}

		// 얼어붙은 호수
		float pxp, pyp;
		IsoToScreen(POND_X, POND_Y, &pxp, &pyp);
		pxp += sx; pyp += sy;
		R->DrawEllipse(pxp, pyp + 4.0f, (POND_R + 0.45f) * kx, (POND_R + 0.45f) * ky,
			Col(0.94f, 0.96f, 1.0f), Col(0.84f, 0.88f, 0.95f));
		R->DrawEllipse(pxp, pyp, POND_R * kx, POND_R * ky,
			Col(0.62f, 0.76f, 0.88f), Col(0.46f, 0.60f, 0.76f), 0.25f);
		// 얼음 위 반짝임 — 셰이더 물결 대신 천천히 도는 빛
		for (int i = 0; i < 7; ++i)
		{
			float a = Hash(i, 21) * 2.0f * PI_F + rc.time * 0.08f;
			float r = Hash(i, 23) * POND_R * 0.7f;
			float qx, qy;
			IsoToScreen(POND_X + cosf(a) * r, POND_Y + sinf(a) * r, &qx, &qy);
			float tw = 0.5f + 0.5f * sinf(rc.time * (1.3f + i * 0.4f) + i);
			R->DrawEllipse(qx + sx, qy + sy, 26.0f + 18.0f * tw, 6.0f + 3.0f * tw,
				Fade(Col(1.0f, 1.0f, 1.0f), 0.18f + 0.22f * tw));
		}
		R->DrawEllipse(pxp - 30.0f, pyp - 12.0f, POND_R * kx * 0.5f, 10.0f,
			Fade(Col(1.0f, 1.0f, 1.0f), 0.25f));
	}
};

// 정적 스프라이트 하나 (나무·덤불·그루터기·오두막)
class PropActor : public Actor
{
public:
	PropActor(int sprite, float x, float y, float scale, bool flip, float up)
		: m_Sprite(sprite), m_Scale(scale), m_Flip(flip)
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_prop");
		SetProfile(prof);
		SetPosition(x, y);
		SetBounds(160.0f * scale, 160.0f * scale, up * scale, 60.0f * scale);
	}

protected:
	virtual void OnRender(const RenderContext&, float sx, float sy)
	{
		R->DrawShadow(sx + 3.0f, sy + 2.0f, 70.0f * m_Scale, 26.0f * m_Scale, 0.26f, 0.26f);
		Cast::DrawStatic(R, m_Sprite, sx, sy, m_Scale, m_Flip, Col(1.0f, 1.0f, 1.0f));
	}

private:
	int   m_Sprite;
	float m_Scale;
	bool  m_Flip;
};

// 오두막 굴뚝 연기 — 오두막보다 위에 그려야 해서 깊이를 앞으로 당긴 따로의 Actor
class SmokeActor : public Actor
{
public:
	SmokeActor(float x, float y)
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_smoke");
		SetProfile(prof);
		SetPosition(x, y);
		SetDepthBias(4.0f);
		SetBounds(120.0f, 120.0f, 320.0f, 10.0f);
	}

protected:
	virtual void OnRender(const RenderContext& rc, float sx, float sy)
	{
		for (int i = 0; i < 6; ++i)
		{
			float u = rc.time * 0.22f + i / 6.0f;
			float up = u - floorf(u);
			float wob = sinf(u * 5.0f + i) * 12.0f + up * 30.0f;
			R->DrawEllipse(sx + wob, sy - up * 150.0f, 24.0f + up * 40.0f, 20.0f + up * 30.0f,
				Fade(Col(0.86f, 0.88f, 0.92f), (1.0f - up) * 0.30f));
		}
	}
};

// 은둔 요리사 오스카 — 회색 망토
class HermitActor : public Actor
{
public:
	HermitActor(float x, float y)
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_hermit");
		SetProfile(prof);
		SetPosition(x, y);
		SetBounds(60.0f, 60.0f, 130.0f, 20.0f);
	}

	float faceX = 1.0f, faceY = 0.4f;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 황혼꿀새 — 마지막 한 마리
class BirdActor : public Actor
{
public:
	BirdActor(float x, float y)
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_bird");
		SetProfile(prof);
		SetPosition(x, y);
		SetBounds(160.0f, 160.0f, 500.0f, 30.0f);
	}

	float t = 0.0f;
	float flyT = -1.0f;     // >= 0 이면 날아가는 중
	float caughtT = -1.0f;  // >= 0 이면 빛이 되는 중
	float faceX = 1.0f, faceY = 1.0f;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

class PlayerActor : public Actor
{
public:
	PlayerActor()
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_player");
		SetProfile(prof);
		SetBounds(60.0f, 60.0f, 120.0f, 20.0f);
	}

	float faceX = -1.0f, faceY = -1.0f;
	float walkPhase = 0.0f;
	bool  walking = false;
	float idleT = 0.0f;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

class TartuActor : public Actor
{
public:
	TartuActor()
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_tartu");
		SetProfile(prof);
		SetBounds(50.0f, 50.0f, 70.0f, 20.0f);
	}

	float dirX = 1.0f, dirY = 1.0f;
	bool  moving = false;
	float t = 0.0f;
	float idleT = 0.0f;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 남쪽 길 — 밤나무 숲으로 돌아가는 출입구
class PortalActor : public Actor
{
public:
	PortalActor(float x, float y)
	{
		static const ActorProfile prof = SceneGraph::RegisterActorProfile("finale_portal");
		SetProfile(prof);
		SetPosition(x, y);
		SetBounds(80.0f, 80.0f, 160.0f, 40.0f);
	}

	float t = 0.0f;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

static SceneGraph   g_Scene;
static PlayerActor* g_Player = 0;
static TartuActor*  g_Tartu = 0;
static HermitActor* g_Hermit = 0;
static BirdActor*   g_Bird = 0;

// ---- Actor 구현 ---------------------------------------------------------------

void PortalActor::OnUpdate(float dt)
{
	t += dt;
	float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
	if (dx * dx + dy * dy < 1.0f && !DialogOpen() && g_Stage <= F_TALKED && g_Travel < 0)
		g_Travel = World::RG_FOREST;
}

void PortalActor::OnRender(const RenderContext&, float sx, float sy)
{
	float pulse = 0.5f + 0.5f * sinf(t * 3.0f);
	R->DrawEllipse(sx, sy, 100.0f + pulse * 12.0f, 46.0f + pulse * 6.0f,
		Fade(Col(1.0f, 0.84f, 0.52f), 0.14f + pulse * 0.08f));
	R->DrawShadow(sx + 2.0f, sy, 22.0f, 10.0f, 0.3f, 0.2f);
	R->DrawRect(sx, sy - 34.0f, 7.0f, 68.0f, Col(0.56f, 0.52f, 0.50f), Col(0.40f, 0.38f, 0.36f), 0.3f);
	R->SetRotation(0.12f);
	R->DrawRect(sx - 18.0f, sy - 58.0f, 54.0f, 18.0f, Col(0.66f, 0.64f, 0.62f), Col(0.50f, 0.48f, 0.46f),
		0.15f, 0.2f);
	R->ClearRotation();
	R->DrawEllipse(sx - 4.0f, sy - 72.0f, 26.0f, 8.0f, Col(0.96f, 0.97f, 1.0f));   // 눈 얹힘
}

void HermitActor::OnUpdate(float)
{
	float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
	if (dx * dx + dy * dy < 36.0f) { faceX = dx; faceY = dy; }
}

static void DrawMarker(float sx, float y)
{
	float b = fabsf(sinf(g_Time * 3.0f)) * 6.0f;
	R->SetRotation(PI_F);
	R->DrawTriangle(sx, y - b, 16.0f, 14.0f, Col(1.0f, 0.86f, 0.42f), Col(0.9f, 0.66f, 0.3f));
	R->ClearRotation();
}

void HermitActor::OnRender(const RenderContext&, float sx, float sy)
{
	float top = Cast::DrawVillager(R, sx, sy, faceX, faceY, false, 0.0f, g_Time,
		Col(0.52f, 0.56f, 0.62f), Cast::HAT_CLOAK, RINO_SCALE);
	if (g_Stage == F_ARRIVE && !DialogOpen()) DrawMarker(sx, top - 24.0f);
}

void BirdActor::OnUpdate(float dt)
{
	t += dt;
	if (flyT >= 0.0f) flyT += dt;
	if (caughtT >= 0.0f) caughtT += dt;
	if (flyT < 0.0f && caughtT < 0.0f)
	{
		float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
		if (dx * dx + dy * dy < 25.0f) { faceX = dx; faceY = dy; }
	}
}

void BirdActor::OnRender(const RenderContext&, float sx, float sy)
{
	static int stump = -2, idle = -2, fly = -2, caught = -2;
	if (stump == -2)
	{
		stump = Cast::Sprite("stump");
		idle = Cast::Anim("honeybird.idle");
		fly = Cast::Anim("honeybird.fly");
		caught = Cast::Anim("honeybird.caught");
	}
	// 그루터기 위에 앉아 있다. 그루터기 높이만큼 올린다
	const float perch = 22.0f;
	if (stump >= 0)
	{
		R->DrawShadow(sx + 3.0f, sy + 2.0f, 60.0f, 24.0f, 0.26f, 0.26f);
		Cast::DrawStatic(R, stump, sx, sy, 1.0f, false, Col(1, 1, 1));
	}
	if (g_Stage == F_ARRIVE) return;   // 진실을 듣기 전에는 아직 내려앉지 않았다

	// 해 질 녘 금빛 후광 — 블룸이 집어 간다
	float glow = 0.5f + 0.5f * sinf(t * 1.8f);
	float by = sy - perch;
	if (caughtT < 0.0f)
	{
		float lift = 0.0f, drift = 0.0f, alpha = 1.0f;
		if (flyT >= 0.0f)
		{
			// 퍼덕이며 떠오르고, 하늘 쪽(화면 오른쪽 위)으로 멀어진다
			float u = flyT;
			lift = u * u * 34.0f + u * 60.0f;
			drift = u * u * 22.0f;
			alpha = flyT > 3.4f ? 1.0f - (flyT - 3.4f) / 1.2f : 1.0f;
			if (alpha <= 0.0f) return;
		}
		R->DrawEllipse(sx + drift, by - 30.0f - lift, 90.0f + glow * 20.0f, 70.0f + glow * 14.0f,
			Fade(Col(1.0f, 0.78f, 0.40f), (0.14f + glow * 0.08f) * alpha));
		int anim = (flyT >= 0.0f) ? fly : idle;
		float fx = (flyT >= 0.0f) ? 1.0f : faceX, fy = (flyT >= 0.0f) ? -0.6f : faceY;
		if (anim >= 0)
		{
			if (flyT < 0.0f) R->DrawShadow(sx, by + 2.0f, 40.0f, 14.0f, 0.22f, 0.24f);
			Cast::DrawAnimAt(R, anim, sx + drift, by - lift, fx, fy, t, BIRD_SCALE,
				Col(1.0f, 1.0f, 1.0f, alpha));
		}
		else
		{
			R->DrawEllipse(sx + drift, by - 26.0f - lift, 44.0f, 40.0f,
				Col(0.96f, 0.66f, 0.26f, alpha), Col(0.50f, 0.36f, 0.62f, alpha));
		}
		return;
	}

	// 잡는 쪽 — 빙글 돌며 빛이 된다 (유혈 없음)
	float len = caught >= 0 ? SharedSprites().AnimDuration(caught) : 1.0f;
	float u = caughtT / len;
	if (u > 1.0f) u = 1.0f;
	R->DrawEllipse(sx, by - 30.0f - u * 10.0f, 60.0f + u * 70.0f, 50.0f + u * 60.0f,
		Fade(Col(1.0f, 0.88f, 0.55f), 0.40f * (1.0f - fabsf(u * 2.0f - 1.0f)) + 0.05f));
	for (int i = 0; i < 10; ++i)
	{
		float a = i * 0.628f + caughtT * 2.0f;
		float r = 10.0f + u * 30.0f;
		float al = (u > 0.3f) ? (1.0f - u) : u * 3.0f;
		R->DrawEllipse(sx + cosf(a) * r, by - 30.0f - u * 60.0f - (i % 3) * 6.0f + sinf(a) * r * 0.4f,
			5.0f, 5.0f, Fade(Col(1.0f, 0.95f, 0.75f), al));
	}
	if (caughtT <= len && caught >= 0)
		Cast::DrawAnimAt(R, caught, sx, by, faceX, faceY, caughtT, BIRD_SCALE,
			Col(1.0f, 1.0f, 1.0f, 1.0f - u * 0.5f));
}

void PlayerActor::OnUpdate(float dt)
{
	float mx = 0.0f, my = 0.0f;
	bool locked = DialogOpen() || g_Stage >= F_CHOOSING;
	if (!locked)
	{
		if (g_Key['w'] || g_Key['W']) { mx -= 1.0f; my -= 1.0f; }
		if (g_Key['s'] || g_Key['S']) { mx += 1.0f; my += 1.0f; }
		if (g_Key['a'] || g_Key['A']) { mx -= 1.0f; my += 1.0f; }
		if (g_Key['d'] || g_Key['D']) { mx += 1.0f; my -= 1.0f; }
	}
	float len = sqrtf(mx * mx + my * my);
	walking = false;
	if (len > 0.0001f)
	{
		mx /= len; my /= len;
		faceX = mx; faceY = my;
		float step = PLAYER_SPEED * dt;
		float nx = GetX() + mx * step, ny = GetY() + my * step;
		if (Walkable(nx, GetY())) SetX(nx);
		if (Walkable(GetX(), ny)) SetY(ny);
		walking = true;
		walkPhase += dt * 9.0f;
		idleT = 0.0f;
	}
	else
	{
		idleT += dt;
		// 선택 중에는 꿀새를 본다
		if (g_Stage >= F_CHOOSING)
		{
			faceX = BIRD_X - GetX();
			faceY = BIRD_Y - GetY();
		}
	}
}

void PlayerActor::OnRender(const RenderContext&, float sx, float sy)
{
	Cast::DrawRino(R, sx, sy, faceX, faceY, walking, walkPhase, idleT, RINO_SCALE, false);
}

void TartuActor::OnUpdate(float dt)
{
	t += dt;
	float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
	float d = sqrtf(dx * dx + dy * dy);
	moving = false;
	if (d > 1.25f)
	{
		float sp = (d > 3.0f) ? 5.2f : 3.9f;
		float step = sp * dt;
		if (step > d - 1.1f) step = d - 1.1f;
		float nx = GetX() + dx / d * step, ny = GetY() + dy / d * step;
		if (Walkable(nx, GetY()) || d > 4.0f) SetX(nx);
		if (Walkable(GetX(), ny) || d > 4.0f) SetY(ny);
		dirX = dx; dirY = dy;
		moving = true;
		idleT = 0.0f;
	}
	else
	{
		idleT += dt;
	}
}

void TartuActor::OnRender(const RenderContext&, float sx, float sy)
{
	// 꿀새가 내려앉은 뒤에는 그쪽 냄새를 쫓는다 — 동행 = 탐지 시스템
	bool sniff = idleT > 2.0f;
	float fx = dirX, fy = dirY;
	if (g_Stage == F_TALKED && !moving)
	{
		fx = BIRD_X - GetX();
		fy = BIRD_Y - GetY();
		sniff = true;
	}
	Cast::DrawTartu(R, sx, sy, fx, fy, moving, sniff, t, 1.15f);
}

// =============================================================================
// 진입점
// =============================================================================

void Init(Renderer* renderer, int screenW, int screenH)
{
	R = renderer;
	SCR_W = screenW;
	SCR_H = screenH;
	g_Scene.SetProjection(TILE_W, TILE_H, 1.0f);
}

static void AddProp(Actor* group, const char* name, float x, float y, float scale, float block,
	float up)
{
	int sp = Cast::Sprite(name);
	if (sp < 0) return;
	group->AddChild(new PropActor(sp, x, y, scale, Hash((int)(x * 7), (int)(y * 5)) > 0.5f, up));
	if (block > 0.0f)
	{
		Blocker b = { x, y, block };
		g_Blockers.push_back(b);
	}
}

void Reset()
{
	g_Scene.Clear();
	g_Blockers.clear();
	g_Stage = F_ARRIVE;
	g_Result = OUT_NONE;
	g_Time = 0.0f;
	g_StageT = 0.0f;
	g_ChoiceSel = 1;    // 기본 선택은 놓아준다
	g_Lines.clear();
	g_LineIdx = 0;
	g_After = AFTER_NONE;
	for (int i = 0; i < 256; ++i) g_Key[i] = false;

	Actor* root = g_Scene.GetRoot();
	root->AddChild(new GroundActor());

	Actor* props = g_Scene.CreateGroup();
	props->SetActive(false);

	// 숲 테두리 — 공터 원 바깥 두 겹. 위쪽(화면 먼 쪽)은 빽빽하게, 앞쪽은 성기게
	for (int i = 0; i < 64; ++i)
	{
		float a = (float)i / 64.0f * 2.0f * PI_F + Hash(i, 1) * 0.08f;
		float r = CLEAR_R + 0.6f + Hash(i, 2) * 2.6f;
		float x = CLEAR_X + cosf(a) * r, y = CLEAR_Y + sinf(a) * r;
		// 앞쪽(화면 아래, x + y 가 큰 쪽)은 시야를 가리므로 띄엄띄엄
		if (x + y > CLEAR_X + CLEAR_Y + 5.0f && Hash(i, 3) < 0.6f) continue;
		bool birch = Hash(i, 4) < 0.34f;
		AddProp(props, birch ? "birch" : "snowpine", x, y, 0.95f + Hash(i, 5) * 0.35f, 0.0f, 260.0f);
	}
	// 공터 안 — 몇 그루, 덤불, 그루터기
	static const float INNER[][3] = {
		{ 6.0f, 6.0f, 0 }, { 16.8f, 9.4f, 1 }, { 4.2f, 15.6f, 0 }, { 17.6f, 13.2f, 0 },
		{ 8.6f, 4.2f, 1 }, { 15.8f, 3.2f, 0 } };
	for (int i = 0; i < 6; ++i)
		AddProp(props, INNER[i][2] > 0.5f ? "birch" : "snowpine", INNER[i][0], INNER[i][1],
			1.05f, 0.42f, 260.0f);
	static const float BUSH[][2] = {
		{ 9.0f, 16.0f }, { 13.0f, 9.8f }, { 4.6f, 9.0f }, { 16.4f, 15.6f }, { 7.6f, 8.0f },
		{ 14.6f, 2.8f }, { 18.0f, 6.8f } };
	for (int i = 0; i < 7; ++i)
		AddProp(props, "frostbush", BUSH[i][0], BUSH[i][1], 1.0f, 0.38f, 80.0f);
	AddProp(props, "stump", 12.6f, 15.2f, 1.0f, 0.34f, 60.0f);
	AddProp(props, "stump", 5.4f, 7.6f, 0.9f, 0.32f, 60.0f);
	AddProp(props, "hut", HUT_X, HUT_Y, 1.05f, 0.0f, 260.0f);
	root->AddChild(new SmokeActor(HUT_X - 0.5f, HUT_Y - 0.4f));

	g_Hermit = new HermitActor(HERMIT_X, HERMIT_Y);
	root->AddChild(g_Hermit);
	g_Bird = new BirdActor(BIRD_X, BIRD_Y);
	root->AddChild(g_Bird);
	{
		Blocker b = { BIRD_X, BIRD_Y, 0.45f };   // 그루터기
		g_Blockers.push_back(b);
	}

	root->AddChild(new PortalActor(PORTAL_X, PORTAL_Y));

	g_Player = new PlayerActor();
	g_Player->SetPosition(START_X, START_Y);
	root->AddChild(g_Player);
	g_Tartu = new TartuActor();
	g_Tartu->SetPosition(START_X + 0.8f, START_Y + 0.6f);
	root->AddChild(g_Tartu);

	g_Scene.Flush();

	// 이미 진실을 들었으면 (불러오기) 꿀새가 호숫가에 있다
	if (World::S().hermitTold) g_Stage = F_TALKED;
	g_Visited = false;
	g_Travel = -1;
	Profiler::Event("finale.reset", "\"ok\":1");
}

void Enter(int entry)
{
	float x = START_X, y = START_Y;
	if (entry == World::EN_LOAD && Walkable(World::S().posX, World::S().posY))
	{
		x = World::S().posX;
		y = World::S().posY;
	}
	g_Player->SetPosition(x, y);
	g_Tartu->SetPosition(x + 0.8f, y + 0.6f);
	for (int i = 0; i < 256; ++i) g_Key[i] = false;
	g_Travel = -1;
	if (World::S().hermitTold && g_Stage < F_TALKED) g_Stage = F_TALKED;
	if (!g_Visited)
	{
		g_Visited = true;
		g_Lines.clear();
		g_LineIdx = 0;
		Say(0, L"눈 덮인 공터. 굴뚝에서 연기가 오르는 오두막이 하나 있다.",
			L"타르투가 코를 킁킁대더니, 꼬리를 세우고 오두막 쪽을 본다.");
	}
}

int TakeTravel()
{
	int t = g_Travel;
	g_Travel = -1;
	return t;
}

void SyncToWorld()
{
	if (!g_Player) return;
	World::S().posX = g_Player->GetX();
	World::S().posY = g_Player->GetY();
}

int Result()
{
	return g_Stage == F_DONE ? g_Result : OUT_NONE;
}

static void TalkToHermit()
{
	if (!World::S().noteFound)
	{
		// 단서 없이는 문을 열지 않는다 — 어머니의 쪽지가 이 지역의 열쇠다
		Say(L"오스카", L"...외지 꼬마가 이 눈 속까지 뭐 하러 왔나.",
			L"협회 견습? 협회 사람하고는 할 얘기 없다. 돌아가라.");
		Say(0, L"오두막 문이 닫혔다. 무언가 — 이 사람에게 내밀 것이 필요하다.",
			L"(밤나무 숲 우두머리의 빈터에 단서가 있다)");
		return;
	}
	if (g_Stage != F_ARRIVE)
	{
		Say(L"오스카", L"꿀새는 호숫가 그루터기에 있다.", L"잡든 놓아주든, 네가 정해라. 네 요리니까.");
		return;
	}
	Say(0, L"리노는 말없이 낡은 쪽지를 내밀었다. 「북부 숲의 오스카에게. — 엘레나」");
	Say(L"오스카", L"...엘레나의 아이로구나. 눈매가 똑같다.");
	Say(L"리노", L"어머니가 딱 한 번 만들어 준 요리가 있어요.", L"그게 뭔지 알고 싶어서 왔어요.");
	Say(L"오스카", L"황혼꿀새 수프다.", L"해 질 녘에만 우는 새. 그 꿀샘의 맛은 세상 어디에도 없지.");
	Say(L"오스카", L"엘레나와 나는 협회 동기였다. 그 수프는 우리 둘만 끓일 줄 알았고.");
	Say(L"오스카", L"그런데 상단이 둥지를 싹 털어 갔다. 협회 간부가 눈감아 줬지.",
		L"그래서 나는 협회를 떠났다.");
	Say(L"오스카", L"지금 이 숲에 남은 꿀새는... 저 호숫가의 한 마리뿐이다.");
	Say(L"리노", L"...어머니는 왜 다시 만들어 주지 않았을까요.");
	Say(L"오스카", L"만들 수 없어서가 아니다.",
		L"엘레나는 마지막 둥지를 보고 돌아와서, 다시는 그 수프를 끓이지 않기로 했다.");
	Say(L"오스카", L"그리고 너한테는 다른 걸 먹였지. 네가 기억하는 건 그 수프의 맛만이 아닐 거다.");
	Say(0, L"창밖으로 금빛이 번졌다. 호숫가 그루터기 위에, 무언가 내려앉았다.");
	g_After = AFTER_TALKED;
}

static void AdvanceDialog()
{
	if (!DialogOpen()) return;
	++g_LineIdx;
	if (DialogOpen()) return;
	g_Lines.clear();
	g_LineIdx = 0;
	if (g_After == AFTER_TALKED)
	{
		g_Stage = F_TALKED;
		g_StageT = 0.0f;
		World::S().hermitTold = true;
	}
	g_After = AFTER_NONE;
}

static float DistTo(const Actor* a)
{
	float dx = a->GetX() - g_Player->GetX(), dy = a->GetY() - g_Player->GetY();
	return sqrtf(dx * dx + dy * dy);
}

void SetKey(unsigned char key, bool down)
{
	g_Key[key] = down;
}

void KeyPressed(int key)
{
	bool confirm = (key == 'e' || key == 'E' || key == ' ' || key == 13);
	if (DialogOpen())
	{
		if (confirm) AdvanceDialog();
		return;
	}

	if (g_Stage == F_CHOOSING)
	{
		if (key == KEY_LEFT || key == KEY_UP || key == 'a' || key == 'A' || key == 'w' || key == 'W')
			g_ChoiceSel = 0;
		else if (key == KEY_RIGHT || key == KEY_DOWN || key == 'd' || key == 'D' || key == 's' ||
			key == 'S')
			g_ChoiceSel = 1;
		else if (key == 'q' || key == 'Q')
		{
			g_Stage = F_TALKED;   // 아직 못 정했다
		}
		else if (confirm)
		{
			g_StageT = 0.0f;
			if (g_ChoiceSel == 0)
			{
				g_Stage = F_CATCHING;
				g_Result = OUT_CATCH;
				g_Bird->caughtT = 0.0f;
			}
			else
			{
				g_Stage = F_RELEASING;
				g_Result = OUT_RELEASE;
				g_Bird->flyT = 0.0f;
			}
			char buf[48];
			snprintf(buf, sizeof(buf), "\"choice\":\"%s\"", g_ChoiceSel == 0 ? "catch" : "release");
			Profiler::Event("finale.choice", buf);
		}
		return;
	}

	if (!confirm || g_Stage >= F_RELEASING) return;
	if (DistTo(g_Hermit) < TALK_DIST)
	{
		TalkToHermit();
		return;
	}
	if (g_Stage == F_TALKED && DistTo(g_Bird) < BIRD_DIST)
	{
		g_Stage = F_CHOOSING;
		g_ChoiceSel = 1;
	}
}

void Update(float dt)
{
	PROFILE_SCOPE("finale.update");
	g_Time += dt;
	g_StageT += dt;
	g_Scene.Update(dt);
	if (g_Stage <= F_TALKED) World::S().playTime += dt;

	if (g_Stage == F_RELEASING && g_StageT > 4.8f) g_Stage = F_DONE;
	if (g_Stage == F_CATCHING && g_StageT > 3.2f) g_Stage = F_DONE;
}

// ---- UI -------------------------------------------------------------------------

static void DrawPanel(float cx, float cy, float w, float h, float alpha)
{
	R->DrawRect(cx, cy, w, h,
		Fade(Col(0.13f, 0.14f, 0.18f), alpha),
		Fade(Col(0.07f, 0.08f, 0.10f), alpha), 0.14f);
}

static void DrawUI()
{
	const float W = (float)SCR_W;
	const float H = (float)SCR_H;

	// 눈 — 화면 공간. 사후처리 뒤라 블룸에 먹히지 않고 또렷하다
	for (int i = 0; i < 70; ++i)
	{
		float sp = 26.0f + Hash(i, 31) * 40.0f;
		float x = fmodf(Hash(i, 33) * W + sinf(g_Time * 0.6f + i) * 24.0f + g_Time * 8.0f, W);
		float y = fmodf(Hash(i, 35) * H + g_Time * sp, H + 20.0f) - 10.0f;
		float s = 2.5f + Hash(i, 37) * 3.0f;
		R->DrawEllipse(x, y, s, s, Fade(Col(1.0f, 1.0f, 1.0f), 0.55f));
	}

	// ---- 목표 ----
	const wchar_t* obj = 0;
	if (g_Stage == F_ARRIVE)
		obj = World::S().noteFound ? L"오두막의 은둔 요리사를 찾는다"
			: L"오스카에게 내밀 단서가 없다 — 밤나무 숲 우두머리의 빈터로";
	else if (g_Stage == F_TALKED) obj = L"호숫가 그루터기의 황혼꿀새에게 간다";
	if (obj && !DialogOpen())
	{
		int tw = R->LabelWidth(obj, FONT_BODY);
		DrawPanel(34.0f + tw * 0.5f, 40.0f, tw + 44.0f, 42.0f, 0.66f);
		R->DrawRect(24.0f, 40.0f, 4.0f, 26.0f, UI_ICE, 0.5f);
		R->DrawLabel(36.0f, 30.0f, obj, UI_TEXT, FONT_BODY);
	}
	R->DrawLabel(W - 150.0f, 30.0f, L"북부 숲", Fade(UI_ICE, 0.8f), FONT_BODY);
	R->DrawLabel(W - 150.0f, 60.0f, L"M  지도", Fade(UI_DIM, 0.8f), FONT_SMALL);

	// ---- 상호작용 안내 ----
	if (!DialogOpen() && g_Stage <= F_TALKED)
	{
		const wchar_t* label = 0;
		if (DistTo(g_Hermit) < TALK_DIST) label = L"[E]  대화";
		else if (g_Stage == F_TALKED && DistTo(g_Bird) < BIRD_DIST) label = L"[E]  황혼꿀새 앞에 선다";
		if (label)
		{
			int lw = R->LabelWidth(label, FONT_BODY);
			float pulse = 0.86f + sinf(g_Time * 4.0f) * 0.10f;
			DrawPanel(W * 0.5f, H - 190.0f, lw + 44.0f, 40.0f, 0.72f);
			R->DrawLabelCentered(W * 0.5f, H - 202.0f, label, Fade(UI_GOLD, pulse), FONT_BODY);
		}
	}

	// ---- 대사 ----
	if (DialogOpen())
	{
		const Line& ln = g_Lines[g_LineIdx];
		const float boxH = 118.0f;
		const float boxY = H - boxH * 0.5f - 26.0f;
		DrawPanel(W * 0.5f, boxY, W - 120.0f, boxH, 0.90f);
		R->DrawRect(W * 0.5f, boxY - boxH * 0.5f + 3.0f, W - 120.0f, 5.0f,
			UI_ICE, Shade(UI_ICE, 0.6f), 0.5f);
		float ty = H - 118.0f;
		if (ln.who) R->DrawLabel(84.0f, ty - 32.0f, ln.who, UI_GOLD, FONT_BODY);
		R->DrawLabel(84.0f, ty, ln.l1, UI_TEXT, FONT_BODY);
		if (ln.l2) R->DrawLabel(84.0f, ty + 30.0f, ln.l2, UI_TEXT, FONT_BODY);
		R->DrawLabel(W - 200.0f, H - 46.0f, L"[E]  계속", UI_DIM, FONT_SMALL);
	}

	// ---- 선택 ----
	if (g_Stage == F_CHOOSING)
	{
		R->DrawRect(W * 0.5f, H * 0.5f, W + 4.0f, H + 4.0f, Fade(Col(0.02f, 0.03f, 0.05f), 0.35f), 0.0f);
		DrawPanel(W * 0.5f, H - 160.0f, 760.0f, 220.0f, 0.92f);
		R->DrawLabelCentered(W * 0.5f, H - 258.0f, L"황혼꿀새", UI_GOLD, FONT_TITLE);
		R->DrawLabelCentered(W * 0.5f, H - 220.0f,
			L"포획 등급 9  ·  미식 등급 ★★★  ·  이 숲의 마지막 한 마리", UI_DIM, FONT_SMALL);
		static const wchar_t* const OPT[2] = { L"잡는다", L"놓아준다" };
		static const wchar_t* const SUB[2] = { L"그 맛을, 다시 만든다.", L"어머니처럼, 끓이지 않는다." };
		for (int i = 0; i < 2; ++i)
		{
			float cx = W * 0.5f + (i == 0 ? -180.0f : 180.0f);
			bool sel = (i == g_ChoiceSel);
			if (sel)
			{
				float p = 0.85f + 0.12f * sinf(g_Time * 4.0f);
				R->DrawRect(cx, H - 150.0f, 300.0f, 84.0f, Fade(UI_GOLD, 0.16f * p), 0.30f);
			}
			R->DrawLabelCentered(cx, H - 178.0f, OPT[i], sel ? UI_GOLD : UI_TEXT, FONT_TITLE);
			R->DrawLabelCentered(cx, H - 136.0f, SUB[i], sel ? UI_TEXT : UI_DIM, FONT_SMALL);
		}
		R->DrawLabelCentered(W * 0.5f, H - 84.0f, L"←  →  고르기     E  정하기     Q  조금 더 생각한다",
			UI_DIM, FONT_SMALL);
	}
}

void Render()
{
	if (R == 0 || g_Player == 0) return;
	PROFILE_SCOPE("finale.render");

	R->BeginFrame(C_BACK);
	R->SetFrameTime(g_Time);
	R->SetHaze(Col(0.70f, 0.78f, 0.88f), 0.22f, 1.0f);
	R->SetSeeThrough(true, g_Player->GetDepth(), SCR_W * 0.5f, SCR_H * 0.5f,
		52.0f, 180.0f, 20.0f, 0.34f);

	// 카메라는 리노를 따라가되, 선택 장면에서는 리노와 꿀새 사이로 옮긴다
	float fx = g_Player->GetX(), fy = g_Player->GetY();
	if (g_Stage >= F_CHOOSING)
	{
		fx = (fx + BIRD_X) * 0.5f;
		fy = (fy + BIRD_Y) * 0.5f;
	}
	static float camWX = START_X, camWY = START_Y;
	static float lastT = -1.0f;
	if (g_Time < lastT || lastT < 0.0f) { camWX = fx; camWY = fy; }
	float k = 0.08f;
	camWX += (fx - camWX) * k;
	camWY += (fy - camWY) * k;
	lastT = g_Time;

	float camX, camY;
	IsoToScreen(camWX, camWY, &camX, &camY);

	RenderContext rc;
	rc.renderer = R;
	rc.offX = SCR_W * 0.5f - camX;
	rc.offY = SCR_H * 0.5f + 40.0f - camY;
	rc.cullL = -100.0f;
	rc.cullT = -100.0f;
	rc.cullR = SCR_W + 100.0f;
	rc.cullB = SCR_H + 100.0f;
	rc.time = g_Time;

	g_Scene.Render(rc, LAYER_GROUND, LAYER_WORLD);
	R->EndFrame();

	// 해 질 녘 — 위는 푸르고 아래는 금빛이 살짝
	R->DrawRect(SCR_W * 0.5f, SCR_H * 0.5f, SCR_W + 4.0f, SCR_H + 4.0f,
		Fade(Col(0.30f, 0.40f, 0.62f), 0.16f), Fade(Col(1.0f, 0.70f, 0.40f), 0.08f), 0.0f);

	DrawUI();
}

} // namespace Finale

// =============================================================================
// 엔딩
// =============================================================================

namespace Ending
{

using Finale::R;
using Finale::SCR_W;
using Finale::SCR_H;

static const Col UI_TEXT(0.97f, 0.94f, 0.88f);
static const Col UI_DIM (0.74f, 0.69f, 0.60f);
static const Col UI_GOLD(1.00f, 0.86f, 0.55f);

enum Shot
{
	SH_COOK_FIRST = 0,   // 모은 재료로 끓인다
	SH_DISH_FIRST,       // 편력의 파이
	SH_SHOP,             // 다시 문을 연 가게
	SH_COOK_MEMORY,      // 꿀새로 끓인다
	SH_DISH_MEMORY,      // 황혼꿀새 수프
	SH_LAKE,             // 빈 호숫가
	SH_CREDITS
};

struct Page
{
	const wchar_t* who;
	const wchar_t* l1;
	const wchar_t* l2;
};

struct ShotDef
{
	int         shot;
	const Page* pages;
	int         count;
};

static const Page P_COOK_FIRST[] =
{
	{ 0, L"꿀새가 날아간 하늘을 한참 올려다보았다.", L"날갯짓 소리가 멀어지고, 눈 냄새만 남았다." },
	{ 0, L"리노는 가방을 열었다. 여기까지 오며 모은 것들.",
	     L"토마토마 열매, 알밤멧돼지 등심, 우두머리의 미식핵, 북부 숲의 서리 베리." },
	{ L"오스카", L"...그걸로 뭘 하려고?", 0 },
	{ L"리노", L"제 요리요. 어머니 것도, 꿀새 것도 아닌.", 0 },
};
static const Page P_DISH_FIRST[] =
{
	{ 0, L"어머니의 맛은 아니다.", L"내가 지나온 길의 맛이다." },
	{ L"오스카", L"...엘레나가 웃었겠군.", L"그 녀석도 꼭 이렇게, 손에 있는 걸로 끓였지." },
};
static const Page P_SHOP[] =
{
	{ 0, L"봄. 어머니의 부엌은 새 간판을 달고 다시 문을 열었다.", 0 },
	{ L"미라", L"「그랑 구스토」? 이름 한번 거창하네.", L"...그래도 냄새는 딱 엘레나네 집이다." },
	{ L"심사관 베르나르", L"......", L"이번엔, 빠진 게 없군." },
	{ L"레오", L"한 조각 더. ...이건 이기려고 먹는 거 아니다.", 0 },
	{ 0, L"그해 여름, 북부 숲 호숫가에 꿀새 둥지가 둘 생겼다고 한다.", 0 },
};
static const Page P_COOK_MEMORY[] =
{
	{ 0, L"꿀새는 빛이 되어 리노의 두 손에 내려앉았다.", 0 },
	{ 0, L"오스카에게 배운 대로 불을 낮추고,", L"황금빛 국물이 맑아질 때까지 한참을 기다렸다." },
	{ L"오스카", L"......", 0 },
};
static const Page P_DISH_MEMORY[] =
{
	{ 0, L"그 맛이다. 정말로, 그 맛이다.", 0 },
	{ 0, L"......그런데 왜 이렇게 조용할까.", 0 },
	{ L"오스카", L"그 한 그릇에 섞여 있던 건 꿀새만이 아니었을 거다.",
	  L"엘레나의 부엌, 그리고 어렸던 너." },
};
static const Page P_LAKE[] =
{
	{ 0, L"그해 겨울 이후, 북부 숲에서 해 질 녘 울음소리를 들은 사람은 없다.", 0 },
	{ 0, L"리노는 그 수프를 다시는 끓이지 않았다.", L"어머니가 그랬던 것처럼." },
};

static const ShotDef SHOTS_RELEASE[] =
{
	{ SH_COOK_FIRST, P_COOK_FIRST, 4 },
	{ SH_DISH_FIRST, P_DISH_FIRST, 2 },
	{ SH_SHOP, P_SHOP, 5 },
	{ SH_CREDITS, 0, 0 },
};
static const ShotDef SHOTS_CATCH[] =
{
	{ SH_COOK_MEMORY, P_COOK_MEMORY, 3 },
	{ SH_DISH_MEMORY, P_DISH_MEMORY, 3 },
	{ SH_LAKE, P_LAKE, 2 },
	{ SH_CREDITS, 0, 0 },
};

static int   g_Outcome;
static const ShotDef* g_Shots;
static int   g_ShotCount;
static int   g_Shot;
static int   g_Page;
static float g_T;          // 엔딩 전체 시간
static float g_ShotT;      // 이 컷 시간
static float g_PageT;
static float g_Out;        // >= 0 이면 다음 컷으로 넘어가는 중
static bool  g_Finished;
static float g_CreditY;
static bool  g_CreditEnd;

static const float SHOT_FADE = 0.7f;
static const float TYPE_CPS = 32.0f;

void Start(int outcome)
{
	g_Outcome = outcome;
	g_Shots = (outcome == Finale::OUT_CATCH) ? SHOTS_CATCH : SHOTS_RELEASE;
	g_ShotCount = 4;
	g_Shot = 0;
	g_Page = 0;
	g_T = g_ShotT = g_PageT = 0.0f;
	g_Out = -1.0f;
	g_Finished = false;
	g_CreditY = 0.0f;
	g_CreditEnd = false;
	char buf[48];
	snprintf(buf, sizeof(buf), "\"ending\":\"%s\"", outcome == Finale::OUT_CATCH ? "catch" : "release");
	Profiler::Event("ending.start", buf);
}

bool Finished()
{
	return g_Finished;
}

static const ShotDef& Cur()
{
	return g_Shots[g_Shot];
}

static int PageLen(const Page& p)
{
	return (int)wcslen(p.l1) + (p.l2 ? (int)wcslen(p.l2) : 0);
}

// ---- 크레딧 ----
struct CreditLine
{
	int            style;   // 0 제목, 1 역할, 2 이름, 3 빈 줄, 4 큰 제목
	const wchar_t* text;
};

static const CreditLine CREDITS[] =
{
	{ 4, L"그랑 구스토" },
	{ 1, L"GRAN GUSTO" },
	{ 3, 0 },
	{ 1, L"기획 · 프로그래밍 · 아트" },
	{ 2, L"강석주" },
	{ 3, 0 },
	{ 1, L"한국공학대학교 게임공학과" },
	{ 2, L"게임소프트웨어공학 · 2026" },
	{ 3, 0 },
	{ 1, L"베이스 템플릿" },
	{ 2, L"Lee Taek Hee" },
	{ 3, 0 },
	{ 1, L"엔진" },
	{ 2, L"C++  ·  OpenGL 3.3  ·  freeglut  ·  GLEW" },
	{ 3, 0 },
	{ 1, L"3D 모델 · 스프라이트" },
	{ 2, L"Blender 5.2 — 파이썬 스크립트로 모델링·리깅·베이크·렌더" },
	{ 3, 0 },
	{ 0, L"등장인물" },
	{ 2, L"리노" },
	{ 2, L"타르투" },
	{ 2, L"미라" },
	{ 2, L"심사관 베르나르" },
	{ 2, L"협회 수석 견습 레오" },
	{ 2, L"은둔 요리사 오스카" },
	{ 2, L"엘레나" },
	{ 2, L"황혼꿀새" },
	{ 3, 0 },
	{ 3, 0 },
	{ 0, L"플레이해 주셔서 고맙습니다" },
};
static const int CREDIT_COUNT = (int)(sizeof(CREDITS) / sizeof(CREDITS[0]));

static float CreditHeight()
{
	return CREDIT_COUNT * 44.0f + 120.0f;
}

void Update(float dt)
{
	g_T += dt;
	g_ShotT += dt;
	g_PageT += dt;

	if (g_Out >= 0.0f)
	{
		g_Out += dt;
		if (g_Out >= SHOT_FADE)
		{
			g_Out = -1.0f;
			if (g_Shot + 1 < g_ShotCount)
			{
				++g_Shot;
				g_Page = 0;
				g_ShotT = g_PageT = 0.0f;
			}
		}
		return;
	}

	if (Cur().shot == SH_CREDITS && !g_CreditEnd)
	{
		g_CreditY += dt * 46.0f;
		if (g_CreditY > CreditHeight() + SCR_H * 0.5f) { g_CreditEnd = true; g_PageT = 0.0f; }
	}
}

void KeyPressed(int key)
{
	bool confirm = (key == 'e' || key == 'E' || key == ' ' || key == 13);
	if (g_Out >= 0.0f) return;

	if (Cur().shot == SH_CREDITS)
	{
		if (g_CreditEnd)
		{
			if ((confirm || key == 27) && g_PageT > 1.0f) g_Finished = true;
		}
		else if (confirm || key == 27)
		{
			g_CreditY = CreditHeight() + SCR_H * 0.5f;   // 건너뛰기
		}
		return;
	}

	if (!confirm) return;
	const ShotDef& s = Cur();
	if (g_Page < s.count)
	{
		const Page& p = s.pages[g_Page];
		if ((int)(g_PageT * TYPE_CPS) < PageLen(p))
		{
			g_PageT = (PageLen(p) + 1) / TYPE_CPS;
			return;
		}
	}
	if (g_Page + 1 < s.count)
	{
		++g_Page;
		g_PageT = 0.0f;
		return;
	}
	g_Out = 0.0f;
}

// ---- 그림 ----

static void Glow(float x, float y, float w, float h, const Col& c, float a)
{
	for (int i = 0; i < 4; ++i)
	{
		float k = 1.0f + i * 0.35f;
		R->DrawEllipse(x, y, w * k, h * k, Fade(c, a / (1.0f + i * 1.4f)));
	}
}

static void Sparkles(float cx, float cy, float rx, float ry, float t, float a)
{
	for (int i = 0; i < 12; ++i)
	{
		float u = fmodf(t * 0.4f + i * 0.083f, 1.0f);
		float ang = i * 2.39f;
		float x = cx + cosf(ang) * rx * (0.4f + u * 0.6f);
		float y = cy + sinf(ang) * ry * 0.6f - u * 60.0f;
		float s = 3.0f + 4.0f * sinf(u * 3.14159f);
		R->DrawEllipse(x, y, s, s, Fade(Col(1.0f, 0.95f, 0.75f), (1.0f - u) * 0.8f * a));
	}
}

static void DrawCook(float cx, float cy, float t, bool memory, float a)
{
	Glow(cx, cy - 20.0f, 420.0f, 240.0f, memory ? Col(1.0f, 0.78f, 0.36f) : Col(1.0f, 0.62f, 0.30f),
		0.24f * a);
	float potX = cx, potY = cy + 90.0f;
	Cast::DrawHearth(R, potX, potY, t, 2.6f, 1.0f, true);

	if (memory)
	{
		// 빛 한 덩이가 천천히 솥으로 내려앉는다
		float u = fmodf(t * 0.25f, 1.0f);
		R->DrawEllipse(potX + sinf(t) * 10.0f, potY - 260.0f + u * 160.0f, 30.0f, 30.0f,
			Fade(Col(1.0f, 0.86f, 0.50f), 0.7f * (1.0f - u)));
		Glow(potX, potY - 260.0f + u * 160.0f, 40.0f, 40.0f, Col(1.0f, 0.86f, 0.5f), 0.3f * (1.0f - u));
		return;
	}

	// 재료가 차례로 포물선을 그리며 솥으로 들어간다
	static int items[4] = { -2, -2, -2, -2 };
	if (items[0] == -2)
	{
		items[0] = Cast::Sprite("item_berry");
		items[1] = Cast::Sprite("item_meat");
		items[2] = Cast::Sprite("item_core");
		items[3] = Cast::Sprite("frostbush");
	}
	for (int i = 0; i < 4; ++i)
	{
		float u = fmodf(t * 0.35f - i * 0.25f, 1.0f);
		if (u < 0.0f) u += 1.0f;
		float side = (i % 2) ? 1.0f : -1.0f;
		float x = potX + side * (260.0f - u * 260.0f);
		float y = potY - 150.0f - sinf(u * 3.14159f) * 120.0f + u * 60.0f;
		float al = (u < 0.1f) ? u * 10.0f : (u > 0.85f ? (1.0f - u) / 0.15f : 1.0f);
		if (items[i] >= 0)
			Cast::DrawStatic(R, items[i], x, y, i == 3 ? 0.9f : 1.8f, false, Col(1, 1, 1, al * a));
	}
}

static void DrawDish(float cx, float cy, float t, const char* sprite, float a)
{
	static int spFirst = -2, spMemory = -2;
	if (spFirst == -2)
	{
		spFirst = Cast::Sprite("dish_first_closeup");
		spMemory = Cast::Sprite("dish_memory_closeup");
	}
	int sp = (sprite[5] == 'f') ? spFirst : spMemory;   // "dish_first..." / "dish_memory..."
	Glow(cx, cy, 380.0f, 300.0f, Col(1.0f, 0.82f, 0.50f), 0.22f * a);
	float bob = sinf(t * 1.4f) * 4.0f;
	R->DrawEllipse(cx, cy + 150.0f, 360.0f, 60.0f, Fade(Col(0, 0, 0), 0.28f * a));
	if (sp >= 0) Cast::DrawStatic(R, sp, cx, cy + bob, 1.3f, false, Col(1, 1, 1, a));
	Cast::DrawSteam(R, cx - 30.0f, cy - 60.0f + bob, t, 34.0f, 140.0f, 0.24f * a);
	Cast::DrawSteam(R, cx + 50.0f, cy - 50.0f + bob, t + 0.7f, 28.0f, 120.0f, 0.20f * a);
	Sparkles(cx, cy, 260.0f, 160.0f, t, a);
}

static void DrawShop(float cx, float cy, float t, float a, bool birds)
{
	static int house = -2, sign = -2, fly = -2;
	if (house == -2)
	{
		house = Cast::Sprite("house");
		sign = Cast::Sprite("shop_sign");
		fly = Cast::Anim("honeybird.fly");
	}
	Glow(cx, cy - 40.0f, 560.0f, 260.0f, Col(1.0f, 0.86f, 0.56f), 0.18f * a);
	if (house >= 0) Cast::DrawStatic(R, house, cx - 120.0f, cy + 40.0f, 1.5f, false, Col(1, 1, 1, a));
	if (sign >= 0) Cast::DrawStatic(R, sign, cx + 150.0f, cy + 60.0f, 1.4f, false, Col(1, 1, 1, a));
	Cast::DrawHearth(R, cx + 260.0f, cy + 150.0f, t, 1.2f, 0.7f, true);

	// 손님들 — 미라, 베르나르, 레오, 오스카. 그리고 리노와 타르투
	float base = cy + 190.0f;
	Cast::DrawVillager(R, cx - 330.0f, base, 1.0f, 0.3f, false, 0.0f, t, Col(0.80f, 0.52f, 0.36f),
		Cast::HAT_NONE, 1.6f);
	Cast::DrawVillager(R, cx - 200.0f, base + 20.0f, 1.0f, 0.5f, false, 0.0f, t + 0.4f,
		Col(0.26f, 0.30f, 0.46f), Cast::HAT_OFFICIAL, 1.6f);
	Cast::DrawVillager(R, cx + 330.0f, base + 10.0f, -1.0f, 0.4f, false, 0.0f, t + 0.9f,
		Col(0.62f, 0.20f, 0.22f), Cast::HAT_NOBLE, 1.6f);
	Cast::DrawVillager(R, cx + 430.0f, base - 10.0f, -1.0f, 0.3f, false, 0.0f, t + 1.3f,
		Col(0.52f, 0.56f, 0.62f), Cast::HAT_CLOAK, 1.6f);
	Cast::DrawTartu(R, cx - 40.0f, base + 34.0f, 1.0f, 0.6f, false, false, t, 2.2f);
	Cast::DrawRino(R, cx + 50.0f, base + 30.0f, 0.2f, 1.0f, false, 0.0f, t, 1.7f, false);

	if (birds && fly >= 0)
	{
		// 하늘을 가로지르는 꿀새 두 마리
		for (int i = 0; i < 2; ++i)
		{
			float u = fmodf(t * 0.08f + i * 0.17f, 1.0f);
			float x = -100.0f + u * (SCR_W + 200.0f);
			float y = 120.0f + i * 40.0f + sinf(u * 9.0f + i) * 14.0f;
			Cast::DrawAnimAt(R, fly, x, y, 1.0f, -0.4f, t + i * 0.3f, 0.8f, Col(1, 1, 1, a));
		}
	}
}

static void DrawLake(float cx, float cy, float t, float a)
{
	static int pine = -2, stump = -2;
	if (pine == -2)
	{
		pine = Cast::Sprite("snowpine");
		stump = Cast::Sprite("stump");
	}
	R->DrawEllipse(cx, cy + 120.0f, 620.0f, 200.0f, Col(0.86f, 0.90f, 0.96f, a), Col(0.78f, 0.84f, 0.92f, a));
	R->DrawEllipse(cx + 60.0f, cy + 110.0f, 380.0f, 110.0f, Col(0.60f, 0.72f, 0.84f, a),
		Col(0.48f, 0.60f, 0.74f, a), 0.2f);
	if (stump >= 0) Cast::DrawStatic(R, stump, cx - 160.0f, cy + 140.0f, 1.6f, false, Col(1, 1, 1, a));
	if (pine >= 0)
	{
		Cast::DrawStatic(R, pine, cx - 330.0f, cy + 120.0f, 1.6f, false, Col(1, 1, 1, a));
		Cast::DrawStatic(R, pine, cx + 360.0f, cy + 90.0f, 1.4f, true, Col(1, 1, 1, a));
		Cast::DrawStatic(R, pine, cx + 250.0f, cy + 40.0f, 1.1f, false, Col(0.9f, 0.92f, 1.0f, a));
	}
	for (int i = 0; i < 40; ++i)
	{
		float fx = fmodf(i * 97.0f + sinf(t * 0.7f + i) * 20.0f, (float)SCR_W);
		float fy = fmodf(i * 53.0f + t * (22.0f + (i % 5) * 6.0f), (float)SCR_H);
		R->DrawEllipse(fx, fy, 4.0f, 4.0f, Fade(Col(1, 1, 1), 0.55f * a));
	}
}

static Col ShotBack(int shot)
{
	switch (shot)
	{
	case SH_LAKE:        return Col(0.30f, 0.36f, 0.46f);
	case SH_SHOP:        return Col(0.42f, 0.36f, 0.30f);
	case SH_CREDITS:     return Col(0.07f, 0.06f, 0.06f);
	case SH_DISH_MEMORY: return Col(0.14f, 0.12f, 0.10f);
	default:             return Col(0.17f, 0.12f, 0.09f);
	}
}

static void DrawCredits()
{
	const float W = (float)SCR_W, H = (float)SCR_H;
	float y = H + 20.0f - g_CreditY;
	for (int i = 0; i < CREDIT_COUNT; ++i, y += 44.0f)
	{
		const CreditLine& c = CREDITS[i];
		if (c.style == 3 || y < -60.0f || y > H + 40.0f) continue;
		FontSize f = FONT_BODY;
		Col col = UI_TEXT;
		if (c.style == 4) { f = FONT_LARGE; col = UI_GOLD; }
		else if (c.style == 0) { f = FONT_TITLE; col = UI_GOLD; }
		else if (c.style == 1) { f = FONT_SMALL; col = UI_DIM; }
		R->DrawLabelCentered(W * 0.5f, y, c.text, col, f);
	}

	if (g_CreditEnd)
	{
		float a = g_PageT < 1.0f ? g_PageT : 1.0f;
		bool good = (g_Outcome != Finale::OUT_CATCH);
		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 80.0f, good ? L"진엔딩" : L"엔딩 B",
			Fade(UI_DIM, a), FONT_TITLE);
		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 30.0f, good ? L"자기 맛" : L"재현",
			Fade(UI_GOLD, a), FONT_HUGE);
		if (!good)
			R->DrawLabelCentered(W * 0.5f, H * 0.5f + 70.0f, L"다른 선택도 있었다.",
				Fade(UI_DIM, a * 0.9f), FONT_BODY);
		if (g_PageT > 1.0f)
		{
			float p = 0.55f + 0.35f * sinf(g_T * 4.0f);
			R->DrawLabelCentered(W * 0.5f, H - 70.0f, L"[E]  타이틀로", Fade(UI_DIM, p), FONT_SMALL);
		}
	}
}

void Render()
{
	if (R == 0) return;
	const float W = (float)SCR_W, H = (float)SCR_H;
	const ShotDef& s = Cur();

	float in = g_ShotT / SHOT_FADE;
	if (in > 1.0f) in = 1.0f;
	float out = (g_Out >= 0.0f) ? 1.0f - g_Out / SHOT_FADE : 1.0f;
	float a = in * out;

	R->BeginFrame(ShotBack(s.shot));
	R->SetFrameTime(g_T);
	R->SetHaze(Col(0, 0, 0), 0.0f, 1.0f);
	R->SetSeeThrough(false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);

	float cx = W * 0.5f, cy = H * 0.5f - 70.0f;
	switch (s.shot)
	{
	case SH_COOK_FIRST:  DrawCook(cx, cy, g_T, false, a); break;
	case SH_COOK_MEMORY: DrawCook(cx, cy, g_T, true, a); break;
	case SH_DISH_FIRST:  DrawDish(cx, cy - 10.0f, g_T, "dish_first", a); break;
	case SH_DISH_MEMORY: DrawDish(cx, cy - 10.0f, g_T, "dish_memory", a); break;
	case SH_SHOP:        DrawShop(cx, cy, g_T, a, g_Page >= 4); break;
	case SH_LAKE:        DrawLake(cx, cy, g_T, a); break;
	default: break;
	}
	R->EndFrame();

	if (s.shot == SH_CREDITS)
	{
		DrawCredits();
		return;
	}

	// 요리 이름 — 먹는 순간이 이 게임의 하이라이트다
	if (s.shot == SH_DISH_FIRST || s.shot == SH_DISH_MEMORY)
	{
		bool first = (s.shot == SH_DISH_FIRST);
		R->DrawLabelCentered(W * 0.5f, 40.0f, first ? L"리노의 첫 메뉴" : L"어머니의 맛",
			Fade(UI_DIM, a), FONT_BODY);
		R->DrawLabelCentered(W * 0.5f, 72.0f, first ? L"편력의 파이" : L"황혼꿀새 수프",
			Fade(UI_GOLD, a), FONT_LARGE);
	}

	// ---- 글 ----
	if (g_Page < s.count && g_Out < 0.0f)
	{
		const Page& p = s.pages[g_Page];
		int shown = (int)(g_PageT * TYPE_CPS);
		int n1 = (int)wcslen(p.l1);
		wchar_t buf[160];
		const float boxH = 118.0f;
		R->DrawRect(W * 0.5f, H - boxH * 0.5f - 26.0f, W - 120.0f, boxH,
			Fade(Col(0.10f, 0.08f, 0.07f), 0.82f * in), Fade(Col(0.06f, 0.05f, 0.05f), 0.82f * in), 0.14f);
		float ty = H - 118.0f;
		if (p.who) R->DrawLabel(84.0f, ty - 32.0f, p.who, Fade(UI_GOLD, in), FONT_BODY);
		int k1 = shown < n1 ? shown : n1;
		wcsncpy_s(buf, 160, p.l1, (size_t)k1);
		R->DrawLabel(84.0f, ty, buf, Fade(UI_TEXT, in), FONT_BODY);
		if (p.l2 && shown > n1)
		{
			int k2 = shown - n1;
			int n2 = (int)wcslen(p.l2);
			if (k2 > n2) k2 = n2;
			wcsncpy_s(buf, 160, p.l2, (size_t)k2);
			R->DrawLabel(84.0f, ty + 30.0f, buf, Fade(UI_TEXT, in), FONT_BODY);
		}
		if (shown >= PageLen(p))
			R->DrawLabel(W - 200.0f, H - 46.0f, L"[E]  계속", UI_DIM, FONT_SMALL);
	}
}

} // namespace Ending
