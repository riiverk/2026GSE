/*
	Gran Gusto
	Game Software Engineering, Tech University of Korea

	Base template (c) 2022 Lee Taek Hee.

	This file owns the window, the input plumbing, the frame loop and the scene
	flow (title -> prologue -> act 1 village -> act 2 hunting ground -> act 3
	northern forest -> ending -> credits -> title). All world state lives in the
	active scene; this file only decides which scene is active and fades
	between them.
*/

#include "stdafx.h"

#include <iostream>
#include <cstdio>
#include <string>

#include "Dependencies\glew.h"
#include "Dependencies\freeglut.h"

#include "Renderer.h"
#include "Model.h"
#include "Game.h"
#include "Level1.h"
#include "Story.h"
#include "Finale.h"
#include "Platform.h"
#include "Profiler.h"

static const int WIN_W = 1280;
static const int WIN_H = 720;

// ---- 프레임 루프 설정 ---------------------------------------------------------
// TARGET_FPS  0 이면 제한 없이 idle 루프로 돈다 (그때는 VSYNC 가 상한이 된다).
// VSYNC      -1 드라이버 기본값을 건드리지 않음, 0 끔, 1 켬.
//
// 기본값은 예전과 같은 60 이다. 60 을 넘겨 여유를 재 보고 싶으면 TARGET_FPS
// 를 0, VSYNC 를 0 으로 둔다. 그 상태의 FPS 가 곧 실제 처리 능력이다.
static const int TARGET_FPS = 60;
static const int VSYNC      = -1;

static const char* const LOG_DIR = "Logs";

enum Scene
{
	SCENE_TITLE = 0,
	SCENE_CARDS,       // 프롤로그·막 사이 장면 카드
	SCENE_TUTORIAL,    // 1막 — 고향 마을 (Game)
	SCENE_LEVEL1,      // 2막 — 밤나무 사냥터
	SCENE_FINALE,      // 3막 — 북부 숲
	SCENE_ENDING       // 엔딩 + 크레딧
};

static const char* const SCENE_NAMES[] =
{
	"title", "cards", "tutorial", "level1", "finale", "ending"
};

static Renderer* g_Renderer = NULL;
static double    g_LastTickMs = 0.0;
static double    g_NextTickMs = 0.0;
static Scene     g_Scene = SCENE_TITLE;
static bool      g_ShowFps = false;  // F3 로 켜고 끈다
static bool      g_Paused = false;

// ---- 장면 전환 ----------------------------------------------------------------
// 페이드 아웃 -> (화면이 까만 동안) 다음 씬 초기화 -> 페이드 인.
// 맵 생성 같은 무거운 초기화가 까만 화면 뒤로 숨는다.
static const float FADE_TIME = 0.55f;

static Scene g_NextScene = SCENE_TITLE;
static int   g_NextArg = 0;            // 카드 묶음 번호, 엔딩 종류
static Scene g_AfterCards = SCENE_TUTORIAL;
static float g_Fade = 1.0f;            // 0 투명 .. 1 까맣다. 처음엔 타이틀이 떠오른다
static int   g_FadeDir = -1;           // 1 어두워지는 중, -1 밝아지는 중, 0 정지

static void Go(Scene next, int arg = 0, Scene afterCards = SCENE_TUTORIAL)
{
	if (g_FadeDir == 1) return;        // 이미 넘어가는 중
	g_NextScene = next;
	g_NextArg = arg;
	g_AfterCards = afterCards;
	g_FadeDir = 1;
}

// 씬에 들어설 때 그 씬을 처음부터 시작한다
static void EnterScene(Scene s, int arg)
{
	g_Paused = false;
	switch (s)
	{
	case SCENE_TITLE:    Story::TitleOpen(); break;
	case SCENE_CARDS:    Story::CardsOpen(arg); break;
	case SCENE_TUTORIAL: Game::Reset(); break;
	case SCENE_LEVEL1:   Level1::Reset(0); break;
	case SCENE_FINALE:   Finale::Reset(); break;
	case SCENE_ENDING:   Ending::Start(arg); break;
	}
	g_Scene = s;
	std::cout << "Scene: " << SCENE_NAMES[s] << "\n";
	char buf[48];
	snprintf(buf, sizeof(buf), "\"to\":\"%s\"", SCENE_NAMES[s]);
	Profiler::Event("scene.switch", buf);
}

static bool IsPlayScene()
{
	return g_Scene == SCENE_TUTORIAL || g_Scene == SCENE_LEVEL1 || g_Scene == SCENE_FINALE;
}

// ---- 화면 FPS ----------------------------------------------------------------
// 오른쪽 위, 두 씬의 오른쪽 상단 패널 바로 아래. 목표 대비 색으로 상태를 바로
// 읽을 수 있게 한다 (초록 95% 이상, 노랑 75% 이상, 빨강 그 아래).
static void DrawFpsOverlay()
{
	if (!g_ShowFps) return;

	double fps = Profiler::DisplayFps();
	double ms  = Profiler::DisplayFrameMs();
	if (fps <= 0.0) return;   // 첫 0.25초

	int target = Profiler::TargetFps();
	Col c(0.55f, 0.90f, 0.55f);
	if (target > 0)
	{
		if (fps < target * 0.75)      c = Col(1.00f, 0.45f, 0.40f);
		else if (fps < target * 0.95) c = Col(1.00f, 0.85f, 0.40f);
	}

	wchar_t buf[48];
	swprintf_s(buf, 48, L"FPS %.0f   %.1f ms", fps, ms);

	const float W = (float)WIN_W;
	int tw = g_Renderer->LabelWidth(buf, FONT_SMALL);
	int th = g_Renderer->LabelHeight(FONT_SMALL);
	float cx = W - 30.0f - tw * 0.5f;
	float cy = 84.0f;
	g_Renderer->DrawRect(cx, cy, tw + 22.0f, th + 12.0f,
		Col(0.08f, 0.07f, 0.07f, 0.55f), 0.45f);
	g_Renderer->DrawLabel(W - 30.0f - tw, cy - th * 0.5f - 2.0f, buf, c, FONT_SMALL);
}

static void RenderScene(void)
{
	{
		PROFILE_SCOPE("frame.render");

		switch (g_Scene)
		{
		case SCENE_TITLE:  Story::TitleRender(); break;
		case SCENE_CARDS:  Story::CardsRender(); break;
		case SCENE_LEVEL1: Level1::Render(); break;
		case SCENE_FINALE: Finale::Render(); break;
		case SCENE_ENDING: Ending::Render(); break;
		default:
		{
			PROFILE_SCOPE("tutorial.render");
			Game::Render();
			break;
		}
		}

		if (g_Paused) Story::PauseRender();
		DrawFpsOverlay();
		Story::DrawFade(g_Fade);

		// UI 까지 그린 큐를 내보내고 GPU 타이머를 닫는다
		g_Renderer->FinishFrame();
	}
	{
		// vsync 나 GPU 가 밀려 있으면 여기서 기다린다. frame.swap 이 길면
		// CPU 가 아니라 GPU/주사율 쪽을 봐야 한다는 뜻이다.
		PROFILE_SCOPE("frame.swap");
		glutSwapBuffers();
	}

	Profiler::FrameMark();
}

// 한 번의 게임 갱신. 타이머 루프와 idle 루프가 같이 쓴다.
static void Tick()
{
	PROFILE_SCOPE("frame.update");

	double now = Profiler::NowMs();
	float dt = (float)((now - g_LastTickMs) / 1000.0);
	g_LastTickMs = now;

	// A hitch must not become a step big enough to tunnel through geometry.
	if (dt > 0.1f) dt = 0.1f;
	if (dt < 0.0f) dt = 0.0f;

	// ---- 페이드 ----
	if (g_FadeDir == 1)
	{
		g_Fade += dt / FADE_TIME;
		if (g_Fade >= 1.0f)
		{
			g_Fade = 1.0f;
			EnterScene(g_NextScene, g_NextArg);
			g_FadeDir = -1;
			return;   // 초기화가 길었던 프레임의 dt 를 새 씬에 넘기지 않는다
		}
	}
	else if (g_FadeDir == -1)
	{
		g_Fade -= dt / FADE_TIME;
		if (g_Fade <= 0.0f) { g_Fade = 0.0f; g_FadeDir = 0; }
	}

	if (g_Paused) return;

	// ---- 씬 갱신과 다음 장면으로 넘어갈 조건 ----
	switch (g_Scene)
	{
	case SCENE_TITLE:
		Story::TitleUpdate(dt);
		break;

	case SCENE_CARDS:
		Story::CardsUpdate(dt);
		if (Story::CardsDone()) Go(g_AfterCards);
		break;

	case SCENE_TUTORIAL:
	{
		PROFILE_SCOPE("tutorial.update");
		Game::Update(dt);
		if (Game::ActComplete()) Go(SCENE_CARDS, Story::SEQ_ACT2, SCENE_LEVEL1);
		break;
	}

	case SCENE_LEVEL1:
		Level1::Update(dt);
		if (Level1::IsComplete()) Go(SCENE_CARDS, Story::SEQ_ACT3, SCENE_FINALE);
		break;

	case SCENE_FINALE:
		Finale::Update(dt);
		if (Finale::Result() != Finale::OUT_NONE) Go(SCENE_ENDING, Finale::Result());
		break;

	case SCENE_ENDING:
		Ending::Update(dt);
		if (Ending::Finished()) Go(SCENE_TITLE);
		break;
	}
}

static void Timer(int value)
{
	Tick();
	glutPostRedisplay();

	// 다음 틱은 "지금 + 16ms" 가 아니라 정해진 박자에 맞춘다. 예전 방식은
	// 갱신에 걸린 시간만큼 매 프레임 밀려서 60 을 못 채우고 간격도 흔들렸다.
	const double period = 1000.0 / (double)(TARGET_FPS > 0 ? TARGET_FPS : 60);
	double now = Profiler::NowMs();
	g_NextTickMs += period;
	if (g_NextTickMs < now - period * 2.0) g_NextTickMs = now;   // 크게 밀리면 따라잡지 않는다

	int delay = (int)(g_NextTickMs - now);
	if (delay < 0) delay = 0;
	glutTimerFunc((unsigned int)delay, Timer, 0);
}

static void Idle()
{
	Tick();
	glutPostRedisplay();
}

// 한 번 눌린 키 (일반 키와 KEY_* 특수 키를 한 정수로). 씬마다 해석이 다르다
static void PressKey(int key)
{
	if (g_FadeDir == 1) return;   // 넘어가는 중에는 받지 않는다

	if (g_Paused)
	{
		int a = Story::PauseKey(key);
		if (a == Story::PA_RESUME) g_Paused = false;
		else if (a == Story::PA_TITLE) Go(SCENE_TITLE);
		else if (a == Story::PA_QUIT) glutLeaveMainLoop();
		return;
	}

	if (key == 27 && IsPlayScene())
	{
		g_Paused = true;
		Story::PauseOpen();
		return;
	}

	switch (g_Scene)
	{
	case SCENE_TITLE:
	{
		int a = Story::TitleKey(key);
		if (a == Story::TA_NEW)       Go(SCENE_CARDS, Story::SEQ_PROLOGUE, SCENE_TUTORIAL);
		else if (a == Story::TA_ACT1) Go(SCENE_TUTORIAL);
		else if (a == Story::TA_ACT2) Go(SCENE_CARDS, Story::SEQ_ACT2, SCENE_LEVEL1);
		else if (a == Story::TA_ACT3) Go(SCENE_CARDS, Story::SEQ_ACT3, SCENE_FINALE);
		else if (a == Story::TA_QUIT) glutLeaveMainLoop();
		break;
	}

	case SCENE_CARDS:
		Story::CardsKey(key);
		break;

	case SCENE_TUTORIAL:
		if (key == 'e' || key == 'E' || key == ' ' || key == 13) Game::Interact();
		if (key == 'g' || key == 'G') Game::Gratitude();
		break;

	case SCENE_LEVEL1:
		if (key < 256) Level1::KeyPressed((unsigned char)key);
		break;

	case SCENE_FINALE:
		Finale::KeyPressed(key);
		break;

	case SCENE_ENDING:
		Ending::KeyPressed(key);
		break;
	}
}

static void KeyDown(unsigned char key, int x, int y)
{
	// 걷기 키는 씬이 직접 읽는다 (누르고 있는 동안)
	if (g_Scene == SCENE_TUTORIAL) Game::SetKey(key, true);
	else if (g_Scene == SCENE_LEVEL1) Level1::SetKey(key, true);
	else if (g_Scene == SCENE_FINALE) Finale::SetKey(key, true);

	PressKey(key);
}

static void KeyUp(unsigned char key, int x, int y)
{
	// 일시정지 중에 뗀 키도 반영해야 풀린 뒤 혼자 걷지 않는다
	if (g_Scene == SCENE_TUTORIAL) Game::SetKey(key, false);
	else if (g_Scene == SCENE_LEVEL1) Level1::SetKey(key, false);
	else if (g_Scene == SCENE_FINALE) Finale::SetKey(key, false);
}

static void SpecialKeyInput(int key, int x, int y)
{
	// F3 화면 FPS. 개발용 바로가기: F1 1막, F2 2막, F4 3막.
	// 마을(1막)에서는 F5 주민 현황, F6 다음 날, F7 상태 덤프, F8 다음 구간.
	if (key == GLUT_KEY_F3)
	{
		g_ShowFps = !g_ShowFps;
		return;
	}
	if (g_Scene == SCENE_TUTORIAL && key >= GLUT_KEY_F5 && key <= GLUT_KEY_F8)
	{
		Game::SpecialKey(key - GLUT_KEY_F1 + 1);
		return;
	}
	if (key == GLUT_KEY_F1) { Go(SCENE_TUTORIAL); return; }
	if (key == GLUT_KEY_F2) { Go(SCENE_LEVEL1); return; }
	if (key == GLUT_KEY_F4) { Go(SCENE_FINALE); return; }

	PressKey(KEY_SPECIAL + key);
}

static void MouseInput(int button, int state, int x, int y)
{
}

// JSON 문자열에 넣기 전에 따옴표와 역슬래시를 뺀다 (GPU 이름 등)
static std::string JsonSafe(const GLubyte* s)
{
	std::string out;
	if (!s) return out;
	for (const char* p = (const char*)s; *p; ++p)
	{
		if (*p == '"' || *p == '\\' || (unsigned char)*p < 0x20) out += ' ';
		else out += *p;
	}
	return out;
}

int main(int argc, char** argv)
{
	Platform::SetConsoleUtf8();
	Profiler::Init(LOG_DIR);
	double startMs = Profiler::NowMs();

	glutInit(&argc, argv);
	// 깊이 버퍼는 쓰지 않는다 (깊이는 painter 정렬). 만들지 않으면 그만큼
	// 메모리와 클리어 대역폭이 준다.
	glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
	glutInitWindowPosition(40, 30);
	glutInitWindowSize(WIN_W, WIN_H);
	glutCreateWindow("Gran Gusto");

	// 창을 X 로 닫아도 glutMainLoop 가 돌아오게 해야 세션 요약이 남는다
	glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);

	glewExperimental = GL_TRUE;
	GLenum err = glewInit();
	if (err != GLEW_OK)
	{
		std::cout << "GLEW init failed.\n";
	}
	if (!glewIsSupported("GL_VERSION_3_3"))
	{
		std::cout << "OpenGL 3.3 is not supported on this device.\n";
	}

	g_Renderer = new Renderer(WIN_W, WIN_H);
	if (!g_Renderer->IsInitialized())
	{
		std::cout << "Renderer could not be initialized.\n";
	}
	else if (!g_Renderer->HasPostProcessing())
	{
		std::cout << "Post-processing unavailable; drawing straight to the back buffer.\n";
	}
	g_Renderer->SetVSync(VSYNC);

	// session_start 는 로그의 첫 줄이어야 하므로 레벨 초기화(맵 생성 이벤트)
	// 보다 먼저 쓴다. 전체 시작 시간은 startup.complete 이벤트로 따로 남긴다.
	{
		std::string gpu = JsonSafe(glGetString(GL_RENDERER));
		std::string ver = JsonSafe(glGetString(GL_VERSION));

		Profiler::SessionInfo info;
#ifdef _DEBUG
		info.build = "Debug";
#else
		info.build = "Release";
#endif
		info.glRenderer = gpu.c_str();
		info.glVersion = ver.c_str();
		info.width = WIN_W;
		info.height = WIN_H;
		info.targetFps = TARGET_FPS;
		info.vsync = VSYNC;
		info.startupMs = Profiler::NowMs() - startMs;
		Profiler::WriteSessionStart(info);
	}

	// Model definitions are built once and cached to Data/models.bin.
	{
		double t0 = Profiler::NowMs();
		Models::Load();
		char buf[64];
		snprintf(buf, sizeof(buf), "\"ms\":%.3f", Profiler::NowMs() - t0);
		Profiler::Event("startup.models_load", buf);
	}

	// Game::Init 이 공용 스프라이트 아틀라스를 올린다. 다른 씬은 그 뒤에
	Game::Init(g_Renderer, WIN_W, WIN_H);
	Level1::Init(g_Renderer, WIN_W, WIN_H);
	Story::Init(g_Renderer, WIN_W, WIN_H);
	Finale::Init(g_Renderer, WIN_W, WIN_H);
	EnterScene(SCENE_TITLE, 0);

	{
		char buf[64];
		snprintf(buf, sizeof(buf), "\"ms\":%.3f", Profiler::NowMs() - startMs);
		Profiler::Event("startup.complete", buf);
	}

	// Without this, holding a key produces repeated down/up pairs from the OS
	// and movement stutters.
	glutIgnoreKeyRepeat(1);

	glutDisplayFunc(RenderScene);
	glutKeyboardFunc(KeyDown);
	glutKeyboardUpFunc(KeyUp);
	glutMouseFunc(MouseInput);
	glutSpecialFunc(SpecialKeyInput);

	// Windows 기본 타이머 해상도(약 15.6ms)로는 16ms 타이머가 들쭉날쭉하다
	Platform::BeginHighResTimer();

	g_LastTickMs = Profiler::NowMs();
	g_NextTickMs = g_LastTickMs;
	if (TARGET_FPS > 0) glutTimerFunc(0, Timer, 0);
	else                glutIdleFunc(Idle);

	glutMainLoop();

	Platform::EndHighResTimer();
	Profiler::Shutdown();

	// glutMainLoop 가 돌아올 때 freeglut 은 이미 창과 GL 컨텍스트를 없앤
	// 뒤다. 여기서 렌더러를 지우면 컨텍스트 없이 glDelete* 를 부르게 되므로
	// 지우지 않고 프로세스 종료에 맡긴다.
	return 0;
}
