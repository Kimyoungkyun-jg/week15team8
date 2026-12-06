#include "EnginePCH.h"
#include "LuaBindings.h"
#include "LuaBindingsInternal.h"

#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Script/LuaActorRef.h"
#include "Script/LuaWidgetRef.h"
#include "Script/CoroutineScheduler.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/EscapeHUD.h"
#include "GameFramework/GameHUD.h"
#include "UI/UserWidget.h"
#include "UI/Button.h"
#include "UI/TextBlock.h"
#include "UI/Image.h"
#include "Asset/AssetManager.h"
#include "Audio/SoundWave.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameSession.h"
#include "Game/Lobby/LobbyGameMode.h"
#include "Input/MouseCapture.h"

namespace
{
	struct FLuaClickBinding { AActor* Owner; FLuaWidgetRef Button; };
	TArray<FLuaClickBinding> ClickBindings;
	TArray<FLuaActorRef> PendingDestroies;
}

namespace LuaBindingsDetail
{
	AActor* OwnerFromEnv(sol::this_environment& ThisEnv)
	{
		if (!ThisEnv)
			return nullptr;

		sol::environment& Env = ThisEnv;
		sol::optional<FLuaActorRef> Ref = Env["obj"];
		return Ref
			? Ref->Get()
			: nullptr;
	}

	UWorld* WorldFromEnv(sol::this_environment& ThisEnv, const char* FuncName)
	{
		AActor* Owner = OwnerFromEnv(ThisEnv);
		UWorld* World = Owner ? Owner->GetWorld() : nullptr;
		if (!World)
			throw sol::error(FString(FuncName) + " must be called from an actor script.");
		return World;
	}

	void AddPendingDestroy(const FLuaActorRef& Ref)
	{
		PendingDestroies.Add(Ref);
	}

	void TrackClickBinding(AActor* Owner, const FLuaWidgetRef& Button)
	{
		ClickBindings.Add({ Owner, Button });
	}

	void RegisterAudio(sol::state& Lua)
	{
		Lua.set_function("PlaySound2D", [](sol::this_environment ThisEnv, const FString& Path,
			sol::optional<float> Volume, sol::optional<float> Pitch)
			{
				if (USoundWave* Sound = UAssetManager::Get().LoadSound(Path))
					UGameplayStatics::PlaySound2D(WorldFromEnv(ThisEnv, "PlaySound2D"), Sound,
						Volume.value_or(1.0f), Pitch.value_or(1.0f));
			});

		Lua.set_function("PlaySoundAtLocation", [](sol::this_environment ThisEnv, const FString& Path,
			const FVector& Location, sol::optional<float> Volume, sol::optional<float> Pitch)
			{
				if (USoundWave* Sound = UAssetManager::Get().LoadSound(Path))
					UGameplayStatics::PlaySoundAtLocation(WorldFromEnv(ThisEnv, "PlaySoundAtLocation"), Sound,
						Location, Volume.value_or(1.0f), Pitch.value_or(1.0f));
			});
	}

	void RegisterGameplay(sol::state& Lua)
	{
		Lua.set_function("IsLobbyEveryoneReady", [](sol::this_environment Env) {
			ALobbyGameMode* Mode = Cast<ALobbyGameMode>(OwnerFromEnv(Env));
			return Mode && Mode->AreAllPlayersReady();
		});
		Lua.set_function("StartLobbyGame", [](sol::this_environment Env, const FString& MapPath) {
			if (ALobbyGameMode* Mode = Cast<ALobbyGameMode>(OwnerFromEnv(Env)))
				Mode->StartGameFromLobby(MapPath);
		});
		// 범용 게임모드 상태 조회 함수
		Lua.set_function("GetPlayerCount", [](sol::this_environment ThisEnv) -> int32 {
			UWorld* World = WorldFromEnv(ThisEnv, "GetPlayerCount");
			AGameMode* Mode = World ? World->GetGameMode() : nullptr;
			AGameSession* Session = Mode ? Mode->GetGameSession() : nullptr;
			if (Session) return Session->GetOccupiedCount();
			return (World && World->GetPlayerController()) ? 1 : 0;
		});
		Lua.set_function("IsNetServer", [](sol::this_environment ThisEnv) -> bool {
			UWorld* World = WorldFromEnv(ThisEnv, "IsNetServer");
			return World && World->IsNetServer();
		});
		Lua.set_function("HasAuthority", [](sol::this_environment ThisEnv) -> bool {
			UWorld* World = WorldFromEnv(ThisEnv, "HasAuthority");
			return World && World->HasAuthority();
		});
		Lua.set_function("GetCurrentMapName", [](sol::this_environment ThisEnv) -> FString {
			UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldFromEnv(ThisEnv, "GetCurrentMapName"));
			return GameInstance ? GameInstance->GetMapIdentifier() : FString();
		});
		Lua.set_function("GetGameModeClassName", [](sol::this_environment ThisEnv) -> FString {
			UWorld* World = WorldFromEnv(ThisEnv, "GetGameModeClassName");
			AGameMode* Mode = World ? World->GetGameMode() : nullptr;
			if (Mode && Mode->GetClass()) return Mode->GetClass()->Name;
			return World ? World->GetGameModeClassName() : FString();
		});
		// 실제 전환은 다음 Tick 시작. 호출한 뒤의 코드도 이번 프레임에는 그대로 실행된다.
		Lua.set_function("OpenLevel", [](sol::this_environment ThisEnv, const FString& LevelName) {
			UGameplayStatics::OpenLevel(WorldFromEnv(ThisEnv, "OpenLevel"), LevelName);
			});
		// 마우스 모드
		Lua.new_enum(
			"PlayerMouseMode",
			"Default", EPlayerMouseMode::Default,
			"RightDragLook", EPlayerMouseMode::RightDragLook);

		Lua.set_function(
			"SetPlayerMouseMode",
			[](sol::this_environment Env, EPlayerMouseMode Mode) -> bool
			{
				if (Mode != EPlayerMouseMode::Default &&
					Mode != EPlayerMouseMode::RightDragLook)
				{
					return false;
				}

				AActor* Owner = OwnerFromEnv(Env);
				UWorld* World = Owner ? Owner->GetWorld() : nullptr;
				if (!World || !World->IsGameWorld())
					return false;

				APlayerController* PC = World->GetPlayerController();
				if (!PC || PC->GetPawn() != Owner)
					return false;

				PC->SetPlayerMouseMode(Mode);
				return true;
			});
		// 커서 잠금 모드
		Lua.new_enum("CursorMode", "Free", ECursorMode::Free, "Locked", ECursorMode::Locked);
		Lua.set_function("SetCursorMode", [](sol::this_environment ThisEnv, ECursorMode Mode) {
			if (UWorld* World = WorldFromEnv(ThisEnv, "SetCursorMode"))
				if (APlayerController* PlayerController = World->GetPlayerController())
					PlayerController->SetCursorMode(Mode);
			});
		Lua.set_function("GetCursorMode", [](sol::this_environment ThisEnv) {
			UWorld* World = WorldFromEnv(ThisEnv, "GetCursorMode");
			APlayerController* PlayerController = World ? World->GetPlayerController() : nullptr;
			return PlayerController ? PlayerController->GetCursorMode() : ECursorMode::Free;
			});
		Lua.set_function("SetGameValue", [](sol::this_environment ThisEnv, const FString& Key, double Value) {
			if (UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldFromEnv(ThisEnv, "SetGameValue")))
				GameInstance->SetValue(Key, Value);
			});
		Lua.set_function("GetGameValue", [](sol::this_environment ThisEnv, const FString& Key, sol::optional<double> Default) {
			const double Fallback = Default.value_or(0.0);
			UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldFromEnv(ThisEnv, "GetGameValue"));
			return GameInstance ? GameInstance->GetValue(Key, Fallback) : Fallback;
			});
	}

	void RegisterWidget(sol::state& Lua)
	{
		Lua.new_usertype<FLuaWidgetRef>("Widget", sol::no_constructor,
			"IsValid", [](const FLuaWidgetRef& R) { return R.Get() != nullptr; },
			"Name", sol::property([](const FLuaWidgetRef& R) { return DerefWidget<UWidget>(R).WidgetName; }),
			"Visible", sol::property(
				[](const FLuaWidgetRef& R) { return DerefWidget<UWidget>(R).IsVisible(); },
				[](const FLuaWidgetRef& R, bool b) { DerefWidget<UWidget>(R).Visibility = b ? 0 : 1; }),
			"Find", [](const FLuaWidgetRef& R, const std::string& Name) -> sol::optional<FLuaWidgetRef>
			{
				UWidget* Found = DerefWidget<UUserWidget>(R).FindWidget(Name);
				return Found ? sol::optional(FLuaWidgetRef::Make(Found)) : sol::nullopt;
			},
			"AddToViewport", [](const FLuaWidgetRef& R, sol::optional<int> Z) { DerefWidget<UUserWidget>(R).AddToViewport(Z.value_or(0)); },
			"RemoveFromViewport", [](const FLuaWidgetRef& R) { DerefWidget<UUserWidget>(R).RemoveFromViewport(); },
			"Destroy", [](const FLuaWidgetRef& R) { DerefWidget<UUserWidget>(R).Destroy(); },
			"SetText", [](const FLuaWidgetRef& R, const std::string& T) { DerefWidget<UTextBlock>(R).SetText(T); },
			// UE의 UImage::SetBrushFromTexture에 대응한다. 경로는 위젯 파일의 TexturePath와 같은 형식이다
			"SetTexture", [](const FLuaWidgetRef& R, const std::string& Path) { DerefWidget<UImage>(R).SetTexturePath(Path); },
			"BindClick", [](sol::this_environment Env, const FLuaWidgetRef& R, sol::protected_function Fn)
			{
				AActor* Owner = OwnerFromEnv(Env);
				if (!Owner) throw sol::error("BindClick needs an Actor script context.");
				UButton& Button = DerefWidget<UButton>(R);
				const FLuaActorRef OwnerRef = FLuaActorRef::Make(Owner);
				Button.OnClicked = [OwnerRef, Fn]
					{
						if (!OwnerRef.Get()) return;              // 액터가 이미 지워졌다
						sol::protected_function_result Result = Fn();
						if (!Result.valid())
						{
							sol::error Err = Result;
							KRS_LOG(Error, "[Lua] OnClicked: {}", Err.what());
						}
					};
				TrackClickBinding(Owner, R);
			});

		Lua.set_function("CreateWidget", [](sol::this_environment Env, const std::string& Path) -> sol::optional<FLuaWidgetRef>
			{
				AActor* Owner = OwnerFromEnv(Env);
				UUserWidget* W = Owner ? ::CreateWidget(Owner->GetWorld(), Path) : nullptr;
				return W ? sol::optional(FLuaWidgetRef::Make(W)) : sol::nullopt;
			});
	}

	ASurvivorPlayerController* GetEscapeHudController(sol::this_environment& Env)
	{
		const AGameHUD* HUD = Cast<AGameHUD>(OwnerFromEnv(Env));
		auto* Controller = HUD ? Cast<ASurvivorPlayerController>(HUD->GetOwningPlayerController()) : nullptr;
		return Controller && Controller->IsLocalController() ? Controller : nullptr;
	}

	void RegisterEscapeAugments(sol::state& Lua)
	{
		Lua.set_function("IsEscapeHudPlayerDead", [](sol::this_environment Env)
		{
			// 게임플레이 HUD가 숨겨진 상태도 함께 전달
			const AEscapeHUD* Hud = Cast<AEscapeHUD>(OwnerFromEnv(Env));
			if (Hud && Hud->IsGameplayHudHidden()) return true;
			const ASurvivorPlayerController* Controller = GetEscapeHudController(Env);
			const ASurvivorCharacter* Survivor = Controller ? Cast<ASurvivorCharacter>(Controller->GetPawn()) : nullptr;
			return !Survivor || Survivor->IsSurvivorDead();
		});

		Lua.set_function("GetEscapeAugmentState", [](sol::this_environment Env, sol::this_state State,
			uint32 PreviousPawn, uint32 PreviousRevision) -> sol::object
		{
			sol::state_view LuaState(State);
			auto* Controller = GetEscapeHudController(Env);
			const auto* Survivor = Controller ? Cast<ASurvivorCharacter>(Controller->GetPawn()) : nullptr;
			const uint32 Pawn = Survivor ? Survivor->GetUUID() : 0;
			const uint32 Revision = Survivor ? Survivor->GetAugmentRevision() : 0;
			if (Pawn == PreviousPawn && Revision == PreviousRevision) return sol::make_object(LuaState, sol::lua_nil);

			sol::table Snapshot = LuaState.create_table();
			Snapshot["pawn"] = Pawn;
			Snapshot["revision"] = Revision;
			Snapshot["offerId"] = Survivor ? Survivor->GetAugmentOfferId() : 0;
			Snapshot["selected"] = Survivor ? GetEscapeAugmentKey(Survivor->GetLastAcquiredAugment()) : "";
			const int32 Flags = Survivor ? Survivor->GetAugmentRerollFlags() : 0;
			Snapshot["canReroll"] = (Flags & EscapeAugmentRerollAvailable) != 0;
			sol::table Cards = LuaState.create_table();
			sol::table Owned = LuaState.create_table();
			if (Survivor)
			{
				const auto& Offers = Survivor->GetAugmentCards();
				int32 Index = 1;
				for (int32 Slot = 0; Slot < EscapeAugmentOfferSize; ++Slot)
				{
					if (Offers[Slot] == EEscapeAugment::None) continue;
					sol::table Card = LuaState.create_table_with("id", GetEscapeAugmentKey(Offers[Slot]), "slot", Slot,
						"value", static_cast<int32>(Offers[Slot]), "rerolled", (Flags & (1 << Slot)) != 0);
					Cards[Index++] = Card;
				}
				Index = 1;
				for (EEscapeAugment Augment : Survivor->GetOwnedAugments())
					Owned[Index++] = GetEscapeAugmentKey(Augment);
			}
			Snapshot["cards"] = Cards;
			Snapshot["owned"] = Owned;
			return sol::make_object(LuaState, Snapshot);
		});

		Lua.set_function("SubmitEscapeAugmentAction", [](sol::this_environment Env, int32 OfferId, const FString& Action,
			int32 Slot, int32 ExpectedCard)
		{
			auto* Controller = GetEscapeHudController(Env);
			auto* Survivor = Controller ? Cast<ASurvivorCharacter>(Controller->GetPawn()) : nullptr;
			if (!Survivor || !Survivor->HasAugmentOffer() || OfferId != Survivor->GetAugmentOfferId()) return;
			EEscapeAugmentAction Request;
			if (Action == "select") Request = EEscapeAugmentAction::Select;
			else if (Action == "refresh") Request = EEscapeAugmentAction::Reroll;
			else if (Action == "cancel") Request = EEscapeAugmentAction::Cancel;
			else return;
			Survivor->ServerAugmentAction(OfferId, static_cast<int32>(Request), Slot, ExpectedCard);
		});

		Lua.set_function("IsEscapeAugmentListOpen", [](sol::this_environment Env)
		{
			const auto* Controller = GetEscapeHudController(Env);
			return Controller && Controller->IsAugmentListOpen();
		});

		Lua.set_function("SetEscapeAugmentMenuOpen", [](sol::this_environment Env, bool bOpen)
		{
			if (auto* Controller = GetEscapeHudController(Env)) Controller->SetAugmentMenuOpen(bOpen);
		});
	}

	void RegisterCoroutine(sol::state& Lua)
	{
		Lua.set_function("StartCoroutine",
			[](sol::this_environment ThisEnv, sol::function Fn)
			{
				UWorld* World = WorldFromEnv(ThisEnv, "StartCoroutine");
				World->GetCoroutineScheduler().Start(OwnerFromEnv(ThisEnv), Fn);
			});

		// C++ 함수가 반환값을 yield 값으로 남기고 멈춘다. 코루틴 밖에서 부르면 Lua 에러
		Lua.set_function("wait", sol::yielding(
			[](float Seconds)
			{
				return std::make_tuple("time", Seconds);
			}));
		Lua.set_function("wait_frame", sol::yielding(
			[]()
			{
				return;
			}));
		Lua.set_function("wait_until", sol::yielding(
			[](sol::function Cond)
			{
				return std::make_tuple("until", Cond);
			}));
		Lua.set_function("wait_until_move_done", sol::yielding(
			[]()
			{
				return "move";
			}));

		Lua.set_function("move_to",
			[](sol::this_environment ThisEnv, const FVector& Target, float Speed)
			{
				UWorld* World = WorldFromEnv(ThisEnv, "move_to");
				World->GetCoroutineScheduler().MoveTo(OwnerFromEnv(ThisEnv), Target, Speed);
			});
	}
}

namespace FLuaBindings
{
	void Register(sol::state& Lua)
	{
		using namespace LuaBindingsDetail;
		// TODO(B): wait, wait_until, wait_until_move_done, StartCoroutine
		RegisterMath(Lua);
		RegisterActor(Lua);
		RegisterComponent(Lua);
		RegisterInput(Lua);
		RegisterCoroutine(Lua);
		RegisterWidget(Lua);
		RegisterGameplay(Lua);
		RegisterEscapeAugments(Lua);
		RegisterAudio(Lua);
		RegisterCameraAction(Lua);
		RegisterAnimation(Lua);
		RegisterZombie(Lua);
	}

	void FlushPendingDestroy(UWorld* World)
	{
		TArray<FLuaActorRef> ToDestroy = std::move(PendingDestroies);
		PendingDestroies = TArray<FLuaActorRef>();

		for (const FLuaActorRef& Ref : ToDestroy)
		{
			if (Ref.World != World)
			{
				continue;
			}
			if (AActor* Actor = Ref.Get()) // 살아 있는 액터만 Destroy
			{
				Actor->Destroy();
			}
		}
	}

	void ReleaseCallbacks(AActor* Owner)
	{
		for (int32 i = ClickBindings.Num() - 1; i >= 0; --i)
		{
			if (ClickBindings[i].Owner != Owner) continue;
			if (UButton* B = Cast<UButton>(ClickBindings[i].Button.Get()))
				B->OnClicked = nullptr;
			ClickBindings.RemoveAt(i);
		}

		LuaBindingsDetail::ReleaseAnimGraphBindings(Owner);
	}
}
