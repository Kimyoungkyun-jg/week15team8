#include "EnginePCH.h"
#include "Components/ZombieVoiceComponent.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetUtils.h"
#include "Audio/SoundAttenuation.h"
#include "Audio/SoundWave.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <random>
#include <unordered_map>
#include <vector>

namespace
{
	constexpr const char* VoiceKindNames[] = { "Idle", "Chase", "Alert", "Attack", "Pain", "Death" };
	constexpr int32 KindCount = static_cast<int32>(EZombieVoice::Count);
	constexpr int32 MaxVariations = 8;

	// 종류별 쿨다운(초). 같은 좀비가 같은 소리를 연달아 내지 않게 한다
	constexpr float KindCooldown[KindCount] = { 3.0f, 1.2f, 4.0f, 0.8f, 0.6f, 0.0f };
	// 종류별 볼륨. 평소 소리는 작게, 사건 소리는 크게
	constexpr float KindVolume[KindCount] = { 0.55f, 0.7f, 0.9f, 0.85f, 0.8f, 0.95f };

	// 거리 감쇠 (m). 이 안은 그대로, 밖으로 Falloff만큼 가면 0
	constexpr float VoiceInnerRadius = 3.0f;
	constexpr float VoiceFalloff = 28.0f;

	// 달린다고 보는 수평 속도 (m/s)
	constexpr float ChaseSpeed = 1.6f;

	// 호드가 한꺼번에 울면 소리가 뭉개진다. 모든 좀비가 함께 쓰는 초당 예산(토큰 버킷)
	constexpr float AmbientBudgetPerSecond = 5.0f;
	constexpr float AmbientBudgetMax = 4.0f;
	constexpr float EventBudgetPerSecond = 12.0f;
	constexpr float EventBudgetMax = 8.0f;

	std::mt19937& VoiceRandom()
	{
		static std::mt19937 Random(std::random_device{}());
		return Random;
	}

	float VoiceRandomRange(float Min, float Max)
	{
		return std::uniform_real_distribution<float>(Min, Max)(VoiceRandom());
	}

	struct FVoiceSetSounds
	{
		std::array<std::vector<USoundWave*>, KindCount> Sounds;
	};

	// 폴더별로 한 번만 찾아 읽는다. 사운드 객체는 UAssetManager가 수명을 가진다
	const FVoiceSetSounds& FindVoiceSounds(const FString& VoiceSet)
	{
		static std::unordered_map<FString, FVoiceSetSounds> Cache;
		auto Found = Cache.find(VoiceSet);
		if (Found != Cache.end()) return Found->second;

		FVoiceSetSounds& Set = Cache[VoiceSet];
		for (int32 Kind = 0; Kind < KindCount; ++Kind)
		{
			for (int32 Index = 1; Index <= MaxVariations; ++Index)
			{
				char Name[32];
				std::snprintf(Name, sizeof(Name), "%s_%02d.wav", VoiceKindNames[Kind], Index);
				const FString Path = "Sounds/Zombies/Voice/" + VoiceSet + "/" + Name;
				std::error_code Error;
				if (!std::filesystem::exists(FAssetUtils::ResolveAssetFilePath(Path), Error)) break;
				if (USoundWave* Sound = UAssetManager::Get().LoadSound(Path)) Set.Sounds[Kind].push_back(Sound);
			}
		}
		return Set;
	}

	struct FVoiceBudget
	{
		float Tokens = 0.0f;
		float LastTime = -1.0f;

		bool TryConsume(float Now, float PerSecond, float Max)
		{
			if (LastTime < 0.0f || Now < LastTime) Tokens = Max;
			else Tokens = FMath::Min(Max, Tokens + (Now - LastTime) * PerSecond);
			LastTime = Now;
			if (Tokens < 1.0f) return false;
			Tokens -= 1.0f;
			return true;
		}
	};

	float NextAmbientDelay(bool bChasing)
	{
		return bChasing ? VoiceRandomRange(1.5f, 3.5f) : VoiceRandomRange(4.0f, 9.0f);
	}
}

UZombieVoiceComponent::UZombieVoiceComponent()
{
	// 좀비가 직접 TickAmbient를 불러 준다 (서버 Tick·클라이언트 표시 Tick이 다르기 때문)
	PrimaryComponentTick.bCanEverTick = false;
	AmbientTimer = VoiceRandomRange(1.0f, 6.0f);
}

void UZombieVoiceComponent::ResetVoice()
{
	Age = 0.0f;
	AmbientTimer = VoiceRandomRange(1.0f, 6.0f);
	SmoothedSpeed = 0.0f;
	bHasLastLocation = false;
	for (float& Time : NextAllowedTime) Time = 0.0f;
}

void UZombieVoiceComponent::TickAmbient(float DeltaTime, const FVector& Location)
{
	if (!(DeltaTime > 0.0f)) return;
	Age += DeltaTime;

	if (bHasLastLocation)
	{
		const float DX = Location.X - LastLocation.X;
		const float DY = Location.Y - LastLocation.Y;
		const float Speed = std::sqrt(DX * DX + DY * DY) / DeltaTime;
		// 순간이동(풀 재활용·복제 보정)은 속도로 보지 않는다
		if (std::isfinite(Speed) && Speed < 30.0f)
		{
			const float Alpha = FMath::Min(1.0f, DeltaTime * 4.0f);
			SmoothedSpeed += (Speed - SmoothedSpeed) * Alpha;
		}
	}
	LastLocation = Location;
	bHasLastLocation = true;

	AmbientTimer -= DeltaTime;
	if (AmbientTimer > 0.0f) return;
	const bool bChasing = SmoothedSpeed > ChaseSpeed;
	AmbientTimer = NextAmbientDelay(bChasing);
	Play(bChasing ? EZombieVoice::Chase : EZombieVoice::Idle);
}

bool UZombieVoiceComponent::Play(EZombieVoice Kind)
{
	const int32 KindIndex = static_cast<int32>(Kind);
	if (KindIndex < 0 || KindIndex >= KindCount) return false;
	AActor* Owner = GetOwner();
	UWorld* World = Owner ? Owner->GetWorld() : GetWorld();
	if (!Owner || !World || !World->IsGameWorld()) return false;

	const float Now = World->GetTimeSeconds();
	if (Now < NextAllowedTime[KindIndex]) return false;

	const bool bAmbient = Kind == EZombieVoice::Idle || Kind == EZombieVoice::Chase;
	static FVoiceBudget AmbientBudget;
	static FVoiceBudget EventBudget;
	// 죽음 소리는 예산과 상관없이 낸다
	if (Kind != EZombieVoice::Death)
	{
		FVoiceBudget& Budget = bAmbient ? AmbientBudget : EventBudget;
		if (!Budget.TryConsume(Now, bAmbient ? AmbientBudgetPerSecond : EventBudgetPerSecond,
			bAmbient ? AmbientBudgetMax : EventBudgetMax))
		{
			return false;
		}
	}

	const std::vector<USoundWave*>* Sounds = &FindVoiceSounds(VoiceSet).Sounds[KindIndex];
	// 특수 좀비 폴더에 없는 종류는 일반 좀비 소리로 대신한다
	if (Sounds->empty() && VoiceSet != "Common") Sounds = &FindVoiceSounds("Common").Sounds[KindIndex];
	if (Sounds->empty()) return false;

	USoundWave* Sound = (*Sounds)[std::uniform_int_distribution<size_t>(0, Sounds->size() - 1)(VoiceRandom())];
	NextAllowedTime[KindIndex] = Now + KindCooldown[KindIndex];
	// 아픈 소리 직후 평소 소리가 겹치지 않게 한다
	if (!bAmbient) AmbientTimer = FMath::Max(AmbientTimer, 1.5f);

	FSoundAttenuationSettings Attenuation;
	Attenuation.InnerRadius = VoiceInnerRadius;
	Attenuation.FalloffDistance = VoiceFalloff;
	const FVector Location = Owner->GetActorLocation() + FVector(0.0f, 0.0f, 1.4f);
	UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, KindVolume[KindIndex],
		VoiceRandomRange(0.92f, 1.08f), 0.0f, &Attenuation);
	return true;
}
