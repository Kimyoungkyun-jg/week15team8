#pragma once

#include "UI/UserWidget.h"
#include "LobbyWidgets.generated.h"

class ALobbyPawn;

UCLASS()
class UAnimatedMenuTitle : public UWidget
{
	GENERATED_BODY()
public:
	void OnLoaded() override;
	void Tick(float DeltaTime) override;
	void Paint(FUIDrawList& DrawList, float ParentOpacity) const override;

private:
	struct FTitlePoint
	{
		FVector2 Source;
		int32 LetterIndex = 0;
		float LetterWeight = 0.0f;
	};

	UTexture2D* Texture = nullptr;
	TArray<FTitlePoint> TitlePoints;
	TArray<uint32> TitleIndices;
	double ElapsedTime = 0.0;
};

UCLASS()
class UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	void NativeConstruct() override;
	void NativeTick(float DeltaTime) override;
};

UCLASS()
class ULobbyWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	void NativeConstruct() override;
	void NativeTick(float DeltaTime) override;
private:
	ALobbyPawn* FindLocalPawn() const;
	bool bNameInitialized = false;
};
