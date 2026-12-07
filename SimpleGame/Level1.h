#pragma once

class Renderer;
class JsonWriter;

// -----------------------------------------------------------------------------
// 밤나무 숲 (2막) — 열린 세계의 한 지역. 파일 이름은 처음 이름(레벨 1) 그대로
//
// 때리고, 줍고, 경험치를 쌓고, 오른 레벨만큼 스탯을 찍는다. 숲은 끝이 없다:
// 손으로 정한 중심부(192x192) 바깥으로 같은 규칙의 숲이 무한히 이어지고,
// 16x16 청크 단위로 필요할 때 만들어 플레이어 주변만 올린다 (청크 스트리밍).
// 중심부의 서쪽 끝은 마을로, 북쪽 고개는 북부 숲으로 이어진다.
//
// 진행(우두머리·쪽지)과 성장치(레벨·스탯·가방)는 World 에 있다. 숲을 떠날 때
// SyncToWorld, 들어올 때 Enter 가 주고받는다.
// -----------------------------------------------------------------------------
namespace Level1
{
	void Init(Renderer* renderer, int screenW, int screenH);
	void Reset(unsigned int seed);      // 숲을 처음부터 다시 짠다 (새 게임·불러오기). 씨앗은 고정

	// 숲에 들어선다. entry 는 World::Entry (어느 길로 왔나)
	void Enter(int entry);
	// 성장치·위치를 World 에 적는다 (떠나기 전, 저장하기 전)
	void SyncToWorld();
	// 출입구를 밟았으면 갈 지역 (World::Region), 아니면 -1. 읽으면 지운다
	int  TakeTravel();

	void Update(float dt);
	void Render();

	void SetKey(unsigned char key, bool down);
	void KeyPressed(unsigned char key);

	// 모니터 (Tools/monitor.html) — 열린 "maps" 배열에 이 맵 객체를 붙인다
	void WriteMonitorMap(JsonWriter& w, bool active);
}
