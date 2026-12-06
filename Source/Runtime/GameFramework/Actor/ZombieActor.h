#pragma once

#include "GameFramework/Character.h"
#include "ZombieActor.generated.h"

class UCapsuleComponent;
class UPathFollowingComponent;
class UPrimitiveComponent;
class UScriptComponent;
class UZombieStatusComponent;
class UZombieVoiceComponent;
enum class EZombieVoice : uint8;

// 특수 감염자(스모커·스피터·헌터·자키) 간보기 AI의 상태. UE라면 StateTree(UStateTreeComponent)의 최상위 상태들에 해당한다.
// 서버에서만 돈다. 능력 자체(혀·침·덮치기·올라타기)는 각 좀비의 AbilityPhase가 따로 맡는다
enum class ESpecialAIState : uint8
{
	Stalk,     // 거리를 두고 목표 주위를 돌며 기회를 본다
	Engage,    // 기회가 왔다: 능력 사거리로 들어가 능력을 쓴다
	Retreat,   // 능력을 쓰고 나서(또는 실패해서) 잠깐 물러난다
};

UCLASS()
class AZombieActor : public ACharacter
{
	GENERATED_BODY()
public:
	AZombieActor();
	void BeginPlay() override;
	void InitializeReplicatedPresentation() override;
	void TickReplicatedPresentation(float DeltaTime) override;
	void Tick(float DeltaTime) override;
	void EndPlay() override;
	void ReactToHit();
	virtual void ApplyDamage(int32 DamageAmount, AActor* DamageInstigator);
	// 밀치기: Seconds 동안 공격·이동을 멈추고 Push(월드 m) 방향·거리만큼 밀려난다
	// bLaunchUpward: 낮게 미끄러지듯 밀리는 대신 45도 위로 띄워 Push 거리만큼 날린다 (스트롱 스트롱)
	void Stun(float Seconds, const FVector& Push, bool bLaunchUpward = false);
	bool IsStunned() const { return StunTimeLeft > 0.0f; }
	bool SetHealth(int32 InHealth);
	int32 GetHealth() const;
	bool IsDead() const;
	bool CanLeaveCombatLOD() const;
	bool UsesMeasuredLocomotionSpeed() const override { return true; }
	bool IsPooledActive() const { return bPooledActive; }
	void SetPoolManaged(bool bManaged) { bPoolManaged = bManaged; }
	void SetCommonAppearance(int32 Index);
	void ActivateFromPool(const FTransform& SpawnTransform);
	void DeactivateToPool();
	UZombieStatusComponent* GetStatusComponent() const { return StatusComponent; }
	bool SetCombatTuning(float InDetectionRadius, float InAttackRadius,
		float InAttackCooldown, float InWalkSpeed);
	ACharacter* GetTarget() const { return Target; }
	// 소리(총성 등): Location에서 Radius 안의 살아 있는 좀비가 Source를 쫓기 시작한다. 서버에서만 부른다
	static void ReportNoise(UWorld* World, const FVector& Location, float Radius, ACharacter* Source);
	// 소리를 듣거나 맞아서 Source를 알아챈다
	void AlertTo(ACharacter* Source);
	// 웨이브(호드) 좀비는 시야·소리와 상관없이 가까운 생존자에게 달려든다
	void SetHordeMode(bool bInHorde) { bHordeMode = bInHorde; }
	// 웨이브 스폰 시 옥상 낙하와 경유점 경로를 따라 합류하도록 설정한다
	void StartWaveEntry(bool bDropFromRoof, const FVector& InDropStart, const FVector& InDropLanding,
		const TArray<FVector>& InWaypoints);
	float GetBulletHitLaunchStrength() const { return BulletHitLaunchStrength; }
	float GetRagdollBulletImpulseStrength() const { return RagdollBulletImpulseStrength; }
	int32 GetAbilityPhase() const { return AbilityPhase; }
	int32 GetPinnedTargetNetActorId() const { return PinnedTargetNetActorId; }
	// Actor를 붙잡고(끌기·덮치기·들이받아 누르기) 있는가. 서버는 포인터로, 클라이언트는 복제된 NetActorId로 판정한다
	bool IsPinning(const AActor* Actor) const;
	// 다른 특수 좀비가 이미 붙잡고 있는 생존자인가. 한 생존자를 둘이 동시에 잡지 않게 능력 시작·붙잡는 순간에 확인한다
	bool IsHeldByOtherSpecial(const AActor* Victim) const;
	// 붙잡힌 생존자가 취할 전신 자세 몽타주. 붙잡지 않은 단계면 nullptr (서버가 생존자 쪽에서 재생한다)
	virtual const char* GetVictimPoseMontage() const { return nullptr; }
	// 붙잡은 생존자와 몸이 겹치는 좀비(헌터·자키)는 그 생존자에게 들어온 공격을 대신 맞는다 (L4D2처럼 올라탄 좀비를 쏴서 떼어 낸다)
	virtual bool TakesHitsForPinnedVictim() const { return false; }
	// 붙잡은 생존자의 자세 클립이 이 좀비 원점 기준으로 만들어졌는가 (L4D2 차저 들기·내리찍기 짝 애니메이션).
	// true면 생존자는 메시만 이 좀비 메시 위치·방향에 맞춰 그린다
	virtual bool AlignsVictimMeshToSelf() const { return false; }
	// 짝 애니메이션 정렬 때 생존자 메시에 더할 Yaw(도). 생존자 클립이 좀비 클립과 반대 방향으로 변환된 경우 보정한다
	virtual float GetVictimMeshYawOffset() const { return 0.0f; }

	// 디버그(F6): 추적·이동·공격을 멈춘다. 맞기·밀치기·죽기는 그대로 처리한다.
	static bool bDebugFreezeAI;
	// 검증용: 특수 감염자가 간을 보지 않고 곧바로 능력을 쓴다 (능력 자체만 검사하는 테스트에서 켠다)
	static bool bDebugSkipStalk;
	ESpecialAIState GetSpecialAIState() const { return SpecialAIState; }

	UFUNCTION()
	void OnRep_IsDead();
	UFUNCTION()
	void OnRep_AbilityState();
	UFUNCTION()
	void OnRep_PooledActive();
	UFUNCTION()
	void OnRep_CommonAppearance();
	UFUNCTION()
	void OnRep_VoiceCue();
	// 서버에서 사건 소리(알아챔·공격·아픔)를 내고 클라이언트에도 같은 소리를 내게 한다
	void PlayVoiceEvent(EZombieVoice Kind);
	UZombieVoiceComponent* GetVoiceComponent() const { return VoiceComponent; }
	int32 GetVoiceCue() const { return VoiceCue; }

	// 좀비 FBX 재질의 정반사를 거의 없애 매트하게 만든다 (일반·특수·군중 공통)
	static void ApplyMatteZombieMaterials(class USkeletalMesh* Mesh);

protected:
	void ConfigureZombieAssets(
		const FString& MeshPath,
		const FString& AnimBlueprintPath,
		const FVector& MeshRelativeScale = FVector(1.0f, 1.0f, 1.0f),
		const FVector& MeshRelativeLocation = FVector(0.0f, 0.0f, -1.0f));

	virtual bool IsValidTarget(ACharacter* Candidate) const;
	virtual ACharacter* FindTarget();
	// 정면 시야각 안이고 벽에 가리지 않았는가
	bool CanSee(const ACharacter* Candidate, float SightRadiusSquared) const;
	virtual void UpdateMovement(float DeltaTime);
	virtual void TryPrimaryAttack(float DeltaTime);
	virtual void OnDeath(AActor* Killer);
	virtual void OnAbilityNotify(const FString& NotifyName) {}
	virtual void OnAbilityStateReplicated() {}
	virtual void ReleaseActiveAbilityEffects() {}
	virtual void ResetPooledAbilityState() {}
	virtual const char* GetSpecialTuningName() const { return nullptr; }
	virtual void ApplySpecialAbilityTuning() {}
	// 죽을 때 몸이 터져 연기로 사라지는가 (스모커). false면 래그돌, 래그돌을 못 하면 Death 애니메이션
	virtual bool UsesDeathBurst() const { return false; }

	float PlayAbilityMontage(const FString& MontagePath, float PlayRate = 1.0f, const FString& StartSection = "");
	void StopAbilityMontage(float BlendOutTime = 0.1f);
	void BindAbilityNotifies();
	bool HasServerAuthority() const;
	bool IsActorAliveInWorld(const AActor* Candidate) const;
	uint32 GetUniqueEffectSourceId() const;
	void FaceTargetHorizontal(const FVector& TargetLocation);
	void SetAbilityState(int32 NewPhase, AActor* PinnedTarget = nullptr);
	AActor* ResolveReplicatedActorByNetId(int32 NetId) const;
	void DisableDefaultCombatTuningScript();

	// ---- 특수 감염자 간보기 AI ----
	// 능력을 지금 써도 되는가. 간보기 AI를 쓰지 않는 좀비는 늘 true, 쓰는 좀비는 Engage 상태에서만 true
	bool CanCommitSpecialAbility() const;
	// 능력이 준비됐는가 (쿨다운이 끝났는가). Stalk에서 Engage로 넘어가는 조건 가운데 하나
	virtual bool IsSpecialAbilityReady() const { return true; }
	// 능력을 쓸 수 있는 거리 (m). 공격 단계에서는 이 안으로만 들어가고, 이보다 가까워지면 물러난다
	virtual void GetSpecialAbilityRange(float& OutMin, float& OutMax) const { OutMin = 0.0f; OutMax = AttackRadius; }
	void EnterSpecialAIState(ESpecialAIState NewState);
	void UpdateSpecialAIMovement(float DeltaTime);
	void StopSpecialAIMovement();
	bool IsTargetFacingMe(float MinDot) const;
	// 내비게이션 경로로 Goal까지 걷는다. 경로가 없으면 직선으로 간다
	void MoveTowardLocation(const FVector& Goal, float DeltaTime);
	// 걷는 방향으로 천천히 몸을 돌린다 (간보기·후퇴 중에는 목표가 아니라 가는 쪽을 본다)
	void FaceMovementDirection(float DeltaTime);

	void BindStatusCallbacks();
	void HandleStatusDamaged(int32 DamageAmount, int32 NewHealth, AActor* Instigator);
	void HandleStatusDied(AActor* Killer);
	void ApplyClientDeathPresentation();
	// 서버(OnDeath)와 클라이언트(ApplyClientDeathPresentation)가 같은 죽음 연출을 고른다
	void PlayDeathPresentation(bool bAllowRagdoll);

	UCapsuleComponent* RightHandHitCapsule = nullptr;
	UPathFollowingComponent* PathFollowingComponent = nullptr;
	UScriptComponent* CombatTuningScript = nullptr;
	UZombieStatusComponent* StatusComponent = nullptr;
	UZombieVoiceComponent* VoiceComponent = nullptr;
	int32 RightHandBoneIndex = -1;
	ACharacter* Target = nullptr;
	float AttackTimer = 0.0f;
	float StunTimeLeft = 0.0f;
	float PathRepathTimer = 0.0f;
	float AggroExpireTime = -1.0f;      // 이 시각(World 초)까지는 Target을 보지 못해도 쫓는다
	float NextPerceptionTime = 0.0f;    // 시야 레이캐스트는 매 프레임 하지 않는다
	bool bHordeMode = false;
	bool bUseBaseRightHandMelee = true;
	bool bClientDeathPresentationApplied = false;
	FString ZombieAnimBlueprintPath;
	UPROPERTY(ReplicatedUsing=OnRep_PooledActive)
	bool bPooledActive = true;
	bool bPoolManaged = false;
	UPROPERTY(ReplicatedUsing=OnRep_IsDead)
	bool bIsDead = false;
	UPROPERTY(ReplicatedUsing=OnRep_AbilityState)
	int32 AbilityPhase = 0;
	UPROPERTY(ReplicatedUsing=OnRep_AbilityState)
	int32 PinnedTargetNetActorId = 0;
	// 사건 소리 복제: 종류 * 256 + 일련번호. 같은 종류가 연달아 와도 값이 바뀌어 OnRep가 불린다
	UPROPERTY(ReplicatedUsing=OnRep_VoiceCue)
	int32 VoiceCue = 0;
	int32 VoiceCueSerial = 0;
	int32 LastVoiceAbilityPhase = 0;   // 능력 시작(0 → 0 아님)을 알아채려고 직전 값을 기억한다
	const AActor* PinnedTargetActor = nullptr;   // 비교 전용 (역참조하지 않는다). 네트워크 없는 단독 실행용

	UPROPERTY(EditAnywhere)
	float DetectionRadius = 15.0f;   // GameTuning::ZombieDetectionRadius와 같게 둔다
	UPROPERTY(EditAnywhere)
	float AttackRadius = 2.0f;
	UPROPERTY(EditAnywhere)
	float AttackCooldown = 1.5f;
	UPROPERTY(EditAnywhere)
	float BulletHitLaunchStrength = 10.0f;

	UPROPERTY(EditAnywhere)
	float RagdollBulletImpulseStrength = 3.0f;

	// 간보기 AI 설정. bUseStalkAI가 false면 일반 좀비처럼 목표에게 곧장 달려든다
	bool bUseStalkAI = false;
	UPROPERTY(EditAnywhere)
	float StalkMinRange = 6.0f;        // 간볼 때 목표와 유지하는 거리 (m)
	UPROPERTY(EditAnywhere)
	float StalkMaxRange = 11.0f;
	UPROPERTY(EditAnywhere)
	float StalkTimeMin = 1.5f;         // 최소 이만큼은 간을 본다 (무작위)
	UPROPERTY(EditAnywhere)
	float StalkTimeMax = 3.5f;
	UPROPERTY(EditAnywhere)
	float StalkGiveUpTime = 7.0f;      // 목표가 계속 이쪽을 봐도 이 시간이 지나면 들어간다
	UPROPERTY(EditAnywhere)
	float StalkOpportunityDot = 0.5f;  // 목표 시선과 나 사이 cos가 이보다 작으면(시선 밖) 기회로 본다
	UPROPERTY(EditAnywhere)
	float EngageTimeout = 3.0f;        // 들어갔는데 이 시간 안에 능력을 못 쓰면 다시 물러난다
	UPROPERTY(EditAnywhere)
	float RetreatTime = 1.5f;          // 최소 이만큼은 물러난다. 간보기 거리 밖으로 나갈 때까지 계속 물러난다
	UPROPERTY(EditAnywhere)
	float RetreatMaxTime = 5.0f;

	ESpecialAIState SpecialAIState = ESpecialAIState::Stalk;
	float SpecialAIStateTime = 0.0f;
	float StalkDuration = 2.5f;
	float OrbitSign = 1.0f;            // bStalkCircle일 때 도는 방향. 간보기를 시작할 때만 정하고 도중에 뒤집지 않는다
	float HopTimer = 0.0f;
	float AbilityWindupTimer = -1.0f;  // <0: 준비 동작 전, 0 이상: 준비 동작 중
	bool bAbilityWindupDone = false;

	// 종류별 성격. 각 특수 감염자 생성자에서 정한다 (UE라면 BehaviorTree 에셋마다 다른 노드 배치에 해당한다)
	bool bStalkCircle = false;          // 헌터: 한 방향으로만 목표 둘레를 돌다가 빈틈에 덮친다
	bool bStalkHop = false;             // 자키: 다가가며 깡충깡충 뛰고 낄낄거린다
	bool bApproachToMelee = false;      // 차저: 능력이 쉬는 동안 간을 보지 않고 천천히 걸어 들어가 근접 공격한다
	bool bEngageOnSight = false;        // 차저: 사거리 안에서 능력이 준비되면 빈틈을 기다리지 않고 바로 들어간다
	bool bFleeUntilReady = false;       // 스모커·스피터: 능력을 쓴 뒤 다시 준비될 때까지 멀리 도망쳐 숨는다
	bool bRetreatAfterAbility = true;   // false면 능력이 끝나도 물러나지 않는다 (차저)
	bool bPreferPinnedTargets = false;  // 스피터: 다른 특수 감염자에게 붙잡힌 생존자를 오히려 노린다
	float AbilityWindupTime = 0.0f;     // >0이면 능력 직전 멈춰 서서 Alert 소리(포효·비명)를 내고 이만큼 기다린다

private:
	UPROPERTY(ReplicatedUsing=OnRep_CommonAppearance)
	int32 CommonAppearance = -1;
	bool UsesEscapeGameTuning() const;
	void ApplyGameTuning();
	void ApplySpecialGameTuning();
	void OnRightHandOverlap(UPrimitiveComponent* Self, AActor* OtherActor, UPrimitiveComponent* OtherComponent);
	bool CanClimbOverZombies() const;
	bool UpdateZombieClimb(float DeltaTime, const FVector& TargetDirection, float HorizontalDistance, float StopDistance);
	void StartZombieClimb();
	void StopZombieClimb();
	void StopWaveEntry();
	bool UpdateWaveRoofDrop(float DeltaTime);
	bool UpdateWaveWaypoints(float DeltaTime);
	uint32 AppliedTuningVersion = 0;
	bool bAttackLanded = false;
	float CorpseLifeRemaining = -1.0f;
	bool bRoofDropping = false;
	FVector RoofDropStart = FVector::ZeroVector;
	FVector RoofDropLanding = FVector::ZeroVector;
	float RoofDropElapsed = 0.0f;
	float RoofDropDuration = 0.0f;
	TArray<FVector> WaveWaypoints;
	int32 NextWaveWaypointIndex = 0;
	bool bClimbingZombies = false;
	bool bClimbSupported = false;
	float ClimbBlockedTime = 0.0f;
	float SavedClimbGravityScale = 1.0f;
	float SavedClimbAirControl = 0.35f;
	FVector LastClimbCheckLocation = FVector::ZeroVector;
	bool bHasClimbCheckLocation = false;
};
