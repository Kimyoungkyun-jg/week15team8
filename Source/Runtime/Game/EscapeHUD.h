#pragma once

#include "GameFramework/GameHUD.h"
#include "EscapeHUD.generated.h"

// Content/UI/EscapeHUD.widget에 로컬 생존자와 팀원의 플레이 상태를 표시한다.
UCLASS()
class AEscapeHUD : public AGameHUD
{
	GENERATED_BODY()

public:
	AEscapeHUD();
	virtual void Tick(float DeltaTime) override;
};
