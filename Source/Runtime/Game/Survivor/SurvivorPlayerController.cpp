#include "EnginePCH.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/SurvivorCharacter.h"

void ASurvivorPlayerController::InputKey(int32 Key, bool bDown)
{
	// WASD 등 이동 키 상태는 부모가 기록한다
	Super::InputKey(Key, bDown);
	// TODO 헤더 주석의 키 배치대로 GetSurvivor()의 On* 함수 호출
}

void ASurvivorPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// TODO 휠 입력 → OnWheel
}

ASurvivorCharacter* ASurvivorPlayerController::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetPawn());
}
