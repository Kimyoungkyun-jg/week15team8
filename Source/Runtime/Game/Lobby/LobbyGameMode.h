#pragma once

#include "GameFramework/Actor/SpotLightActor.h"
#include "GameFramework/GameMode.h"
#include "Math/RandomStream.h"
#include "LobbyGameMode.generated.h"

class ALobbyPawn;
class ASkeletalMeshActor;
class UParticleSystemComponent;

UCLASS()
class AMenuFlickeringSpotLight : public ASpotLightActor
{
	GENERATED_BODY()
public:
	AMenuFlickeringSpotLight();
	void BeginPlay() override;
	void Tick(float DeltaTime) override;

private:
	UPROPERTY(EditAnywhere)
	float InitialFlickerDelay = 1.0f;

	UPROPERTY(EditAnywhere)
	float FlickerInterval = 5.0f;

	UParticleSystemComponent* Sparks = nullptr;
	UStaticMeshComponent* Lens = nullptr;
	FRandomStream FlickerRandom;
	float BaseIntensity = 0.0f;
	float TimeUntilFlicker = 0.0f;
	float FlickerTime = -1.0f;
};

UCLASS()
class AMainMenuGameMode : public AGameMode
{
	GENERATED_BODY()
public:
	AMainMenuGameMode();
	void BeginPlay() override;
	void Tick(float DeltaTime) override;
	UClass* GetPlayerControllerClass() const override;
	UClass* GetHUDClass() const override;
	bool AllowsPlayerControllerInput() const override { return false; }
	bool AllowsMouseCapture() const override { return false; }

private:
	TArray<ASkeletalMeshActor*> AlleyZombies;
	float AlleyTime = 0.0f;
	bool bAlleyWalkStarted = false;
};

UCLASS()
class ALobbyGameMode : public AGameMode
{
	GENERATED_BODY()
public:
	ALobbyGameMode();
	UClass* GetDefaultPawnClass() const override;
	UClass* GetPlayerControllerClass() const override;
	UClass* GetHUDClass() const override;
	bool AllowsPlayerControllerInput() const override { return false; }
	bool AllowsMouseCapture() const override { return false; }
	bool AreAllPlayersReady() const;
	bool TrySelectCharacter(ALobbyPawn* Player, int32 Index);
	void RequestStartGame();
	void StartGameFromLobby(const FString& MapPath);
	void Logout(APlayerController* Exiting) override;
private:
	bool bTravelStarted = false;
};
