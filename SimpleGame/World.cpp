// 열린 세계의 공용 상태 (World.h). 목표 문구가 한글이라 UTF-8 BOM.

#include "stdafx.h"
#include "World.h"

#include <cstdio>
#include <cstring>

#include "Profiler.h"

namespace World
{

static State g_State;
static const char* const SAVE_PATH = "save.txt";

State& S()
{
	return g_State;
}

void NewGame()
{
	State& s = g_State;
	memset(&s, 0, sizeof(s));
	s.region = RG_VILLAGE;
	s.prog.level = 1;
	s.prog.str = s.prog.agi = s.prog.vit = 1;
	s.prog.hp = -1;   // 다음에 숲에 들어갈 때 최대 체력으로
}

bool HasSave()
{
	FILE* f = 0;
	if (fopen_s(&f, SAVE_PATH, "r") != 0 || !f) return false;
	fclose(f);
	return true;
}

bool Save()
{
	FILE* f = 0;
	if (fopen_s(&f, SAVE_PATH, "w") != 0 || !f) return false;
	const State& s = g_State;
	fprintf(f, "version 1\n");
	fprintf(f, "region %d\n", s.region);
	fprintf(f, "pos %.3f %.3f\n", s.posX, s.posY);
	fprintf(f, "village %d\n", s.villageStage);
	fprintf(f, "flags %d %d %d %d %d\n", s.licensed ? 1 : 0, s.rivalMet ? 1 : 0,
		s.bossCaught ? 1 : 0, s.noteFound ? 1 : 0, s.hermitTold ? 1 : 0);
	fprintf(f, "cards %d %d %d\n", s.seenCard[0] ? 1 : 0, s.seenCard[1] ? 1 : 0,
		s.seenCard[2] ? 1 : 0);
	fprintf(f, "time %.1f\n", s.playTime);
	const Progress& p = s.prog;
	fprintf(f, "prog %d %d %d %d %d %d %d\n", p.level, p.xp, p.points, p.str, p.agi, p.vit, p.hp);
	fprintf(f, "bag %d %d %d\n", p.bag[0], p.bag[1], p.bag[2]);
	fclose(f);

	char buf[64];
	snprintf(buf, sizeof(buf), "\"region\":%d,\"level\":%d", s.region, p.level);
	Profiler::Event("world.save", buf);
	return true;
}

bool Load()
{
	FILE* f = 0;
	if (fopen_s(&f, SAVE_PATH, "r") != 0 || !f) return false;
	NewGame();
	State& s = g_State;
	char key[32];
	while (fscanf_s(f, "%31s", key, (unsigned)sizeof(key)) == 1)
	{
		int a = 0, b = 0, c = 0, d = 0, e = 0, g = 0, h = 0;
		if (strcmp(key, "region") == 0 && fscanf_s(f, "%d", &a) == 1)
			s.region = (a >= 0 && a < RG_COUNT) ? a : RG_VILLAGE;
		else if (strcmp(key, "pos") == 0)
			fscanf_s(f, "%f %f", &s.posX, &s.posY);
		else if (strcmp(key, "village") == 0)
			fscanf_s(f, "%d", &s.villageStage);
		else if (strcmp(key, "flags") == 0 && fscanf_s(f, "%d %d %d %d %d", &a, &b, &c, &d, &e) == 5)
		{
			s.licensed = a != 0; s.rivalMet = b != 0; s.bossCaught = c != 0;
			s.noteFound = d != 0; s.hermitTold = e != 0;
		}
		else if (strcmp(key, "cards") == 0 && fscanf_s(f, "%d %d %d", &a, &b, &c) == 3)
		{
			s.seenCard[0] = a != 0; s.seenCard[1] = b != 0; s.seenCard[2] = c != 0;
		}
		else if (strcmp(key, "time") == 0)
			fscanf_s(f, "%f", &s.playTime);
		else if (strcmp(key, "prog") == 0 &&
			fscanf_s(f, "%d %d %d %d %d %d %d", &a, &b, &c, &d, &e, &g, &h) == 7)
		{
			Progress& p = s.prog;
			p.level = a < 1 ? 1 : a; p.xp = b; p.points = c;
			p.str = d < 1 ? 1 : d; p.agi = e < 1 ? 1 : e; p.vit = g < 1 ? 1 : g; p.hp = h;
		}
		else if (strcmp(key, "bag") == 0 && fscanf_s(f, "%d %d %d", &a, &b, &c) == 3)
		{
			s.prog.bag[0] = a; s.prog.bag[1] = b; s.prog.bag[2] = c;
		}
		else
		{
			// 모르는 줄은 건너뛴다 (버전이 올라가도 옛 세이브를 읽게)
			int ch;
			while ((ch = fgetc(f)) != EOF && ch != '\n') {}
		}
	}
	fclose(f);
	Profiler::Event("world.load", "\"ok\":1");
	return true;
}

const wchar_t* RegionName(int region)
{
	switch (region)
	{
	case RG_VILLAGE: return L"고향 마을";
	case RG_FOREST:  return L"밤나무 숲";
	case RG_NORTH:   return L"북부 숲";
	default:         return L"";
	}
}

const wchar_t* MainObjective()
{
	const State& s = g_State;
	if (!s.licensed) return 0;
	if (!s.bossCaught)
		return L"밤나무 숲 가장 안쪽(동쪽)의 우두머리 알밤멧돼지";
	if (!s.hermitTold)
	{
		if (s.prog.level < NORTH_MIN_LEVEL)
			return L"북부 숲으로 — 고개를 넘으려면 몸을 단련해야 한다 (레벨 4)";
		return L"밤나무 숲 북쪽 고개 너머, 북부 숲의 오스카를 찾는다";
	}
	return L"북부 숲 호숫가의 황혼꿀새에게 간다";
}

int ObjectiveRegion()
{
	const State& s = g_State;
	if (!s.licensed) return RG_VILLAGE;
	if (!s.bossCaught) return RG_FOREST;
	return RG_NORTH;
}

} // namespace World
