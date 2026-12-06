#pragma once

#include "Game/World/InteractableActor.h"
#include "SaferoomDoorActor.generated.h"

class UStaticMeshComponent;

// 세이프룸 철문. E로 열고 닫는다.
// 서버가 문 상태와 회전을 정하고, 클라이언트는 복제된 Transform만 그린다.
// 액터 원점이 경첩이고 Yaw만 돈다 (충돌도 함께 돈다).
UCLASS()
class ASaferoomDoorActor : public AInteractableActor
{
	GENERATED_BODY()

public:
	ASaferoomDoorActor();

	void BeginPlay() override;
	void Tick(float DeltaTime) override;

	bool CanInteract(const ASurvivorCharacter& User) const override;
	bool GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction) override;

	bool IsOpen() const { return bOpen; }
	void SetOpen(bool bInOpen);

	UStaticMeshComponent* GetDoorMesh() const { return DoorMesh; }

	// 닫힌 상태의 Yaw (도)
	UPROPERTY(EditAnywhere)
	float ClosedYaw = 0.0f;

	// 열린 상태의 Yaw (도)
	UPROPERTY(EditAnywhere)
	float OpenYaw = 90.0f;

	// 처음에 열린 채로 시작하는가
	UPROPERTY(EditAnywhere)
	bool bStartOpen = false;

	// 회전 속도 (도/초)
	UPROPERTY(EditAnywhere)
	float SwingSpeed = 220.0f;

private:
	// 예전 Lua 문 이름 규칙(SafeDoor<번호>_c<닫힌 Yaw>_o<열린 Yaw>_s<0|1>)에서 설정을 읽는다
	bool ParseLegacyName();
	void ApplyYaw(float Yaw);
	// 완전히 닫혔을 때만 Pawn을 막는다. 도는 중·열린 문은 Pawn을 통과시킨다.
	// 회전이 순간이동이라 문짝이 캡슐을 밀어내지 못하고 파고들어 끼이기 때문이다
	void UpdatePawnBlocking();
	bool bBlockingPawns = true;

	// 씬의 AStaticMeshActor와 같은 이름("UStaticMeshComponent")이라 기존 문 데이터(메시·충돌)를 그대로 받는다
	UStaticMeshComponent* DoorMesh = nullptr;

	UPROPERTY(Replicated)
	bool bOpen = false;

	float CurrentYaw = 0.0f;
};
