#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include "WeaponFeelComponent.generated.h"

class ASurvivorCharacter;
class UParticleSystemComponent;
class UStaticMeshComponent;
struct FItemDef;

// 임시 무기 모양 (메시 애셋이 오기 전). Cube를 이 크기(m)로 늘려 쓴다.
struct FWeaponPlaceholderShape
{
	FVector Size = FVector(0.0f, 0.0f, 0.0f);   // 0이면 표시하지 않는다
	const char* MaterialPath = "";
	float PitchDeg = 0.0f;                        // 근접무기는 위로 세워 든다
};
const FWeaponPlaceholderShape& GetWeaponPlaceholderShape(EItemId Id);

// 무기 "손맛" 연출만 맡는다: 1인칭 무기(뷰모델), 총구 화염, 탄착 효과, 총소리, 반동.
// 규칙(피해·탄약·쿨타임)은 WeaponComponent가 갖고, 여기는 결과를 보여 주기만 한다.
UCLASS()
class UWeaponFeelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponFeelComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime) override;
	void InitializePresentation();
	void TickClientPresentation(float DeltaTime);

	// ---------------- WeaponComponent·SurvivorCharacter가 호출 ----------------
	void SetHeldItem(EItemId Id);          // 손에 든 물건이 바뀌었을 때 (뷰모델 모양 교체)
	void SetFirstPersonVisible(bool bVisible);   // 1인칭일 때만 뷰모델이 보인다
	void OnGunFired(const FItemDef& Def);  // 총구 화염, 총소리, 반동
	void OnBulletImpact(const FVector& Location, bool bFlesh);   // 맞은 자리 효과 (좀비·생존자 = 피)
	void OnMeleeSwing();                   // 뷰모델 휘두르기 흔들림

private:
	ASurvivorCharacter* GetSurvivor() const;
	void UpdateViewModelTransform();
	void PlayPooled(TArray<UParticleSystemComponent*>& Pool, int32& NextIndex, const FVector& Location);

	UStaticMeshComponent* ViewModel = nullptr;     // 카메라에 붙는 1인칭 무기
	UParticleSystemComponent* Muzzle = nullptr;    // 카메라에 붙는 총구 화염
	TArray<UParticleSystemComponent*> SparkPool;
	TArray<UParticleSystemComponent*> BloodPool;
	int32 NextSpark = 0;
	int32 NextBlood = 0;

	EItemId HeldItem = EItemId::None;
	bool bFirstPerson = false;
	bool bViewModelHasMesh = false;   // 실제 무기 StaticMesh 사용 여부 (false면 임시 큐브)
	float KickBack = 0.0f;      // 뷰모델이 뒤로 밀린 거리 (m), 매 프레임 0으로 돌아온다
	float KickPitch = 0.0f;     // 뷰모델이 들린 각도 (도)
	float SwingTime = 0.0f;     // 근접 휘두르기 흔들림 남은 시간
	float RecoilDebt = 0.0f;    // 반동으로 올라간 시점 중 아직 되돌리지 않은 각도 (도)
	float TimeSinceShot = 0.0f;
};
