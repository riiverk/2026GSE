// 이야기 흐름의 화면들 (Story.h). 화면에 보이는 한글 문자열이 많아 UTF-8 BOM.

#include "stdafx.h"
#include "Story.h"

#include <cmath>
#include <cwchar>

#include "Renderer.h"
#include "Cast.h"
#include "Game.h"
#include "World.h"
#include "Profiler.h"

namespace Story
{

static Renderer* R = 0;
static int SCR_W = 1280;
static int SCR_H = 720;

static const Col UI_TEXT(0.97f, 0.94f, 0.88f);
static const Col UI_DIM (0.74f, 0.69f, 0.60f);
static const Col UI_GOLD(1.00f, 0.86f, 0.55f);

static float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static float Smooth(float v) { v = Clamp01(v); return v * v * (3.0f - 2.0f * v); }

static void DrawPanel(float cx, float cy, float w, float h, float alpha)
{
	R->DrawRect(cx, cy, w, h,
		Fade(Col(0.16f, 0.13f, 0.12f), alpha),
		Fade(Col(0.09f, 0.07f, 0.07f), alpha), 0.14f);
}

static bool IsConfirm(int key)
{
	return key == 13 || key == ' ' || key == 'e' || key == 'E';
}

// =============================================================================
// 타이틀
// =============================================================================

enum TitlePage { TP_MAIN = 0, TP_CHAPTER, TP_HELP };

static float g_TitleT;
static int   g_TitlePage;
static int   g_TitleSel;
static int   g_SpSign = -2;

// 메인 메뉴. 세이브가 있으면 맨 위에 "이어하기"
enum MainItem { MI_CONTINUE = 0, MI_NEW, MI_CHAPTER, MI_HELP, MI_QUIT };
static const wchar_t* const MAIN_LABELS[] =
{
	L"이어하기", L"새로 시작", L"장 선택", L"조작법", L"게임 종료"
};
static bool g_HasSave;

static int MainCount()
{
	return g_HasSave ? 5 : 4;
}

static int MainItemAt(int i)
{
	return g_HasSave ? i : i + 1;
}

static const wchar_t* const CHAPTER_ITEMS[] =
{
	L"1막  출발 — 고향 마을", L"2막  편력 — 밤나무 사냥터", L"3막  귀결 — 북부 숲", L"뒤로"
};
static const int CHAPTER_COUNT = 4;

void TitleOpen()
{
	g_TitleT = 0.0f;
	g_TitlePage = TP_MAIN;
	g_TitleSel = 0;
	g_HasSave = World::HasSave();
	// 마을은 처음부터. 타이틀 배경이 곧 1막의 첫 장면이다
	Game::Reset();
}

void TitleUpdate(float dt)
{
	g_TitleT += dt;
	Game::UpdateBackdrop(dt);
}

static void DrawMenu(const wchar_t* const* items, int count, float x, float y, bool main = false)
{
	for (int i = 0; i < count; ++i)
	{
		const wchar_t* label = main ? MAIN_LABELS[MainItemAt(i)] : items[i];
		bool sel = (i == g_TitleSel);
		float yy = y + i * 46.0f;
		if (sel)
		{
			float pulse = 0.85f + sinf(g_TitleT * 4.0f) * 0.12f;
			R->DrawRect(x + 150.0f, yy + 12.0f, 330.0f, 40.0f,
				Fade(Col(1.0f, 0.86f, 0.55f), 0.16f * pulse), 0.45f);
			R->DrawDiamond(x - 4.0f, yy + 12.0f, 12.0f, 12.0f, Fade(UI_GOLD, pulse));
		}
		R->DrawLabel(x + 14.0f, yy, label, sel ? UI_GOLD : UI_TEXT, FONT_BODY);
	}
}

void TitleRender()
{
	if (R == 0) return;
	const float W = (float)SCR_W;
	const float H = (float)SCR_H;

	// 마을을 천천히 훑는 카메라. 광장에서 시장, 방앗간을 오간다
	float u = g_TitleT * 0.035f;
	float cx = 124.0f + sinf(u) * 9.0f;
	float cy = 128.0f + sinf(u * 0.7f + 1.0f) * 7.0f;
	Game::RenderBackdrop(cx, cy);   // BeginFrame .. EndFrame 까지 한다

	// 왼쪽을 어둡게 — 로고와 메뉴가 읽히게
	R->DrawRect(250.0f, H * 0.5f, 620.0f, H + 4.0f,
		Fade(Col(0.07f, 0.05f, 0.05f), 0.64f), Fade(Col(0.07f, 0.05f, 0.05f), 0.78f), 0.0f);

	float in = Smooth(g_TitleT / 1.2f);

	// ---- 로고 ----
	if (g_SpSign == -2) g_SpSign = Cast::Sprite("shop_sign");
	float ly = 112.0f + (1.0f - in) * 16.0f;
	R->DrawLabel(70.0f, ly, L"그랑 구스토", Fade(UI_GOLD, in), FONT_HUGE);
	R->DrawLabel(76.0f, ly + 92.0f, L"GRAN  GUSTO", Fade(UI_DIM, in), FONT_BODY);
	R->DrawRect(256.0f, ly + 132.0f, 372.0f, 2.0f, Fade(UI_GOLD, 0.6f * in), 0.5f);
	R->DrawLabel(74.0f, ly + 146.0f, L"가장 위험한 짐승이, 가장 맛있다.",
		Fade(UI_TEXT, 0.85f * in), FONT_SMALL);

	// ---- 리노와 타르투 — 오른쪽 아래, 크게 ----
	if (Cast::Ready())
	{
		float bx = W - 230.0f, by = H - 70.0f;
		R->DrawEllipse(bx - 20.0f, by + 4.0f, 300.0f, 70.0f, Fade(Col(0, 0, 0), 0.18f));
		Cast::DrawTartu(R, bx - 110.0f, by + 10.0f, 1.0f, 0.6f, false,
			fmodf(g_TitleT, 8.0f) > 5.0f, g_TitleT, 2.2f);
		Cast::DrawRino(R, bx, by, 0.6f, 1.0f, false, 0.0f, g_TitleT, 2.0f, false);
		if (g_SpSign >= 0)
			Cast::DrawStatic(R, g_SpSign, bx + 130.0f, by + 6.0f, 1.25f, false, Col(1, 1, 1));
	}

	// ---- 메뉴 ----
	float my = 380.0f;
	if (g_TitlePage == TP_MAIN)
	{
		DrawMenu(0, MainCount(), 84.0f, my - (g_HasSave ? 46.0f : 0.0f), true);
	}
	else if (g_TitlePage == TP_CHAPTER)
	{
		R->DrawLabel(84.0f, my - 44.0f, L"장 선택", UI_DIM, FONT_SMALL);
		DrawMenu(CHAPTER_ITEMS, CHAPTER_COUNT, 84.0f, my);
	}
	else
	{
		DrawPanel(250.0f, my + 120.0f, 420.0f, 284.0f, 0.86f);
		static const wchar_t* const HELP[] =
		{
			L"W A S D          이동 (화면 기준)",
			L"E                  대화 · 상호작용 · 공격",
			L"Space            공격 (밤나무 숲)",
			L"G                  감사 의례 (포획 직후)",
			L"Tab               능력치 (밤나무 숲)",
			L"M                  지도",
			L"↑ ↓  Enter      선택",
			L"ESC               일시정지",
		};
		for (int i = 0; i < 8; ++i)
			R->DrawLabel(64.0f, my + 2.0f + i * 30.0f, HELP[i], UI_TEXT, FONT_SMALL);
		R->DrawLabel(64.0f, my + 246.0f, L"[E]  돌아가기", UI_DIM, FONT_SMALL);
	}

	R->DrawLabel(70.0f, H - 40.0f, L"한국공학대학교 게임소프트웨어공학  ·  2026",
		Fade(UI_DIM, 0.7f), FONT_SMALL);
}

int TitleKey(int key)
{
	if (g_TitlePage == TP_HELP)
	{
		if (IsConfirm(key) || key == 27) g_TitlePage = TP_MAIN;
		return TA_NONE;
	}

	int count = (g_TitlePage == TP_MAIN) ? MainCount() : CHAPTER_COUNT;
	if (key == KEY_UP || key == 'w' || key == 'W')
	{
		g_TitleSel = (g_TitleSel + count - 1) % count;
		return TA_NONE;
	}
	if (key == KEY_DOWN || key == 's' || key == 'S')
	{
		g_TitleSel = (g_TitleSel + 1) % count;
		return TA_NONE;
	}
	if (key == 27)
	{
		if (g_TitlePage == TP_CHAPTER) { g_TitlePage = TP_MAIN; g_TitleSel = g_HasSave ? 2 : 1; return TA_NONE; }
		return TA_QUIT;
	}
	if (!IsConfirm(key)) return TA_NONE;

	if (g_TitlePage == TP_MAIN)
	{
		switch (MainItemAt(g_TitleSel))
		{
		case MI_CONTINUE: return TA_CONTINUE;
		case MI_NEW:      return TA_NEW;
		case MI_CHAPTER:  g_TitlePage = TP_CHAPTER; g_TitleSel = 0; return TA_NONE;
		case MI_HELP:     g_TitlePage = TP_HELP; return TA_NONE;
		default:          return TA_QUIT;
		}
	}
	switch (g_TitleSel)
	{
	case 0: return TA_ACT1;
	case 1: return TA_ACT2;
	case 2: return TA_ACT3;
	default: g_TitlePage = TP_MAIN; g_TitleSel = g_HasSave ? 2 : 1; return TA_NONE;
	}
}

// =============================================================================
// 장면 카드
// =============================================================================

enum CardArt
{
	ART_HEARTH = 0,   // 어머니의 부엌
	ART_MEMORY,       // 기억 속 한 그릇 — 금빛 실루엣
	ART_HOUSE,        // 해 질 녘 빈 집
	ART_RINO,         // 리노와 타르투
	ART_WAGON,        // 협회 마차
	ART_BOAR,         // 알밤멧돼지
	ART_NOTE,         // 어머니의 쪽지
	ART_NORTH,        // 북부 숲
	ART_CHAPTER       // 막 제목만
};

struct Card
{
	int            art;
	const wchar_t* l1;
	const wchar_t* l2;
};

static const Card SEQ_PROLOGUE_CARDS[] =
{
	{ ART_HEARTH, L"어머니의 부엌에는 늘 솥 하나가 끓고 있었다.",
	              L"리노는 그 김 속에서 자랐다." },
	{ ART_MEMORY, L"아주 어릴 때, 단 한 번 먹어 본 요리가 있다.",
	              L"맛은 또렷한데, 그게 무엇이었는지는 모른다." },
	{ ART_HOUSE,  L"어머니는 끝내 알려 주지 않았다.",
	              L"그리고 그해 봄이 오기 전에 떠났다." },
	{ ART_RINO,   L"그 맛을 다시 만들기 위해,",
	              L"리노는 요리사가 되기로 했다." },
	{ ART_CHAPTER, L"1막", L"출발" },
};

static const Card SEQ_ACT2_CARDS[] =
{
	{ ART_WAGON,  L"협회 견습 허가증. 이제 마을 밖에서도 사냥할 수 있다.",
	              L"심사관의 마차는 밤나무 숲 어귀에서 리노를 내려 주었다." },
	{ ART_BOAR,   L"알밤멧돼지의 숲. 먼저 덤벼드는 미식종은 처음이다.",
	              L"리노는 어머니의 국자를 고쳐 쥐었다." },
	{ ART_CHAPTER, L"2막", L"편력" },
};

static const Card SEQ_ACT3_CARDS[] =
{
	{ ART_NOTE,   L"우두머리의 둥지에서 낡은 쪽지가 나왔다.",
	              L"「북부 숲의 오스카에게. — 엘레나」  어머니의 글씨였다." },
	{ ART_NORTH,  L"북쪽으로 사흘. 공기가 차고, 빛깔이 다르다.",
	              L"눈 냄새 사이로 아주 희미하게, 꿀 냄새가 난다." },
	{ ART_CHAPTER, L"3막", L"귀결" },
};

static const Card* const SEQS[SEQ_COUNT] = { SEQ_PROLOGUE_CARDS, SEQ_ACT2_CARDS, SEQ_ACT3_CARDS };
static const int SEQ_LEN[SEQ_COUNT] = { 5, 3, 3 };

// 글자가 한 자씩 나온다. 초당 글자 수
static const float TYPE_CPS = 30.0f;
static const float CARD_FADE = 0.5f;

static int   g_Seq;
static int   g_Card;
static float g_CardT;
static float g_CardsT;
static bool  g_CardsDone;
static float g_CardOut;    // > 0 이면 다음 카드로 넘어가는 중 (페이드)

void CardsOpen(int seq)
{
	g_Seq = (seq >= 0 && seq < SEQ_COUNT) ? seq : 0;
	g_Card = 0;
	g_CardT = 0.0f;
	g_CardsT = 0.0f;
	g_CardsDone = false;
	g_CardOut = -1.0f;
}

bool CardsDone()
{
	return g_CardsDone;
}

static int CardTextLen(const Card& c)
{
	return (int)wcslen(c.l1) + (int)wcslen(c.l2);
}

void CardsUpdate(float dt)
{
	g_CardT += dt;
	g_CardsT += dt;
	if (g_CardOut >= 0.0f && !g_CardsDone)
	{
		g_CardOut += dt;
		if (g_CardOut >= CARD_FADE)
		{
			if (g_Card + 1 >= SEQ_LEN[g_Seq])
			{
				// 마지막 카드 — 사라진 채로 두고 다음 씬을 기다린다
				g_CardOut = CARD_FADE;
				g_CardsDone = true;
			}
			else
			{
				g_CardOut = -1.0f;
				g_Card++;
				g_CardT = 0.0f;
			}
		}
	}
	// 막 제목 카드는 혼자 넘어간다
	const Card& c = SEQS[g_Seq][g_Card];
	if (c.art == ART_CHAPTER && g_CardT > 2.6f && g_CardOut < 0.0f && !g_CardsDone)
		g_CardOut = 0.0f;
}

void CardsKey(int key)
{
	if (g_CardsDone) return;
	if (key == 27)
	{
		g_CardsDone = true;   // 건너뛰기 — 지금 카드를 그대로 두고 화면이 어두워진다
		return;
	}
	if (!IsConfirm(key) || g_CardOut >= 0.0f) return;

	const Card& c = SEQS[g_Seq][g_Card];
	int shown = (int)(g_CardT * TYPE_CPS);
	if (shown < CardTextLen(c))
	{
		g_CardT = (CardTextLen(c) + 1) / TYPE_CPS;   // 먼저 글자를 다 보여 준다
		return;
	}
	g_CardOut = 0.0f;
}

// ---- 카드 그림 ----------------------------------------------------------------

static void ArtGlow(float x, float y, float w, float h, const Col& c, float a)
{
	for (int i = 0; i < 4; ++i)
	{
		float k = 1.0f + i * 0.35f;
		R->DrawEllipse(x, y, w * k, h * k, Fade(c, a / (1.0f + i * 1.4f)));
	}
}

static void DrawCardArt(int art, float cx, float cy, float t, float a)
{
	const Col white(1.0f, 1.0f, 1.0f, a);
	switch (art)
	{
	case ART_HEARTH:
		ArtGlow(cx, cy - 30.0f, 340.0f, 200.0f, Col(1.0f, 0.62f, 0.28f), 0.22f * a);
		Cast::DrawHearth(R, cx, cy + 60.0f, t, 2.6f, 0.8f, true);
		break;

	case ART_MEMORY:
	{
		// 무엇인지 모르는 한 그릇. 형체만 금빛으로 비친다
		static int sp = -2;
		if (sp == -2) sp = Cast::Sprite("dish_memory_closeup");
		ArtGlow(cx, cy, 300.0f, 220.0f, Col(1.0f, 0.78f, 0.40f), 0.30f * a);
		if (sp >= 0)
		{
			float pulse = 0.5f + 0.1f * sinf(t * 1.7f);
			Cast::DrawStatic(R, sp, cx, cy, 1.1f, false,
				Col(1.0f * pulse + 0.3f, 0.75f * pulse + 0.2f, 0.45f * pulse + 0.1f, 0.55f * a));
		}
		Cast::DrawSteam(R, cx, cy - 40.0f, t, 40.0f, 120.0f, 0.28f * a);
		break;
	}

	case ART_HOUSE:
	{
		static int house = -2;
		if (house == -2) house = Cast::Sprite("house");
		ArtGlow(cx, cy - 20.0f, 420.0f, 220.0f, Col(0.98f, 0.56f, 0.36f), 0.18f * a);
		if (house >= 0)
			Cast::DrawStatic(R, house, cx, cy + 120.0f, 1.6f, false,
				Col(0.78f, 0.66f, 0.70f, a));
		Cast::DrawHearth(R, cx + 190.0f, cy + 150.0f, t, 1.2f, 0.0f, false);
		break;
	}

	case ART_RINO:
		ArtGlow(cx, cy, 300.0f, 200.0f, Col(1.0f, 0.80f, 0.50f), 0.18f * a);
		Cast::DrawTartu(R, cx - 90.0f, cy + 110.0f, 1.0f, 0.5f, false, false, t, 3.0f);
		Cast::DrawRino(R, cx + 30.0f, cy + 100.0f, 0.5f, 1.0f, false, 0.0f, t, 2.8f, false);
		break;

	case ART_WAGON:
	{
		static int wagon = -2;
		if (wagon == -2) wagon = Cast::Sprite("wagon");
		ArtGlow(cx, cy, 380.0f, 200.0f, Col(0.94f, 0.82f, 0.56f), 0.16f * a);
		if (wagon >= 0) Cast::DrawStatic(R, wagon, cx - 60.0f, cy + 110.0f, 2.4f, false, white);
		Cast::DrawRino(R, cx + 150.0f, cy + 130.0f, -1.0f, 0.2f, false, 0.0f, t, 2.4f, true);
		break;
	}

	case ART_BOAR:
	{
		static int boar = -2;
		if (boar == -2) boar = Cast::Anim("boar.idle");
		ArtGlow(cx, cy, 360.0f, 200.0f, Col(0.86f, 0.60f, 0.36f), 0.16f * a);
		Cast::DrawRino(R, cx - 130.0f, cy + 110.0f, 1.0f, -0.2f, false, 0.0f, t, 2.4f, true);
		if (boar >= 0)
		{
			R->DrawShadow(cx + 120.0f, cy + 112.0f, 120.0f, 46.0f, 0.34f, 0.22f);
			Cast::DrawAnimAt(R, boar, cx + 120.0f, cy + 110.0f, -1.0f, 0.2f, t, 2.6f, white);
		}
		break;
	}

	case ART_NOTE:
	{
		ArtGlow(cx, cy, 300.0f, 220.0f, Col(1.0f, 0.86f, 0.60f), 0.20f * a);
		// 접힌 자국이 있는 쪽지 한 장
		R->SetRotation(-0.06f);
		R->DrawRect(cx, cy, 300.0f, 200.0f, Col(0.95f, 0.90f, 0.78f, a),
			Col(0.86f, 0.78f, 0.62f, a), 0.04f, 0.2f);
		R->ClearRotation();
		R->DrawRect(cx, cy, 2.0f, 196.0f, Col(0.70f, 0.62f, 0.48f, 0.45f * a), 0.0f);
		for (int i = 0; i < 5; ++i)
		{
			float w = (i == 4) ? 110.0f : 220.0f - (i % 2) * 30.0f;
			R->DrawRect(cx - 120.0f + w * 0.5f, cy - 62.0f + i * 26.0f, w, 3.0f,
				Col(0.36f, 0.28f, 0.22f, 0.55f * a), 0.5f);
		}
		static int core = -2;
		if (core == -2) core = Cast::Sprite("item_core");
		if (core >= 0) Cast::DrawStatic(R, core, cx + 112.0f, cy + 84.0f, 1.6f, false, white);
		break;
	}

	case ART_NORTH:
	{
		static int pine = -2, birch = -2, hut = -2;
		if (pine == -2)
		{
			pine = Cast::Sprite("snowpine");
			birch = Cast::Sprite("birch");
			hut = Cast::Sprite("hut");
		}
		ArtGlow(cx, cy, 420.0f, 220.0f, Col(0.70f, 0.82f, 0.96f), 0.18f * a);
		if (hut >= 0)   Cast::DrawStatic(R, hut, cx + 40.0f, cy + 110.0f, 1.4f, false, white);
		if (pine >= 0)  Cast::DrawStatic(R, pine, cx - 190.0f, cy + 130.0f, 1.5f, false, white);
		if (birch >= 0) Cast::DrawStatic(R, birch, cx + 230.0f, cy + 140.0f, 1.3f, false, white);
		// 눈송이
		for (int i = 0; i < 26; ++i)
		{
			float fx = cx - 300.0f + fmodf(i * 97.0f + sinf(t * 0.7f + i) * 20.0f, 600.0f);
			float fy = cy - 200.0f + fmodf(i * 53.0f + t * (22.0f + (i % 5) * 6.0f), 400.0f);
			R->DrawEllipse(fx, fy, 4.0f, 4.0f, Fade(Col(1.0f, 1.0f, 1.0f), 0.55f * a));
		}
		break;
	}

	default:
		break;
	}
}

// 막마다 바탕 빛깔. 북부 숲만 차갑다 (기획서 7.1)
static Col SeqBackground(int seq)
{
	if (seq == SEQ_ACT3) return Col(0.13f, 0.15f, 0.20f);
	if (seq == SEQ_ACT2) return Col(0.17f, 0.14f, 0.11f);
	return Col(0.16f, 0.12f, 0.10f);
}

void CardsRender()
{
	if (R == 0) return;
	const float W = (float)SCR_W;
	const float H = (float)SCR_H;
	const Card& c = SEQS[g_Seq][g_Card];

	float in = Smooth(g_CardT / CARD_FADE);
	float out = (g_CardOut >= 0.0f) ? 1.0f - Smooth(g_CardOut / CARD_FADE) : 1.0f;
	float a = in * out;

	R->BeginFrame(SeqBackground(g_Seq));
	R->SetFrameTime(g_CardsT);
	R->SetHaze(Col(0, 0, 0), 0.0f, 1.0f);
	R->SetSeeThrough(false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);

	if (c.art != ART_CHAPTER)
		DrawCardArt(c.art, W * 0.5f, H * 0.5f - 70.0f - (1.0f - in) * 10.0f, g_CardsT, a);

	R->EndFrame();

	if (c.art == ART_CHAPTER)
	{
		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 74.0f, c.l1, Fade(UI_DIM, a), FONT_TITLE);
		R->DrawRect(W * 0.5f, H * 0.5f - 20.0f, 220.0f * a, 2.0f, Fade(UI_GOLD, a), 0.5f);
		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 4.0f, c.l2, Fade(UI_GOLD, a), FONT_HUGE);
		return;
	}

	// ---- 글 ----
	int shown = (int)(g_CardT * TYPE_CPS);
	int n1 = (int)wcslen(c.l1);
	wchar_t buf[160];

	int k1 = shown < n1 ? shown : n1;
	wcsncpy_s(buf, 160, c.l1, (size_t)k1);
	float ty = H - 150.0f;
	int fullW = R->LabelWidth(c.l1, FONT_BODY);
	R->DrawLabel(W * 0.5f - fullW * 0.5f, ty, buf, Fade(UI_TEXT, out), FONT_BODY);

	int k2 = shown - n1;
	if (k2 > 0)
	{
		int n2 = (int)wcslen(c.l2);
		if (k2 > n2) k2 = n2;
		wcsncpy_s(buf, 160, c.l2, (size_t)k2);
		int fw2 = R->LabelWidth(c.l2, FONT_BODY);
		R->DrawLabel(W * 0.5f - fw2 * 0.5f, ty + 36.0f, buf, Fade(UI_TEXT, out), FONT_BODY);
	}

	if (shown >= CardTextLen(c))
	{
		float p = 0.55f + 0.35f * sinf(g_CardsT * 4.0f);
		R->DrawLabel(W - 220.0f, H - 46.0f, L"[E]  계속", Fade(UI_DIM, p * out), FONT_SMALL);
	}
	R->DrawLabel(36.0f, H - 46.0f, L"ESC  건너뛰기", Fade(UI_DIM, 0.5f), FONT_SMALL);
}

// =============================================================================
// 일시정지
// =============================================================================

static int g_PauseSel;

static const wchar_t* const PAUSE_ITEMS[] = { L"계속하기", L"타이틀로", L"게임 종료" };
static const int PAUSE_COUNT = 3;

void PauseOpen()
{
	g_PauseSel = 0;
}

void PauseRender()
{
	const float W = (float)SCR_W;
	const float H = (float)SCR_H;
	R->DrawRect(W * 0.5f, H * 0.5f, W + 4.0f, H + 4.0f, Fade(Col(0.04f, 0.03f, 0.03f), 0.55f), 0.0f);
	DrawPanel(W * 0.5f, H * 0.5f, 360.0f, 250.0f, 0.92f);
	R->DrawLabelCentered(W * 0.5f, H * 0.5f - 104.0f, L"일시정지", UI_GOLD, FONT_TITLE);
	for (int i = 0; i < PAUSE_COUNT; ++i)
	{
		bool sel = (i == g_PauseSel);
		float y = H * 0.5f - 38.0f + i * 46.0f;
		if (sel)
			R->DrawRect(W * 0.5f, y + 12.0f, 260.0f, 38.0f, Fade(UI_GOLD, 0.16f), 0.45f);
		R->DrawLabelCentered(W * 0.5f, y, PAUSE_ITEMS[i], sel ? UI_GOLD : UI_TEXT, FONT_BODY);
	}
}

int PauseKey(int key)
{
	if (key == 27) return PA_RESUME;
	if (key == KEY_UP || key == 'w' || key == 'W')
		g_PauseSel = (g_PauseSel + PAUSE_COUNT - 1) % PAUSE_COUNT;
	else if (key == KEY_DOWN || key == 's' || key == 'S')
		g_PauseSel = (g_PauseSel + 1) % PAUSE_COUNT;
	else if (IsConfirm(key))
	{
		if (g_PauseSel == 0) return PA_RESUME;
		if (g_PauseSel == 1) return PA_TITLE;
		return PA_QUIT;
	}
	return PA_NONE;
}

// =============================================================================
// 지역 이름 띠
// =============================================================================

static const wchar_t* g_BannerName = 0;
static const wchar_t* g_BannerSub = 0;
static float g_BannerT = -1.0f;
static const float BANNER_TIME = 3.2f;

void ShowBanner(const wchar_t* name, const wchar_t* sub)
{
	g_BannerName = name;
	g_BannerSub = sub;
	g_BannerT = 0.0f;
}

void UpdateBanner(float dt)
{
	if (g_BannerT >= 0.0f)
	{
		g_BannerT += dt;
		if (g_BannerT > BANNER_TIME) g_BannerT = -1.0f;
	}
}

void DrawBanner()
{
	if (g_BannerT < 0.0f || !g_BannerName || R == 0) return;
	float a = g_BannerT < 0.5f ? g_BannerT / 0.5f : 1.0f;
	if (g_BannerT > BANNER_TIME - 0.8f) a = (BANNER_TIME - g_BannerT) / 0.8f;
	const float W = (float)SCR_W;
	float y = 96.0f;
	R->DrawRect(W * 0.5f, y + 26.0f, 520.0f, 84.0f, Fade(Col(0.06f, 0.05f, 0.05f), 0.45f * a), 0.5f);
	R->DrawLabelCentered(W * 0.5f, y, g_BannerName, Fade(UI_GOLD, a), FONT_TITLE);
	R->DrawRect(W * 0.5f, y + 42.0f, 180.0f * a, 2.0f, Fade(UI_GOLD, 0.7f * a), 0.5f);
	if (g_BannerSub)
		R->DrawLabelCentered(W * 0.5f, y + 50.0f, g_BannerSub, Fade(UI_DIM, a), FONT_SMALL);
}

// =============================================================================
// 지도
// =============================================================================

void DrawWorldMap(int current, float t)
{
	if (R == 0) return;
	const float W = (float)SCR_W, H = (float)SCR_H;
	const World::State& ws = World::S();

	R->DrawRect(W * 0.5f, H * 0.5f, W + 4.0f, H + 4.0f, Fade(Col(0.04f, 0.03f, 0.03f), 0.62f), 0.0f);
	// 양피지
	R->DrawRect(W * 0.5f, H * 0.5f, 900.0f, 560.0f, Col(0.90f, 0.84f, 0.70f), Col(0.80f, 0.72f, 0.56f),
		0.04f, 0.25f);
	const Col INK(0.30f, 0.22f, 0.16f);
	const Col INK_DIM(0.48f, 0.40f, 0.32f);
	R->DrawLabelCentered(W * 0.5f, H * 0.5f - 252.0f, L"지도", INK, FONT_TITLE);

	// 지역 자리 (지도 위 좌표). 마을 — 서쪽, 숲 — 가운데, 북부 숲 — 북쪽 위
	const float PX[3] = { W * 0.5f - 280.0f, W * 0.5f + 20.0f, W * 0.5f + 150.0f };
	const float PY[3] = { H * 0.5f + 90.0f, H * 0.5f + 40.0f, H * 0.5f - 150.0f };
	const Col RCOL[3] = { Col(0.86f, 0.56f, 0.36f), Col(0.42f, 0.56f, 0.36f), Col(0.62f, 0.74f, 0.88f) };

	// 길 — 점선. 막힌 길은 흐리게
	bool open01 = ws.licensed;
	bool open12 = ws.licensed && ws.prog.level >= World::NORTH_MIN_LEVEL;
	for (int seg = 0; seg < 2; ++seg)
	{
		float ax = PX[seg], ay = PY[seg], bx = PX[seg + 1], by = PY[seg + 1];
		bool open = seg == 0 ? open01 : open12;
		for (int i = 1; i < 14; ++i)
		{
			float u = i / 14.0f;
			R->DrawEllipse(ax + (bx - ax) * u, ay + (by - ay) * u, 6.0f, 6.0f,
				Fade(open ? INK : INK_DIM, open ? 0.85f : 0.35f));
		}
	}

	int target = World::ObjectiveRegion();
	for (int r = 0; r < 3; ++r)
	{
		float x = PX[r], y = PY[r];
		R->DrawEllipse(x, y, 150.0f, 92.0f, Shade(RCOL[r], 1.0f), Shade(RCOL[r], 0.8f));
		R->DrawLabelCentered(x, y - 14.0f, World::RegionName(r), INK, FONT_BODY);

		const wchar_t* note = 0;
		if (r == World::RG_VILLAGE) note = L"어머니의 가게 · 솥에서 저장";
		else if (r == World::RG_FOREST)
			note = !ws.licensed ? L"협회 허가증이 있어야 들어간다"
				: (ws.bossCaught ? L"우두머리  포획 ✓" : L"우두머리 알밤멧돼지 (동쪽 빈터)");
		else
			note = !ws.licensed ? L"???"
				: (ws.prog.level < World::NORTH_MIN_LEVEL ? L"고개가 너무 춥다 — 레벨 4"
				: (!ws.noteFound ? L"은둔 요리사 — 단서가 필요하다"
				: (ws.hermitTold ? L"호숫가의 황혼꿀새" : L"은둔 요리사 오스카")));
		R->DrawLabelCentered(x, y + 56.0f, note, INK_DIM, FONT_SMALL);

		if (r == current)
		{
			float b = fabsf(sinf(t * 3.0f)) * 6.0f;
			R->SetRotation(3.14159265f);
			R->DrawTriangle(x, y - 66.0f - b, 18.0f, 16.0f, Col(0.80f, 0.24f, 0.18f));
			R->ClearRotation();
			R->DrawLabelCentered(x, y - 102.0f - b, L"지금 여기", Col(0.70f, 0.22f, 0.16f), FONT_SMALL);
		}
		if (r == target)
		{
			float p = 0.6f + 0.4f * sinf(t * 4.0f);
			R->DrawDiamond(x + 86.0f, y - 30.0f, 18.0f * p + 6.0f, 18.0f * p + 6.0f, Col(0.95f, 0.70f, 0.20f));
		}
	}

	// 아래 — 목표와 리노의 상태
	const wchar_t* obj = World::MainObjective();
	if (obj) R->DrawLabelCentered(W * 0.5f, H * 0.5f + 182.0f, obj, INK, FONT_SMALL);
	wchar_t buf[160];
	int mins = (int)(ws.playTime / 60.0f);
	swprintf_s(buf, 160, L"레벨 %d   ·   열매 %d  등심 %d  미식핵 %d   ·   여정 %d분",
		ws.prog.level, ws.prog.bag[0], ws.prog.bag[1], ws.prog.bag[2], mins);
	R->DrawLabelCentered(W * 0.5f, H * 0.5f + 214.0f, buf, INK_DIM, FONT_SMALL);
	R->DrawLabelCentered(W * 0.5f, H * 0.5f + 246.0f, L"M / ESC  닫기", INK_DIM, FONT_SMALL);
}

// =============================================================================

void DrawFade(float alpha)
{
	if (alpha <= 0.001f || R == 0) return;
	R->DrawRect(SCR_W * 0.5f, SCR_H * 0.5f, SCR_W + 8.0f, SCR_H + 8.0f,
		Col(0.0f, 0.0f, 0.0f, alpha > 1.0f ? 1.0f : alpha), 0.0f);
}

void Init(Renderer* renderer, int screenW, int screenH)
{
	R = renderer;
	SCR_W = screenW;
	SCR_H = screenH;
	g_SpSign = -2;
}

} // namespace Story
