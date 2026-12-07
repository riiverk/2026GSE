#pragma once

// -----------------------------------------------------------------------------
// 열린 세계의 공용 상태 — 지역을 오가도, 껐다 켜도 남아야 하는 것.
//
//   지역      고향 마을 / 밤나무 숲 / 북부 숲. 길로 이어져 있고 언제든 오간다
//   진행      허가증, 우두머리, 어머니의 쪽지, 오스카의 이야기
//   성장      레벨·경험치·스탯·가방 (밤나무 숲의 PlayerActor 와 주고받는다)
//
// 씬(Game / Level1 / Finale)은 각자 월드를 들고 있고, 여기에는 "다시 들어올 때
// 맞춰야 하는 사실"만 둔다. 세이브 파일은 실행 폴더의 save.txt (키 값 한 줄씩).
// -----------------------------------------------------------------------------
namespace World
{
	enum Region
	{
		RG_VILLAGE = 0,   // 1막 — 고향 마을 (Game)
		RG_FOREST,        // 2막 — 밤나무 숲 (Level1). 청크 스트리밍
		RG_NORTH,         // 3막 — 북부 숲 (Finale)
		RG_COUNT
	};

	// 어느 길로 들어왔는가 — 도착 위치를 정한다
	enum Entry
	{
		EN_START = 0,     // 그 지역의 기본 시작점 (새 게임, 장 선택)
		EN_FROM_VILLAGE,
		EN_FROM_FOREST,
		EN_FROM_NORTH,
		EN_LOAD           // 세이브에 적힌 자리
	};

	enum Item { IT_BERRY = 0, IT_MEAT, IT_CORE, IT_COUNT };

	struct Progress
	{
		int level, xp, points, str, agi, vit, hp;
		int bag[IT_COUNT];
	};

	struct State
	{
		int   region;
		float posX, posY;      // 저장 시점의 위치 (EN_LOAD 로 들어갈 때)

		int   villageStage;    // Game 의 퀘스트 단계 (Game.cpp QuestState)
		bool  licensed;        // 견습 허가증 — 마을 밖이 열린다
		bool  rivalMet;        // 숲 어귀에서 레오를 만났다
		bool  bossCaught;      // 밤나무 숲 우두머리
		bool  noteFound;       // 어머니의 쪽지 (= 북부 숲의 단서)
		bool  hermitTold;      // 오스카에게 진실을 들었다
		bool  seenCard[RG_COUNT];   // 지역에 처음 들어갈 때 장면 카드를 봤다
		float playTime;

		Progress prog;
	};

	// 북부 숲으로 넘어가는 고개. 미식종을 먹고 몸이 단련돼야(내한) 넘는다
	static const int NORTH_MIN_LEVEL = 4;

	State& S();

	void NewGame();
	bool HasSave();
	bool Save();
	bool Load();

	const wchar_t* RegionName(int region);

	// 지금 따라가야 할 큰 목표 (어느 지역에 있든 같은 이야기). 마을의 1막
	// 튜토리얼 동안은 0 — 마을이 자기 목표를 보여 준다
	const wchar_t* MainObjective();

	// 목표가 있는 지역 (월드맵 표시용). 없으면 -1
	int ObjectiveRegion();
}
