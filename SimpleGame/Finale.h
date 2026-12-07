#pragma once

class Renderer;

// -----------------------------------------------------------------------------
// 3막 — 북부 숲 (Finale) 과 엔딩 (Ending)
//
// 북부 숲은 걸어 다니는 작은 공터다. 은둔 요리사 오스카에게 진실을 듣고,
// 호숫가의 마지막 황혼꿀새 앞에서 잡을지 놓아줄지 고른다.
// 엔딩은 고른 쪽에 따라 조리 → 한 그릇 → 후일담 → 크레딧으로 이어진다.
// -----------------------------------------------------------------------------
namespace Finale
{
	enum Outcome
	{
		OUT_NONE = 0,
		OUT_RELEASE,   // 놓아준다 — 진엔딩 「자기 맛」
		OUT_CATCH      // 잡는다 — 엔딩 B 「재현」
	};

	void Init(Renderer* renderer, int screenW, int screenH);
	void Reset();                 // 새 게임·불러오기. World 의 진행(오스카)을 반영한다

	// 열린 세계의 한 지역으로서: 들어서기 / 떠날 곳 / 위치 기록
	void Enter(int entry);        // World::Entry
	int  TakeTravel();            // 남쪽 길을 밟았으면 World::RG_FOREST, 아니면 -1
	void SyncToWorld();

	void Update(float dt);
	void Render();

	void SetKey(unsigned char key, bool down);
	void KeyPressed(int key);     // Story.h 의 KEY_* 도 받는다

	// 선택과 그 직후 연출이 끝나면 OUT_RELEASE / OUT_CATCH
	int Result();
}

namespace Ending
{
	void Start(int outcome);
	void Update(float dt);
	void Render();
	void KeyPressed(int key);
	bool Finished();              // 크레딧까지 끝났다 — 타이틀로
}
