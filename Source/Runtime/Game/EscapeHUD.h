#pragma once

#include "GameFramework/GameHUD.h"
#include <optional>
#include "EscapeHUD.generated.h"

class UScriptComponent;

// Content/UI/EscapeHUD.widget에 로컬 생존자와 팀원의 플레이 상태를 표시한다.
UCLASS()
class AEscapeHUD : public AGameHUD
{
	GENERATED_BODY()

public:
	AEscapeHUD();
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay() override;

private:
	// 부활 대기·정조준 중에 화면 가장자리를 어둡게 한다. 0이면 원래 값으로 되돌린다
	void SetHudVignette(float Intensity);

	UScriptComponent* AugmentUI = nullptr;
	std::optional<float> VignetteBeforeHud;
};
