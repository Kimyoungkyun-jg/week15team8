#pragma once

#include "GameFramework/GameMode.h"
#include "EscapeGameMode.generated.h"

// 탈출 게임 모드. 씬의 GameModeClassName을 "AEscapeGameMode"로 두면
// 생존자(ASurvivorCharacter)와 생존자 컨트롤러(ASurvivorPlayerController)로 시작한다.
// TODO 사망 후 10초 부활, 세이프하우스, 탈출 판정
UCLASS()
class AEscapeGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	virtual UClass* GetDefaultPawnClass() const override;
	virtual UClass* GetPlayerControllerClass() const override;
	virtual UClass* GetHUDClass() const override;   // 디버그 HUD (AEscapeHUD)
};
