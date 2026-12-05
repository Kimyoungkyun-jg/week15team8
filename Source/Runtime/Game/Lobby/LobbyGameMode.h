#pragma once

#include "GameFramework/GameMode.h"
#include "LobbyGameMode.generated.h"

class ALobbyPawn;

UCLASS()
class AMainMenuGameMode : public AGameMode
{
	GENERATED_BODY()
public:
	UClass* GetPlayerControllerClass() const override;
	UClass* GetHUDClass() const override;
	bool AllowsPlayerControllerInput() const override { return false; }
	bool AllowsMouseCapture() const override { return false; }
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
