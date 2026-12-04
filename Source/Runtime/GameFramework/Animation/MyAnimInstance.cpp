#include "EnginePCH.h"
#include "MyAnimInstance.h"
#include "Asset/AssetManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFrameWork/Pawn.h"
#include "Network/LanProtocol.h"

// 발소리(Walk/Jog의 PlaySound)와 공격 판정(Punch_Jab의 AttackWindow) Notify는 .anim.bin에 저장돼 있다.
// AnimSequence 에디터의 타임라인에서 편집한다.

void UMyAnimInstance::NativeInitializeAnimation()
{
	USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(GetOuter());

	//AnimNode 설정
	int32 Loco = StateMachine.AddState("Locomotion", &LocomotionPlayer);
	// Hit 상태를 빠져나가는 순간 피격 플래그를 내린다
	FAnimStateDesc HitState;
	HitState.Name = "Hit";
	HitState.Pose.SetLinkNode(&HitPlayer);
	HitState.OnExit = [this](UAnimInstance*) { bIsHit = false; };
	int32 Hit = StateMachine.AddState(HitState);

	// Attack 상태를 빠져나가는 순간(정상 종료든 Hit에 끊기든) 공격 플래그를 내린다
	FAnimStateDesc AttackState;
	AttackState.Name = "Attack";
	AttackState.Pose.SetLinkNode(&AttackPlayer);
	AttackState.OnExit = [this](UAnimInstance*) { bIsAttacking = false; };
	int32 Attack = StateMachine.AddState(AttackState);

	//TEMP : BlendSpace 생성 밎 설정
	auto LoadSequence = [](const FString& Path) -> UAnimSequence*
	{
		return Path.empty() ? nullptr : UAssetManager::Get().LoadAnimSequence(Path);
	};
	auto* Idle = LoadSequence(IdleAnimationPath);
	auto* Walk = LoadSequence(WalkAnimationPath);
	auto* Running = LoadSequence(RunAnimationPath);

	auto* BlendSpace = NewObject<UBlendSpace1D>();

	if (Idle) BlendSpace->AddSample(Idle, FVector(0, 0, 0));
	if (Walk) BlendSpace->AddSample(Walk, FVector(200, 0, 0));
	if (Running) BlendSpace->AddSample(Running, FVector(550, 0, 0));
	LocomotionPlayer.BlendSpace = BlendSpace;
	LocomotionPlayer.X = 0.f;

	AttackPlayer.Sequence = LoadSequence(AttackAnimationPath);
	AttackPlayer.bLooping = false;

	HitPlayer.Sequence = LoadSequence(HitAnimationPath);
	HitPlayer.bLooping = false;

	StateMachine.SetInitialState(Loco);

	FAnimTransitionDesc LocoToAttack;
	LocoToAttack.From = Loco;
	LocoToAttack.To = Attack;
	LocoToAttack.Rule = [this](const FAnimTransitionContext&) { return bIsAttacking; };
	StateMachine.AddTransition(LocoToAttack);

	FAnimTransitionDesc AttackToLoco;
	AttackToLoco.From = Attack;
	AttackToLoco.To = Loco;
	AttackToLoco.Rule = [this](const FAnimTransitionContext&) { return AttackPlayer.IsFinished(); };
	StateMachine.AddTransition(AttackToLoco);

	//AnyTransition으로 Hit 추가
	FAnimTransitionDesc AnyToHit;
	AnyToHit.From = INDEX_NONE;
	AnyToHit.To = Hit;
	AnyToHit.Priority = -1;
	AnyToHit.CrossfadeDuration = 0.1f;
	AnyToHit.Rule = [this](const FAnimTransitionContext&) { return bIsHit; };
	StateMachine.AddTransition(AnyToHit);

	// Hit 클립이 끝나면 Locomotion으로 복귀 (OnExit에서 bIsHit = false)
	FAnimTransitionDesc HitToLoco;
	HitToLoco.From = Hit;
	HitToLoco.To = Loco;
	HitToLoco.Rule = [this](const FAnimTransitionContext&) { return HitPlayer.IsFinished(); };
	StateMachine.AddTransition(HitToLoco);

	RootNode = &StateMachine;
}

void UMyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	if (!IsReplicatedPresentationMode())
	{
		if (APawn* Pawn = TryGetPawnOwner())
		{
			// UE GroundSpeed: 수평 속도만, cm/s 단위 (BlendSpace 샘플이 UE 값 기준)
			const FVector Velocity = Pawn->GetVelocity();
			Speed = FVector(Velocity.X, Velocity.Y, 0.0f).Size() * WorldToCm;
		}
	}

	LocomotionPlayer.X = Speed;                     // UE 에서는 핀 바인딩이 대신한다
}

bool UMyAnimInstance::CaptureReplicatedAnimationState(FLanAnimState& OutState) const
{
	OutState.AnimAssetId = "UMyAnimInstance|" + IdleAnimationPath + "|" + WalkAnimationPath + "|" + RunAnimationPath;
	OutState.AnimAssetHash = LanProtocol::HashStringIdentifier(OutState.AnimAssetId);
	OutState.GroundSpeed = Speed;
	OutState.CurrentStateName = StateMachine.GetCurrentStateName().ToString();
	ELanAnimStateFlags Flags = ELanAnimStateFlags::None;
	if (bIsAttacking) Flags |= ELanAnimStateFlags::IsAttacking;
	if (bIsHit) Flags |= ELanAnimStateFlags::IsHit;
	OutState.Flags = Flags;
	return true;
}

void UMyAnimInstance::ApplyReplicatedAnimationState(const FLanAnimState& State)
{
	SetReplicatedPresentationMode(true);
	StateMachine.SetExternalStateControl(true);
	Speed = State.GroundSpeed;
	bIsAttacking = HasFlag(State.Flags, ELanAnimStateFlags::IsAttacking);
	bIsHit = HasFlag(State.Flags, ELanAnimStateFlags::IsHit);
	LocomotionPlayer.X = Speed;
	if (!State.CurrentStateName.empty())
	{
		StateMachine.ForceStateByName(FName(State.CurrentStateName), 0.1f);
	}
}
