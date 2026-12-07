#pragma once

class Renderer;

// -----------------------------------------------------------------------------
// 이야기 흐름의 화면들 — 타이틀, 장면 카드(프롤로그·막 사이), 일시정지, 페이드.
//
// 씬 전환 자체는 SimpleGame.cpp 가 한다. 여기 함수들은 그리기와 입력 해석만 하고
// "무엇을 원하는가"를 돌려준다 (TitleKey 의 반환값, CardsDone 등).
// -----------------------------------------------------------------------------

// 특수 키를 일반 키와 한 정수로 받는다. 256 + GLUT 특수 키 번호
enum StoryKey
{
	KEY_SPECIAL = 256,
	KEY_LEFT    = 256 + 100,
	KEY_UP      = 256 + 101,
	KEY_RIGHT   = 256 + 102,
	KEY_DOWN    = 256 + 103
};

namespace Story
{
	enum TitleAction
	{
		TA_NONE = 0,
		TA_CONTINUE,   // save.txt 에서 이어하기
		TA_NEW,        // 프롤로그부터
		TA_ACT1,       // 장 선택
		TA_ACT2,
		TA_ACT3,
		TA_QUIT
	};

	enum CardSeq
	{
		SEQ_PROLOGUE = 0,   // 프롤로그 + "1막 출발"
		SEQ_ACT2,           // 마차 + "2막 편력"
		SEQ_ACT3,           // 어머니의 쪽지 + "3막 귀결"
		SEQ_COUNT
	};

	enum PauseAction
	{
		PA_NONE = 0,
		PA_RESUME,
		PA_TITLE,
		PA_QUIT
	};

	void Init(Renderer* renderer, int screenW, int screenH);

	// ---- 타이틀 ----
	// 배경은 고향 마을(Game)을 그대로 돌린다. 주민이 오가는 진짜 장면이다
	void TitleOpen();
	void TitleUpdate(float dt);
	void TitleRender();
	int  TitleKey(int key);          // TitleAction

	// ---- 장면 카드 ----
	void CardsOpen(int seq);
	void CardsUpdate(float dt);
	void CardsRender();
	void CardsKey(int key);
	bool CardsDone();

	// ---- 일시정지 (게임 씬 위에 얹는다) ----
	void PauseOpen();
	void PauseRender();
	int  PauseKey(int key);          // PauseAction

	// ---- 지역 이름 띠 (지역에 들어설 때 잠깐) ----
	void ShowBanner(const wchar_t* name, const wchar_t* sub);
	void UpdateBanner(float dt);
	void DrawBanner();

	// ---- 지도 (M) — 열린 세계의 세 지역, 지금 위치, 목표, 막힌 길의 이유 ----
	void DrawWorldMap(int currentRegion, float time);

	// ---- 화면 전환 ----
	// 0..1. 모든 UI 위에 검은 막을 덮는다 (FinishFrame 직전에 부른다)
	void DrawFade(float alpha);
}
