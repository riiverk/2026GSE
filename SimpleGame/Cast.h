#pragma once

// -----------------------------------------------------------------------------
// 등장인물 그리기 — 씬이 달라도 같은 사람은 같은 모습이어야 한다.
//
// 튜토리얼(Game), 사냥터(Level1), 북부 숲(Finale), 타이틀·장면 카드(Story)가
// 리노·타르투·주민 스프라이트를 같은 규칙으로 그리게 모아 둔다. 아틀라스는
// SharedSprites() 하나이고, Game::Init 이 올린 뒤 Cast::Load 를 부른다.
//
// 스프라이트가 없으면 Ready() 가 false 이고, 그리기 함수는 아무것도 하지 않는다.
// -----------------------------------------------------------------------------

class Renderer;
struct Col;

namespace Cast
{
	// 주민 모자 (villager_hat.<id>). 이름 있는 인물의 차림을 정한다
	enum Hat
	{
		HAT_NONE = 0, HAT_OFFICIAL, HAT_CLOAK, HAT_HUNTER, HAT_TRAVELER, HAT_MERCHANT,
		HAT_NOBLE, HAT_PILGRIM, HAT_COUNT
	};

	void Load();
	bool Ready();

	// 이름으로 찾기 (없으면 -1). Load 뒤에 쓴다
	int Anim(const char* name);
	int Sprite(const char* name);

	// 리노. walkPhase 는 걷기 위상(라디안, 한 바퀴 = 한 걸음 주기), t 는 대기 시간.
	// ladle 이면 사냥 국자를 든 모습. 반환값은 머리 위 스크린 y
	float DrawRino(Renderer* r, float sx, float sy, float faceX, float faceY,
		bool walking, float walkPhase, float t, float scale, bool ladle);
	// 감사 의례 동작 (t 초 경과)
	float DrawRinoGratitude(Renderer* r, float sx, float sy, float faceX, float faceY,
		float t, float scale);

	// 타르투. sniff 면 킁킁 동작
	void DrawTartu(Renderer* r, float sx, float sy, float dirX, float dirY,
		bool moving, bool sniff, float t, float scale);

	// 주민 몸 + 옷(cloth 색을 곱한다) + 모자. 반환값은 머리 위 스크린 y
	float DrawVillager(Renderer* r, float sx, float sy, float faceX, float faceY,
		bool walking, float walkPhase, float t, const Col& cloth, int hat, float scale);

	// 애니메이션 한 프레임 (방향 있음). 그림자는 그리지 않는다
	void DrawAnimAt(Renderer* r, int anim, float sx, float sy, float dirX, float dirY,
		float t, float scale, const Col& tint);
	// 화덕 + 불꽃 + 솥. heat 0..1 은 불 세기, steam 이면 김이 오른다
	void DrawHearth(Renderer* r, float sx, float sy, float t, float scale, float heat, bool steam);

	// 김 한 줄기 (요리 클로즈업 위). (sx, sy) 는 김이 시작하는 곳
	void DrawSteam(Renderer* r, float sx, float sy, float t, float width, float rise, float alpha);

	// 정적 스프라이트
	void DrawStatic(Renderer* r, int sprite, float sx, float sy, float scale, bool flip,
		const Col& tint);
}
