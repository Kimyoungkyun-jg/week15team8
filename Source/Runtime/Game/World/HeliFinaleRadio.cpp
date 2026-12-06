#include "EnginePCH.h"
#include "Game/World/HeliFinaleRadio.h"
#include "Game/World/SaferoomVolume.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/EscapeGameMode.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "LevelSequence/LevelSequence.h"
#include "LevelSequence/LevelSequencePlayer.h"
#include "MovieScene/MovieScene.h"
#include "Asset/AssetManager.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Render/SceneView.h"
#include "UObject/UObjectGlobals.h"
#include <cmath>
#include <format>
#include <memory>
#include <algorithm>

namespace
{
	constexpr const char* RadioMeshPath = "Meshes/Props/MilitaryRadio/MilitaryRadio.obj";
	constexpr const char* RadioMaterialPath = "Materials/Props/M_MilitaryRadio.material";

	bool IsInsideBox(const FVector& Location, const FVector& Center, const FVector& Extent)
	{
		return std::fabs(Location.X - Center.X) <= Extent.X &&
			std::fabs(Location.Y - Center.Y) <= Extent.Y &&
			std::fabs(Location.Z - Center.Z) <= Extent.Z;
	}

	template <typename Func>
	void ForEachActor(const UWorld& World, Func&& Visit)
	{
		for (ULevel* Level : World.GetLevels())
			if (Level)
				for (AActor* Actor : Level->GetActors())
					if (Actor) Visit(Actor);
	}

	void SetActorShown(AActor* Actor, bool bShown)
	{
		if (USceneComponent* Root = Actor ? Actor->GetRootComponent() : nullptr)
			Root->SetHiddenInGame(!bShown, true);
	}

	void InitHeliAnimation(AActor* Heli)
	{
		if (!Heli) return;

		for (UActorComponent* Component : Heli->GetComponents())
		{
			if (auto* Mesh = Cast<USkeletalMeshComponent>(Component))
				Mesh->InitializeReplicatedPresentation();
		}
	}

	void TickHeliAnimation(AActor* Heli, float DeltaTime)
	{
		if (!Heli) return;

		for (UActorComponent* Component : Heli->GetComponents())
		{
			if (auto* Mesh = Cast<USkeletalMeshComponent>(Component))
				Mesh->TickReplicatedAnimation(DeltaTime);
		}
	}
}

AHeliFinaleRadio::AHeliFinaleRadio()
{
	// 서버가 단계를 정하고 복제한다. 무전기 자체는 움직이지 않는다
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;

	// 씬의 AStaticMeshActor·문과 같은 이름이라 씬에 적은 메시·충돌 설정을 그대로 받는다
	RadioMesh = CreateDefaultSubobject<UStaticMeshComponent>("UStaticMeshComponent");
	RadioMesh->SetCollisionProfile(ECollisionProfile::BlockAll);
	RadioMesh->SetupAttachment(GetRootComponent());

	EndingMusic = CreateDefaultSubobject<UAudioComponent>("EndingMusic");
	EndingMusic->SetAutoActivate(false);
	EndingMusic->bAllowSpatialization = false;
	EndingMusic->SetupAttachment(GetRootComponent());
}

AHeliFinaleRadio::~AHeliFinaleRadio()
{
	// 클라이언트 월드는 BeginPlay를 호출하지 않아 EndPlay가 불리지 않으므로 소멸자에서도 시퀀스를 정리한다
	ReleaseSequence(true);
}

AHeliFinaleRadio* AHeliFinaleRadio::Find(const UWorld& World)
{
	AHeliFinaleRadio* Found = nullptr;
	ForEachActor(World, [&Found](AActor* Actor)
	{
		if (!Found) Found = Cast<AHeliFinaleRadio>(Actor);
	});
	return Found;
}

void AHeliFinaleRadio::BeginPlay()
{
	Super::BeginPlay();
	InitializePresentation();
}

void AHeliFinaleRadio::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	InitializePresentation();

	// EscapeHeli가 비복제 맵 액터인 경우에만 클라이언트에서 로터 애니메이션을 직접 초기화한다
	if (AActor* Heli = FindActorNamed(HeliActorName); Heli && !Heli->GetIsReplicated())
		InitHeliAnimation(Heli);
}

void AHeliFinaleRadio::InitializePresentation()
{
	if (RadioMesh && !RadioMesh->GetStaticMesh())
	{
		if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(RadioMeshPath))
		{
			RadioMesh->SetStaticMesh(Mesh);

			// OBJ 슬롯 0은 기본 머티리얼, 슬롯 1이 본체(M_MilitaryRadio)다
			if (UMaterialInterface* Mat = UAssetManager::LoadMaterialAsset(RadioMaterialPath))
				RadioMesh->SetMaterial(1, Mat);
		}
		else
			KRS_LOG(Error, "AHeliFinaleRadio: failed to load mesh {}", RadioMeshPath);
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	EndingMusic->SoundPath = EndingMusicPath;
	EndingMusic->GetSound();

	// 헬기는 날아오기 전까지 숨긴다 (씬에서는 시퀀스 편집을 위해 보이는 자리에 둔다)
	if (AActor* Heli = FindActorNamed(HeliActorName)) SetActorShown(Heli, false);
	else KRS_LOG(Warning, "[Finale] heli actor '{}' not found", HeliActorName);

	if (!FindEscapeZone()) KRS_LOG(Warning, "[Finale] escape zone '{}' not found", EscapeZoneName);

	PresentedPhase = EHeliFinalePhase::Idle;
	bEscapeSequenceStarted = false;
}

void AHeliFinaleRadio::EndPlay()
{
	ReleaseSequence(true);
	Super::EndPlay();
}

AActor* AHeliFinaleRadio::FindActorNamed(const FString& Name) const
{
	const UWorld* World = GetWorld();
	if (!World || Name.empty()) return nullptr;
	AActor* Found = nullptr;
	ForEachActor(*World, [&](AActor* Actor)
	{
		if (!Found && Actor->GetName() == Name) Found = Actor;
	});
	return Found;
}

ASaferoomVolume* AHeliFinaleRadio::FindEscapeZone() const
{
	return Cast<ASaferoomVolume>(FindActorNamed(EscapeZoneName));
}

void AHeliFinaleRadio::BeginEscape()
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || Phase != EHeliFinalePhase::HeliWaiting) return;
	// 컷씬 동안은 조작도 피해도 받지 않는다 (탑승한 것으로 본다)
	ForEachActor(*World, [](AActor* Actor)
	{
		if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
		{
			Survivor->SetRoundEndLocked(true);
			if (USurvivorHealthComponent* Health = Survivor->GetHealth()) Health->SetGodMode(true);
		}
	});
	PhaseDuration = GetSequenceDuration(EscapeSequence, FallbackEscapeDuration);
	SetPhase(EHeliFinalePhase::Escaping);
}

void AHeliFinaleRadio::PlayEndingMusic()
{
	const UWorld* World = GetWorld();
	if (!World || EndingMusicStartTime >= 0.0f || !EndingMusic->GetSound()) return;

	EndingMusic->Play();
	EndingMusicStartTime = World->GetTimeSeconds();
}

bool AHeliFinaleRadio::AreAllSurvivorsInside(const FVector& Center, const FVector& Extent) const
{
	const UWorld* World = GetWorld();
	if (!World) return false;
	int32 Alive = 0;
	bool bAllInside = true;
	ForEachActor(*World, [&](AActor* Actor)
	{
		const auto* Survivor = Cast<ASurvivorCharacter>(Actor);
		if (!Survivor || Survivor->IsSurvivorDead()) return;
		++Alive;
		if (!IsInsideBox(Survivor->GetActorLocation(), Center, Extent)) bAllInside = false;
	});
	return Alive > 0 && bAllInside;
}

bool AHeliFinaleRadio::CanInteract(const ASurvivorCharacter& User) const
{
	if (IsInUse() || Phase != EHeliFinalePhase::Idle) return false;
	if ((User.GetActorLocation() - GetActorLocation()).SizeSquared() > UseRange * UseRange) return false;
	// 살아 있는 생존자가 모두 광장에 모여야 한다
	return AreAllSurvivorsInside(PlazaCenter, PlazaExtent);
}

bool AHeliFinaleRadio::GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction)
{
	if (!User || !CanInteract(*User)) return false;
	OutInteraction.Text = "무전으로 구조 요청";
	OutInteraction.Duration = 2.0f;
	OutInteraction.OnComplete = [this]()
	{
		UWorld* World = GetWorld();
		if (!World || !World->HasAuthority() || Phase != EHeliFinalePhase::Idle) return;
		StartHoldout();
	};
	return true;
}

void AHeliFinaleRadio::StartHoldout()
{
	if (auto* Trigger = Cast<AZombieWaveTrigger>(FindActorNamed("AZombieWaveTrigger_0"));
		Trigger && Trigger->WaveId == "Finale") Trigger->RequestActivation();
	KRS_LOG(Info, "[Finale] radio used: holdout {}s", HoldoutDuration);
	HordeTimer = HordeInterval;   // 무전하자마자 첫 무리가 온다
	HordeCount = 0;
	HoldoutSecondsLeft = static_cast<int32>(std::ceil(HoldoutDuration));
	SetPhase(EHeliFinalePhase::Holdout);
}

bool AHeliFinaleRadio::DebugSetHoldoutSecondsLeft(float Seconds)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return false;
	if (Phase == EHeliFinalePhase::Idle) StartHoldout();
	if (Phase != EHeliFinalePhase::Holdout)
	{
		KRS_LOG(Warning, "[Finale] debug holdout skip: phase {}", Phase);
		return false;
	}
	PhaseElapsed = std::max(0.0f, HoldoutDuration - Seconds);
	HoldoutSecondsLeft = std::max(0, static_cast<int32>(std::ceil(HoldoutDuration - PhaseElapsed)));
	KRS_LOG(Info, "[Finale] debug holdout left -> {}s", HoldoutSecondsLeft);
	return true;
}

void AHeliFinaleRadio::SetPhase(int32 NewPhase)
{
	Phase = NewPhase;
	PhaseElapsed = 0.0f;
	KRS_LOG(Info, "[Finale] phase -> {}", NewPhase);
}

void AHeliFinaleRadio::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	if (World->HasAuthority()) TickServer(DeltaTime);

	TickPresentation(DeltaTime);
}

void AHeliFinaleRadio::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	TickPresentation(DeltaTime);

	// EscapeHeli가 비복제 맵 액터인 경우에만 헬기가 보이기 시작한 뒤 로터 애니메이션을 직접 진행한다
	if (PresentedPhase >= EHeliFinalePhase::HeliArriving)
		if (AActor* Heli = FindActorNamed(HeliActorName); Heli && !Heli->GetIsReplicated())
			TickHeliAnimation(Heli, DeltaTime);
}

void AHeliFinaleRadio::TickPresentation(float DeltaTime)
{
	bool bStartedSequence = false;

	// 서버는 바로, 클라이언트는 복제된 단계를 받으면 헬기·컷씬을 재생한다
	if (Phase != PresentedPhase)
	{
		const int32 NewPhase = Phase;
		PresentedPhase = NewPhase;
		bStartedSequence = ApplyPhasePresentation(NewPhase);
	}

	// 이번 틱에 시작한 시퀀스는 Play()에서 첫 프레임을 이미 평가했으므로 다음 틱부터 진행한다
	if (ActiveSequencePlayer && !bStartedSequence)
		ActiveSequencePlayer->Update(DeltaTime);
}

void AHeliFinaleRadio::TickServer(float DeltaTime)
{
	if (Phase == EHeliFinalePhase::Idle || Phase == EHeliFinalePhase::Finished) return;
	PhaseElapsed += DeltaTime;

	const bool bHordeActive = Phase == EHeliFinalePhase::Holdout ||
		(bHordeWhileWaiting && (Phase == EHeliFinalePhase::HeliArriving || Phase == EHeliFinalePhase::HeliWaiting));
	if (bHordeActive)
	{
		HordeTimer += DeltaTime;
		if (HordeTimer >= HordeInterval)
		{
			HordeTimer = 0.0f;
			SpawnHorde();
		}
	}

	switch (Phase)
	{
	case EHeliFinalePhase::Holdout:
	{
		HoldoutSecondsLeft = std::max(0, static_cast<int32>(std::ceil(HoldoutDuration - PhaseElapsed)));
		if (PhaseElapsed >= HoldoutDuration)
		{
			PhaseDuration = GetSequenceDuration(ArriveSequence, FallbackArriveDuration);
			SetPhase(EHeliFinalePhase::HeliArriving);
		}
		break;
	}
	case EHeliFinalePhase::HeliArriving:
		if (PhaseElapsed >= PhaseDuration) SetPhase(EHeliFinalePhase::HeliWaiting);
		break;
	case EHeliFinalePhase::HeliWaiting:
		// 탈출 완료 판정과 영상 시작은 GameMode가 처리한다.
		break;
	case EHeliFinalePhase::Escaping:
		if (PhaseElapsed >= PhaseDuration)
		{
			PhaseDuration = CreditsFadeIn + CreditsHold + CreditsFadeOut;
			SetPhase(EHeliFinalePhase::Credits);
		}
		break;
	case EHeliFinalePhase::Credits:
		if (PhaseElapsed >= PhaseDuration)
		{
			ASaferoomVolume* Zone = FindEscapeZone();
			if (auto* GameMode = Cast<AEscapeGameMode>(GetWorld()->GetGameMode()); GameMode && Zone)
				GameMode->BeginRoundEnd(Zone);
			else
				KRS_LOG(Warning, "[Finale] cannot end round (game mode or escape zone missing)");
			SetPhase(EHeliFinalePhase::Finished);
		}
		break;
	default:
		break;
	}
}

float AHeliFinaleRadio::GetCreditsOpacity(float Elapsed) const
{
	if (Elapsed <= 0.0f) return 0.0f;
	if (Elapsed < CreditsFadeIn) return Elapsed / CreditsFadeIn;
	const float OutStart = CreditsFadeIn + CreditsHold;
	if (Elapsed < OutStart) return 1.0f;
	if (CreditsFadeOut <= 0.0f) return 0.0f;
	return std::clamp(1.0f - (Elapsed - OutStart) / CreditsFadeOut, 0.0f, 1.0f);
}

float AHeliFinaleRadio::GetEscapedOpacity(float CreditsElapsed) const
{
	if (EndingMusicStartTime >= 0.0f)
	{
		constexpr float RevealTime = 17.0f;
		constexpr float FadeDuration = 0.25f;
		const float MusicElapsed = GetWorld()->GetTimeSeconds() - EndingMusicStartTime;
		return FMath::Clamp((MusicElapsed - RevealTime) / FadeDuration, 0.0f, 1.0f);
	}

	const float FadeStart = CreditsFadeIn + CreditsHold * 0.1f;
	const float FadeDuration = FMath::Max(CreditsHold * 0.3f, SMALL_NUMBER);
	return FMath::Clamp((CreditsElapsed - FadeStart) / FadeDuration, 0.0f, 1.0f);
}

void AHeliFinaleRadio::SpawnHorde()
{
	UWorld* World = GetWorld();
	auto* GameMode = World ? Cast<AEscapeGameMode>(World->GetGameMode()) : nullptr;
	if (!GameMode) return;

	TArray<FVector> Points;
	ForEachActor(*World, [this, &Points](AActor* Actor)
	{
		if (Actor->GetName().rfind(HordeSpawnPrefix, 0) == 0) Points.Add(Actor->GetActorLocation());
	});
	if (Points.IsEmpty())
	{
		KRS_LOG(Warning, "[Finale] no horde spawn actors named {}*", HordeSpawnPrefix);
		return;
	}
	++HordeCount;
	const int32 Specials = (HordeSpecialEvery > 0 && HordeCount % HordeSpecialEvery == 0) ? 1 : 0;
	GameMode->SpawnFinaleHorde(Points, HordeCommonCount, Specials);
}

float AHeliFinaleRadio::GetSequenceDuration(const FString& Path, float Fallback) const
{
	if (Path.empty()) return Fallback;
	std::unique_ptr<ULevelSequence> Sequence(ULevelSequence::LoadLevelSequence(Path));
	const UMovieScene* Scene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!Scene) return Fallback;
	const FMovieSceneFrameRange& Range = Scene->GetPlaybackRange();
	const FFrameRate Rate = Scene->GetTickResolution();
	if (Rate.Numerator <= 0) return Fallback;
	const double Frames = static_cast<double>(Range.UpperBound.Value - Range.LowerBound.Value);
	return static_cast<float>(Frames * Rate.Denominator / Rate.Numerator);
}

void AHeliFinaleRadio::ReleaseSequence(bool bResetOverlay)
{
	if (ActiveSequencePlayer)
	{
		// Fade/Letterbox 트랙이 쓰는 전역 오버레이는 월드 밖 상태라 종료 시 초기화한다
		if (bResetOverlay)
			GCameraOverlayDebug = FCameraOverlayDebug{};

		ActiveSequencePlayer->DiscardStateAndStop();
		delete ActiveSequencePlayer;
		ActiveSequencePlayer = nullptr;
	}

	delete ActiveSequence;
	ActiveSequence = nullptr;
}

bool AHeliFinaleRadio::PlaySequence(const FString& Path, bool bCinematic, bool bJumpToEnd)
{
	UWorld* World = GetWorld();
	if (!World || Path.empty()) return false;

	// 이전 시퀀스(도착 등)는 되돌리지 않고 버린다 (헬기가 도착한 자리에 그대로 남도록)
	ReleaseSequence(false);

	ActiveSequence = ULevelSequence::LoadLevelSequence(Path);
	if (!ActiveSequence)
	{
		KRS_LOG(Warning, "[Finale] sequence not playable: {}", Path);
		return false;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bAutoPlay = false;
	Settings.bPauseAtEnd = true;           // 마지막 프레임(헬기 위치·카메라·페이드)을 유지한다
	Settings.bDisableCameraCuts = !bCinematic;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;

	ActiveSequencePlayer = NewObject<ULevelSequencePlayer>(this);
	ActiveSequencePlayer->Initialize(ActiveSequence, World, Settings);

	if (bJumpToEnd)
	{
		const float EndSeconds = static_cast<float>(ActiveSequencePlayer->GetDuration().AsSeconds());
		ActiveSequencePlayer->SetPlaybackPosition(
			FMovieSceneSequencePlaybackParams(EndSeconds, EUpdatePositionMethod::Jump));
	}
	else
	{
		ActiveSequencePlayer->Play();
	}

	return true;
}

void AHeliFinaleRadio::SetSurvivorsCinematic(bool bCinematic)
{
	if (const UWorld* World = GetWorld())
		ForEachActor(*World, [bCinematic](AActor* Actor)
		{
			if (auto* Survivor = Cast<ASurvivorCharacter>(Actor)) Survivor->SetCinematicHidden(bCinematic);
		});
}

bool AHeliFinaleRadio::ApplyPhasePresentation(int32 NewPhase)
{
	AActor* Heli = FindActorNamed(HeliActorName);
	if (NewPhase >= EHeliFinalePhase::HeliArriving && Heli) SetActorShown(Heli, true);

	bool bStartedSequence = false;

	if (NewPhase == EHeliFinalePhase::HeliArriving)
		bStartedSequence = PlaySequence(ArriveSequence, false);

	if (NewPhase >= EHeliFinalePhase::Escaping && !bEscapeSequenceStarted)
	{
		bEscapeSequenceStarted = true;
		SetSurvivorsCinematic(true);
		// 도착 시퀀스는 되돌리지 않고 버리고, 탈출 시퀀스는 GameMode의 멀티캐스트가 재생한다.
		ReleaseSequence(false);
	}

	return bStartedSequence;
}

FString AHeliFinaleRadio::GetObjectiveText(const ASurvivorCharacter* LocalSurvivor) const
{
	switch (Phase)
	{
	case EHeliFinalePhase::Idle:
	{
		if (!LocalSurvivor || !IsInsideBox(LocalSurvivor->GetActorLocation(), PlazaCenter, PlazaExtent)) return {};
		return AreAllSurvivorsInside(PlazaCenter, PlazaExtent)
			? "광장 중앙 석상의 무전기로 구조를 요청하세요"
			: "모든 생존자가 광장에 모여야 무전기를 쓸 수 있습니다";
	}
	case EHeliFinalePhase::Holdout:
		return std::format("구조 헬기 도착까지 {}:{:02}  -  버티세요!", HoldoutSecondsLeft / 60, HoldoutSecondsLeft % 60);
	case EHeliFinalePhase::HeliArriving:
		return "구조 헬기가 접근 중입니다!";
	case EHeliFinalePhase::HeliWaiting:
		return "헬기에 탑승하세요!  모든 생존자가 광장 중앙에 모여야 합니다";
	default:
		return {};
	}
}
