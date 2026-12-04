#pragma once

#include "GameFramework/GameHUD.h"
#include "EscapeHUD.generated.h"

class UTextBlock;

// 확인용 디버그 HUD. 체력·탄약·슬롯·상호작용을 글자로 띄운다 (정식 HUD가 생기면 교체).
// 위젯: Content/UI/DebugHUD.widget (Line0~Line5 텍스트 + 가운데 Crosshair)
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
};
