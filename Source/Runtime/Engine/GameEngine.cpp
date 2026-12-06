#include "EnginePCH.h"
#include "GameEngine.h"

#include "Launch/LaunchEngineLoop.h"
#include "Core/CoreGlobals.h"
#include "Core/Window.h"
#include "Core/Stats/LightweightStats.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Input/InputSystem.h"
#include "Input/GameKeyboardInput.h"
#include "Input/MouseCapture.h"
#include "GameFramework/PlayerController.h"
#include "Render/RenderCommand.h"
#include "Render/Renderer.h"
#include "Render/SceneRenderer.h"
#include "Render/Swapchain.h"
#include "Render/Texture2D.h"
#include "Audio/AudioDevice.h"
#include "Core/Misc/Paths.h"

#include <cstdlib>
#include <shellapi.h>
#include <string_view>

namespace
{
	constexpr const char* GameConfigPath = "Config/DefaultGame.ini";

	FString WideToUtf8String(const std::wstring& WideText)
	{
		if (WideText.empty())
		{
			return FString();
		}
		const int32 Required = ::WideCharToMultiByte(
			CP_UTF8, 0, WideText.c_str(), static_cast<int32>(WideText.size()),
			nullptr, 0, nullptr, nullptr);
		if (Required <= 0)
		{
			return FString();
		}
		FString Result(static_cast<size_t>(Required), '\0');
		::WideCharToMultiByte(
			CP_UTF8, 0, WideText.c_str(), static_cast<int32>(WideText.size()),
			Result.data(), Required, nullptr, nullptr);
		return Result;
	}

	bool TryParsePortValue(const FString& Text, uint16& OutPort)
	{
		if (Text.empty())
		{
			return false;
		}
		char* EndPtr = nullptr;
		const unsigned long Parsed = std::strtoul(Text.c_str(), &EndPtr, 10);
		if (!EndPtr || *EndPtr != '\0' || Parsed == 0 || Parsed > 65535ul)
		{
			return false;
		}
		OutPort = static_cast<uint16>(Parsed);
		return true;
	}
}

FEngineConfig UGameEngine::GetConfig() const
{
	Settings = FGameSettings::Load(GameConfigPath);

	FEngineConfig Desc;
	Desc.Title = Settings.WindowTitle.c_str();   // 이 객체(클래스 기본 객체)가 살아 있는 동안 유효하다.
	Desc.Width = Settings.Width;
	Desc.Height = Settings.Height;
	Desc.bBorderless = Settings.bBorderless;
	Desc.SyncInterval = Settings.bVSync ? 1 : 0;
	// 3D는 게임 뷰포트의 오프스크린 타깃에 그리고 백버퍼로는 복사만 한다.
	Desc.bCreateDepthBuffer = false;
	// Escape is delivered to game logic; the runtime does not bind it to exit.
	Desc.bExitOnEscape = false;
	Desc.SplashImage = "Engine/Splash/KurisuSplash.png";
	return Desc;
}

bool UGameEngine::Init()
{
	if (!Super::Init()) return false;

	// GetConfig는 GEngine이 생기기 전에 클래스 기본 객체에서 불린다. 실제 엔진 객체는 여기서 설정을 읽는다.
	Settings = FGameSettings::Load(GameConfigPath);
	ParseLaunchNetOptions();

	UIRenderer = MakeUnique<FUIRenderer>();
	UIRenderer->Init();

	GetLoadingScreen().SetImagePath(Settings.LoadingScreenImage);

	return true;
}

void UGameEngine::ParseLaunchNetOptions()
{
	LaunchNetOptions = FGameLaunchNetOptions{};

	int32 ArgCount = 0;
	LPWSTR* Args = ::CommandLineToArgvW(::GetCommandLineW(), &ArgCount);
	if (!Args)
	{
		return;
	}

	for (int32 Index = 1; Index < ArgCount; ++Index)
	{
		const std::wstring ArgW = Args[Index];
		if (_wcsicmp(ArgW.c_str(), L"-listen") == 0)
		{
			LaunchNetOptions.NetMode = EGameLaunchNetMode::ListenServer;
			continue;
		}
		if (_wcsicmp(ArgW.c_str(), L"-client") == 0)
		{
			LaunchNetOptions.NetMode = EGameLaunchNetMode::Client;
			continue;
		}

		constexpr std::wstring_view MapPrefix = L"-map=";
		if (ArgW.size() > MapPrefix.size() &&
			_wcsnicmp(ArgW.c_str(), MapPrefix.data(), MapPrefix.size()) == 0)
		{
			LaunchNetOptions.OverrideMapPath = WideToUtf8String(ArgW.substr(MapPrefix.size()));
			continue;
		}

		constexpr std::wstring_view ServerPrefix = L"-server=";
		if (ArgW.size() > ServerPrefix.size() &&
			_wcsnicmp(ArgW.c_str(), ServerPrefix.data(), ServerPrefix.size()) == 0)
		{
			FString ServerSpec = WideToUtf8String(ArgW.substr(ServerPrefix.size()));
			const size_t ColonPos = ServerSpec.rfind(':');
			if (ColonPos != FString::npos)
			{
				uint16 ParsedPort = 0;
				if (TryParsePortValue(ServerSpec.substr(ColonPos + 1), ParsedPort))
				{
					LaunchNetOptions.Port = ParsedPort;
				}
				ServerSpec = ServerSpec.substr(0, ColonPos);
			}
			if (!ServerSpec.empty())
			{
				LaunchNetOptions.ServerAddress = ServerSpec;
			}
			if (LaunchNetOptions.NetMode == EGameLaunchNetMode::Standalone)
			{
				LaunchNetOptions.NetMode = EGameLaunchNetMode::Client;
			}
			continue;
		}

		constexpr std::wstring_view PortPrefix = L"-port=";
		if (ArgW.size() > PortPrefix.size() &&
			_wcsnicmp(ArgW.c_str(), PortPrefix.data(), PortPrefix.size()) == 0)
		{
			uint16 ParsedPort = 0;
			if (TryParsePortValue(WideToUtf8String(ArgW.substr(PortPrefix.size())), ParsedPort))
			{
				LaunchNetOptions.Port = ParsedPort;
			}
			continue;
		}
	}

	::LocalFree(Args);
}

bool UGameEngine::Start()
{
	const FString MapToOpen = LaunchNetOptions.OverrideMapPath.empty()
		? Settings.StartupMap
		: LaunchNetOptions.OverrideMapPath;

	if (!OpenStartupMap(MapToOpen))
	{
		const FString Message = "Cannot open startup map:\n" + MapToOpen +
			"\n\nCheck GameDefaultMap in Config/DefaultGame.ini and the Scenes folder.";
		MessageBoxW(GetEngineLoop().GetMainWindow()->GetHandle(), std::wstring(Message.begin(), Message.end()).c_str(), L"Kurisu Engine", MB_OK | MB_ICONERROR);
		return false;
	}

	FWorldContext* Context = GetWorldContextFromType(EWorldType::Game);
	UGameInstance* GameInstance = Context ? Context->OwningGameInstance : nullptr;
	if (GameInstance)
	{
		if (LaunchNetOptions.NetMode == EGameLaunchNetMode::ListenServer)
		{
			if (!GameInstance->StartListenServer(LaunchNetOptions.Port))
			{
				KRS_LOG(Error, "[LanNet] Failed to start listen server on port {}", LaunchNetOptions.Port);
			}
		}
		else if (LaunchNetOptions.NetMode == EGameLaunchNetMode::Client)
		{
			if (!GameInstance->ConnectToListenServer(LaunchNetOptions.ServerAddress, LaunchNetOptions.Port))
			{
				KRS_LOG(Error, "[LanNet] Failed to connect client to {}:{}",
					LaunchNetOptions.ServerAddress, LaunchNetOptions.Port);
			}
		}
	}

	return true;
}

// 한 프레임의 순서: 맵 전환, 뷰포트 영역, 입력, 월드, 오디오, UI, 렌더.
void UGameEngine::Tick(float DeltaTime)
{
	FWorldContext* Context = GetWorldContextFromType(EWorldType::Game);
	if (!Context) return;

	// 지난 프레임에 요청된 맵 전환을 월드 Tick 전에 처리한다.
	TickWorldTravel(*Context);
	if (Context->bShowingLoadingScreen)
	{
		DrawLoadingScreen();
		FStatRegistry::EndFrame();
		return;
	}
	if (!Context->World() || !Context->GameViewport)
		return;
	FGameViewportClient& Viewport = *Context->GameViewport;
	UWorld* World = Context->World();

	HWND WindowHandle = GetEngineLoop().GetMainWindow()->GetHandle();

	RECT ClientRect{};
	POINT ClientOrigin{ 0, 0 };

	if (::GetClientRect(WindowHandle, &ClientRect) &&
		::ClientToScreen(WindowHandle, &ClientOrigin))
	{
		Viewport.SetRect(FRect{
			static_cast<float>(ClientOrigin.x),
			static_cast<float>(ClientOrigin.y),
			static_cast<float>(ClientRect.right - ClientRect.left),
			static_cast<float>(ClientRect.bottom - ClientRect.top)
			});
	}

	DispatchInput(Viewport, DeltaTime);
	if (Viewport.ConsumeExitRequest())
	{
		FMouseCapture::Release();
		RequestEngineExit("game viewport exit request");
		return;
	}
	if (!World->AllowsMouseCapture())
		SetGameMouseCapture(World, false);
	else if (APlayerController* PC = World->GetPlayerController(); PC && PC->GetCursorMode() == ECursorMode::Locked)
		SetGameMouseCapture(World, true);

	// 네트워크 수신, 월드 틱, 상태 수집, 송신 순서로 실행한다
	if (UGameInstance* GameInstance = Context->OwningGameInstance)
	{
		GameInstance->TickNetDispatch();
		GameInstance->TickSession(DeltaTime);
	}

	World->Tick(DeltaTime);

	if (UGameInstance* GameInstance = Context->OwningGameInstance)
	{
		GameInstance->CaptureReplicationState(DeltaTime);
		GameInstance->TickNetFlush();
	}
	if (FAudioDevice* AudioDevice = GetMainAudioDevice())
	{
		if (APlayerController* PC = World->GetPlayerController())
		{
			FVector Location, Front, Right;
			PC->GetAudioListenerPosition(Location, Front, Right);
			AudioDevice->SetListener(World, Location, Front, Right);
		}
		AudioDevice->Update(true);
	}
	Viewport.TickUI(DeltaTime);

	// 이번 프레임의 월드·UI Tick에서 맵 전환이 요청됐으면 씬 대신 로딩 화면을 바로 그린다.
	// 전원 동기화 대기 중에도 씬 대신 로딩 화면을 유지한다
	const bool bHoldLoadingScreen = Context->OwningGameInstance && Context->OwningGameInstance->ShouldKeepLoadingScreen();
	if (ShowLoadingScreenForPendingTravel(*Context) || bHoldLoadingScreen)
	{
		DrawLoadingScreen();
		FStatRegistry::EndFrame();
		return;
	}

	// 클라이언트가 맵 전환 직후 아직 자기 폰을 받지 못했으면 원점 카메라 대신 로딩 화면을 그린다.
	// 수신·월드 Tick은 위에서 이미 돌았으므로 스냅샷이 오면 다음 프레임에 풀린다.
	if (Context->bAwaitingLocalPawn)
	{
		constexpr float AwaitingLocalPawnTimeout = 10.0f;
		Context->AwaitingLocalPawnElapsed += DeltaTime;
		if (World->GetPlayerPawn() || !World->IsNetClient() ||
			Context->AwaitingLocalPawnElapsed >= AwaitingLocalPawnTimeout)
		{
			if (!World->GetPlayerPawn())
				KRS_LOG(Warning, "[LanNet] Local pawn not received after travel; showing world anyway");
			Context->bAwaitingLocalPawn = false;
		}
		else
		{
			DrawLoadingScreen();
			FStatRegistry::EndFrame();
			return;
		}
	}
	RedrawViewports(Viewport);
	FStatRegistry::EndFrame();
}

bool UGameEngine::OpenStartupMap(const FString& MapPath)
{
	if (FWorldContext* Previous = GetWorldContextFromType(EWorldType::Game))
		DestroyWorldContext(Previous->World());

	FWorldContext& Context = CreateNewWorldContext(EWorldType::Game);
	UGameInstance* GameInstance = UGameInstance::CreateConfigured(Settings.GameInstanceClassName);
	GameInstance->SetWorldContext(&Context);

	// 월드 시작 전에 네트워크 권한 모드를 설정해 클라이언트 자체 폰 생성을 막는다
	EWorldNetMode InitialNetMode = EWorldNetMode::Standalone;
	if (LaunchNetOptions.NetMode == EGameLaunchNetMode::ListenServer)
	{
		InitialNetMode = EWorldNetMode::ListenServer;
	}
	else if (LaunchNetOptions.NetMode == EGameLaunchNetMode::Client)
	{
		InitialNetMode = EWorldNetMode::Client;
	}
	GameInstance->SetPendingNetMode(InitialNetMode);

	if (!GameInstance->InitializeStandalone(MapPath) || !GameInstance->StartGameInstance())
	{
		DestroyWorldContext(Context.World());
		return false;
	}
	KRS_LOG(Info, "Game map loaded: {}", MapPath);
	return true;
}

void UGameEngine::DispatchInput(FGameViewportClient& Viewport, float DeltaTime)
{
	// 다른 창이 앞에 있으면 눌린 키를 모두 놓은 것으로 처리한다.
	const bool bForeground = ::GetForegroundWindow() == GetEngineLoop().GetMainWindow()->GetHandle();
	static int32 LastForegroundState = -1;   // [InputDiag] 임시: 포커스가 바뀔 때만 남긴다
	if (LastForegroundState != static_cast<int32>(bForeground))
	{
		LastForegroundState = static_cast<int32>(bForeground);
		KRS_LOG(Info, "[InputDiag] game window foreground={}", bForeground);
	}
	if (!bForeground)
	{
		FInputSystem::ConsumeTextInput();
		Viewport.LostFocus();
		return;
	}

	UWorld* World = Viewport.GetWorld();
	APlayerController* PC = World ? World->GetPlayerController() : nullptr;

	if (PC && PC->UsesFreeCursorInput())
	{
		const HWND Window = GetEngineLoop().GetMainWindow()->GetHandle();

		if (FInputSystem::IsKeyPressed(EKeyCode::Escape))
		{
			Viewport.LostFocus();
			Viewport.InputKey(nullptr, static_cast<int32>(EKeyCode::Escape), true);
			return;
		}

		POINT Cursor{};
		if (World->IsPaused() || ::IsIconic(Window) ||
			(PC->IsRightDragLookActive() && !FMouseCapture::IsActive(Window)) ||
			!::GetCursorPos(&Cursor) || !::ScreenToClient(Window, &Cursor))
		{
			Viewport.LostFocus();
			return;
		}

		Viewport.DispatchFreeCursorInput(
			static_cast<float>(Cursor.x), static_cast<float>(Cursor.y), DeltaTime);
		return;
	}

	DispatchGameKeyboardInput([&](int32 Key, bool bDown) { Viewport.InputKey(nullptr, Key, bDown); });
	Viewport.InputText(FInputSystem::ConsumeTextInput());
	if (FInputSystem::IsKeyPressed(EKeyCode::Escape)) Viewport.InputKey(nullptr, static_cast<int32>(EKeyCode::Escape), true);
	if (FInputSystem::IsKeyReleased(EKeyCode::Escape)) Viewport.InputKey(nullptr, static_cast<int32>(EKeyCode::Escape), false);

	Viewport.MouseMove(nullptr, FInputSystem::GetMouseX(), FInputSystem::GetMouseY());

	for (EMouseButton Button : GameMouseButtons)
	{
		const int32 Key = GetGameMouseButtonKey(Button);
		if (FInputSystem::IsMousePressed(Button))  Viewport.InputKey(nullptr, Key, true);
		if (FInputSystem::IsMouseReleased(Button)) Viewport.InputKey(nullptr, Key, false);
	}

	Viewport.InputAxis(nullptr, 0, EGameInputAxis::MouseX, static_cast<float>(FInputSystem::GetMouseDeltaX()), DeltaTime);
	Viewport.InputAxis(nullptr, 0, EGameInputAxis::MouseY, static_cast<float>(FInputSystem::GetMouseDeltaY()), DeltaTime);
	DispatchGameWheelInput([&](float Wheel) { Viewport.InputAxis(nullptr, 0, EGameInputAxis::MouseWheel, Wheel, DeltaTime); });
}

// 게임 뷰포트를 다시 그린다. UE의 UGameEngine::RedrawViewports와 같은 자리다.
// 그리는 일은 뷰포트 클라이언트의 Draw가 하고, 여기서는 크기를 맞추고 결과를 백버퍼로 옮긴다.
void UGameEngine::RedrawViewports(FGameViewportClient& Viewport)
{
	FEngineLoop& Loop = GetEngineLoop();
	const uint32 Width = Loop.GetViewportWidth();
	const uint32 Height = Loop.GetViewportHeight();
	if (!Width || !Height) return;

	// 크기가 같으면 아무것도 하지 않으므로 매 프레임 불러도 된다. 창 크기 변경도 여기서 따라간다.
	Viewport.Resize(Width, Height);

	// 게임 설정 파일에서 읽은 렌더 설정을 뷰포트에 넘긴다.
	Viewport.EngineShowFlags = Settings.RenderOptions;

	if (!Viewport.Draw(Loop.GetRenderer(), UIRenderer.get()))
		return;

	// FXAA를 켜면 SceneColor가 FXAA 결과로 바뀌어 있다. PIE 별도 창과 같은 방식으로 복사한다.
	FTexture2D* Backbuffer = Loop.GetSwapchain()->GetBackbuffer();
	FTexture2D* SceneColor = Viewport.GetColorTarget();
	if (!Backbuffer || !SceneColor ||
		Backbuffer->GetWidth() != SceneColor->GetWidth() || Backbuffer->GetHeight() != SceneColor->GetHeight())
		return;
	FRenderDevice::Get()->GetContext()->CopyResource(Backbuffer->GetRawPtr(), SceneColor->GetRawPtr());
}

void UGameEngine::DrawLoadingScreen()
{
	FSwapchain* Swapchain = GetEngineLoop().GetSwapchain();
	if (!UIRenderer || !Swapchain) return;
	GetLoadingScreen().Draw(Swapchain->GetBackbuffer(), *UIRenderer);
}

// UObject 일괄 삭제와 Device 해제 전에 월드와 GPU 자원을 먼저 정리한다.
void UGameEngine::PreExit()
{
	FMouseCapture::Release();
	if (FWorldContext* Context = GetWorldContextFromType(EWorldType::Game))
		DestroyWorldContext(Context->World());
	UIRenderer.reset();
}

bool UGameEngine::SetGameMouseCapture(const UWorld* InWorld, bool bEnabled)
{
	FWindow* Window = GetEngineLoop().GetMainWindow();
	FWorldContext* Context = GetWorldContextFromType(EWorldType::Game);
	if (!Window || !InWorld || !Context || InWorld != Context->World())
		return false;
	if (bEnabled && !InWorld->AllowsMouseCapture())
		bEnabled = false;
	RECT Bounds{};
	::GetClientRect(Window->GetHandle(), &Bounds);
	::MapWindowPoints(Window->GetHandle(), nullptr, reinterpret_cast<POINT*>(&Bounds), 2);

	const APlayerController* PC = InWorld->GetPlayerController();
	return FMouseCapture::Update(
		Window->GetHandle(), Bounds, bEnabled,
		PC && PC->UsesFreeCursorInput());
}
