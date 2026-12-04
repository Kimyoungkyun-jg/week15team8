#pragma once

#include "GameFramework/GameHUD.h"
#include "EscapeHUD.generated.h"

class UTextBlock;

// 확인용 디버그 HUD. 체력·탄약·슬롯·상호작용을 글자로 띄운다 (정식 HUD가 생기면 교체).
// 위젯: Content/UI/DebugHUD.widget (Line0~Line5 텍스트 + 가운데 크로스헤어 CrossT/B/L/R/Dot + 그 아래 AimInfo)
UCLASS()
class AEscapeHUD : public AGameHUD
{
	GENERATED_BODY()

public:
	AEscapeHUD();
	virtual void Tick(float DeltaTime) override;

private:
	static constexpr int32 LineCount = 6;
	void SetLine(int32 Index, const FString& Text);
	// 총: 탄퍼짐 원뿔 크기만큼 네 막대를 벌린다. 맞히면 잠깐 빨갛게. 총이 아니면 점만
	void UpdateCrosshair(class ASurvivorCharacter* Survivor);
	// 조준점이 닿은 픽업의 이름 + 탄약을 조준점 아래 AimInfo 글자로 띄운다
	void UpdateAimInfo(class ASurvivorCharacter* Survivor);
};
