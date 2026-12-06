#pragma once

#include "GameFramework/GameHUD.h"
#include "Containers/Map.h"
#include "UI/Image.h"
#include <optional>
#include "EscapeHUD.generated.h"

class UScriptComponent;
class UCameraComponent;
class ASaferoomVolume;
class ASurvivorCharacter;
class ASurvivorPlayerController;
class UPanelWidget;

UCLASS()
class UAmmoPickupFlight : public UImage
{
	GENERATED_BODY()

public:
	void StartFlight();
	void Tick(float DeltaTime) override;
	void Paint(FUIDrawList& DrawList, float ParentOpacity) const override;

private:
	TArray<float> FlightAges;
};

// Content/UI/EscapeHUD.widget에 로컬 생존자와 팀원의 플레이 상태를 표시한다.
UCLASS()
class AEscapeHUD : public AGameHUD
{
	GENERATED_BODY()

public:
	AEscapeHUD();
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay() override;
	void PlayAmmoPickup();
	bool ToggleControlsGuide();
	bool SetDeveloperOverlayVisible(bool bVisible);
	bool SetPauseMenuVisible(bool bVisible);
	bool ShowsPickupBounds() const { return bShowPickupBounds; }
	bool IsGameplayHudHidden() const;

private:
	void BuildDeveloperOverlay(UPanelWidget& Root, ASurvivorPlayerController& Controller);
	void UpdateDeveloperOverlay(const ASurvivorCharacter& Survivor);
	void SetDeathLayout(UPanelWidget& Root, bool bDead);

	// 저체력·빈사·부활 대기·정조준 중에 화면 가장자리를 어둡게 한다. 0이면 원래 값으로 되돌린다
	void SetHudVignette(float Intensity);

	// 세이프룸 통계 화면 동안 로컬 카메라에 피사계 심도를 걸어 배경을 흐린다
	void SetStatsBlur(UCameraComponent* Camera, bool bBlur);

	UScriptComponent* AugmentUI = nullptr;
	UUserWidget* DeveloperOverlay = nullptr;
	UUserWidget* PauseMenu = nullptr;   // ESC 메뉴. 뷰포트가 소유하고 OnDestroyed에서 비운다
	bool bShowPickupBounds = false;
	ASaferoomVolume* EndedSaferoom = nullptr;   // 레벨이 소유한다. 지역이 끝난 세이프룸
	class AHeliFinaleRadio* FinaleRadio = nullptr;   // 레벨이 소유한다. 피날레가 없는 맵이면 nullptr
	bool bFinaleSearched = false;
	float CreditsElapsed = 0.0f;   // 크레딧 단계가 된 뒤 흐른 시간
	float StatsElapsed = 0.0f;
	bool bStatsBlurApplied = false;
	TMap<FString, int32> VisibilityBeforeDeath;
	std::optional<float> VignetteBeforeHud;
};
