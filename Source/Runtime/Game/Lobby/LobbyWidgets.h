#pragma once

#include "UI/UserWidget.h"
#include "LobbyWidgets.generated.h"

class ALobbyPawn;
class ACameraActor;
class AMenuFlickeringSpotLight;
class ASkeletalMeshActor;

UCLASS()
class UMainMenuCredits : public UWidget
{
	GENERATED_BODY()
public:
	void OnLoaded() override;
	void Paint(FUIDrawList& DrawList, float ParentOpacity) const override;

private:
	UPROPERTY(EditAnywhere)
	TArray<FString> Lines;

	UFont* Font = nullptr;
};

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
class UMenuStreetWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	void NativeConstruct() override;
	void NativeTick(float DeltaTime) override;

private:
	ACameraActor* StreetCamera = nullptr;
	TArray<ASkeletalMeshActor*> AlleyZombies;
	TArray<AMenuFlickeringSpotLight*> ClientStreetLights;
	bool bAlleyWalkStarted = false;
};

UCLASS()
class UMainMenuWidget : public UMenuStreetWidget
{
	GENERATED_BODY()
protected:
	void NativeConstruct() override;
	void NativeTick(float DeltaTime) override;
};

UCLASS()
class ULobbyWidget : public UMenuStreetWidget
{
	GENERATED_BODY()
protected:
	void NativeConstruct() override;
	void NativeTick(float DeltaTime) override;
private:
	ALobbyPawn* FindLocalPawn() const;
	bool bNameInitialized = false;
};
