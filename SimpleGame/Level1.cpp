#include "stdafx.h"

#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cwchar>

#include "Level1.h"
#include "Renderer.h"
#include "Model.h"
#include "Actor.h"
#include "SceneGraph.h"
#include "Profiler.h"
#include "JsonWriter.h"
#include "SpriteAtlas.h"
#include "Cast.h"
#include "World.h"

#include <unordered_map>
#include <cstdlib>

// =============================================================================
// 레벨 1 — 사냥터
//
// 이 파일은 UTF-8 BOM 으로 저장되어 있다. 인코딩을 바꾸지 말 것.
// =============================================================================

namespace Level1 {

// -----------------------------------------------------------------------------
// 상수
// -----------------------------------------------------------------------------


static const float TILE_W = 72.0f;
static const float TILE_H = 36.0f;

static const float PI_F = 3.14159265f;

// 카메라 줌.
//
// 나무 키우기와 시야 확보는 서로 반대 방향이라 나무 크기만으로는 둘 다
// 만족시킬 수 없었다. 나무를 사람의 두 배 넘게 키우고 화면 전체를 줌아웃
// 하면 둘 다 성립한다 — 나무는 높아 보이고, 화면에 들어오는 타일 수는
// 오히려 늘어난다. 이게 "크기감"의 정체다.
//
// 1.0 이 원래 배율. 낮출수록 멀리서 본다.
static const float WORLD_ZOOM = 0.74f;

// 나무 크기 — 모델 치수는 건드리지 말고 여기만 만진다.
// 모델 기준 높이는 활엽수 169px, 침엽수 186px (사람은 60~77px).
static const float TREE_SCALE = 0.92f;
static const float TREE_JITTER = 0.18f;

// 대기 원근. 먼 것(= 화면 위쪽)을 하늘색으로 빼준다. 쿼터뷰에서 쓸 수 있는
// 가장 강한 깊이 단서이고, 비용은 색 보간 한 번이다.
static const Col   C_HAZE(0.68f, 0.75f, 0.80f);
static const float HAZE_STRENGTH = 0.32f;

// 플레이어를 가리는 나무를 비친다. 나무를 키우면 반드시 필요해진다.
static const float SEETHRU_X     = 52.0f;
static const float SEETHRU_UP    = 180.0f;
static const float SEETHRU_ALPHA = 0.34f;

static Renderer* R = 0;
static int SCR_W = 1280;
static int SCR_H = 720;

// -----------------------------------------------------------------------------
// 팔레트
// -----------------------------------------------------------------------------

// 예전 팔레트는 풀·길·숲이 전부 황토 계열이라, 채도를 올리면 화면 전체가
// 누렇게 떴다. 녹색은 녹색으로, 흙은 중립 회갈색으로 갈라 둔다.
static const Col C_SKY    (0.74f, 0.78f, 0.80f);
static const Col C_GRASS  (0.42f, 0.56f, 0.36f);
static const Col C_TRAIL  (0.64f, 0.59f, 0.50f);
static const Col C_THICK  (0.22f, 0.31f, 0.25f);   // 숲(벽)
static const Col C_WATER  (0.26f, 0.47f, 0.56f);
static const Col C_EMBER  (0.38f, 0.35f, 0.31f);

// -----------------------------------------------------------------------------
// 타일
// -----------------------------------------------------------------------------

enum TileType
{
	T_THICK = 0,   // 빽빽한 숲. 통행 불가
	T_GRASS,
	T_TRAIL,
	T_WATER,
	T_EMBER
};


// -----------------------------------------------------------------------------
// 난수 — 시드를 찍어 두면 같은 맵을 다시 볼 수 있다
// -----------------------------------------------------------------------------

static unsigned int g_Rng = 1;
static unsigned int g_Seed = 1;

static unsigned int NextRand()
{
	g_Rng = g_Rng * 1664525u + 1013904223u;
	return g_Rng;
}

static int RandInt(int lo, int hi)          // [lo, hi]
{
	if (hi <= lo) return lo;
	return lo + (int)(NextRand() % (unsigned int)(hi - lo + 1));
}

static float RandF()
{
	return (float)(NextRand() >> 8) / 16777216.0f;
}

// -----------------------------------------------------------------------------
// 엔티티 데이터
// -----------------------------------------------------------------------------

enum Species { SP_TOMATOMA = 0, SP_BOAR, SP_COUNT };

struct SpeciesInfo
{
	const wchar_t* name;
	int   model;
	int   maxHp;
	int   xp;
	int   contactDamage;   // 0 이면 비선공
	float speed;
	float aggroRange;
	float scale;
	Col   body;
	Col   accent;
};

static const SpeciesInfo g_Species[SP_COUNT] =
{
	{ L"토마토마",   MODEL_TOMATOMA, 14, 8,  0, 1.10f, 0.0f, 1.00f,
	  Col(0.82f, 0.28f, 0.24f), Col(0.42f, 0.60f, 0.30f) },
	{ L"알밤멧돼지", MODEL_BOAR,     34, 22, 7, 2.35f, 6.5f, 1.00f,
	  Col(0.46f, 0.33f, 0.24f), Col(0.72f, 0.58f, 0.36f) },
};

// 선공 몬스터의 행동 상태.
//
// 이전에는 상태 없이 매 프레임 플레이어 쪽으로 직진하기만 했다. 그러면
// 도착한 뒤에도 계속 밀고 들어와 몸을 비비게 되고, 여러 마리가 같은 목표를
// 향하니 한 점에 겹쳐 쌓인다. 접근 -> 준비 -> 돌진 -> 경직 사이클로 끊어야
// 각자 다른 타이밍에 움직이면서 공간이 생긴다.
enum MonState
{
	MS_WANDER = 0,
	MS_CHASE,
	MS_WINDUP,
	MS_CHARGE,
	MS_RECOVER,
	MS_FLEE        // 비선공 전용
};

enum ItemKind { IK_BERRY = 0, IK_MEAT, IK_CORE, IK_COUNT };

struct ItemInfo
{
	const wchar_t* name;
	Col            color;
};

static const ItemInfo g_Items[IK_COUNT] =
{
	{ L"토마토마 열매", Col(0.86f, 0.34f, 0.28f) },
	{ L"멧돼지 등심",   Col(0.78f, 0.46f, 0.44f) },
	{ L"미식핵",        Col(0.95f, 0.84f, 0.42f) },
};

// 무기. 판정 거리와 부채꼴 폭은 무기가 정한다.
//
// 맨손은 1.75 타일 / 120도였는데, 선공 몬스터가 빙빙 도는 대기 거리
// (1.35~2.3 타일)보다 짧아서 돌진이 끝날 때까지 칠 수가 없었다.

// 국자 치수. 길이는 "지면과 평행한 월드 방향으로 잰 px" 이고, 화면에는
// 아이소 투영으로 눕혀서 그린다 (정면 방향은 절반으로 짧아진다).
static const float LADLE_HAND_R = 14.0f;   // 휘두를 때 몸통 중심에서 손까지
static const float LADLE_HANDLE = 56.0f;   // 자루 길이
static const float LADLE_GRIP   = 8.0f;    // 자루 끝에서 손까지
static const float LADLE_R      = 12.0f;   // 머리(그릇) 반지름
static const float LADLE_DEPTH  = 11.0f;   // 그릇 깊이 (화면 px)
// 실제 국자는 자루가 그릇 위로 꺾여 올라가 있어서, 자루를 수평으로 쥐어도
// 그릇이 자루 끝보다 아래에 매달린다. 자루 기준 "아래" 방향으로 이만큼 내린다.
static const float LADLE_NECK_DROP = 5.0f;
// 그릇을 자루 끝 쪽으로 당겨 붙이는 양 (자루 방향 px). 0 이면 입구 테두리가
// 자루 끝에 딱 닿는다. 키울수록 자루가 그릇 안으로 파고들어 짧고 뭉툭해 보인다
static const float LADLE_HEAD_TUCK = 5.0f;

// 판정 거리는 그림에서 나온다. 국자 머리 바깥 끝까지의 길이를 타일로 바꾸고
// 몬스터 몸 반경만큼 더한다. 지면 방향 1 타일 = TILE_W / sqrt(2) px.
static const float LADLE_REACH_TILES =
	(LADLE_HAND_R + LADLE_HANDLE - LADLE_GRIP + LADLE_R * 2.0f - LADLE_HEAD_TUCK)
		/ (TILE_W * 0.70710678f)
	+ 0.45f;

enum WeaponKind { WP_LADLE = 0, WP_COUNT };

struct WeaponInfo
{
	const wchar_t* name;
	float range;    // 타일
	float arcDot;   // 정면과의 내적 하한. 0.30 이면 좌우 약 72도
};

// 국자는 머리 위로 들어올렸다가 정면으로 내려친다. 가로로 쓸던 때(좌우
// 72도)보다 궤적이 좁으므로 판정 부채꼴도 좌우 60도로 줄인다.
static const WeaponInfo g_Weapons[WP_COUNT] =
{
	{ L"국자", LADLE_REACH_TILES, 0.50f },
};

enum PropType
{
	PROP_TREE = 0,   // 활엽수
	PROP_ROCK,
	PROP_FIRE,       // 모닥불
	PROP_PINE,       // 침엽수
	PROP_BUSH
};

// =============================================================================
// Actor
//
// 화면에 놓이는 것은 전부 여기 있는 Actor 다. 위치는 Actor 가 갖고, 나머지
// 게임 상태는 각 클래스의 필드로 둔다. 위치는 부모 기준이지만 이 레벨의
// 그룹 노드는 전부 원점에 있으므로 GetX/GetY 가 곧 월드 좌표다.
// =============================================================================

// 지면. 타일 데이터는 청크 캐시(TileAt)에 있고, 이 Actor 는 그리는 일만 한다.
//
// 지면은 두 겹이다.
//   바닥  TerrainLayer. 타일마다 마름모를 그리지 않고, 셰이더가 픽셀마다
//         주변 타일 종류를 섞고 경계를 노이즈로 휘게 만든다. 격자 선이 없고
//         풀·길·물·숲의 경계가 곡선이 된다. draw call 1. 숲이 끝없으므로
//         플레이어 둘레 창(7x7 청크)만 텍스처로 올리고, 셰이더 노이즈는
//         창이 아니라 월드 좌표로 푼다 — 창이 옮겨 가도 경계가 튀지 않는다.
//   장식  잡초·자갈. 청크마다 정적 배치 하나 (ChunkDecorActor). 
class GroundActor : public Actor
{
public:
	GroundActor();

	// 지형 창을 바꾼다. tiles 는 w*w, (ox, oy) 는 창의 월드 타일 원점
	void SetWindow(const unsigned char* tiles, int w, int ox, int oy);

protected:
	virtual void OnRender(const RenderContext& rc, float sx, float sy);

private:
	void Bake(const RenderContext& rc);

	TerrainLayer m_Terrain;
	bool         m_Baked;
};

// 청크 하나의 바닥 장식(잡초·자갈). 청크가 올라올 때 생기고, 처음 그려질 때
// 정적 배치(GPU 버퍼)로 한 번 굽는다. 청크가 내려가면 버퍼째 사라진다
class ChunkDecorActor : public Actor
{
public:
	ChunkDecorActor(int cx, int cy);

protected:
	virtual void OnRender(const RenderContext& rc, float sx, float sy);

private:
	void Bake(const RenderContext& rc);

	int         m_CX, m_CY;
	StaticBatch m_Decor;
	bool        m_Baked;
};

class PropActor : public Actor
{
public:
	PropActor(int type, float x, float y, float phase, float scale, float tint);

	int   type;
	float phase;
	float scale;   // 개체별 크기 편차. 같은 크기가 늘어서면 숲으로 안 보인다
	float tint;    // 개체별 색 변주 (0..1). 월드 좌표 해시라 셀 기준 로컬 좌표로는 못 구한다

protected:
	virtual void OnRender(const RenderContext& rc, float sx, float sy);

private:
	// 프롭은 움직이지 않지만 몬스터·플레이어와 깊이 순서가 섞이므로 정적
	// 배치로 뺄 수 없다. 대신 도형 목록을 처음 한 번 기록해 두고 매 프레임
	// 재생한다 (모델 관절 계산, 팔레트, 해시를 건너뛴다). 바람 흔들림과
	// 비침·대기 원근은 GPU 가 풀기 때문에 기록이 낡지 않는다.
	void Record(const RenderContext& rc);
	void DrawShapes(float sx, float sy);

	std::vector<ShapeInstance> m_Cache;
	bool m_Cached;
};

static const long long NO_HOME = (long long)0x7FFFFFFFFFFFFFFFLL;

class MonsterActor : public Actor
{
public:
	MonsterActor(int species, float x, float y);

	int   species;
	float homeX, homeY;
	float tgtX, tgtY;
	float wait;
	float phase;
	float faceX;
	float dirX, dirY;  // 스프라이트 방향 (월드, 단위 벡터). faceX 는 SDF 좌우 반전용
	bool  moving;
	int   hp;
	float hurtFlash;
	float knockX, knockY;

	int   state;
	float stateT;      // 현재 상태 경과 시간
	float chargeX;     // 돌진 시작 시 고정한 방향
	float chargeY;
	float atkCd;

	// 우두머리 (2막 목표). 크기·체력·접촉 피해가 따로다
	bool  boss;
	float sizeMul;
	int   maxHp;
	long long homeKey; // 태어난 청크 (그 청크가 내려가면 같이 내려간다). NO_HOME = 상주
	int   tier;        // 숲의 깊이 단계 — 체력·피해·경험치 배율

	void SetTier(int t);

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);

private:
	void SetState(int s);
	void Move(float vx, float vy, float dt);
	void WanderStep(float speed, float dt, float* mvx, float* mvy);
};

class DropActor : public Actor
{
public:
	DropActor(int kind, float x, float y);

	int   kind;
	float bob;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 한 프레임의 사람 포즈. 몸과 손에 쥔 무기가 같은 값을 써야 무기가 손에서
// 떨어지지 않는다.
struct PlayerPose
{
	float ang[HJ_COUNT];
	float off[HJ_COUNT * 2];
	float squash;
	int   flags;       // 손 앞뒤 플래그
	float bob;
	float weaponDir;   // 국자가 뻗은 월드 방향 (라디안, 지면 평면)
	float weaponPitch; // 지면에서 올라간 각 (라디안). 음수면 머리가 아래
	float side;        // 손 쪽 회전 부호
	bool  swinging;    // 궤적을 그릴 구간 (내려치는 중)
};

class PlayerActor : public Actor
{
public:
	PlayerActor();

	void    GetPose(PlayerPose* out) const;
	Palette MakePalette() const;

	float faceX, faceY;
	float flipX;        // 마지막으로 향한 화면 좌우. 정면/후면 이동 중엔 유지된다
	float walkPhase;
	bool  walking;

	int   hp;
	int   level;
	int   xp;
	int   statPoints;

	int   str;   // 공격력
	int   vit;   // 최대 체력
	int   agi;   // 공격 속도 / 이동 속도

	float attackTimer;    // 공격 모션 경과 시간 (음수 = 공격 중 아님)
	float attackCooldown;
	bool  attackHitDone;

	float hurtFlash;
	float invuln;

	int   weapon;
	int   bag[IK_COUNT];

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 플레이어가 쥔 무기. 플레이어의 자식 노드라 위치는 부모를 따라오고, 모양은
// 부모의 포즈에서 앞손 관절 위치를 받아 그린다. 손이 몸통 앞에 있으면
// 플레이어 바로 뒤에, 뒤로 돌아가 있으면 바로 앞에 그려지도록 깊이
// 바이어스를 매 프레임 바꾼다.
class WeaponActor : public Actor
{
public:
	WeaponActor();

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 떠오르는 글자. 월드에 붙어 있지만 줌과 사후처리를 받으면 안 되므로
// 오버레이 레이어로 EndFrame 뒤에 그린다.
class FloatTextActor : public Actor
{
public:
	FloatTextActor(float x, float y, const wchar_t* s, const Col& c);

	float   life;
	wchar_t text[24];
	Col     color;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 쓰러진 미식종이 빙글 돌며 작아지고 빛이 되어 사라지는 연출 (유혈 없음).
// 몬스터 Actor 는 쓰러지는 즉시 지우고 이 Actor 를 그 자리에 둔다. 스프라이트가
// 없으면 만들지 않는다
class CatchFxActor : public Actor
{
public:
	CatchFxActor(int species, float x, float y, float dirX, float dirY);

	int   species;
	float t;
	float dirX, dirY;
	float size;        // 우두머리는 크게

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 라이벌 레오 — 협회 수석 견습. 2막 처음과 우두머리를 잡은 뒤에 나타나
// 몇 마디 하고 떠난다. 그리는 것은 Cast::DrawVillager (주민 스프라이트 + 붉은 옷)
class RivalActor : public Actor
{
public:
	RivalActor(float x, float y);

	float faceX, faceY;
	float phase;
	bool  leaving;
	float leaveX, leaveY;   // 떠나는 방향 (단위 벡터)
	float leaveT;

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// 숲의 출입구 — 마을로 가는 길(서쪽), 북부 숲으로 넘어가는 고개(북쪽).
// 밟으면 그쪽 지역으로 간다. 고개는 몸이 단련돼야(레벨) 넘는다
class PortalActor : public Actor
{
public:
	PortalActor(float x, float y, int dest, float pushX, float pushY);

	float t;
	int   dest;            // World::Region
	float pushX, pushY;    // 막혔을 때 되돌려 보내는 방향

protected:
	virtual void OnUpdate(float dt);
	virtual void OnRender(const RenderContext& rc, float sx, float sy);
};

// -----------------------------------------------------------------------------
// 씬 그래프
//
//   root
//    +- ground          GroundActor
//    +- props           (비활성 — 갱신할 것이 없다)
//    |   +- cell[0,0]   PropActor ...     셀 원점 기준 로컬 좌표
//    |   +- cell[1,0]   PropActor ...
//    |   ...
//    +- player          PlayerActor
//    +- monsters        MonsterActor ...
//    +- drops           DropActor ...
//    +- texts           FloatTextActor ...
//
// 형제 순서가 곧 갱신 순서다. 플레이어가 먼저 움직이고 공격 판정을 낸 뒤
// 몬스터가 반응해야 이전 동작과 같다.
//
// 프롭은 수가 가장 많고 움직이지 않으므로 16x16 타일 청크 그룹으로 묶는다
// (아래 "청크 스트리밍"). 청크 그룹의 서브트리 경계는 한 번 계산하면 바뀌지
// 않고, 화면 밖 청크는 안의 프롭을 하나도 보지 않고 버려진다. 플레이어에게서
// 먼 청크는 아예 씬 그래프에서 내린다.
//
// 몬스터·드롭은 움직이므로 청크에 넣으면 경계를 넘을 때마다 부모를 옮겨야
// 한다. 평평한 그룹에 두고, 몬스터는 태어난 청크 번호(home)만 기억해 그
// 청크가 내려갈 때 같이 내려간다.
// -----------------------------------------------------------------------------


static SceneGraph   g_Scene;
static PlayerActor* g_Player   = 0;
static Actor*       g_PropGroup = 0;
static Actor*       g_MonGroup  = 0;
static Actor*       g_DropGroup = 0;
static Actor*       g_FxGroup   = 0;
static Actor*       g_TextGroup = 0;
static Actor*       g_StoryGroup = 0;   // 라이벌, 출구

// ---- 2막 진행 ----------------------------------------------------------------
// 진행 플래그(우두머리, 쪽지)는 World 에 있다 — 숲을 나갔다 와도, 껐다 켜도 남는다
static const int BOSS_HP    = 260;
static const int BOSS_HIT   = 14;
static const float BOSS_SIZE = 1.75f;


struct LineL1
{
	const wchar_t* who;
	const wchar_t* l1;
	const wchar_t* l2;
};
static std::vector<LineL1> g_Lines;
static size_t g_LineIdx;
static int    g_AfterDialog;   // 대사가 끝나면 할 일 (AfterDialog 열거)

enum AfterDialog { AD_NONE = 0, AD_RIVAL_LEAVE };

static void Say(const wchar_t* who, const wchar_t* l1, const wchar_t* l2 = 0)
{
	LineL1 l = { who, l1, l2 };
	g_Lines.push_back(l);
}

static bool DialogOpen()
{
	return g_LineIdx < g_Lines.size();
}

static RivalActor* FindRival()
{
	if (!g_StoryGroup) return 0;
	const std::vector<Actor*>& ch = g_StoryGroup->GetChildren();
	for (size_t i = 0; i < ch.size(); ++i)
	{
		if (ch[i]->IsDestroyed()) continue;
		RivalActor* r = dynamic_cast<RivalActor*>(ch[i]);
		if (r) return r;
	}
	return 0;
}

// ---- 블렌더 스프라이트 (Art/scripts). 아틀라스는 Game::Init 이 읽어 올린다 ----
// 하나라도 없으면 그 개체만 예전 SDF 모델로 그린다
struct LevelSprites
{
	bool ok;
	int  playerIdle, playerWalk, playerAttack;   // rino_ladle.* — 국자를 쥔 리노
	int  monIdle[SP_COUNT], monMove[SP_COUNT], monCaught[SP_COUNT];
	int  boarWindup, boarCharge;
	int  item[IK_COUNT];
	int  tree, pine, bush, rock, campfire;
};
static LevelSprites g_LSpr;

// 배율: 리노·토마토마는 튜토리얼과 같게. 멧돼지는 예전 SDF 모델 크기에 맞춘다
static const float PLAYER_SPRITE_SCALE   = 0.9f;
static const float TOMATOMA_SPRITE_SCALE = 1.3f;
static const float BOAR_SPRITE_SCALE     = 1.25f;
static const float ITEM_SPRITE_SCALE     = 1.2f;

static void LoadLevelSprites()
{
	PROFILE_SCOPE("level1.sprite_load");
	LevelSprites& L = g_LSpr;
	L.ok = SharedSpritesReady();
	const SpriteAtlas& sa = SharedSprites();
	L.playerIdle   = sa.FindAnim("rino_ladle.idle");
	L.playerWalk   = sa.FindAnim("rino_ladle.walk");
	L.playerAttack = sa.FindAnim("rino_ladle.attack");
	static const char* const MOB[SP_COUNT]  = { "tomatoma", "boar" };
	static const char* const MOVE[SP_COUNT] = { "hop", "run" };
	char nm[64];
	for (int i = 0; i < SP_COUNT; ++i)
	{
		snprintf(nm, sizeof(nm), "%s.idle", MOB[i]);    L.monIdle[i] = sa.FindAnim(nm);
		snprintf(nm, sizeof(nm), "%s.%s", MOB[i], MOVE[i]); L.monMove[i] = sa.FindAnim(nm);
		snprintf(nm, sizeof(nm), "%s.caught", MOB[i]);  L.monCaught[i] = sa.FindAnim(nm);
	}
	L.boarWindup = sa.FindAnim("boar.windup");
	L.boarCharge = sa.FindAnim("boar.charge");
	static const char* const ITEM[IK_COUNT] = { "item_berry", "item_meat", "item_core" };
	for (int i = 0; i < IK_COUNT; ++i) L.item[i] = sa.FindSprite(ITEM[i]);
	L.tree     = sa.FindSprite("tree");
	L.pine     = sa.FindSprite("pine");
	L.bush     = sa.FindSprite("bush");
	L.rock     = sa.FindSprite("rock");
	L.campfire = sa.FindSprite("campfire");
	printf("[Level1] sprites %s: player %s, boar %s, items %d/%d\n", L.ok ? "on" : "off",
		(L.playerIdle >= 0 && L.playerWalk >= 0 && L.playerAttack >= 0) ? "ok" : "missing",
		(L.monIdle[SP_BOAR] >= 0 && L.boarWindup >= 0 && L.boarCharge >= 0) ? "ok" : "missing",
		(L.item[0] >= 0) + (L.item[1] >= 0) + (L.item[2] >= 0), (int)IK_COUNT);
}

static bool PlayerSpriteReady()
{
	return g_LSpr.ok && g_LSpr.playerIdle >= 0 && g_LSpr.playerWalk >= 0 &&
		g_LSpr.playerAttack >= 0;
}

static bool MonSpriteReady(int species)
{
	if (!g_LSpr.ok) return false;
	if (g_LSpr.monIdle[species] < 0 || g_LSpr.monMove[species] < 0) return false;
	if (species == SP_BOAR) return g_LSpr.boarWindup >= 0 && g_LSpr.boarCharge >= 0;
	return true;
}

static float MonSpriteScale(int species)
{
	return (species == SP_BOAR ? BOAR_SPRITE_SCALE : TOMATOMA_SPRITE_SCALE) *
		g_Species[species].scale;
}

// 프롭 스프라이트 (없으면 -1)
static int PropSprite(int type)
{
	if (!g_LSpr.ok) return -1;
	switch (type)
	{
	case PROP_TREE: return g_LSpr.tree;
	case PROP_PINE: return g_LSpr.pine;
	case PROP_BUSH: return g_LSpr.bush;
	case PROP_ROCK: return g_LSpr.rock;
	case PROP_FIRE: return g_LSpr.campfire;
	default:        return -1;
	}
}

static int   XpToNext(int level)           { return 25 + (level - 1) * 18; }
static int   MaxHp(const PlayerActor& p)   { return 40 + p.vit * 12; }
static int   AtkPower(const PlayerActor& p){ return 6 + p.str * 3; }
static float AtkCooldown(const PlayerActor& p)
{
	float cd = 0.55f - p.agi * 0.025f;
	return cd < 0.22f ? 0.22f : cd;
}
static float MoveSpeed(const PlayerActor& p) { return 4.20f + p.agi * 0.12f; }

static const float ATTACK_MOTION = 0.30f;

// 판정 시점(모션 비율). 내려친 국자가 바닥에 닿는 순간이다 (LadlePitch 의
// 내려치기 구간 끝). 들어올리는 동안에는 맞지 않는다.
static const float ATTACK_HIT_T  = 0.54f;

// -----------------------------------------------------------------------------
// 상태
// -----------------------------------------------------------------------------

static float g_Time;
static bool  g_Key[256];
static bool  g_StatPanel;
static int   g_Kills;
static int   g_MonSpawned[SP_COUNT];   // 모니터용 — 이번 맵에 처음 놓인 수


// -----------------------------------------------------------------------------
// 유틸
// -----------------------------------------------------------------------------

// 정수 해시 — 숲이 끝없으므로 좌표가 아주 커져도 품질이 같아야 한다.
// (sin 기반 해시는 좌표가 수천을 넘으면 float 정밀도가 모자라 무늬가 반복된다)
static float Hash(int x, int y)
{
	unsigned int h = (unsigned int)x * 0x8da6b343u ^ (unsigned int)y * 0xd8163841u;
	h ^= h >> 16;
	h *= 0x7feb352du;
	h ^= h >> 15;
	h *= 0x846ca68bu;
	h ^= h >> 16;
	return (float)(h & 0x00FFFFFFu) / 16777216.0f;
}

static void IsoToScreen(float wx, float wy, float* sx, float* sy)
{
	*sx = (wx - wy) * (TILE_W * 0.5f);
	*sy = (wx + wy) * (TILE_H * 0.5f);
}

// 줌은 렌더러가 제출 직전에 걸어 준다. 하지만 텍스트처럼 EndFrame 뒤에
// 그리는 것은 줌이 꺼진 상태라, 좌표를 직접 옮겨 줘야 자리가 맞는다.
static void ZoomPoint(float* sx, float* sy)
{
	float ox = SCR_W * 0.5f;
	float oy = SCR_H * 0.5f;
	*sx = ox + (*sx - ox) * WORLD_ZOOM;
	*sy = oy + (*sy - oy) * WORLD_ZOOM;
}


static void AddText(float x, float y, const wchar_t* s, const Col& c)
{
	g_TextGroup->AddChild(new FloatTextActor(x, y, s, c));
}

// =============================================================================
// 맵 생성 — 끝없는 숲
//
// 숲에는 가장자리가 없다. 타일은 청크(16x16) 단위로 필요할 때 만든다.
//
//   중심부 (0..191, 0..191)  손으로 정한 장소 — 마을 길, 야영지, 우두머리의
//                             빈터, 북부 고개 — 와 그 사이 오솔길. 한 번 짜서 둔다
//   그 바깥 전부              같은 노이즈 숲 + 청크 해시로 흩은 야영지(모닥불).
//                             좌표만 주면 언제 만들어도 같은 타일이 나온다
//
// 그래서 멀리 갔다 와도, 세이브를 불러도 같은 숲이다. 만든 청크 타일은 캐시에
// 두고, 캐시가 커지면 멀리 있는 것부터 버린다 (다시 오면 다시 만든다).
//
// 화면 기준 방향 (sx = x - y, sy = x + y):
//   왼쪽  = 마을로 가는 길       위 = 북부 숲 고개
//   가운데 = 야영지               오른쪽 = 우두머리의 빈터
// 야영지에서 멀어질수록 미식종이 세진다 (깊이 = 난이도).
// =============================================================================

static const unsigned int FOREST_SEED = 20261207u;

static const int   CORE = 192;                          // 손으로 정한 중심부 크기
static const float GATE_W_X = 9.0f,   GATE_W_Y = 150.0f;   // 마을로 (서쪽 끝)
static const float ARRIVE_W_X = 14.0f, ARRIVE_W_Y = 145.0f;
static const float GATE_N_X = 30.0f,  GATE_N_Y = 22.0f;    // 북부 숲 고개
static const float ARRIVE_N_X = 35.0f, ARRIVE_N_Y = 27.5f;
static const float CAMP_X = 92.0f,    CAMP_Y = 98.0f;      // 숲 한가운데 야영지
static const float BOSS_X = 160.0f,   BOSS_Y = 44.0f;      // 우두머리의 빈터
static const float BOSS_ARENA_R = 9.5f;

static const float FIRES[][2] = {
	{ 92.5f, 98.5f }, { 50.5f, 128.5f }, { 130.5f, 70.5f }, { 120.5f, 140.5f }
};
static const int FIRE_COUNT = 4;

static float g_SpawnX = ARRIVE_W_X, g_SpawnY = ARRIVE_W_Y;   // 쓰러지면 돌아오는 곳

static unsigned char g_Core[CORE][CORE];

static const int CHUNK = 16;

static int FloorDiv(int a, int b)
{
	return (a >= 0) ? a / b : -((-a + b - 1) / b);
}

static long long ChunkKey(int cx, int cy)
{
	return ((long long)cx << 32) ^ (long long)(unsigned int)cy;
}

static bool IsCoreChunk(int cx, int cy)
{
	return cx >= 0 && cy >= 0 && cx < CORE / CHUNK && cy < CORE / CHUNK;
}

static float ValueNoise(float x, float y)
{
	float ix = floorf(x), iy = floorf(y);
	float fx = x - ix, fy = y - iy;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	int cx = (int)ix, cy = (int)iy;
	float a = Hash(cx, cy), b = Hash(cx + 1, cy);
	float c = Hash(cx, cy + 1), d = Hash(cx + 1, cy + 1);
	float lo = a + (b - a) * fx;
	float hi = c + (d - c) * fx;
	return lo + (hi - lo) * fy;
}

static float ForestField(float x, float y)
{
	return 0.58f * ValueNoise(x / 13.0f + 3.1f, y / 13.0f + 7.7f)
		+ 0.30f * ValueNoise(x / 6.0f + 11.3f, y / 6.0f + 1.9f)
		+ 0.12f * ValueNoise(x / 2.7f + 5.5f, y / 2.7f + 9.1f);
}

// 노이즈만으로 정하는 타일 — 빽빽한 숲 덩어리와 연못. 풀밭이 넉넉히 이어지게
// (풀이 반을 넘어야 덩어리 사이로 길이 끊기지 않는다) 숲 문턱을 높게 잡았다
static unsigned char BaseTile(int x, int y)
{
	float f = ForestField((float)x, (float)y);
	if (f > 0.60f) return T_THICK;
	if (f < 0.28f) return T_WATER;
	return T_GRASS;
}

// 중심부 밖 청크 하나에 야영지가 있는가 (그 청크 안의 자리까지)
static bool WildCamp(int cx, int cy, float* fx, float* fy)
{
	if (IsCoreChunk(cx, cy)) return false;
	if (Hash(cx * 7 + 101, cy * 13 + 59) > 0.07f) return false;
	*fx = cx * CHUNK + 8.5f + (Hash(cx * 3 + 5, cy * 11 + 2) - 0.5f) * 6.0f;
	*fy = cy * CHUNK + 8.5f + (Hash(cx * 17 + 9, cy * 5 + 31) - 0.5f) * 6.0f;
	return true;
}

static unsigned char GenTile(int x, int y)
{
	if (x >= 0 && y >= 0 && x < CORE && y < CORE) return g_Core[y][x];

	// 둘레 청크의 야영지 공터 — 공터는 청크 경계를 넘을 수 있어서 이웃도 본다
	int cx = FloorDiv(x, CHUNK), cy = FloorDiv(y, CHUNK);
	for (int dy = -1; dy <= 1; ++dy)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			float fx, fy;
			if (!WildCamp(cx + dx, cy + dy, &fx, &fy)) continue;
			float ddx = x + 0.5f - fx, ddy = y + 0.5f - fy;
			float d2 = ddx * ddx + ddy * ddy;
			if (d2 < 0.5f) return T_EMBER;
			if (d2 < 4.5f * 4.5f) return T_GRASS;
		}
	}
	return BaseTile(x, y);
}

// ---- 타일 캐시 ----------------------------------------------------------------

struct ChunkTiles
{
	unsigned char t[CHUNK][CHUNK];
};

static std::unordered_map<long long, ChunkTiles*> g_TileCache;
static long long   g_LastTileKey = 0x7FFFFFFFFFFFFFFFLL;
static ChunkTiles* g_LastTiles = 0;

static ChunkTiles* TilesOf(int cx, int cy)
{
	long long key = ChunkKey(cx, cy);
	if (key == g_LastTileKey && g_LastTiles) return g_LastTiles;
	std::unordered_map<long long, ChunkTiles*>::iterator it = g_TileCache.find(key);
	ChunkTiles* ct;
	if (it != g_TileCache.end())
	{
		ct = it->second;
	}
	else
	{
		ct = new ChunkTiles;
		for (int ly = 0; ly < CHUNK; ++ly)
			for (int lx = 0; lx < CHUNK; ++lx)
				ct->t[ly][lx] = GenTile(cx * CHUNK + lx, cy * CHUNK + ly);
		g_TileCache[key] = ct;
		PROFILE_COUNT("level1.chunk_tiles_generated", 1);
	}
	g_LastTileKey = key;
	g_LastTiles = ct;
	return ct;
}

static unsigned char TileAt(int x, int y)
{
	int cx = FloorDiv(x, CHUNK), cy = FloorDiv(y, CHUNK);
	return TilesOf(cx, cy)->t[y - cy * CHUNK][x - cx * CHUNK];
}

static bool IsSolid(float wx, float wy)
{
	unsigned char t = TileAt((int)floorf(wx), (int)floorf(wy));
	return t == T_THICK || t == T_WATER;
}

static void ClearTileCache()
{
	for (std::unordered_map<long long, ChunkTiles*>::iterator it = g_TileCache.begin();
		it != g_TileCache.end(); ++it)
		delete it->second;
	g_TileCache.clear();
	g_LastTiles = 0;
	g_LastTileKey = 0x7FFFFFFFFFFFFFFFLL;
}

// 캐시가 커지면 플레이어에게서 먼 청크 타일부터 버린다
static void TrimTileCache(int pcx, int pcy)
{
	if (g_TileCache.size() < 4096) return;
	for (std::unordered_map<long long, ChunkTiles*>::iterator it = g_TileCache.begin();
		it != g_TileCache.end();)
	{
		int cx = (int)(it->first >> 32);
		int cy = (int)(unsigned int)(it->first & 0xFFFFFFFFLL);
		int d = abs(cx - pcx);
		if (abs(cy - pcy) > d) d = abs(cy - pcy);
		if (d > 8)
		{
			delete it->second;
			it = g_TileCache.erase(it);
		}
		else ++it;
	}
	g_LastTiles = 0;
	g_LastTileKey = 0x7FFFFFFFFFFFFFFFLL;
}

// ---- 중심부 ---------------------------------------------------------------------

static void CoreDisc(float cx, float cy, float r, unsigned char tile)
{
	for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); ++y)
	{
		for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); ++x)
		{
			if (x < 0 || y < 0 || x >= CORE || y >= CORE) continue;
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			if (dx * dx + dy * dy <= r * r) g_Core[y][x] = tile;
		}
	}
}

// 두 점을 구불구불한 오솔길로 잇는다. 숲과 물을 뚫는다 (여울·벌목한 길)
static void CarveTrail(float ax, float ay, float bx, float by, float seed)
{
	float L = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
	if (L < 0.01f) return;
	float px = -(by - ay) / L, py = (bx - ax) / L;
	int n = (int)(L * 2.0f);
	for (int i = 0; i <= n; ++i)
	{
		float u = (float)i / (float)n;
		float w = sinf(u * PI_F * 3.0f + seed) * 4.0f * sinf(u * PI_F);
		CoreDisc(ax + (bx - ax) * u + px * w, ay + (by - ay) * u + py * w, 1.35f, T_TRAIL);
	}
}

static void GenerateCore()
{
	for (int y = 0; y < CORE; ++y)
		for (int x = 0; x < CORE; ++x)
			g_Core[y][x] = BaseTile(x, y);

	// 장소
	CoreDisc(CAMP_X, CAMP_Y, 7.0f, T_GRASS);
	CoreDisc(BOSS_X, BOSS_Y, BOSS_ARENA_R, T_GRASS);
	CoreDisc(GATE_W_X + 2.0f, GATE_W_Y - 2.0f, 5.0f, T_GRASS);
	CoreDisc(GATE_N_X + 2.0f, GATE_N_Y + 2.0f, 5.0f, T_GRASS);
	CoreDisc(50.0f, 128.0f, 4.0f, T_GRASS);
	CoreDisc(130.0f, 70.0f, 4.0f, T_GRASS);
	CoreDisc(120.0f, 140.0f, 5.0f, T_GRASS);
	CoreDisc(60.0f, 60.0f, 4.0f, T_GRASS);

	// 오솔길 — 마을 길 → 야영지 → 우두머리, 야영지 → 북부 고개, 야영지 → 남쪽 빈터
	CarveTrail(GATE_W_X, GATE_W_Y, 50.0f, 128.0f, 0.3f);
	CarveTrail(50.0f, 128.0f, CAMP_X, CAMP_Y, 1.1f);
	CarveTrail(CAMP_X, CAMP_Y, 130.0f, 70.0f, 2.0f);
	CarveTrail(130.0f, 70.0f, BOSS_X, BOSS_Y, 0.7f);
	CarveTrail(CAMP_X, CAMP_Y, 60.0f, 60.0f, 2.6f);
	CarveTrail(60.0f, 60.0f, GATE_N_X, GATE_N_Y, 1.7f);
	CarveTrail(CAMP_X, CAMP_Y, 120.0f, 140.0f, 0.9f);

	for (int i = 0; i < FIRE_COUNT; ++i)
		g_Core[(int)FIRES[i][1]][(int)FIRES[i][0]] = T_EMBER;
}

// 모닥불 곁인가 — 중심부의 넷 + 둘레 청크의 야생 야영지
static bool NearFire(float x, float y, float r2)
{
	for (int i = 0; i < FIRE_COUNT; ++i)
	{
		float dx = FIRES[i][0] - x, dy = FIRES[i][1] - y;
		if (dx * dx + dy * dy < r2) return true;
	}
	int cx = FloorDiv((int)floorf(x), CHUNK), cy = FloorDiv((int)floorf(y), CHUNK);
	for (int dy = -1; dy <= 1; ++dy)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			float fx, fy;
			if (!WildCamp(cx + dx, cy + dy, &fx, &fy)) continue;
			float ex = fx - x, ey = fy - y;
			if (ex * ex + ey * ey < r2) return true;
		}
	}
	return false;
}

// 야영지에서의 거리 — 숲의 깊이
static float ForestDepth(float x, float y)
{
	float dx = x - CAMP_X, dy = y - CAMP_Y;
	return sqrtf(dx * dx + dy * dy);
}

// 깊이 단계. 중심부(반지름 ~110) 안은 1, 그 밖은 90 타일마다 한 단계
static int DepthTier(float x, float y)
{
	float d = ForestDepth(x, y) - 110.0f;
	if (d <= 0.0f) return 1;
	int t = 2 + (int)(d / 90.0f);
	return t > 9 ? 9 : t;
}

// =============================================================================
// 청크 스트리밍
//
// 끝없는 숲을 16x16 타일 청크로 나눈다. 플레이어가 있는 청크에서 체비셰프
// 거리 LOAD_R 안의 청크만 씬 그래프에 올라와 있다 (5x5 = 25개).
//
//   올릴 때  타일(캐시에 없으면 생성), 소품(나무·덤불·바위·모닥불) Actor,
//            바닥 장식(잡초·자갈) 정적 배치(청크별 VBO), 청크 씨앗 몬스터
//   내릴 때  소품·장식·몬스터를 버린다 (VBO 도 해제). 살아남은 수만 기억한다
//   바닥     플레이어 둘레 7x7 청크(112x112 타일)만 지형 텍스처 창으로 올린다.
//            청크를 넘을 때마다 창을 옮겨 다시 올린다 (1.2만 바이트)
//
// 내리는 거리(KEEP_R)를 올리는 거리보다 하나 크게 둬서, 경계에서 서성여도
// 같은 청크를 매 프레임 올렸다 내렸다 하지 않는다.
// =============================================================================

static const int   LOAD_R = 2;
static const int   KEEP_R = 3;
static const int   WIN_CHUNKS = 2 * KEEP_R + 1;          // 지형 창 (청크)
static const int   WIN_TILES = WIN_CHUNKS * CHUNK;       // 112
static const float RESPAWN_T = 60.0f;   // 사냥한 청크가 다시 차는 시간

struct Chunk
{
	Actor* props;
	Actor* decor;
	bool   loaded;
	bool   known;        // 한 번이라도 올라왔다 (아래 두 값이 유효)
	int    monsFull;     // 처음 채우는 수 (청크 씨앗으로 정해짐)
	int    monsLeft;     // 내릴 때 살아 있던 수
	float  respawnAt;    // 이 시각이 지나면 다시 가득 찬다
};

static std::unordered_map<long long, Chunk> g_Chunks;
static std::vector<long long> g_LoadedKeys;
static int   g_StreamCX = -999999, g_StreamCY = -999999;
static int   g_ChunksLoaded;
static int   g_ChunkLoadsTotal;
static Actor* g_LoadingCell = 0;   // AddProp 가 붙일 청크
static Actor* g_DecorGroup = 0;
static GroundActor* g_Ground = 0;
static unsigned char g_WinTiles[WIN_TILES * WIN_TILES];

// 월드 좌표로 받아 지금 올리는 청크 아래에 청크 기준 로컬 좌표로 붙인다
static void AddProp(int type, float wx, float wy, float phase, float scale)
{
	Actor* cell = g_LoadingCell;
	if (!cell) return;
	float tint = Hash((int)(wx * 7.0f), (int)(wy * 13.0f));
	cell->AddChild(new PropActor(type, wx - cell->GetX(), wy - cell->GetY(),
		phase, scale, tint));
}

static void PlaceProps(int x0, int y0)
{
	int x1 = x0 + CHUNK, y1 = y0 + CHUNK;

	// 바닥과 맞닿은 숲 타일에만 나무를 세운다. 숲 내부까지 세우면 보이지도
	// 않는 개체 수천 개를 정렬하게 된다.
	for (int y = y0; y < y1; ++y)
	{
		for (int x = x0; x < x1; ++x)
		{
			if (TileAt(x, y) != T_THICK) continue;

			bool edge =
				TileAt(x - 1, y) != T_THICK || TileAt(x + 1, y) != T_THICK ||
				TileAt(x, y - 1) != T_THICK || TileAt(x, y + 1) != T_THICK;
			if (!edge) continue;

			float r = Hash(x * 7, y * 13);

			int type;
			if (r > 0.86f)      type = PROP_ROCK;
			else if (r > 0.55f) type = PROP_PINE;
			else                type = PROP_TREE;

			// 타일 중앙에 정확히 꽂으면 격자가 드러난다
			float px = x + 0.30f + Hash(x * 3, y * 11) * 0.40f;
			float py = y + 0.30f + Hash(x * 11, y * 3) * 0.40f;
			float phase = Hash(x, y) * 6.28f;
			float scale = TREE_SCALE + Hash(x * 5, y * 17) * TREE_JITTER;
			AddProp(type, px, py, phase, scale);
		}
	}

	// 빈 땅 — 덤불과 돌멩이. 큰 나무만 있고 바닥이 비면 세트장처럼 보인다.
	for (int y = y0; y < y1; ++y)
	{
		for (int x = x0; x < x1; ++x)
		{
			if (TileAt(x, y) != T_GRASS) continue;
			float r = Hash(x * 23, y * 31);
			if (r < 0.90f) continue;

			int type = (r > 0.965f) ? PROP_ROCK : PROP_BUSH;
			float px = x + 0.18f + Hash(x * 13, y * 7) * 0.64f;
			float py = y + 0.18f + Hash(x * 7, y * 13) * 0.64f;
			float phase = r * 6.28f;
			float scale = (type == PROP_ROCK ? 0.50f : 0.80f) + Hash(x * 19, y * 5) * 0.35f;
			AddProp(type, px, py, phase, scale);
		}
	}

	// 모닥불 — 쉼터. 곁에 있으면 체력이 찬다
	for (int i = 0; i < FIRE_COUNT; ++i)
	{
		int fx = (int)FIRES[i][0], fy = (int)FIRES[i][1];
		if (fx < x0 || fy < y0 || fx >= x1 || fy >= y1) continue;
		AddProp(PROP_FIRE, FIRES[i][0], FIRES[i][1], i * 1.7f, 1.0f);
	}
	float wfx, wfy;
	if (WildCamp(FloorDiv(x0, CHUNK), FloorDiv(y0, CHUNK), &wfx, &wfy))
		AddProp(PROP_FIRE, wfx, wfy, Hash(x0, y0) * 6.28f, 1.0f);
}

// 청크 씨앗 난수 — 같은 청크는 언제 올려도 같은 자리에 같은 무리가 산다
static unsigned int ChunkRand(unsigned int* s)
{
	*s = *s * 1664525u + 1013904223u;
	return *s >> 8;
}

static unsigned int ChunkSeed(int cx, int cy, unsigned int salt)
{
	return FOREST_SEED ^ ((unsigned int)cx * 73856093u) ^ ((unsigned int)cy * 19349663u) ^ salt;
}

static bool InSafeZone(float x, float y)
{
	float dx = x - ARRIVE_W_X, dy = y - ARRIVE_W_Y;
	if (dx * dx + dy * dy < 100.0f) return true;          // 마을 길 어귀
	dx = x - ARRIVE_N_X; dy = y - ARRIVE_N_Y;
	if (dx * dx + dy * dy < 49.0f) return true;           // 북부 고개
	dx = x - CAMP_X; dy = y - CAMP_Y;
	if (dx * dx + dy * dy < 49.0f) return true;           // 야영지
	dx = x - BOSS_X; dy = y - BOSS_Y;
	if (dx * dx + dy * dy < BOSS_ARENA_R * BOSS_ARENA_R) return true;   // 우두머리는 혼자 지킨다
	if (NearFire(x, y, 25.0f)) return true;               // 모닥불 곁은 쉼터
	return false;
}

static int ChunkMonsterCap(int cx, int cy)
{
	unsigned int s = ChunkSeed(cx, cy, 0x9E3779B9u);
	int n = 2 + (int)(ChunkRand(&s) % 3u);
	// 깊은 숲은 무리가 크다
	if (DepthTier(cx * CHUNK + 8.0f, cy * CHUNK + 8.0f) >= 3) ++n;
	return n;
}

static void SpawnChunkMonsters(int cx, int cy, int count)
{
	if (count <= 0) return;
	unsigned int s = ChunkSeed(cx, cy, 977u);
	int placed = 0;
	for (int tries = 0; tries < count * 6 && placed < count; ++tries)
	{
		float mx = cx * CHUNK + 1.0f + (ChunkRand(&s) % 1000u) / 1000.0f * (CHUNK - 2.0f);
		float my = cy * CHUNK + 1.0f + (ChunkRand(&s) % 1000u) / 1000.0f * (CHUNK - 2.0f);
		float roll = (ChunkRand(&s) % 1000u) / 1000.0f;
		if (IsSolid(mx, my) || InSafeZone(mx, my)) continue;

		// 마을 길에서 멀어질수록 알밤멧돼지가 많다 — 깊이가 곧 난이도
		float dx = mx - ARRIVE_W_X, dy = my - ARRIVE_W_Y;
		float depth = sqrtf(dx * dx + dy * dy);
		float boarP = (depth - 30.0f) / 140.0f;
		if (boarP < 0.12f) boarP = 0.12f;
		if (boarP > 0.70f) boarP = 0.70f;
		int species = (roll < boarP) ? SP_BOAR : SP_TOMATOMA;

		MonsterActor* m = new MonsterActor(species, mx, my);
		m->homeKey = ChunkKey(cx, cy);
		m->SetTier(DepthTier(mx, my));
		g_MonGroup->AddChild(m);
		g_MonSpawned[species]++;
		++placed;
	}
}

static bool BossAlive()
{
	const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
	for (size_t i = 0; i < mons.size(); ++i)
	{
		if (mons[i]->IsDestroyed()) continue;
		if (static_cast<const MonsterActor*>(mons[i])->boss) return true;
	}
	return false;
}

static void SpawnBoss()
{
	MonsterActor* boss = new MonsterActor(SP_BOAR, BOSS_X, BOSS_Y);
	boss->boss = true;
	boss->homeKey = NO_HOME;   // 청크와 같이 내려가지 않는다 (빈터에 묶여 있다)
	boss->sizeMul = BOSS_SIZE;
	boss->maxHp = BOSS_HP;
	boss->hp = BOSS_HP;
	g_MonGroup->AddChild(boss);
}

static void LoadChunk(int cx, int cy)
{
	long long key = ChunkKey(cx, cy);
	Chunk& c = g_Chunks[key];
	if (c.loaded) return;
	if (!c.known)
	{
		c.known = true;
		c.monsFull = c.monsLeft = ChunkMonsterCap(cx, cy);
		c.respawnAt = 0.0f;
	}

	TilesOf(cx, cy);   // 타일을 먼저 만든다 (소품·장식·몬스터가 다 본다)

	c.props = g_Scene.CreateGroup(g_PropGroup);
	c.props->SetPosition((float)(cx * CHUNK), (float)(cy * CHUNK));
	g_LoadingCell = c.props;
	PlaceProps(cx * CHUNK, cy * CHUNK);
	g_LoadingCell = 0;

	ChunkDecorActor* d = new ChunkDecorActor(cx, cy);
	g_DecorGroup->AddChild(d);
	c.decor = d;

	int n = (g_Time >= c.respawnAt) ? c.monsFull : c.monsLeft;
	SpawnChunkMonsters(cx, cy, n);

	c.loaded = true;
	g_LoadedKeys.push_back(key);
	++g_ChunksLoaded;
	++g_ChunkLoadsTotal;
	PROFILE_COUNT("level1.chunk_loads", 1);
}

static void UnloadChunk(long long key)
{
	std::unordered_map<long long, Chunk>::iterator it = g_Chunks.find(key);
	if (it == g_Chunks.end() || !it->second.loaded) return;
	Chunk& c = it->second;

	if (c.props) c.props->Destroy();
	if (c.decor) c.decor->Destroy();
	c.props = c.decor = 0;

	int alive = 0;
	const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
	for (size_t i = 0; i < mons.size(); ++i)
	{
		if (mons[i]->IsDestroyed()) continue;
		MonsterActor* m = static_cast<MonsterActor*>(mons[i]);
		if (m->boss || m->homeKey != key) continue;
		++alive;
		m->Destroy();
	}
	// 잡은 만큼은 한동안 비어 있다. 다 잡았으면 RESPAWN_T 뒤에 다시 찬다
	if (alive < c.monsFull)
	{
		c.monsLeft = alive;
		c.respawnAt = g_Time + RESPAWN_T;
	}
	else
	{
		c.monsLeft = c.monsFull;
	}

	c.loaded = false;
	--g_ChunksLoaded;
	PROFILE_COUNT("level1.chunk_unloads", 1);
}

// 플레이어 둘레 7x7 청크를 지형 창으로 (셰이더는 창 밖을 창 가장자리 값으로 본다)
static void RebuildTerrainWindow(int pcx, int pcy)
{
	int ox = (pcx - KEEP_R) * CHUNK, oy = (pcy - KEEP_R) * CHUNK;
	for (int y = 0; y < WIN_TILES; ++y)
		for (int x = 0; x < WIN_TILES; ++x)
			g_WinTiles[y * WIN_TILES + x] = TileAt(ox + x, oy + y);
	if (g_Ground) g_Ground->SetWindow(g_WinTiles, WIN_TILES, ox, oy);
}

static void UpdateStreaming(bool force)
{
	int pcx = FloorDiv((int)floorf(g_Player->GetX()), CHUNK);
	int pcy = FloorDiv((int)floorf(g_Player->GetY()), CHUNK);
	if (!force && pcx == g_StreamCX && pcy == g_StreamCY) return;
	g_StreamCX = pcx;
	g_StreamCY = pcy;

	PROFILE_SCOPE("level1.streaming");
	for (int dy = -LOAD_R; dy <= LOAD_R; ++dy)
		for (int dx = -LOAD_R; dx <= LOAD_R; ++dx)
			LoadChunk(pcx + dx, pcy + dy);

	for (size_t i = 0; i < g_LoadedKeys.size();)
	{
		long long key = g_LoadedKeys[i];
		int cx = (int)(key >> 32);
		int cy = (int)(unsigned int)(key & 0xFFFFFFFFLL);
		int d = abs(cx - pcx);
		if (abs(cy - pcy) > d) d = abs(cy - pcy);
		if (d > KEEP_R)
		{
			UnloadChunk(key);
			g_LoadedKeys[i] = g_LoadedKeys.back();
			g_LoadedKeys.pop_back();
		}
		else ++i;
	}

	RebuildTerrainWindow(pcx, pcy);
	TrimTileCache(pcx, pcy);

	// 우두머리는 빈터가 올라와 있을 때만 깨어 있다
	int bcx = (int)BOSS_X / CHUNK, bcy = (int)BOSS_Y / CHUNK;
	std::unordered_map<long long, Chunk>::iterator bt = g_Chunks.find(ChunkKey(bcx, bcy));
	bool bossNear = bt != g_Chunks.end() && bt->second.loaded;
	if (bossNear && !World::S().bossCaught && !BossAlive()) SpawnBoss();
	if (!bossNear)
	{
		const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
		for (size_t i = 0; i < mons.size(); ++i)
		{
			MonsterActor* m = static_cast<MonsterActor*>(mons[i]);
			if (!m->IsDestroyed() && m->boss) m->Destroy();   // 다음에 오면 체력이 가득
		}
	}

	char buf[96];
	snprintf(buf, sizeof(buf), "\"cx\":%d,\"cy\":%d,\"loaded\":%d,\"tile_cache\":%d",
		pcx, pcy, g_ChunksLoaded, (int)g_TileCache.size());
	Profiler::Event("level1.stream", buf);
}

// =============================================================================
// 진입점
// =============================================================================

static bool g_Built = false;
static int  g_Travel = -1;          // 출입구를 밟았다 — SimpleGame 이 가져간다
static float g_GateMsgT = 0.0f;     // 고개가 막혔다는 말을 너무 자주 하지 않게

static void RivalIntro()
{
	float rx = ARRIVE_W_X + 1.4f, ry = ARRIVE_W_Y + 0.6f;
	if (IsSolid(rx, ry)) { rx = ARRIVE_W_X - 1.2f; ry = ARRIVE_W_Y + 1.0f; }
	if (IsSolid(rx, ry)) { rx = ARRIVE_W_X; ry = ARRIVE_W_Y + 1.6f; }
	g_StoryGroup->AddChild(new RivalActor(rx, ry));
	Say(L"레오", L"견습 허가증 받았다며? 시골 식당집 꼬마가.");
	Say(L"레오", L"이 숲 가장 안쪽, 해 뜨는 쪽 빈터에 알밤멧돼지 우두머리가 있다.",
		L"협회 수석 견습이 누군지, 그 녀석으로 보여 주지.");
	Say(L"리노", L"...난 재료만 있으면 돼.");
	Say(L"레오", L"재료? 하. 요리는 이기려고 하는 거다. 먼저 간다.");
	g_AfterDialog = AD_RIVAL_LEAVE;
	World::S().rivalMet = true;
}

// 숲 전체를 새로 짠다 (새 게임·불러오기). 청크는 비운 채로 두고 Enter 가 올린다
void Reset(unsigned int)
{
	double t0 = Profiler::NowMs();
	g_Seed = FOREST_SEED;
	g_Rng = FOREST_SEED;

	g_Scene.Clear();
	GroundActor* ground = new GroundActor();
	ground->SetDepthBias(-1.0e9f);   // 바닥 레이어 안에서 지형이 맨 먼저, 청크 장식이 그 위
	g_Scene.GetRoot()->AddChild(ground);
	g_Ground = ground;
	g_DecorGroup = g_Scene.CreateGroup();
	g_PropGroup = g_Scene.CreateGroup();
	g_PropGroup->SetActive(false);
	g_Player = new PlayerActor();
	g_Player->AddChild(new WeaponActor());   // 기본 무기 — 국자
	g_Scene.GetRoot()->AddChild(g_Player);
	g_MonGroup  = g_Scene.CreateGroup();
	g_DropGroup = g_Scene.CreateGroup();
	g_FxGroup   = g_Scene.CreateGroup();
	g_StoryGroup = g_Scene.CreateGroup();
	g_TextGroup = g_Scene.CreateGroup();

	ClearTileCache();
	GenerateCore();
	g_Chunks.clear();
	g_LoadedKeys.clear();
	g_StreamCX = g_StreamCY = -999999;
	g_ChunksLoaded = 0;
	for (int s = 0; s < SP_COUNT; ++s) g_MonSpawned[s] = 0;

	g_Lines.clear();
	g_LineIdx = 0;
	g_AfterDialog = AD_NONE;
	g_Travel = -1;
	g_SpawnX = ARRIVE_W_X;
	g_SpawnY = ARRIVE_W_Y;

	// 출입구 — 막혔을 때 되밀 방향은 도착 지점 쪽
	{
		float dx = ARRIVE_W_X - GATE_W_X, dy = ARRIVE_W_Y - GATE_W_Y, l = sqrtf(dx * dx + dy * dy);
		g_StoryGroup->AddChild(new PortalActor(GATE_W_X, GATE_W_Y, World::RG_VILLAGE, dx / l, dy / l));
		dx = ARRIVE_N_X - GATE_N_X; dy = ARRIVE_N_Y - GATE_N_Y; l = sqrtf(dx * dx + dy * dy);
		g_StoryGroup->AddChild(new PortalActor(GATE_N_X, GATE_N_Y, World::RG_NORTH, dx / l, dy / l));
	}

	g_Player->SetPosition(ARRIVE_W_X, ARRIVE_W_Y);
	g_Time = 0.0f;
	g_Kills = 0;
	g_StatPanel = false;
	for (int i = 0; i < 256; ++i) g_Key[i] = false;

	g_Scene.Flush();
	g_Built = true;

	char buf[160];
	snprintf(buf, sizeof(buf), "\"seed\":%u,\"core\":%d,\"chunk\":%d,\"ms\":%.3f",
		g_Seed, CORE, CHUNK, Profiler::NowMs() - t0);
	Profiler::Event("level1.reset", buf);
}

// World 의 성장치를 플레이어에 싣는다 (들어올 때)
static void PullProgress()
{
	const World::Progress& p = World::S().prog;
	PlayerActor& pl = *g_Player;
	pl.level = p.level < 1 ? 1 : p.level;
	pl.xp = p.xp;
	pl.statPoints = p.points;
	pl.str = p.str < 1 ? 1 : p.str;
	pl.agi = p.agi < 1 ? 1 : p.agi;
	pl.vit = p.vit < 1 ? 1 : p.vit;
	pl.hp = (p.hp > 0 && p.hp <= MaxHp(pl)) ? p.hp : MaxHp(pl);
	pl.bag[IK_BERRY] = p.bag[World::IT_BERRY];
	pl.bag[IK_MEAT]  = p.bag[World::IT_MEAT];
	pl.bag[IK_CORE]  = p.bag[World::IT_CORE];
}

void SyncToWorld()
{
	if (!g_Built || !g_Player) return;
	World::Progress& p = World::S().prog;
	const PlayerActor& pl = *g_Player;
	p.level = pl.level; p.xp = pl.xp; p.points = pl.statPoints;
	p.str = pl.str; p.agi = pl.agi; p.vit = pl.vit; p.hp = pl.hp;
	p.bag[World::IT_BERRY] = pl.bag[IK_BERRY];
	p.bag[World::IT_MEAT]  = pl.bag[IK_MEAT];
	p.bag[World::IT_CORE]  = pl.bag[IK_CORE];
	World::S().posX = pl.GetX();
	World::S().posY = pl.GetY();
}

void Enter(int entry)
{
	if (!g_Built) Reset(0);
	PullProgress();

	float x = ARRIVE_W_X, y = ARRIVE_W_Y;
	if (entry == World::EN_FROM_NORTH) { x = ARRIVE_N_X; y = ARRIVE_N_Y; }
	else if (entry == World::EN_LOAD && !IsSolid(World::S().posX, World::S().posY))
	{
		x = World::S().posX;
		y = World::S().posY;
	}
	g_Player->SetPosition(x, y);
	g_Player->attackTimer = -1.0f;
	g_SpawnX = (entry == World::EN_FROM_NORTH) ? ARRIVE_N_X : ARRIVE_W_X;
	g_SpawnY = (entry == World::EN_FROM_NORTH) ? ARRIVE_N_Y : ARRIVE_W_Y;
	for (int i = 0; i < 256; ++i) g_Key[i] = false;
	g_Travel = -1;
	g_StatPanel = false;

	UpdateStreaming(true);
	if (!World::S().rivalMet && World::S().licensed) RivalIntro();
	g_Scene.Flush();
}

int TakeTravel()
{
	int t = g_Travel;
	g_Travel = -1;
	return t;
}

void Init(Renderer* renderer, int screenW, int screenH)
{
	R = renderer;
	SCR_W = screenW;
	SCR_H = screenH;
	Models::Load();
	g_Scene.SetProjection(TILE_W, TILE_H, 1.0f);
	LoadLevelSprites();     // Game::Init 이 아틀라스를 먼저 올린다 (SimpleGame.cpp)
	Reset(0);
}

// =============================================================================
// Actor 생성
// =============================================================================

PropActor::PropActor(int type_, float x, float y, float phase_, float scale_, float tint_)
	: type(type_), phase(phase_), scale(scale_), tint(tint_), m_Cached(false)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("prop");
	SetProfile(prof);
	SetPosition(x, y);

	// 나무가 크므로 위쪽 여유를 나무 높이만큼 잡는다. 밑동이 화면 아래로
	// 내려가도 수관은 아직 보인다.
	SetBounds(200.0f, 200.0f, 300.0f, 240.0f);
}

MonsterActor::MonsterActor(int species_, float x, float y)
	: species(species_),
	homeX(x), homeY(y), tgtX(x), tgtY(y),
	wait(RandF() * 2.0f), phase(RandF() * 6.28f),
	faceX(1.0f), dirX(0.7071f), dirY(0.7071f), moving(false),
	hp(g_Species[species_].maxHp),
	hurtFlash(0.0f), knockX(0.0f), knockY(0.0f),
	state(MS_WANDER), stateT(0.0f), chargeX(0.0f), chargeY(0.0f),
	atkCd(RandF() * 0.8f),
	boss(false), sizeMul(1.0f), maxHp(g_Species[species_].maxHp), homeKey(NO_HOME), tier(1)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("monster");
	SetProfile(prof);
	SetPosition(x, y);
	SetBounds(200.0f, 200.0f, 220.0f, 220.0f);
}

DropActor::DropActor(int kind_, float x, float y)
	: kind(kind_), bob(RandF() * 6.28f)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("drop");
	SetProfile(prof);
	SetPosition(x, y);
	SetBounds(20.0f, 20.0f, 48.0f, 8.0f);
}

CatchFxActor::CatchFxActor(int species_, float x, float y, float dirX_, float dirY_)
	: species(species_), t(0.0f), dirX(dirX_), dirY(dirY_), size(1.0f)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("catch_fx");
	SetProfile(prof);
	SetPosition(x, y);
	SetBounds(70.0f, 70.0f, 110.0f, 30.0f);
}

void MonsterActor::SetTier(int t)
{
	tier = t < 1 ? 1 : t;
	maxHp = (int)(g_Species[species].maxHp * (1.0f + 0.45f * (tier - 1)));
	hp = maxHp;
}

RivalActor::RivalActor(float x, float y)
	: faceX(-1.0f), faceY(0.0f), phase(0.0f), leaving(false), leaveX(1.0f), leaveY(0.0f),
	leaveT(0.0f)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("rival");
	SetProfile(prof);
	SetPosition(x, y);
	SetBounds(60.0f, 60.0f, 120.0f, 20.0f);
}

PortalActor::PortalActor(float x, float y, int dest_, float pushX_, float pushY_)
	: t(0.0f), dest(dest_), pushX(pushX_), pushY(pushY_)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("portal");
	SetProfile(prof);
	SetPosition(x, y);
	SetBounds(90.0f, 90.0f, 160.0f, 40.0f);
}

PlayerActor::PlayerActor()
	: faceX(0.0f), faceY(1.0f), flipX(1.0f),
	walkPhase(0.0f), walking(false),
	hp(0), level(1), xp(0), statPoints(0),
	str(1), vit(1), agi(1),
	attackTimer(-1.0f), attackCooldown(0.0f), attackHitDone(false),
	hurtFlash(0.0f), invuln(0.0f), weapon(WP_LADLE)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("player");
	SetProfile(prof);

	hp = MaxHp(*this);
	for (int i = 0; i < IK_COUNT; ++i) bag[i] = 0;
	SetBounds(60.0f, 60.0f, 110.0f, 20.0f);
}

WeaponActor::WeaponActor()
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("weapon");
	SetProfile(prof);

	// 머리 위로 치켜든 국자(발에서 약 110px 위)와 내려친 궤적까지
	SetBounds(120.0f, 120.0f, 150.0f, 80.0f);
}

FloatTextActor::FloatTextActor(float x, float y, const wchar_t* s, const Col& c)
	: life(1.1f), color(c)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("float_text");
	SetProfile(prof);
	SetPosition(x, y);
	SetLayer(LAYER_OVERLAY);
	SetBounds(80.0f, 80.0f, 90.0f, 10.0f);
	wcsncpy_s(text, 24, s, _TRUNCATE);
}

// =============================================================================
// 전투 / 성장
// =============================================================================

static void GainXp(int amount)
{
	PlayerActor& p = *g_Player;
	p.xp += amount;

	while (p.xp >= XpToNext(p.level))
	{
		p.xp -= XpToNext(p.level);
		p.level++;
		p.statPoints += 2;
		p.hp = MaxHp(p);          // 레벨업 시 전체 회복

		wchar_t buf[24];
		swprintf_s(buf, 24, L"레벨 %d !", p.level);
		AddText(p.GetX(), p.GetY(), buf, Col(1.0f, 0.88f, 0.45f));
	}
}

static void DropLoot(const MonsterActor& m)
{
	int kind = (m.species == SP_BOAR) ? IK_MEAT : IK_BERRY;
	g_DropGroup->AddChild(new DropActor(kind, m.GetX(), m.GetY()));

	// 미식핵은 드물게
	if (RandF() < 0.10f)
	{
		g_DropGroup->AddChild(new DropActor(IK_CORE,
			m.GetX() + 0.35f, m.GetY() + 0.25f));
	}
}

// 우두머리를 잡았다 — 미식핵 셋, 레오가 다시 나타나고, 둥지에서 쪽지가 나온다
static void OnBossCaught(const MonsterActor& m)
{
	World::S().bossCaught = true;
	World::S().noteFound = true;
	for (int i = 0; i < 3; ++i)
	{
		float a = i * 2.094f;
		g_DropGroup->AddChild(new DropActor(IK_CORE, m.GetX() + cosf(a) * 0.6f,
			m.GetY() + sinf(a) * 0.6f));
	}
	AddText(m.GetX(), m.GetY() - 0.4f, L"우두머리 포획!", Col(1.0f, 0.88f, 0.45f));

	float rx = g_Player->GetX() - 1.5f, ry = g_Player->GetY() + 0.4f;
	if (IsSolid(rx, ry)) { rx = g_Player->GetX() + 1.2f; ry = g_Player->GetY() - 1.0f; }
	if (IsSolid(rx, ry)) { rx = g_Player->GetX(); ry = g_Player->GetY() + 1.3f; }
	g_StoryGroup->AddChild(new RivalActor(rx, ry));

	g_Lines.clear();
	g_LineIdx = 0;
	Say(0, L"쓰러진 우두머리가 빛이 되어 흩어진다.", L"숨을 고르고, 받아내고, 고맙다고 말한다.");
	Say(L"레오", L"...내가 두 번이나 놓친 녀석을, 네가?");
	Say(L"레오", L"하나만 묻자. 넌 왜 요리하냐. 이기려고? 협회 인정 받으려고?");
	Say(L"리노", L"다시 먹고 싶은 맛이 있어서.", L"어머니가 딱 한 번 만들어 준 거. 이름도 몰라.");
	Say(L"레오", L"...그게 다야?");
	Say(L"레오", L"이상한 녀석. ...이상하게, 그 말이 안 잊히겠군.");
	Say(0, L"우두머리가 지키던 덤불 속에 낡은 쪽지가 끼어 있었다.",
		L"「북부 숲의 오스카에게. — 엘레나」  어머니의 글씨다.");
	Say(0, L"북부 숲은 이 숲 북쪽 고개 너머다.",
		g_Player->level < World::NORTH_MIN_LEVEL
			? L"고개는 몹시 춥다고 한다. 미식종을 더 먹어 몸을 단련해야 넘을 수 있다 (레벨 4)."
			: L"지금 몸이면 고개의 추위도 견딜 만하다.");
	g_AfterDialog = AD_RIVAL_LEAVE;
}

static void DoAttackHit()
{
	const PlayerActor& p = *g_Player;
	const WeaponInfo& wp = g_Weapons[p.weapon];
	int dmg = AtkPower(p);
	float fx = p.faceX;
	float fy = p.faceY;
	float flen = sqrtf(fx * fx + fy * fy);
	if (flen < 0.001f) { fx = 0.0f; fy = 1.0f; flen = 1.0f; }
	fx /= flen;
	fy /= flen;

	bool hitAny = false;

	const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
	for (size_t i = 0; i < mons.size(); ++i)
	{
		if (mons[i]->IsDestroyed()) continue;
		MonsterActor& m = *static_cast<MonsterActor*>(mons[i]);

		float dx = m.GetX() - p.GetX();
		float dy = m.GetY() - p.GetY();
		float d = sqrtf(dx * dx + dy * dy);
		if (d > wp.range || d < 0.001f) continue;

		// 정면 부채꼴. 폭은 무기가 정한다
		float dot = (dx / d) * fx + (dy / d) * fy;
		if (dot < wp.arcDot) continue;

		int roll = dmg + RandInt(-dmg / 6, dmg / 6);
		if (roll < 1) roll = 1;

		m.hp -= roll;
		m.hurtFlash = 0.22f;
		m.knockX = (dx / d) * 3.4f;
		m.knockY = (dy / d) * 3.4f;
		hitAny = true;

		wchar_t buf[24];
		swprintf_s(buf, 24, L"%d", roll);
		AddText(m.GetX(), m.GetY(), buf, Col(1.0f, 0.92f, 0.72f));

		if (m.hp <= 0)
		{
			m.Destroy();
			if (MonSpriteReady(m.species) && g_LSpr.monCaught[m.species] >= 0)
			{
				CatchFxActor* fx = new CatchFxActor(m.species, m.GetX(), m.GetY(), m.dirX, m.dirY);
				fx->size = m.sizeMul;
				g_FxGroup->AddChild(fx);
			}
			g_Kills++;
			GainXp(g_Species[m.species].xp * (m.boss ? 6 : m.tier));
			DropLoot(m);
			if (m.boss) OnBossCaught(m);
		}
	}

	if (!hitAny)
	{
		// 허공을 갈라도 피드백은 준다
		AddText(p.GetX() + fx * wp.range * 0.7f, p.GetY() + fy * wp.range * 0.7f, L"휙",
			Col(0.85f, 0.85f, 0.80f, 0.8f));
	}
}

static void HurtPlayer(int amount)
{
	PlayerActor& p = *g_Player;
	if (p.invuln > 0.0f) return;

	p.hp -= amount;
	p.hurtFlash = 0.35f;
	p.invuln = 0.7f;

	wchar_t buf[24];
	swprintf_s(buf, 24, L"-%d", amount);
	AddText(p.GetX(), p.GetY() - 0.3f, buf, Col(1.0f, 0.50f, 0.42f));

	if (p.hp <= 0)
	{
		// 사망 — 경험치는 유지하고 시작 지점에서 부활한다.
		// 경험치 쌓기가 목적인 레벨이라 사망 페널티는 두지 않는다.
		p.hp = MaxHp(p);
		p.SetPosition(g_SpawnX, g_SpawnY);
		AddText(p.GetX(), p.GetY(), L"쓰러졌다", Col(1.0f, 0.6f, 0.5f));
	}
}

static void SpendStat(int which)
{
	PlayerActor& p = *g_Player;
	if (p.statPoints <= 0) return;

	if (which == 0) p.str++;
	else if (which == 1) { p.vit++; p.hp += 12; }
	else if (which == 2) p.agi++;
	else return;

	p.statPoints--;
}

// =============================================================================
// 갱신
// =============================================================================

static const float MON_SEP_RADIUS   = 1.15f;   // 이 안으로 들어오면 서로 밀어낸다
static const float MON_SEP_STRENGTH = 2.6f;
static const float PLAYER_CLEARANCE = 0.72f;   // 플레이어 몸 안으로 못 들어온다

static const float BOAR_STANDOFF = 1.55f;
static const float BOAR_WINDUP_T = 0.34f;
static const float BOAR_CHARGE_T = 0.34f;
static const float BOAR_CHARGE_SPEED = 6.6f;
static const float BOAR_RECOVER_T = 0.80f;
static const float BOAR_ATK_CD = 1.10f;

// 비선공 도망. 진입/해제 거리를 벌려 경계에서 떨지 않게 한다.
static const float FLEE_NEAR  = 1.80f;
static const float FLEE_FAR   = 3.40f;
static const float FLEE_MAX_T = 2.40f;

// ---- 플레이어 -----------------------------------------------------------

void PlayerActor::OnUpdate(float dt)
{
	if (hurtFlash > 0.0f) hurtFlash -= dt;
	if (invuln > 0.0f)    invuln -= dt;
	if (attackCooldown > 0.0f) attackCooldown -= dt;

	// 공격 모션 진행. 모션 중간(40%)에 판정이 한 번 들어간다.
	if (attackTimer >= 0.0f)
	{
		attackTimer += dt;
		float t = attackTimer / ATTACK_MOTION;
		if (!attackHitDone && t >= ATTACK_HIT_T)
		{
			attackHitDone = true;
			DoAttackHit();
		}
		if (t >= 1.0f) attackTimer = -1.0f;
	}

	float mx = 0.0f, my = 0.0f;
	if (g_Key['w'] || g_Key['W']) { mx -= 1.0f; my -= 1.0f; }
	if (g_Key['s'] || g_Key['S']) { mx += 1.0f; my += 1.0f; }
	if (g_Key['a'] || g_Key['A']) { mx -= 1.0f; my += 1.0f; }
	if (g_Key['d'] || g_Key['D']) { mx += 1.0f; my -= 1.0f; }

	float len = sqrtf(mx * mx + my * my);
	walking = false;

	if (len > 0.0001f && !g_StatPanel)
	{
		mx /= len;
		my /= len;
		faceX = mx;
		faceY = my;

		// 화면 좌우는 월드 축이 아니라 (x - y) 다. 이 값이 0인 정면/후면
		// 이동에서는 직전 방향을 유지해야 제자리에서 뒤집히지 않는다.
		float screenH = mx - my;
		if (screenH < -0.05f)     flipX = -1.0f;
		else if (screenH > 0.05f) flipX =  1.0f;

		float step = MoveSpeed(*this) * dt;
		float nx = GetX() + mx * step;
		float ny = GetY() + my * step;
		if (!IsSolid(nx, GetY())) SetX(nx);
		if (!IsSolid(GetX(), ny)) SetY(ny);

		walking = true;
		walkPhase += dt * 9.5f;
	}
	else
	{
		walkPhase += dt * 1.6f;
	}

	// 모닥불 근처에서는 체력이 천천히 찬다 (중심부의 넷 + 깊은 숲의 야영지)
	bool nearFire = NearFire(GetX(), GetY(), 6.0f);
	if (nearFire)
	{
		static float heal = 0.0f;
		heal += dt;
		if (heal > 0.7f)
		{
			heal = 0.0f;
			if (hp < MaxHp(*this)) hp += 2;
		}
	}
}

// ---- 몬스터 -------------------------------------------------------------

void MonsterActor::SetState(int s)
{
	state = s;
	stateT = 0.0f;
}

void MonsterActor::Move(float vx, float vy, float dt)
{
	float nx = GetX() + vx * dt;
	float ny = GetY() + vy * dt;
	if (!IsSolid(nx, GetY())) SetX(nx);
	if (!IsSolid(GetX(), ny)) SetY(ny);
}

// 자기 영역 안에서 목적지를 찍고 걸어간다. 도착하면 잠깐 쉰다.
void MonsterActor::WanderStep(float speed, float dt, float* mvx, float* mvy)
{
	if (wait > 0.0f)
	{
		wait -= dt;
		return;
	}

	float dx = tgtX - GetX();
	float dy = tgtY - GetY();
	float d = sqrtf(dx * dx + dy * dy);

	if (d < 0.18f)
	{
		float a = RandF() * 6.28f;
		float rr = 0.8f + RandF() * 2.6f;
		tgtX = homeX + cosf(a) * rr;
		tgtY = homeY + sinf(a) * rr;
		wait = 0.6f + RandF() * 2.2f;
	}
	else
	{
		*mvx = dx / d * speed;
		*mvy = dy / d * speed;
	}
}

void MonsterActor::OnUpdate(float dt)
{
	const SpeciesInfo& si = g_Species[species];
	const PlayerActor& p = *g_Player;

	stateT += dt;
	if (atkCd > 0.0f) atkCd -= dt;
	if (hurtFlash > 0.0f) hurtFlash -= dt;
	phase += dt * (moving ? 7.0f : 2.2f);

	// 넉백은 의도한 이동과 별개로 바로 밀어낸다
	if (knockX != 0.0f || knockY != 0.0f)
	{
		Move(knockX, knockY, dt);

		float decay = 1.0f - dt * 7.0f;
		if (decay < 0.0f) decay = 0.0f;
		knockX *= decay;
		knockY *= decay;
		if (fabsf(knockX) < 0.05f) knockX = 0.0f;
		if (fabsf(knockY) < 0.05f) knockY = 0.0f;
	}

	float pdx = p.GetX() - GetX();
	float pdy = p.GetY() - GetY();
	float pd = sqrtf(pdx * pdx + pdy * pdy);
	float pnx = (pd > 0.001f) ? pdx / pd : 0.0f;
	float pny = (pd > 0.001f) ? pdy / pd : 1.0f;

	float mvx = 0.0f, mvy = 0.0f;

	if (si.contactDamage > 0)
	{
		// 개체마다 대기 거리와 도는 방향을 다르게 준다. 전부 같은 값이면
		// 한 무리가 같은 반지름의 원에 몰려 서로를 밀어내며 떨린다.
		// phase 는 스폰 때 무작위로 잡히므로 그대로 개체 식별자로 쓴다.
		float side = (phase > PI_F) ? 1.0f : -1.0f;
		float standoff = 1.35f + (phase / 6.2832f) * 0.95f;

		switch (state)
		{
		case MS_WANDER:
			WanderStep(si.speed * 0.45f, dt, &mvx, &mvy);
			if (pd < si.aggroRange) SetState(MS_CHASE);
			break;

		case MS_CHASE:
			if (pd > si.aggroRange * 1.4f)
			{
				SetState(MS_WANDER);
			}
			else if (pd > standoff)
			{
				mvx = pnx * si.speed;
				mvy = pny * si.speed;
			}
			else if (atkCd <= 0.0f)
			{
				SetState(MS_WINDUP);
			}
			else
			{
				// 사거리 안이지만 아직 못 덤빈다. 파고들지 말고 옆으로 돈다.
				mvx = -pny * si.speed * 0.55f * side;
				mvy =  pnx * si.speed * 0.55f * side;
			}
			break;

		case MS_WINDUP:
			// 제자리에서 움츠린다. 예고 동작이 있어야 돌진이 읽힌다.
			if (stateT >= BOAR_WINDUP_T)
			{
				// 정면으로 조준하면 플레이어 몸 한가운데로 박히고, 밀어내기와
				// 맞물려 돌진 내내 몸에 갈리게 된다. 옆으로 빗겨 조준해서
				// 스쳐 지나가도록 만든다.
				float ax = pnx - pny * 0.45f * side;
				float ay = pny + pnx * 0.45f * side;
				float al = sqrtf(ax * ax + ay * ay);
				if (al < 0.001f) { ax = pnx; ay = pny; al = 1.0f; }
				chargeX = ax / al;
				chargeY = ay / al;
				SetState(MS_CHARGE);
			}
			break;

		case MS_CHARGE:
			// 방향을 고정하고 직진한다. 매 프레임 조준하면 플레이어를
			// 따라붙어 비비는 모양이 된다.
			mvx = chargeX * BOAR_CHARGE_SPEED;
			mvy = chargeY * BOAR_CHARGE_SPEED;
			if (pd < (boss ? 1.0f + (sizeMul - 1.0f) * 0.6f : 1.0f))
				HurtPlayer(boss ? BOSS_HIT : si.contactDamage + (si.contactDamage * (tier - 1)) / 2);
			if (stateT >= BOAR_CHARGE_T)
			{
				// 쿨다운에 편차를 준다. 고정값이면 한 번 동기화된 무리가
				// 계속 같은 박자로 달려든다.
				atkCd = BOAR_ATK_CD + RandF() * 0.9f;
				SetState(MS_RECOVER);
			}
			break;

		case MS_RECOVER:
		{
			// 관성으로 지나쳐 간 뒤 서서히 멈춘다. 곧장 플레이어 쪽으로
			// 방향을 되돌리면 다시 달라붙는다.
			float k = 1.0f - (stateT / BOAR_RECOVER_T);
			if (k < 0.0f) k = 0.0f;
			mvx = chargeX * si.speed * 1.10f * k;
			mvy = chargeY * si.speed * 1.10f * k;
			if (stateT >= BOAR_RECOVER_T) SetState(MS_CHASE);
			break;
		}

		default:
			SetState(MS_WANDER);
			break;
		}
	}
	else
	{
		// 비선공 — 가까이 오면 물러난다.
		//
		// 예전에는 pd < 2.0 한 줄로 도망 여부를 매 프레임 다시 판단했다.
		// 문제가 둘이었다. 경계선에서 도망과 배회가 프레임마다 번갈아
		// 켜지면서 방향이 뒤집혔고, 도망치는 동안 배회 목표(tgt)가
		// 플레이어 뒤쪽에 그대로 남아 있어서 도망이 끝나자마자 플레이어
		// 쪽으로 되돌아왔다. 플레이어가 가만히 서 있어도 다가왔다
		// 물러나기를 끝없이 반복하던 것의 정체가 이것이다.
		//
		// 상태로 분리하고, 진입 거리보다 해제 거리를 훨씬 크게 잡는다.
		if (state != MS_FLEE && pd < FLEE_NEAR && pd > 0.01f)
		{
			SetState(MS_FLEE);
			wait = 0.0f;
		}

		if (state == MS_FLEE)
		{
			if (pd > FLEE_FAR || stateT > FLEE_MAX_T)
			{
				SetState(MS_WANDER);

				// 도망친 자리를 새 영역으로 삼는다. 원래 영역을 그대로
				// 두면 플레이어를 다시 통과해 돌아온다.
				homeX = GetX();
				homeY = GetY();
				tgtX = GetX();
				tgtY = GetY();
				wait = 0.5f + RandF() * 1.2f;
			}
			else
			{
				float ax = -pnx;
				float ay = -pny;

				// 벽에 몰리면 벽을 따라 미끄러진다. 막힌 방향으로 계속
				// 밀면 제자리에서 떤다.
				if (IsSolid(GetX() + ax * 0.7f, GetY() + ay * 0.7f))
				{
					float tx = -ay, ty = ax;
					if (IsSolid(GetX() + tx * 0.7f, GetY() + ty * 0.7f))
					{
						tx = ay; ty = -ax;
					}
					ax = tx; ay = ty;
				}

				// 가까울수록 다급하게
				float boost = 1.0f + (FLEE_NEAR - pd) * 0.75f;
				if (boost > 2.20f) boost = 2.20f;
				mvx = ax * si.speed * boost;
				mvy = ay * si.speed * boost;
			}
		}
		else
		{
			WanderStep(si.speed, dt, &mvx, &mvy);
		}
	}

	// 서로 밀어내기. 같은 목표를 향해 몰려오면 한 점에 쌓여 한 마리처럼
	// 보이고, 겹친 채로 서로의 이동을 방해해 떨림이 생긴다.
	float sepX = 0.0f, sepY = 0.0f;
	const std::vector<Actor*>& mons = GetParent()->GetChildren();

	// 몬스터끼리 전부 비교한다 (N^2). 수가 늘면 제일 먼저 터질 곳이라
	// 비교 횟수를 그대로 남긴다. 20,000 을 넘으면 공간 격자가 필요하다.
	PROFILE_COUNT("level1.monster_sep_pairs", mons.size() - 1);
	for (size_t k = 0; k < mons.size(); ++k)
	{
		const Actor* o = mons[k];
		if (o == this || o->IsDestroyed()) continue;

		float dx = GetX() - o->GetX();
		float dy = GetY() - o->GetY();
		float d2 = dx * dx + dy * dy;
		if (d2 > MON_SEP_RADIUS * MON_SEP_RADIUS || d2 < 0.0001f) continue;

		float d = sqrtf(d2);
		float push = (MON_SEP_RADIUS - d) / MON_SEP_RADIUS;
		sepX += (dx / d) * push;
		sepY += (dy / d) * push;
	}
	mvx += sepX * MON_SEP_STRENGTH;
	mvy += sepY * MON_SEP_STRENGTH;

	moving = (fabsf(mvx) > 0.05f || fabsf(mvy) > 0.05f);
	if (moving) Move(mvx, mvy, dt);

	// 플레이어 몸 안으로 파고들지 못하게 되민다.
	//
	// 단 돌진 중에는 끈다. 돌진은 2.2 타일을 달려 플레이어를 통과하는
	// 동작인데 여기서 막아 버리면, 밀어내기와 전진이 맞서면서 돌진 내내
	// 몸에 밀착해 갈리는 모양이 된다.
	pdx = p.GetX() - GetX();
	pdy = p.GetY() - GetY();
	pd = sqrtf(pdx * pdx + pdy * pdy);
	if (state != MS_CHARGE && pd < PLAYER_CLEARANCE && pd > 0.001f)
	{
		float back = PLAYER_CLEARANCE - pd;
		float bx = GetX() - (pdx / pd) * back;
		float by = GetY() - (pdy / pd) * back;
		if (!IsSolid(bx, GetY())) SetX(bx);
		if (!IsSolid(GetX(), by)) SetY(by);
	}

	// 방향 전환에 여유를 둔다. 임계값이 0.02 면 정지 근처의 미세한
	// 떨림에도 좌우가 뒤집혀 깜빡이는 것처럼 보인다.
	if (mvx > 0.35f)       faceX =  1.0f;
	else if (mvx < -0.35f) faceX = -1.0f;

	// 스프라이트는 화면 8방향이라 y 성분도 쓴다. 같은 이유로 느린 움직임은 거른다.
	// 돌진 중에는 고정한 돌진 방향을 본다 (넉백에 밀려도 고개를 돌리지 않는다)
	if (state == MS_CHARGE)
	{
		dirX = chargeX;
		dirY = chargeY;
	}
	else
	{
		float mv2 = mvx * mvx + mvy * mvy;
		if (mv2 > 0.35f * 0.35f)
		{
			float ml = sqrtf(mv2);
			dirX = mvx / ml;
			dirY = mvy / ml;
		}
	}
}

// ---- 드롭 / 글자 --------------------------------------------------------

void DropActor::OnUpdate(float dt)
{
	PlayerActor& p = *g_Player;

	bob += dt * 3.0f;

	float dx = p.GetX() - GetX();
	float dy = p.GetY() - GetY();
	float dist = sqrtf(dx * dx + dy * dy);

	// 가까우면 빨려 들어온다. 줍는 조작을 따로 두지 않는다.
	if (dist < 1.6f && dist > 0.001f)
	{
		Translate((dx / dist) * 6.0f * dt, (dy / dist) * 6.0f * dt);
	}

	if (dist < 0.45f)
	{
		Destroy();
		p.bag[kind]++;

		if (kind == IK_CORE)
		{
			// 미식핵은 스탯 포인트를 직접 준다
			p.statPoints++;
			AddText(GetX(), GetY(), L"미식핵 +1", Col(0.98f, 0.86f, 0.44f));
		}
		else
		{
			GainXp(3);
			AddText(GetX(), GetY(), g_Items[kind].name, Col(0.86f, 0.92f, 0.80f));
		}
	}
}

void RivalActor::OnUpdate(float dt)
{
	phase += dt * (leaving ? 9.5f : 1.6f);
	if (!leaving)
	{
		// 리노 쪽을 본다
		float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
		if (dx * dx + dy * dy > 0.01f) { faceX = dx; faceY = dy; }
		return;
	}
	leaveT += dt;
	faceX = leaveX;
	faceY = leaveY;
	float step = 3.6f * dt;
	float nx = GetX() + leaveX * step, ny = GetY() + leaveY * step;
	// 벽에 막히면 그냥 그 자리에서 사라진다 (숲 속으로)
	if (!IsSolid(nx, GetY())) SetX(nx);
	if (!IsSolid(GetX(), ny)) SetY(ny);
	if (leaveT > 2.4f) Destroy();
}

void PortalActor::OnUpdate(float dt)
{
	t += dt;
	float dx = g_Player->GetX() - GetX(), dy = g_Player->GetY() - GetY();
	if (dx * dx + dy * dy > 1.1f * 1.1f || DialogOpen() || g_Travel >= 0) return;

	// 북부 고개 — "이건 아직 무리다"를 레벨 제한 문구 대신 추위로 알린다
	if (dest == World::RG_NORTH && g_Player->level < World::NORTH_MIN_LEVEL)
	{
		g_Player->SetPosition(g_Player->GetX() + pushX * 0.9f, g_Player->GetY() + pushY * 0.9f);
		if (g_Time - g_GateMsgT > 4.0f)
		{
			g_GateMsgT = g_Time;
			static wchar_t need[96];
			swprintf_s(need, 96, L"미식종을 더 잡아먹고 몸을 단련하자. (레벨 %d 필요 — 지금 %d)",
				World::NORTH_MIN_LEVEL, g_Player->level);
			Say(0, L"고개에서 칼바람이 몰아친다. 몸이 버티지 못한다.", need);
		}
		return;
	}
	g_Travel = dest;
}

void CatchFxActor::OnUpdate(float dt)
{
	t += dt;
	// 마지막 프레임 뒤에 빛만 잠깐 남긴다
	if (t > SharedSprites().AnimDuration(g_LSpr.monCaught[species]) + 0.25f) Destroy();
}

void FloatTextActor::OnUpdate(float dt)
{
	life -= dt;
	Translate(0.0f, -dt * 0.5f);
	if (life <= 0.0f) Destroy();
}

// ---- 진입점 -------------------------------------------------------------

void Update(float dt)
{
	PROFILE_SCOPE("level1.update");

	g_Time += dt;
	// 대사 중에는 세계가 멈춘다 (튜토리얼과 같은 규칙)
	if (!DialogOpen())
	{
		// 청크를 먼저 올리고 내린다 — 갱신 끝의 Flush 가 같은 프레임에 반영한다
		UpdateStreaming(false);
		g_Scene.Update(dt);
		World::S().playTime += dt;
	}
	// 목표 문구·지도가 지금 레벨을 보게 매 프레임 적는다 (정수 몇 개라 싸다)
	SyncToWorld();
	PROFILE_GAUGE("level1.chunks_loaded", g_ChunksLoaded);

	PROFILE_GAUGE("level1.monsters_alive", g_MonGroup->GetChildren().size());
	PROFILE_GAUGE("level1.drops", g_DropGroup->GetChildren().size());
	PROFILE_GAUGE("level1.float_texts", g_TextGroup->GetChildren().size());
}

void SetKey(unsigned char key, bool down)
{
	g_Key[key] = down;
}

static void AdvanceDialog()
{
	if (!DialogOpen()) return;
	++g_LineIdx;
	if (DialogOpen()) return;

	// 마지막 줄을 넘겼다
	g_Lines.clear();
	g_LineIdx = 0;
	if (g_AfterDialog == AD_RIVAL_LEAVE)
	{
		RivalActor* r = FindRival();
		if (r)
		{
			// 우두머리 쪽으로 (처음), 또는 아무 데로나 (나중) 걸어 나간다
			float dx = BOSS_X - r->GetX(), dy = BOSS_Y - r->GetY();
			if (World::S().bossCaught) { dx = r->GetX() - g_Player->GetX(); dy = r->GetY() - g_Player->GetY(); }
			float l = sqrtf(dx * dx + dy * dy);
			if (l < 0.01f) { dx = 1.0f; dy = 0.0f; l = 1.0f; }
			r->leaveX = dx / l;
			r->leaveY = dy / l;
			r->leaving = true;
		}
	}
	g_AfterDialog = AD_NONE;
}

void KeyPressed(unsigned char key)
{
	PlayerActor& p = *g_Player;

	if (DialogOpen())
	{
		if (key == ' ' || key == 'e' || key == 'E' || key == 13) AdvanceDialog();
		return;
	}

	if (key == ' ' || key == 'e' || key == 'E')
	{
		if (p.attackCooldown <= 0.0f && p.attackTimer < 0.0f && !g_StatPanel)
		{
			p.attackTimer = 0.0f;
			p.attackHitDone = false;
			p.attackCooldown = AtkCooldown(p);
		}
	}
	else if (key == '\t')
	{
		g_StatPanel = !g_StatPanel;
	}
	else if (key == '1') SpendStat(0);
	else if (key == '2') SpendStat(1);
	else if (key == '3') SpendStat(2);
}


// =============================================================================
// 그리기
// =============================================================================

// ---- 곡선 지형 --------------------------------------------------------------
//
// 경계가 얼마나 휘는지(타일 단위)와 얼마나 또렷한지. 휨을 0.5 가까이 올리면
// 한 칸짜리 길이 끊어져 보이기 시작한다.
static const float TERRAIN_WARP  = 0.38f;
static const float TERRAIN_SHARP = 7.0f;
static const int   TERRAIN_TYPES = 5;   // T_THICK .. T_EMBER

// 아래 세 함수는 Shaders/Ground.fs 의 Hash / Noise / 가중치 계산과 똑같아야
// 한다. 화면에 보이는 곡선 경계와 잡초를 심을 자리를 맞추는 데 쓴다.
static float TerrainHash(int x, int y)
{
	unsigned int h = (unsigned int)x * 1597334677u ^ (unsigned int)y * 3812015801u;
	h = (h ^ (h >> 15)) * 2246822519u;
	h = (h ^ (h >> 13)) * 3266489917u;
	h ^= h >> 16;
	return (float)(h & 0x00FFFFFFu) / 16777215.0f;
}

static float TerrainNoise(float x, float y)
{
	float ix = floorf(x), iy = floorf(y);
	float fx = x - ix, fy = y - iy;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	int cx = (int)ix, cy = (int)iy;
	float a = TerrainHash(cx, cy);
	float b = TerrainHash(cx + 1, cy);
	float d = TerrainHash(cx, cy + 1);
	float e = TerrainHash(cx + 1, cy + 1);
	float lo = a + (b - a) * fx;
	float hi = d + (e - d) * fx;
	return lo + (hi - lo) * fy;
}


// 월드 좌표(타일 단위)에서 화면에 보이는 지형 종류
static int TerrainTypeAt(float wx, float wy)
{
	float px = wx + (TerrainNoise(wx * 0.9f, wy * 0.9f) - 0.5f) * 2.0f * TERRAIN_WARP;
	float py = wy + (TerrainNoise(wx * 0.9f + 17.3f, wy * 0.9f + 5.1f) - 0.5f) * 2.0f * TERRAIN_WARP;

	float qx = px - 0.5f, qy = py - 0.5f;
	float ix = floorf(qx), iy = floorf(qy);
	float fx = qx - ix, fy = qy - iy;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	int cx = (int)ix, cy = (int)iy;

	float wt[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	wt[TileAt(cx, cy)]         += (1.0f - fx) * (1.0f - fy);
	wt[TileAt(cx + 1, cy)]     += fx * (1.0f - fy);
	wt[TileAt(cx, cy + 1)]     += (1.0f - fx) * fy;
	wt[TileAt(cx + 1, cy + 1)] += fx * fy;

	int best = 0;
	for (int k = 1; k < TERRAIN_TYPES; ++k)
		if (wt[k] > wt[best]) best = k;
	return best;
}

GroundActor::GroundActor()
	: m_Baked(false)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("ground");
	SetProfile(prof);

	SetLayer(LAYER_GROUND);

	// 끝없는 땅 — 언제나 화면에 있다. 컬링에 걸리지 않을 만큼 크게
	SetBounds(1.0e9f, 1.0e9f, 1.0e9f, 1.0e9f);
}

void GroundActor::SetWindow(const unsigned char* tiles, int w, int ox, int oy)
{
	m_Terrain.SetTiles(tiles, w, w);
	m_Terrain.SetOrigin(ox, oy);
}

void GroundActor::Bake(const RenderContext&)
{
	m_Terrain.SetTypeCount(TERRAIN_TYPES);
	m_Terrain.SetTypeColor(T_THICK, C_THICK);
	m_Terrain.SetTypeColor(T_GRASS, C_GRASS);
	m_Terrain.SetTypeColor(T_TRAIL, C_TRAIL);
	m_Terrain.SetTypeColor(T_WATER, C_WATER);
	m_Terrain.SetTypeColor(T_EMBER, C_EMBER);
	m_Terrain.SetWaterType(T_WATER);
	m_Terrain.SetShape(TERRAIN_WARP, TERRAIN_SHARP);
	m_Baked = true;
}

void GroundActor::OnRender(const RenderContext& rc, float, float)
{
	if (!m_Baked) Bake(rc);
	R->DrawTerrain(m_Terrain, rc.offX, rc.offY, TILE_W, TILE_H);
}

ChunkDecorActor::ChunkDecorActor(int cx, int cy)
	: m_CX(cx), m_CY(cy), m_Baked(false)
{
	static const ActorProfile prof = SceneGraph::RegisterActorProfile("chunk_decor");
	SetProfile(prof);
	SetLayer(LAYER_GROUND);
	// 앵커 = 청크 위 꼭짓점 (cx*16, cy*16). 청크 마름모의 외접 사각형
	SetPosition((float)(cx * CHUNK), (float)(cy * CHUNK));
	const float half = CHUNK * TILE_W * 0.5f;
	SetBounds(half + TILE_W, half + TILE_W, TILE_H, CHUNK * TILE_H + TILE_H);
}

void ChunkDecorActor::Bake(const RenderContext& rc)
{
	double t0 = Profiler::NowMs();

	// 자리는 타일 해시로 정하되, 곡선 경계를 따라 실제로 그 지형인 곳에만
	// 심는다. 안 그러면 경계가 휘어 들어간 물 위에 잡초가 뜬다.
	const float hw = TILE_W * 0.5f;
	const float hh = TILE_H * 0.5f;
	int planted = 0;

	R->BeginRecord(&m_Decor);

	for (int y = m_CY * CHUNK; y < (m_CY + 1) * CHUNK; ++y)
	{
		for (int x = m_CX * CHUNK; x < (m_CX + 1) * CHUNK; ++x)
		{
			unsigned char t = TileAt(x, y);
			if (t != T_GRASS && t != T_TRAIL) continue;

			// 월드 원점 기준으로 기록하고, 그릴 때 카메라 오프셋만 더한다
			float sx, sy;
			rc.Project((float)x + 0.5f, (float)y + 0.5f, 0.0f, &sx, &sy);

			if (t == T_GRASS)
			{
				// 잡초는 타일당 최대 세 포기. 한 포기씩만 찍으면 오히려
				// 격자 간격이 드러난다.
				for (int k = 0; k < 3; ++k)
				{
					if (Hash(x * 3 + k * 37, y * 5 + k * 91) < 0.62f) continue;
					float ox = (Hash(x * 7 + k * 13, y + k * 53) - 0.5f) * 44.0f;
					float oy = (Hash(x + k * 71, y * 9 + k * 17) - 0.5f) * 20.0f;

					// 화면 오프셋 -> 월드 오프셋 (밑동 기준)
					float wx = x + 0.5f + (ox / hw + oy / hh) * 0.5f;
					float wy = y + 0.5f + (oy / hh - ox / hw) * 0.5f;
					if (TerrainTypeAt(wx, wy) != T_GRASS) continue;

					float th = 7.0f + Hash(x * 5 + k, y * 3 + k) * 6.0f;
					Col tuft = Shade(C_GRASS, 1.10f + Hash(x + k, y + k) * 0.30f);
					R->DrawTriangle(sx + ox, sy + oy - th * 0.4f, 4.5f, th, tuft);
					++planted;
				}
			}
			else
			{
				for (int k = 0; k < 2; ++k)
				{
					if (Hash(x * 9 + k * 29, y * 3 + k * 61) < 0.70f) continue;
					float ox = (Hash(x * 5 + k * 7, y * 7 + k) - 0.5f) * 46.0f;
					float oy = (Hash(x * 2 + k, y * 5 + k * 3) - 0.5f) * 20.0f;

					float wx = x + 0.5f + (ox / hw + oy / hh) * 0.5f;
					float wy = y + 0.5f + (oy / hh - ox / hw) * 0.5f;
					if (TerrainTypeAt(wx, wy) != T_TRAIL) continue;

					R->DrawEllipse(sx + ox, sy + oy, 7.0f + k * 3.0f, 4.0f,
						Shade(C_TRAIL, 0.84f));
					++planted;
				}
			}
		}
	}

	R->EndRecord();
	m_Baked = true;

	PROFILE_COUNT("level1.chunk_decor_bakes", 1);
	PROFILE_SAMPLE("level1.chunk_decor_ms", Profiler::NowMs() - t0);
	PROFILE_COUNT("level1.chunk_decor_instances", planted);
}

void ChunkDecorActor::OnRender(const RenderContext& rc, float, float)
{
	if (!m_Baked) Bake(rc);
	R->DrawStatic(m_Decor, rc.offX, rc.offY);
}

// 도형 목록을 원점 기준(카메라 없이) 좌표로 그린다. 기록할 때 한 번만 쓴다.
void PropActor::DrawShapes(float sx, float sy)
{
	Palette pal;
	float k = scale;
	float v = tint;
	float depth = GetDepth();

	// 비침은 나무만 — 바위와 덤불은 플레이어를 가릴 만큼 크지 않다
	bool tall = (type == PROP_TREE || type == PROP_PINE);
	int shadowFlags = tall ? ANCHOR_SEETHRU : 0;
	int bodyFlags = ANCHOR_HAZE | (tall ? ANCHOR_SEETHRU : 0);

	int spr = PropSprite(type);
	if (spr >= 0 && type != PROP_FIRE)
	{
		// 한 장을 크기·색·좌우만 바꿔 숲 전체에 쓴다. 바람은 발을 축으로 GPU 가 돌린다
		const SpriteFrame& f = SharedSprites().Frame(spr);
		bool flip = (phase > 3.1416f);
		Col c(0.90f + v * 0.16f, 0.93f + v * 0.10f, 0.90f + v * 0.06f);
		float sw = tall ? 74.0f : (type == PROP_BUSH ? 30.0f : 34.0f);
		R->SetAnchor(sx, sy, depth, shadowFlags);
		R->DrawShadow(sx + 4.0f * k, sy + 2.0f * k, sw * k, sw * 0.42f * k, 0.30f, 0.26f);
		R->SetAnchor(sx, sy, depth, bodyFlags);
		if (tall) R->SetSway(sx, sy, phase, 0.016f, 0.55f);
		DrawSpriteFrame(R, f, sx, sy, k, flip, c);
		if (tall) R->ClearSway();
		R->ClearAnchor();
		return;
	}

	if (type == PROP_TREE || type == PROP_PINE || type == PROP_BUSH)
	{
		// 활엽수는 노랑을 뺀 중간 녹색, 침엽수는 더 어둡고 푸른 녹색.
		// 둘의 색온도가 갈려야 숲이 한 덩어리로 안 보인다.
		if (type == PROP_PINE)
			pal.c[CS_CLOTH] = Col(0.25f + v * 0.06f, 0.41f + v * 0.09f, 0.32f + v * 0.06f);
		else
			pal.c[CS_CLOTH] = Col(0.33f + v * 0.10f, 0.51f + v * 0.12f, 0.33f + v * 0.07f);
		pal.c[CS_DARK] = Col(0.38f, 0.30f, 0.23f);

		if (type == PROP_BUSH)
		{
			R->DrawShadow(sx + 2.0f, sy + 1.0f, 28.0f * k, 13.0f * k, 0.26f, 0.28f);
			R->SetAnchor(sx, sy, depth, bodyFlags);
			Models::Draw(R, MODEL_BUSH, sx, sy, NULL, NULL, pal, k, 1.0f, 1.0f, 0xFF, 1.0f);
		}
		else
		{
			// 그림자는 줄기 밑동 기준. 수관 폭으로 깔면 나무가 떠 보인다.
			R->SetAnchor(sx, sy, depth, shadowFlags);
			R->DrawShadow(sx + 4.0f * k, sy + 2.0f * k, 44.0f * k, 20.0f * k, 0.30f, 0.26f);

			// 바람 — 수관 관절(1)을 축으로 sin(t * 0.55 + phase) * 0.03 rad
			R->SetAnchor(sx, sy, depth, bodyFlags);
			Models::DrawSwaying(R, type == PROP_PINE ? MODEL_PINE : MODEL_TREE,
				sx, sy, pal, k, 1.0f, 1, phase, 0.030f, 0.55f);
		}
	}
	else
	{
		pal.c[CS_CLOTH] = Col(0.60f + v * 0.08f, 0.60f + v * 0.07f, 0.58f + v * 0.07f);
		R->DrawShadow(sx + 2.0f * k, sy + 1.0f, 32.0f * k, 15.0f * k, 0.28f, 0.26f);
		R->SetAnchor(sx, sy, depth, bodyFlags);
		Models::Draw(R, MODEL_ROCK, sx, sy, NULL, NULL, pal, k, 1.0f, 1.0f, 0xFF, 1.0f);
	}

	R->ClearAnchor();
}

void PropActor::Record(const RenderContext& rc)
{
	float x0, y0;
	rc.Project(GetWorldX(), GetWorldY(), GetWorldZ(), &x0, &y0);

	R->BeginRecord(&m_Cache);
	DrawShapes(x0, y0);
	R->EndRecord();
	m_Cached = true;

	PROFILE_COUNT("level1.prop_cache_builds", 1);
	PROFILE_COUNT("level1.prop_cache_instances", m_Cache.size());
}

void PropActor::OnRender(const RenderContext& rc, float sx, float sy)
{
	if (type == PROP_FIRE && PropSprite(PROP_FIRE) >= 0)
	{
		R->DrawEllipse(sx, sy - 8.0f, 120.0f, 70.0f,
			Fade(Col(1.0f, 0.70f, 0.36f), 0.20f + sinf(rc.time * 5.3f + phase) * 0.04f));
		DrawSpriteFrame(R, SharedSprites().Frame(PropSprite(PROP_FIRE)), sx, sy, 1.0f, false,
			Col(1.0f, 1.0f, 1.0f));
		R->DrawFlame(sx, sy - 18.0f, 28.0f, 38.0f, rc.time + phase, 1.0f, 1.0f);
		return;
	}
	if (type == PROP_FIRE)
	{
		// 모닥불은 불빛 세기가 매 프레임 CPU 에서 변하므로 기록하지 않는다.
		// 몇 개 안 된다.
		R->DrawShadow(sx, sy, 46.0f, 22.0f, 0.34f, 0.22f);
		R->DrawEllipse(sx, sy - 4.0f, 40.0f, 16.0f,
			Col(0.34f, 0.30f, 0.27f), Col(0.20f, 0.18f, 0.16f));
		for (int i = 0; i < 3; ++i)
		{
			float a = phase + i * 2.1f;
			R->DrawRect(sx + cosf(a) * 11.0f, sy - 7.0f, 16.0f, 5.0f,
				Col(0.36f, 0.26f, 0.18f), Col(0.24f, 0.17f, 0.12f), 0.5f);
		}
		R->DrawFlame(sx, sy - 34.0f, 40.0f, 58.0f, rc.time + phase, 1.05f, 1.0f);
		R->DrawFlame(sx + 7.0f, sy - 26.0f, 22.0f, 34.0f, rc.time * 1.3f + phase, 0.85f, 0.85f);
		R->DrawEllipse(sx, sy - 6.0f, 78.0f, 34.0f,
			Fade(Col(1.0f, 0.66f, 0.28f), 0.16f + sinf(rc.time * 6.0f) * 0.03f));
		return;
	}

	if (!m_Cached) Record(rc);
	R->SubmitCached(m_Cache, rc.offX, rc.offY);
}

// 몬스터 스프라이트. 상태마다 동작을 고르고, 맞은 순간은 밝게 번쩍인다
static void DrawMonsterSprite(const MonsterActor& m, float sx, float sy)
{
	const SpriteAtlas& sa = SharedSprites();
	const LevelSprites& L = g_LSpr;
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(m.dirX, m.dirY, &flip);

	int anim = L.monIdle[m.species];
	float t = m.phase / 2.2f;                 // 서 있을 때 위상은 초당 2.2
	if (m.species == SP_BOAR && m.state == MS_WINDUP)
	{
		anim = L.boarWindup;
		t = m.stateT;
	}
	else if (m.species == SP_BOAR && m.state == MS_CHARGE)
	{
		anim = L.boarCharge;
		t = m.stateT;
	}
	else if (m.moving)
	{
		anim = L.monMove[m.species];
		t = m.phase / 7.0f;                   // 움직일 때 위상은 초당 7
	}

	float k = MonSpriteScale(m.species) * m.sizeMul;
	R->DrawShadow(sx + 2.0f, sy + 1.0f, (m.species == SP_BOAR ? 46.0f : 30.0f) * k / 1.25f,
		16.0f, 0.30f, 0.24f);
	Col tint(1.0f, 1.0f, 1.0f);
	if (m.hurtFlash > 0.0f)
	{
		// 셰이더가 틴트를 곱하므로 1 을 넘기면 밝아진다
		float f = m.hurtFlash / 0.22f;
		tint = Col(1.0f + 0.9f * f, 1.0f + 0.8f * f, 1.0f + 0.7f * f);
	}
	R->SetAnchor(sx, sy, m.GetDepth(), ANCHOR_HAZE);
	DrawSpriteFrame(R, sa.AnimFrameAt(anim, dir, t), sx, sy, k, flip, tint);
	R->ClearAnchor();
}

void MonsterActor::OnRender(const RenderContext&, float sx, float sy)
{
	const SpeciesInfo& si = g_Species[species];
	if (MonSpriteReady(species))
	{
		DrawMonsterSprite(*this, sx, sy);
		if (boss)
		{
			// 우두머리 — 항상 이름과 긴 체력 막대
			float w = 96.0f;
			float ratio = (float)hp / (float)maxHp;
			float gy = sy - 72.0f * sizeMul - 6.0f;
			R->DrawRect(sx, gy, w + 4.0f, 9.0f, Fade(Col(0.08f, 0.06f, 0.06f), 0.80f), 0.5f);
			R->DrawRect(sx - w * 0.5f + w * ratio * 0.5f, gy, w * ratio, 6.0f,
				Col(0.95f, 0.55f, 0.25f), Col(0.70f, 0.30f, 0.16f), 0.5f);
			R->DrawDiamond(sx - w * 0.5f - 10.0f, gy, 12.0f, 12.0f, Col(1.0f, 0.86f, 0.45f));
			return;
		}
		if (hp < maxHp)
		{
			float w = 38.0f;
			float ratio = (float)hp / (float)maxHp;
			float gy = sy - (species == SP_BOAR ? 72.0f : 62.0f);
			R->DrawRect(sx, gy, w + 2.0f, 6.0f, Fade(Col(0.08f, 0.06f, 0.06f), 0.75f), 0.5f);
			R->DrawRect(sx - w * 0.5f + w * ratio * 0.5f, gy, w * ratio, 4.0f,
				Col(0.85f, 0.35f, 0.30f), Col(0.62f, 0.22f, 0.20f), 0.5f);
		}
		return;
	}

	Palette pal;
	pal.c[CS_CLOTH]  = si.body;
	pal.c[CS_ACCENT] = si.accent;
	pal.c[CS_DARK]   = Shade(si.body, 0.62f);
	pal.c[CS_SKIN]   = si.body;
	pal.c[CS_HAIR]   = si.accent;
	pal.c[CS_TROUSERS] = si.body;
	pal.c[CS_SHOE]   = Shade(si.body, 0.6f);

	if (hurtFlash > 0.0f)
	{
		float k = hurtFlash / 0.22f;
		for (int i = 0; i < CS_COUNT; ++i)
			pal.c[i] = Mix(pal.c[i], Col(1.0f, 0.92f, 0.88f), k * 0.75f);
	}

	float hop = moving ? fabsf(sinf(phase)) * 7.0f : fabsf(sinf(phase * 0.4f)) * 1.8f;

	R->DrawShadow(sx + 2.0f, sy + 1.0f, 36.0f - hop * 0.5f, 16.0f, 0.30f, 0.24f);

	// 몸에만 대기 원근을 건다. 그림자와 체력 게이지는 예전에도 안 걸었다
	R->SetAnchor(sx, sy, GetDepth(), ANCHOR_HAZE);

	if (species == SP_BOAR)
	{
		float legs[7] = { 0, 0, 0, 0, 0, 0, 0 };
		float sp = phase;
		legs[3] = sinf(sp) * 0.55f;
		legs[4] = sinf(sp + 2.0f) * 0.55f;
		legs[5] = sinf(sp + 3.14f) * 0.55f;
		legs[6] = sinf(sp + 5.1f) * 0.55f;
		legs[1] = sinf(sp * 2.0f) * 0.03f;
		legs[2] = sinf(sp) * 0.05f;
		// 움츠렸다가 튀어나가는 게 보여야 돌진을 피할 수 있다
		float sq = 1.0f;
		if (state == MS_WINDUP)      sq = 1.0f - 0.18f * (stateT / BOAR_WINDUP_T);
		else if (state == MS_CHARGE) sq = 1.08f;

		Models::Draw(R, MODEL_BOAR, sx, sy - hop * 0.35f, legs, NULL, pal,
			si.scale, sq, faceX, 0xFF, 1.0f);
	}
	else
	{
		float ang[2] = { 0.0f, sinf(phase * 0.8f) * 0.06f };
		float sq = 1.0f - (hop / 7.0f) * 0.08f;
		Models::Draw(R, MODEL_TOMATOMA, sx, sy - hop, ang, NULL, pal,
			si.scale, sq, faceX, 0xFF, 1.0f);
	}

	R->ClearAnchor();

	// 체력 게이지 — 다친 개체만
	if (hp < maxHp)
	{
		float w = 38.0f;
		float ratio = (float)hp / (float)maxHp;
		R->DrawRect(sx, sy - 62.0f, w + 2.0f, 6.0f, Fade(Col(0.08f, 0.06f, 0.06f), 0.75f), 0.5f);
		R->DrawRect(sx - w * 0.5f + w * ratio * 0.5f, sy - 62.0f, w * ratio, 4.0f,
			Col(0.85f, 0.35f, 0.30f), Col(0.62f, 0.22f, 0.20f), 0.5f);
	}
}

// ---- 국자 궤적 ------------------------------------------------------------
//
// 국자 방향은 (지면 위 방위 dir, 지면에서 올라간 각 pitch) 두 개로 잡는다.
// 평소에는 손 쪽으로 비껴 들고 머리를 살짝 떨군다. 공격은 정면 쪽으로
// 방위를 모으면서 머리 위로 치켜들었다가(pitch > 90도, 머리 뒤로 넘어감)
// 가속하며 내려쳐 지면 아래쪽까지 꽂는다.

static const float LADLE_IDLE_ROT    = 0.90f;   // 평소 — 정면에서 손 쪽으로 비껴 든다
static const float LADLE_ATTACK_ROT  = 0.30f;   // 내려칠 때 — 정면에 가깝게. 0 이면 몸에 가린다
static const float LADLE_IDLE_PITCH  = -0.20f;  // 평소 — 머리가 손잡이보다 약간 아래
static const float LADLE_RAISE_PITCH = 1.95f;   // 치켜든 끝. 수직을 넘겨 머리 뒤로 젖힌다
// 내려친 끝. 손이 허리 높이라 수평 아래로 조금만 내려가도 머리가 바닥에 닿는다.
// 더 깊게 두면 국자가 땅에 박혀 보인다
static const float LADLE_STRIKE_PITCH = -0.35f;

// 공격 구간 (모션 비율). 0 ~ RAISE 들어올림, ~ STRIKE 내려침, ~ HOLD 찍은 채
// 멈춤, ~ 1 평소 자세로 복귀
static const float LADLE_T_RAISE  = 0.36f;
static const float LADLE_T_STRIKE = 0.54f;   // = ATTACK_HIT_T
static const float LADLE_T_HOLD   = 0.68f;

// 들어올릴 때 손이 도는 중심 (몸통 관절 기준, 평소 손 높이에서 위로)
static const float LADLE_SHOULDER_UP = 10.0f;
static const float LADLE_ARM         = 16.0f;

static float Smooth01(float k)
{
	if (k < 0.0f) k = 0.0f;
	if (k > 1.0f) k = 1.0f;
	return k * k * (3.0f - 2.0f * k);
}

// 지면 위 월드 방향 -> 화면 벡터. 수평(화면 좌우) 방향이 길이 1, 정면
// (카메라 쪽) 방향이 0.5 가 되도록 아이소 투영을 정규화한 것.
static void LadleProject(float dir, float* px, float* py)
{
	float c = cosf(dir), s = sinf(dir);
	*px = (c - s) * 0.70710678f;
	*py = (c + s) * 0.35355339f;
}

// 3D 방향(방위 + 올라간 각) -> 화면 벡터. 수직은 줄지 않고 그대로 위로 간다.
static void LadleVec(float dir, float pitch, float* px, float* py)
{
	float hx, hy;
	LadleProject(dir, &hx, &hy);
	float c = cosf(pitch), s = sinf(pitch);
	*px = hx * c;
	*py = hy * c - s;
}

// 자루 기준 "아래" (자루에 수직, 수직면 안). 그릇이 매달리는 쪽이다.
static void LadleDown(float dir, float pitch, float* px, float* py)
{
	float hx, hy;
	LadleProject(dir, &hx, &hy);
	float c = cosf(pitch), s = sinf(pitch);
	*px = hx * s;
	*py = hy * s + c;
}

// 모션 비율 -> (정면 기준 방위 회전량, 올라간 각). +side 가 손 쪽.
static void LadleAngles(float attackT, float* rot, float* pitch, bool* swinging)
{
	*swinging = false;
	if (attackT < 0.0f)
	{
		*rot = LADLE_IDLE_ROT;
		*pitch = LADLE_IDLE_PITCH;
		return;
	}

	if (attackT < LADLE_T_RAISE)
	{
		// 끝에서 느려지게 — 치켜든 정점에서 한 박자 머문다
		float k = Smooth01(attackT / LADLE_T_RAISE);
		*rot = LADLE_IDLE_ROT + (LADLE_ATTACK_ROT - LADLE_IDLE_ROT) * k;
		*pitch = LADLE_IDLE_PITCH + (LADLE_RAISE_PITCH - LADLE_IDLE_PITCH) * k;
		return;
	}
	if (attackT < LADLE_T_STRIKE)
	{
		// 가속 곡선. 내려칠수록 빨라져야 무게가 실린다
		*swinging = true;
		float k = (attackT - LADLE_T_RAISE) / (LADLE_T_STRIKE - LADLE_T_RAISE);
		*rot = LADLE_ATTACK_ROT;
		*pitch = LADLE_RAISE_PITCH + (LADLE_STRIKE_PITCH - LADLE_RAISE_PITCH) * k * k;
		return;
	}
	if (attackT < LADLE_T_HOLD)
	{
		// 찍은 반동으로 살짝 튀어 오른다
		float k = (attackT - LADLE_T_STRIKE) / (LADLE_T_HOLD - LADLE_T_STRIKE);
		*rot = LADLE_ATTACK_ROT;
		*pitch = LADLE_STRIKE_PITCH + sinf(k * PI_F) * 0.12f;
		return;
	}
	float k = Smooth01((attackT - LADLE_T_HOLD) / (1.0f - LADLE_T_HOLD));
	*rot = LADLE_ATTACK_ROT + (LADLE_IDLE_ROT - LADLE_ATTACK_ROT) * k;
	*pitch = LADLE_STRIKE_PITCH + (LADLE_IDLE_PITCH - LADLE_STRIKE_PITCH) * k;
}

void PlayerActor::GetPose(PlayerPose* out) const
{
	// 몸은 평소(걷기/숨쉬기) 포즈 위에 공격용 기울기만 얹는다. HumanPose 의
	// 공격 모션은 손을 앞으로 내미는 동작이라 치켜드는 손과 맞지 않는다.
	out->squash = 1.0f;
	out->flags = 0;
	out->bob = Models::HumanPose(out->ang, out->off, &out->squash, &out->flags,
		walkPhase, walking, -1.0f);

	float attackT = (attackTimer >= 0.0f) ? (attackTimer / ATTACK_MOTION) : -1.0f;

	// 바라보는 월드 방향
	float fx = faceX, fy = faceY;
	float fl = sqrtf(fx * fx + fy * fy);
	if (fl < 0.001f) { fx = 0.0f; fy = 1.0f; fl = 1.0f; }
	float faceDir = atan2f(fy / fl, fx / fl);

	// 손 쪽 = 앞손이 있는 화면 쪽(flipX)이면서 카메라 쪽. 두 후보 중 더
	// 그쪽을 향하는 회전 부호를 고른다.
	float side = 1.0f;
	{
		float ax, ay, bx, by;
		LadleProject(faceDir + 1.0f, &ax, &ay);
		LadleProject(faceDir - 1.0f, &bx, &by);
		float sa = ax * flipX + ay;
		float sb = bx * flipX + by;
		side = (sa >= sb) ? 1.0f : -1.0f;
	}

	bool swinging = false;
	float rot, pitch;
	LadleAngles(attackT, &rot, &pitch, &swinging);
	float dir = faceDir + side * rot;
	out->weaponDir = dir;
	out->weaponPitch = pitch;
	out->side = side;
	out->swinging = swinging;

	if (attackT < 0.0f) return;

	// ---- 공격 중: 앞손을 어깨 높이 원 위, 국자 방향으로 옮긴다 ------------
	// 처음과 끝은 평소 손 위치와 섞어서 튀지 않게 한다.
	float w = 1.0f;
	if (attackT < 0.12f)      w = Smooth01(attackT / 0.12f);
	else if (attackT > 0.80f) w = 1.0f - Smooth01((attackT - 0.80f) / 0.20f);

	float px, py;
	LadleVec(dir, pitch, &px, &py);

	// 치켜들 때 몸을 뒤로 젖히고, 내려치면서 앞으로 숙인다. 앞 = 바라보는
	// 방향의 화면 좌우. Draw 가 각에 flipX 를 곱하므로 미리 곱해 둔다
	float fsx, fsy;
	LadleProject(faceDir, &fsx, &fsy);
	float lean = -0.18f + 0.38f * (1.0f - (pitch - LADLE_STRIKE_PITCH)
		/ (LADLE_RAISE_PITCH - LADLE_STRIKE_PITCH));
	out->ang[HJ_BODY] += lean * fsx * flipX * w;
	if (attackT >= LADLE_T_STRIKE && attackT < LADLE_T_HOLD)
		out->squash *= 0.95f;   // 찍는 순간 몸이 눌린다

	const Model& hm = Models::Get(MODEL_HUMAN);
	const ModelJoint& hj = hm.joints[HJ_HAND_F];

	float sq = (out->squash < 0.25f) ? 0.25f : out->squash;
	float sclX = 1.0f / sq;
	float sclY = sq;

	float bx, by, ba;
	Models::JointPosition(MODEL_HUMAN, 0.0f, 0.0f, out->ang, out->off,
		1.0f, out->squash, flipX, HJ_BODY, &bx, &by, &ba);

	// 목표 = 앞손 옆 어깨 높이에서 국자 방향으로 LADLE_ARM. 어깨를 머리 중앙이
	// 아니라 앞손 쪽에 두어야 치켜든 손이 얼굴에 완전히 묻히지 않는다
	float sx0 = bx + hj.ox * flipX * sclX;
	float sy0 = by + hj.oy * sclY - LADLE_SHOULDER_UP;
	float tx = sx0 + px * LADLE_ARM;
	float ty = sy0 + py * LADLE_ARM;

	// Draw 의 관절 계산을 거꾸로 풀어 오프셋을 구한다:
	//   hand = body + R(ba) * ((ox + addX) * sclX * flip, (oy + addY) * sclY)
	float dx = tx - bx, dy = ty - by;
	float c = cosf(-ba), s = sinf(-ba);
	float lx = dx * c - dy * s;
	float ly = dx * s + dy * c;
	float addX = lx / (sclX * flipX) - hj.ox;
	float addY = ly / sclY - hj.oy;

	out->off[HJ_HAND_F * 2 + 0] += (addX - out->off[HJ_HAND_F * 2 + 0]) * w;
	out->off[HJ_HAND_F * 2 + 1] += (addY - out->off[HJ_HAND_F * 2 + 1]) * w;

	// 국자가 카메라 반대쪽으로 넘어가면 손도 몸통 뒤로 보낸다. 치켜들어
	// 수직을 넘기면 cos(pitch) 가 음수가 되어 앞을 봐도 머리 뒤로 간다
	if (w > 0.5f)
	{
		float toCam = (cosf(dir) + sinf(dir)) * cosf(pitch);
		out->flags = (toCam < -0.10f) ? PF_HANDS_SWAP : PF_HANDS_NORMAL;
	}
}

Palette PlayerActor::MakePalette() const
{
	Col cloth(0.36f, 0.46f, 0.60f);
	Palette pal = Models::MakeHumanPalette(cloth, true);

	if (hurtFlash > 0.0f)
	{
		float k = hurtFlash / 0.35f;
		for (int i = 0; i < CS_COUNT; ++i)
			pal.c[i] = Mix(pal.c[i], Col(1.0f, 0.55f, 0.50f), k * 0.7f);
	}
	return pal;
}

void PlayerActor::OnRender(const RenderContext&, float sx, float sy)
{
	if (PlayerSpriteReady())
	{
		// 국자를 쥔 리노. 내려치기는 공격 모션 비율을 그대로 프레임으로 쓴다
		// (Art/scripts/rino.py 의 attack 이 LADLE_T_* 구간과 맞춰져 있다)
		const SpriteAtlas& sa = SharedSprites();
		bool flip = false;
		int dir = SpriteAtlas::SpriteDirFromWorld(faceX, faceY, &flip);
		const SpriteFrame* f;
		if (attackTimer >= 0.0f)
		{
			const SpriteAnim& a = sa.Anim(g_LSpr.playerAttack);
			int k = (int)(attackTimer / ATTACK_MOTION * a.frames);
			if (k >= a.frames) k = a.frames - 1;
			f = &sa.AnimFrameIndex(g_LSpr.playerAttack, dir, k);
		}
		else if (walking)
		{
			const SpriteAnim& a = sa.Anim(g_LSpr.playerWalk);
			float c = walkPhase / 6.2832f;
			int k = (int)floorf((c - floorf(c)) * a.frames);
			f = &sa.AnimFrameIndex(g_LSpr.playerWalk, dir, k);
		}
		else
		{
			// 서 있을 때 위상은 초당 1.6
			f = &sa.AnimFrameAt(g_LSpr.playerIdle, dir, walkPhase / 1.6f);
		}
		Col tint(1.0f, 1.0f, 1.0f);
		if (hurtFlash > 0.0f)
		{
			float k = hurtFlash / 0.35f;
			tint = Col(1.0f + 0.5f * k, 1.0f - 0.35f * k, 1.0f - 0.40f * k);
		}
		R->DrawShadow(sx, sy, 32.0f, 14.0f, 0.34f, 0.22f);
		DrawSpriteFrame(R, *f, sx, sy, PLAYER_SPRITE_SCALE, flip, tint);
		return;
	}

	Palette pal = MakePalette();

	PlayerPose pose;
	GetPose(&pose);

	float bt = walkPhase * 0.13f;
	bool blink = (bt - floorf(bt)) > 0.955f;

	int flags = PF_PLAYER | pose.flags;

	// 카메라와의 거리는 월드 y 가 아니라 (x + y) 축이다. y 만 보면 A/D 처럼
	// 깊이가 전혀 변하지 않는 옆걸음에서도 등이 보인다.
	float depth = (faceX + faceY) * 0.5f;
	if (depth > -0.35f) flags |= PF_FACE_ONLY;
	flags |= blink ? PF_EYE_SHUT : PF_EYE_OPEN;

	R->DrawShadow(sx, sy, 30.0f, 14.0f, 0.34f, 0.22f);
	Models::Draw(R, MODEL_HUMAN, sx, sy - pose.bob,
		pose.ang, pose.off, pal, 1.0f, pose.squash, flipX, flags, 1.0f);
}

// ---- 무기 ---------------------------------------------------------------

// 스테인리스. 밝은 반사와 어두운 반사의 대비가 커야 금속으로 읽힌다
static const Col STEEL_HI (0.93f, 0.95f, 0.97f);
static const Col STEEL_MID(0.72f, 0.75f, 0.79f);
static const Col STEEL_LO (0.44f, 0.47f, 0.52f);

void WeaponActor::OnUpdate(float)
{
	const PlayerActor& p = *static_cast<const PlayerActor*>(GetParent());
	PlayerPose pose;
	p.GetPose(&pose);

	// 앞손이 몸통 뒤로 간 박자에는 플레이어보다 먼저 그려야 한다.
	// 바이어스는 다른 개체와 순서가 뒤바뀌지 않을 만큼 작게 둔다.
	bool handBehind = (pose.flags & PF_HANDS_SWAP) != 0;
	SetDepthBias(handBehind ? -0.001f : 0.001f);
}

// 국자 머리. (rx, ry) 는 입구(테두리) 중심.
// 위로 오목하다 — 아래 반쪽 그릇 위에 입구를 얹고, 입구 안쪽은 먼 벽이 밝고
// 가까운 벽이 어둡게 칠한다. 볼록한 바깥면과 명암 방향이 반대여야 오목하게
// 읽힌다.
static void DrawLadleHead(float rx, float ry, float alpha)
{
	const float w = LADLE_R * 2.0f;
	const float h = LADLE_R;   // 아이소에서 원은 2:1 타원

	R->DrawBowl(rx, ry + LADLE_DEPTH * 0.5f, w, LADLE_DEPTH,
		Fade(STEEL_MID, alpha), Fade(STEEL_LO, alpha), 0.35f);
	// 바깥면 반사광
	R->DrawEllipse(rx - LADLE_R * 0.45f, ry + LADLE_DEPTH * 0.45f, 5.0f, 3.0f,
		Fade(STEEL_HI, 0.75f * alpha));

	// 입구 테두리
	R->DrawEllipse(rx, ry, w + 1.5f, h + 1.0f, Fade(STEEL_HI, alpha));
	// 안쪽 — 먼 벽(위) 밝게, 가까운 벽(아래) 그늘
	R->DrawEllipse(rx, ry + 0.4f, w - 2.5f, h - 2.0f,
		Fade(STEEL_HI, alpha), Fade(STEEL_LO, alpha));
}

// 손 위치와 국자 방향에서 자루 양 끝(x0..x1)과 그릇 입구 중심(rx, ry).
// 입구 원 위에서 자루 방향 점이 곧 방향 벡터 * R 이므로, 그릇 중심은 자루
// 끝에서 (R - TUCK) 만큼 더 나간 뒤 목 꺾임만큼 자루 아래로 내린 곳이다.
static void LadleGeometry(float hx, float hy, float dir, float pitch,
	float* x0, float* y0, float* x1, float* y1, float* rx, float* ry)
{
	float px, py, nx, ny;
	LadleVec(dir, pitch, &px, &py);
	LadleDown(dir, pitch, &nx, &ny);
	*x0 = hx - px * LADLE_GRIP;
	*y0 = hy - py * LADLE_GRIP;
	*x1 = hx + px * (LADLE_HANDLE - LADLE_GRIP);
	*y1 = hy + py * (LADLE_HANDLE - LADLE_GRIP);
	// 자루 방향 벡터로 당기므로 화면 가로·세로 양쪽으로 함께 손잡이에 가까워진다
	*rx = *x1 + px * (LADLE_R - LADLE_HEAD_TUCK) + nx * LADLE_NECK_DROP;
	*ry = *y1 + py * (LADLE_R - LADLE_HEAD_TUCK) + ny * LADLE_NECK_DROP;
}

void WeaponActor::OnRender(const RenderContext&, float sx, float sy)
{
	const PlayerActor& p = *static_cast<const PlayerActor*>(GetParent());
	if (PlayerSpriteReady())
	{
		// 국자는 리노 스프라이트에 들어 있다. 내려치는 구간의 잔상만 남긴다 —
		// 국자 머리가 지나간 세로 부채꼴이 보여야 판정 범위를 읽을 수 있다
		float t = p.attackTimer / ATTACK_MOTION;
		if (p.attackTimer < 0.0f || t < LADLE_T_RAISE || t > LADLE_T_HOLD) return;
		float fx = p.faceX, fy = p.faceY;
		float hx = (fx - fy) * 0.70710678f, hy = (fx + fy) * 0.35355339f;
		float u = (t - LADLE_T_RAISE) / (LADLE_T_HOLD - LADLE_T_RAISE);
		for (int i = 0; i < 4; ++i)
		{
			float a = 1.95f - (1.95f + 0.35f) * (u - i * 0.08f);
			if (a > 1.95f || a < -0.35f) continue;
			float c = cosf(a), sn = sinf(a);
			float rx = sx + hx * c * 58.0f;
			float ry = sy - 34.0f + hy * c * 58.0f - sn * 58.0f;
			R->DrawEllipse(rx, ry, LADLE_R * 2.2f, LADLE_R * 1.1f,
				Fade(Col(1.0f, 0.97f, 0.88f), 0.30f - i * 0.07f));
		}
		return;
	}
	PlayerPose pose;
	p.GetPose(&pose);

	const float flip = p.flipX;

	float hx, hy;
	Models::JointPosition(MODEL_HUMAN, sx, sy - pose.bob, pose.ang, pose.off,
		1.0f, pose.squash, flip, HJ_HAND_F, &hx, &hy, NULL);

	float x0, y0, x1, y1, rx, ry;
	LadleGeometry(hx, hy, pose.weaponDir, pose.weaponPitch,
		&x0, &y0, &x1, &y1, &rx, &ry);

	// 궤적 — 내려오며 지나온 위쪽 각의 머리 잔상. 세로 부채꼴이 보인다
	if (pose.swinging)
	{
		float t = p.attackTimer / ATTACK_MOTION;
		float fade = 0.35f + 0.65f * (t - LADLE_T_RAISE) / (LADLE_T_STRIKE - LADLE_T_RAISE);
		for (int i = 1; i <= 4; ++i)
		{
			float gp = pose.weaponPitch + i * 0.30f;
			if (gp > LADLE_RAISE_PITCH) break;
			float gx0, gy0, gx1, gy1, gx, gy;
			LadleGeometry(hx, hy, pose.weaponDir, gp, &gx0, &gy0, &gx1, &gy1, &gx, &gy);
			R->DrawEllipse(gx, gy, LADLE_R * 2.2f, LADLE_R * 1.1f,
				Fade(Col(1.0f, 0.97f, 0.88f), (0.34f - i * 0.07f) * fade));
		}
	}

	// 머리가 자루보다 카메라에서 멀면 머리를 먼저 그린다. 화면 위아래가
	// 아니라 (x + y) 축 성분으로 본다 — 치켜든 국자는 화면 위에 있어도
	// 앞을 보고 있으면 머리 뒤로 넘어가 있다
	float toCam = (cosf(pose.weaponDir) + sinf(pose.weaponDir)) * cosf(pose.weaponPitch);
	bool headFirst = (toCam < 0.0f);
	if (headFirst) DrawLadleHead(rx, ry, 1.0f);

	float vx = x1 - x0, vy = y1 - y0;
	float len = sqrtf(vx * vx + vy * vy);
	if (len > 0.5f)
	{
		// 세로로 선 사각형을 자루 방향으로 돌린다. (0,-1) 을 a 만큼 돌리면
		// (sin a, -cos a) 이므로 a = atan2(vx, -vy)
		R->SetRotation(atan2f(vx, -vy), 0.0f, 0.0f);
		R->DrawRect((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 4.0f, len,
			STEEL_HI, STEEL_MID, 0.5f, 0.30f);
		R->ClearRotation();
	}

	if (!headFirst) DrawLadleHead(rx, ry, 1.0f);

	// 손이 앞에 있을 때는 자루가 손을 덮으므로 앞손만 다시 그려 쥔 모양을
	// 만든다. 플레이어와 같은 포즈·플래그로 그리므로 음영까지 똑같다.
	if ((pose.flags & PF_HANDS_SWAP) == 0)
	{
		Models::DrawJoint(R, MODEL_HUMAN, sx, sy - pose.bob, pose.ang, pose.off,
			p.MakePalette(), 1.0f, pose.squash, flip, PF_PLAYER | pose.flags, 1.0f,
			HJ_HAND_F);
	}
}

void DropActor::OnRender(const RenderContext&, float sx, float sy)
{
	float up = sinf(bob) * 3.0f;
	const Col& c = g_Items[kind].color;
	if (g_LSpr.ok && g_LSpr.item[kind] >= 0)
	{
		R->DrawShadow(sx, sy, 18.0f, 9.0f, 0.26f, 0.24f);
		R->DrawEllipse(sx, sy - 18.0f - up, 34.0f, 24.0f, Fade(c, kind == IK_CORE ? 0.30f : 0.16f));
		DrawSpriteFrame(R, SharedSprites().Frame(g_LSpr.item[kind]), sx, sy - 6.0f - up,
			ITEM_SPRITE_SCALE, false, Col(1.0f, 1.0f, 1.0f));
		return;
	}

	R->DrawShadow(sx, sy, 18.0f, 9.0f, 0.26f, 0.24f);
	R->DrawEllipse(sx, sy - 30.0f - up, 34.0f, 24.0f, Fade(c, 0.22f));
	R->DrawEllipse(sx, sy - 12.0f - up, 14.0f, 14.0f, Shade(c, 1.20f), Shade(c, 0.78f), 0.28f);
	R->DrawEllipse(sx - 3.0f, sy - 15.0f - up, 5.0f, 4.0f, Fade(Col(1, 1, 1), 0.55f));
}

void CatchFxActor::OnRender(const RenderContext&, float sx, float sy)
{
	const SpriteAtlas& sa = SharedSprites();
	int anim = g_LSpr.monCaught[species];
	float len = sa.AnimDuration(anim);
	float u = t / len;
	if (u > 1.0f) u = 1.0f;

	// 금빛 후광 + 위로 흩어지는 빛 알갱이 (튜토리얼과 같은 연출)
	R->DrawEllipse(sx, sy - 18.0f - u * 8.0f, 30.0f + u * 30.0f, 26.0f + u * 26.0f,
		Fade(Col(1.0f, 0.88f, 0.55f), 0.30f * (1.0f - fabsf(u * 2.0f - 1.0f)) + 0.05f));
	for (int i = 0; i < 6; ++i)
	{
		float a = i * 1.047f + t * 2.0f;
		float r = 8.0f + u * 18.0f;
		float al = (u > 0.3f) ? (1.0f - u) * 0.9f : u * 3.0f * 0.9f;
		R->DrawEllipse(sx + cosf(a) * r, sy - 20.0f - u * 34.0f - (i % 3) * 5.0f + sinf(a) * r * 0.4f,
			4.0f, 4.0f, Fade(Col(1.0f, 0.95f, 0.75f), al));
	}
	if (t > len) return;
	bool flip = false;
	int dir = SpriteAtlas::SpriteDirFromWorld(dirX, dirY, &flip);
	DrawSpriteFrame(R, sa.AnimFrameAt(anim, dir, t), sx, sy, MonSpriteScale(species) * size, flip,
		Col(1.0f, 1.0f, 1.0f, 1.0f - u * 0.6f));
}

void RivalActor::OnRender(const RenderContext&, float sx, float sy)
{
	float a = leaving ? 1.0f - leaveT / 2.4f : 1.0f;
	if (a <= 0.0f) return;
	R->SetAnchor(sx, sy, GetDepth(), ANCHOR_HAZE);
	if (Cast::Ready())
	{
		// 붉은 견습복 + 귀족 모자. 협회 수석 견습의 자존심
		Cast::DrawVillager(R, sx, sy, faceX, faceY, leaving, phase, g_Time,
			Col(0.62f * a + (1.0f - a) * 0.4f, 0.20f, 0.22f), Cast::HAT_NOBLE, PLAYER_SPRITE_SCALE);
	}
	else
	{
		R->DrawShadow(sx, sy, 30.0f, 14.0f, 0.34f, 0.22f);
		R->DrawRect(sx, sy - 30.0f, 22.0f, 44.0f, Col(0.62f, 0.20f, 0.22f, a), 0.4f);
		R->DrawEllipse(sx, sy - 60.0f, 20.0f, 20.0f, Col(0.94f, 0.80f, 0.68f, a));
	}
	R->ClearAnchor();
}

void PortalActor::OnRender(const RenderContext&, float sx, float sy)
{
	// 땅에 빛나는 고리 + 이정표. 북쪽 고개는 차가운 빛, 마을 길은 따뜻한 빛
	float pulse = 0.5f + 0.5f * sinf(t * 3.0f);
	R->DrawEllipse(sx, sy, 110.0f + pulse * 14.0f, 52.0f + pulse * 7.0f,
		Fade(Col(1.0f, 0.86f, 0.50f), 0.16f + pulse * 0.10f));
	R->DrawEllipse(sx, sy, 70.0f, 32.0f, Fade(Col(1.0f, 0.92f, 0.66f), 0.22f));
	for (int i = 0; i < 6; ++i)
	{
		float u = fmodf(t * 0.5f + i / 6.0f, 1.0f);
		float a = i * 1.047f + t * 0.6f;
		R->DrawEllipse(sx + cosf(a) * 30.0f, sy - 10.0f - u * 90.0f + sinf(a) * 10.0f, 5.0f, 5.0f,
			Fade(Col(1.0f, 0.95f, 0.75f), (1.0f - u) * 0.8f));
	}
	R->DrawShadow(sx + 2.0f, sy, 22.0f, 10.0f, 0.3f, 0.2f);
	R->DrawRect(sx, sy - 34.0f, 7.0f, 68.0f, Col(0.56f, 0.40f, 0.26f), Col(0.38f, 0.26f, 0.16f), 0.3f);
	R->SetRotation(-0.12f);
	R->DrawRect(sx + 18.0f, sy - 58.0f, 54.0f, 18.0f, Col(0.74f, 0.56f, 0.36f), Col(0.56f, 0.40f, 0.24f),
		0.15f, 0.2f);
	R->ClearRotation();
	R->DrawTriangle(sx + 50.0f, sy - 62.0f, 12.0f, 18.0f, Col(0.74f, 0.56f, 0.36f), Col(0.56f, 0.40f, 0.24f));
}

void FloatTextActor::OnRender(const RenderContext&, float sx, float sy)
{
	// 오버레이는 줌이 꺼진 뒤에 그리므로 좌표를 직접 옮긴다
	sy -= 70.0f;
	ZoomPoint(&sx, &sy);
	float a = life;
	if (a > 1.0f) a = 1.0f;
	R->DrawLabelCentered(sx, sy, text, Fade(color, a), FONT_SMALL);
}


// =============================================================================
// UI
// =============================================================================

static const Col UI_TEXT(0.97f, 0.94f, 0.88f);
static const Col UI_DIM (0.74f, 0.69f, 0.60f);
static const Col UI_GOLD(1.00f, 0.86f, 0.55f);

static void DrawPanel(float cx, float cy, float w, float h, float alpha)
{
	R->DrawRect(cx, cy, w, h,
		Fade(Col(0.16f, 0.13f, 0.12f), alpha),
		Fade(Col(0.09f, 0.07f, 0.07f), alpha), 0.14f);
}

static void DrawBar(float x, float y, float w, float h, float ratio,
	const Col& fill, const Col& back)
{
	if (ratio < 0.0f) ratio = 0.0f;
	if (ratio > 1.0f) ratio = 1.0f;
	R->DrawRect(x + w * 0.5f, y, w, h, back, 0.45f);
	if (ratio > 0.001f)
	{
		R->DrawRect(x + w * ratio * 0.5f, y, w * ratio, h - 2.0f,
			Shade(fill, 1.15f), Shade(fill, 0.82f), 0.45f);
	}
}

static void DrawUI()
{
	PROFILE_SCOPE("level1.ui");

	wchar_t buf[128];
	const float W = (float)SCR_W;
	const float H = (float)SCR_H;

	// ---- 좌상단 상태 --------------------------------------------------------
	DrawPanel(176.0f, 62.0f, 320.0f, 104.0f, 0.66f);

	swprintf_s(buf, 128, L"Lv %d", g_Player->level);
	R->DrawLabel(36.0f, 24.0f, buf, UI_GOLD, FONT_BODY);

	swprintf_s(buf, 128, L"%d / %d", g_Player->hp, MaxHp(*g_Player));
	R->DrawLabel(150.0f, 26.0f, buf, UI_DIM, FONT_SMALL);

	DrawBar(36.0f, 58.0f, 280.0f, 14.0f,
		(float)g_Player->hp / (float)MaxHp(*g_Player),
		Col(0.80f, 0.30f, 0.28f), Fade(Col(0.10f, 0.08f, 0.08f), 0.85f));

	DrawBar(36.0f, 80.0f, 280.0f, 9.0f,
		(float)g_Player->xp / (float)XpToNext(g_Player->level),
		Col(0.52f, 0.74f, 0.42f), Fade(Col(0.10f, 0.10f, 0.08f), 0.85f));

	swprintf_s(buf, 128, L"EXP %d / %d", g_Player->xp, XpToNext(g_Player->level));
	R->DrawLabel(36.0f, 92.0f, buf, UI_DIM, FONT_SMALL);

	// ---- 우상단 소지품 ------------------------------------------------------
	swprintf_s(buf, 128, L"열매 %d   등심 %d   미식핵 %d   처치 %d",
		g_Player->bag[IK_BERRY], g_Player->bag[IK_MEAT], g_Player->bag[IK_CORE], g_Kills);
	int tw = R->LabelWidth(buf, FONT_SMALL);
	DrawPanel(W - 30.0f - tw * 0.5f, 30.0f, tw + 34.0f, 34.0f, 0.58f);
	R->DrawLabel(W - 30.0f - tw, 21.0f, buf, UI_TEXT, FONT_SMALL);

	// ---- 스탯 포인트 알림 ----------------------------------------------------
	if (g_Player->statPoints > 0 && !g_StatPanel && !DialogOpen())
	{
		swprintf_s(buf, 128, L"스탯 포인트 %d   [Tab]", g_Player->statPoints);
		int pw = R->LabelWidth(buf, FONT_BODY);
		float pulse = 0.82f + sinf(g_Time * 4.0f) * 0.16f;
		DrawPanel(W * 0.5f, H - 66.0f, pw + 46.0f, 40.0f, 0.72f);
		R->DrawLabelCentered(W * 0.5f, H - 78.0f, buf, Fade(UI_GOLD, pulse), FONT_BODY);
	}

	// ---- 조작 안내 -----------------------------------------------------------
	if (g_Time < 14.0f)
	{
		float a = (g_Time > 11.0f) ? (14.0f - g_Time) / 3.0f : 1.0f;
		DrawPanel(150.0f, H - 120.0f, 250.0f, 120.0f, 0.58f * a);
		R->DrawLabel(48.0f, H - 168.0f, L"W A S D    이동",      Fade(UI_TEXT, a), FONT_SMALL);
		R->DrawLabel(48.0f, H - 142.0f, L"Space / E  공격",      Fade(UI_TEXT, a), FONT_SMALL);
		R->DrawLabel(48.0f, H - 116.0f, L"Tab        스탯",      Fade(UI_TEXT, a), FONT_SMALL);
		R->DrawLabel(48.0f, H -  90.0f, L"ESC        일시정지",  Fade(UI_TEXT, a), FONT_SMALL);
	}

	// ---- 지금의 큰 목표 (World) + 지역 이름 ----------------------------------
	{
		const wchar_t* obj = World::MainObjective();
		float oy = 140.0f;
		R->DrawLabel(W - 170.0f, 30.0f, World::RegionName(World::RG_FOREST), Fade(UI_TEXT, 0.85f), FONT_BODY);
		R->DrawLabel(W - 170.0f, 60.0f, L"M  지도", Fade(UI_DIM, 0.8f), FONT_SMALL);
		// 숲의 깊이 — 야영지에서 멀수록 미식종이 세다. 끝이 없다
		{
			int tier = DepthTier(g_Player->GetX(), g_Player->GetY());
			swprintf_s(buf, 128, L"깊이 %d  ·  위험 %d",
				(int)ForestDepth(g_Player->GetX(), g_Player->GetY()), tier);
			R->DrawLabel(W - 170.0f, 84.0f, buf,
				tier >= 3 ? Col(1.0f, 0.62f, 0.50f) : Fade(UI_DIM, 0.8f), FONT_SMALL);
		}
		if (obj)
		{
			int tw = R->LabelWidth(obj, FONT_SMALL);
			if (tw < 290) tw = 290;
			DrawPanel(26.0f + (tw + 30.0f) * 0.5f, oy + 22.0f, tw + 30.0f, 40.0f, 0.62f);
			R->DrawRect(22.0f, oy + 22.0f, 4.0f, 24.0f, UI_GOLD, 0.5f);
			R->DrawLabel(36.0f, oy + 12.0f, obj, UI_TEXT, FONT_SMALL);
		}
	}

	// ---- 길잡이 — 목표 쪽을 가리키는 화살표 (플레이어 발치) ----------------
	if (!DialogOpen() && World::S().licensed && !World::S().hermitTold)
	{
		float tx = World::S().bossCaught ? GATE_N_X : BOSS_X;
		float ty = World::S().bossCaught ? GATE_N_Y : BOSS_Y;
		if (!World::S().bossCaught)
		{
			// 우두머리는 움직이므로 살아 있는 위치를 따라간다
			const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
			for (size_t i = 0; i < mons.size(); ++i)
			{
				if (mons[i]->IsDestroyed()) continue;
				const MonsterActor* m = static_cast<const MonsterActor*>(mons[i]);
				if (m->boss) { tx = m->GetX(); ty = m->GetY(); break; }
			}
		}
		float dx = tx - g_Player->GetX(), dy = ty - g_Player->GetY();
		float dist = sqrtf(dx * dx + dy * dy);
		if (dist > 4.0f)
		{
			float vx = (dx - dy) * TILE_W * 0.5f, vy = (dx + dy) * TILE_H * 0.5f;
			float vl = sqrtf(vx * vx + vy * vy);
			vx /= vl; vy /= vl;
			float cx = W * 0.5f + vx * 70.0f, cy = H * 0.5f - 22.0f + vy * 44.0f;
			float ang = atan2f(vx, -vy);
			float pulse = 0.65f + 0.3f * sinf(g_Time * 5.0f);
			R->SetRotation(ang);
			R->DrawTriangle(cx, cy, 18.0f, 22.0f, Fade(UI_GOLD, pulse), Fade(Shade(UI_GOLD, 0.7f), pulse));
			R->ClearRotation();
		}
	}

	// ---- 대사 상자 ------------------------------------------------------------
	if (DialogOpen())
	{
		const LineL1& ln = g_Lines[g_LineIdx];
		const float boxH = 118.0f;
		const float boxY = H - boxH * 0.5f - 26.0f;
		DrawPanel(W * 0.5f, boxY, W - 120.0f, boxH, 0.90f);
		R->DrawRect(W * 0.5f, boxY - boxH * 0.5f + 3.0f, W - 120.0f, 5.0f,
			UI_GOLD, Shade(UI_GOLD, 0.6f), 0.5f);
		float ty = H - 118.0f;
		if (ln.who) R->DrawLabel(84.0f, ty - 32.0f, ln.who, UI_GOLD, FONT_BODY);
		R->DrawLabel(84.0f, ty, ln.l1, UI_TEXT, FONT_BODY);
		if (ln.l2) R->DrawLabel(84.0f, ty + 30.0f, ln.l2, UI_TEXT, FONT_BODY);
		R->DrawLabel(W - 200.0f, H - 46.0f, L"[E]  계속", UI_DIM, FONT_SMALL);
	}

	// ---- 스탯 패널 -----------------------------------------------------------
	if (g_StatPanel)
	{
		DrawPanel(W * 0.5f, H * 0.5f, 460.0f, 300.0f, 0.90f);

		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 130.0f, L"능력치", UI_GOLD, FONT_TITLE);

		swprintf_s(buf, 128, L"남은 포인트   %d", g_Player->statPoints);
		R->DrawLabelCentered(W * 0.5f, H * 0.5f - 88.0f, buf, UI_TEXT, FONT_BODY);

		float rowY = H * 0.5f - 46.0f;

		swprintf_s(buf, 128, L"[1]  힘    %d        공격력 %d", g_Player->str, AtkPower(*g_Player));
		R->DrawLabel(W * 0.5f - 190.0f, rowY, buf, UI_TEXT, FONT_BODY);

		swprintf_s(buf, 128, L"[2]  체력  %d        최대 HP %d", g_Player->vit, MaxHp(*g_Player));
		R->DrawLabel(W * 0.5f - 190.0f, rowY + 38.0f, buf, UI_TEXT, FONT_BODY);

		swprintf_s(buf, 128, L"[3]  민첩  %d        공속 %.2f초  속도 %.1f",
			g_Player->agi, AtkCooldown(*g_Player), MoveSpeed(*g_Player));
		R->DrawLabel(W * 0.5f - 190.0f, rowY + 76.0f, buf, UI_TEXT, FONT_BODY);

		R->DrawLabelCentered(W * 0.5f, H * 0.5f + 100.0f,
			L"숫자 키로 투자, Tab 으로 닫기", UI_DIM, FONT_SMALL);
	}
}

// =============================================================================
// Render
// =============================================================================

void Render()
{
	if (R == 0 || g_Player == 0) return;

	PROFILE_SCOPE("level1.render");

	R->BeginFrame(C_SKY);
	R->SetFrameTime(g_Time);

	// 대기 원근과 비침은 셰이더가 도형마다 푼다. 여기서는 파라미터만 넘긴다.
	// 플레이어는 항상 화면 중앙이다.
	R->SetHaze(C_HAZE, HAZE_STRENGTH, WORLD_ZOOM);
	R->SetSeeThrough(true, g_Player->GetDepth(), SCR_W * 0.5f, SCR_H * 0.5f,
		SEETHRU_X, SEETHRU_UP, 20.0f, SEETHRU_ALPHA);

	// 카메라는 플레이어를 화면 중앙에 둔다
	float camX, camY;
	IsoToScreen(g_Player->GetWorldX(), g_Player->GetWorldY(), &camX, &camY);

	const float marginX = SCR_W * 0.5f * (1.0f / WORLD_ZOOM - 1.0f);
	const float marginY = SCR_H * 0.5f * (1.0f / WORLD_ZOOM - 1.0f);

	RenderContext rc;
	rc.renderer    = R;
	rc.offX        = SCR_W * 0.5f - camX;
	rc.offY        = SCR_H * 0.5f - camY;
	rc.cullL       = -marginX;
	rc.cullT       = -marginY;
	rc.cullR       = SCR_W + marginX;
	rc.cullB       = SCR_H + marginY;
	rc.time        = g_Time;

	R->SetWorldScale(WORLD_ZOOM);
	g_Scene.Render(rc, LAYER_GROUND, LAYER_WORLD);

	// 오버레이와 UI 는 줌·사후처리의 영향을 받으면 안 된다
	R->ClearWorldScale();
	R->EndFrame();

	g_Scene.Render(rc, LAYER_OVERLAY, LAYER_OVERLAY);

	DrawUI();
}

// -----------------------------------------------------------------------------
// 모니터 (Tools/monitor.html) — 읽기 전용. 사냥터는 Sim 지역이 아니라서
// region 은 null 이다.
// -----------------------------------------------------------------------------

static const char* const SPECIES_IDS[SP_COUNT] = { "tomatoma", "boar" };

void WriteMonitorMap(JsonWriter& w, bool active)
{
	int alive[SP_COUNT] = { 0 };
	int aggro = 0;

	if (g_MonGroup)
	{
		const std::vector<Actor*>& mons = g_MonGroup->GetChildren();
		for (size_t i = 0; i < mons.size(); ++i)
		{
			if (mons[i]->IsDestroyed()) continue;
			const MonsterActor& m = *static_cast<const MonsterActor*>(mons[i]);
			if (m.species < 0 || m.species >= SP_COUNT) continue;
			alive[m.species]++;
			if (m.state == MS_CHASE || m.state == MS_WINDUP || m.state == MS_CHARGE) ++aggro;
		}
	}

	int aliveSum = 0, totalSum = 0;
	for (int s = 0; s < SP_COUNT; ++s)
	{
		aliveSum += alive[s];
		totalSum += g_MonSpawned[s];
	}

	w.BeginObject();
	w.Str("id", "level1");
	w.Str("name", "사냥터 (레벨 1)");
	w.Null("region");
	w.Bool("active", active);
	w.Num("time", g_Time, 1);
	w.Int("seed", (int)g_Seed);

	if (g_Player)
	{
		w.BeginObject("player");
		w.Num("x", g_Player->GetX());
		w.Num("y", g_Player->GetY());
		w.Int("hp", g_Player->hp);
		w.Int("maxHp", MaxHp(*g_Player));
		w.Int("level", g_Player->level);
		w.EndObject();
	}

	w.BeginObject("mobs");
	w.Int("alive", aliveSum);
	w.Int("total", totalSum);
	w.Int("killed", g_Kills);
	w.Int("aggro", aggro);                // 쫓아오거나 돌진 중
	w.BeginArray("species");
	for (int s = 0; s < SP_COUNT; ++s)
	{
		w.BeginObject();
		w.Str("id", SPECIES_IDS[s]);
		w.StrW("name", g_Species[s].name);
		w.Int("alive", alive[s]);
		w.Int("total", g_MonSpawned[s]);
		w.Bool("hostile", g_Species[s].contactDamage > 0);
		w.EndObject();
	}
	w.EndArray();
	w.EndObject();

	w.BeginArray("bosses");
	w.EndArray();
	w.BeginArray("agents");
	w.EndArray();

	w.EndObject();
}

} // namespace Level1
