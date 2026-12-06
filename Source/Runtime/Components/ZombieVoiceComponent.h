#pragma once

#include "Components/ActorComponent.h"
#include "ZombieVoiceComponent.generated.h"

// 좀비 목소리 종류. Content/Sounds/Zombies/Voice/<Type>/<Kind>_NN.wav 파일 이름과 순서를 맞춘다
enum class EZombieVoice : uint8
{
	Idle,    // 어슬렁거릴 때 가끔
	Chase,   // 달려올 때 자주
	Alert,   // 생존자를 알아챘을 때
	Attack,  // 휘두르기·능력 시작
	Pain,    // 맞았을 때
	Death,
	Count,
};

// 좀비 한 마리의 목소리를 고르고 재생한다.
// UE로 치면 USoundCue(무작위 선택·피치 변화)를 쓰는 UAudioComponent 역할이다.
// 좀비 종류마다 폴더만 바꾸고, 같은 폴더의 소리는 모든 좀비가 정적 캐시로 공유한다.
UCLASS()
class UZombieVoiceComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UZombieVoiceComponent();

	// "Common", "Hunter" 처럼 Voice 아래 폴더 이름
	void SetVoiceSet(const FString& InVoiceSet) { VoiceSet = InVoiceSet; }
	const FString& GetVoiceSet() const { return VoiceSet; }

	// 위치 변화로 달리는지 판단해 Idle·Chase를 가끔 낸다. 서버 Tick과 클라이언트 표시 Tick이 각자 부른다
	void TickAmbient(float DeltaTime, const FVector& Location);
	// 한 번 내는 소리. 쿨다운 안이면 무시한다. 반환값은 실제로 재생했는지
	bool Play(EZombieVoice Kind);
	// 다시 풀에서 나오거나 처음 복제됐을 때 예전 상태를 잊는다
	void ResetVoice();
	// 막 생긴(복제된) 좀비는 이미 지난 사건(죽음 등)의 소리를 내지 않는다
	bool IsFreshlySpawned() const { return Age < 0.5f; }

private:
	FString VoiceSet = "Common";
	float Age = 0.0f;
	float AmbientTimer = 0.0f;
	float SmoothedSpeed = 0.0f;
	bool bHasLastLocation = false;
	FVector LastLocation = FVector(0.0f, 0.0f, 0.0f);
	float NextAllowedTime[static_cast<int32>(EZombieVoice::Count)] = {};
};
