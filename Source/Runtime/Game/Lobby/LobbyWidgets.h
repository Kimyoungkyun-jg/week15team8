#pragma once

#include "GameFramework/Actor/SkeletalMeshActor.h"
#include "UI/UserWidget.h"
#include "LobbyWidgets.generated.h"

class ALobbyPawn;
class ACameraActor;
class AMenuFlickeringSpotLight;
class UMaterial;
class UPointLightComponent;
class UStaticMeshComponent;
struct FMinimalViewInfo;

UCLASS()
class ALobbyCharacterPreview : public ASkeletalMeshActor
{
	GENERATED_BODY()
public:
	ALobbyCharacterPreview();
	~ALobbyCharacterPreview() override;
	bool SetCharacter(int32 Index);
	void ShowAt(const FMinimalViewInfo& Camera, FVector2 ScreenCenter, float DeltaTime);
	void Hide();

private:
	UStaticMeshComponent* Pistol = nullptr;
	UPointLightComponent* KeyLight = nullptr;
	UPointLightComponent* FillLight = nullptr;
	TArray<TUniquePtr<UMaterial>> PortraitMaterials;
	FBox BodyBounds{};
	int32 CharacterIndex = INDEX_NONE;
};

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

	UPROPERTY(EditAnywhere)
	FString AwardIconPath;

	UPROPERTY(EditAnywhere)
	FString AwardCaption;

	UFont* Font = nullptr;
	UTexture2D* AwardIcon = nullptr;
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
	void NativeDestruct() override;
	void NativeTick(float DeltaTime) override;
private:
	ALobbyPawn* FindLocalPawn() const;
	void UpdatePlayerPreviews(float DeltaTime);
	ALobbyCharacterPreview* CharacterPreviews[4]{};
	bool bNameInitialized = false;
};
