#pragma once

#include "GameFramework/Actor.h"
#include "Network/LanProtocol.h"
#include "GameMode.generated.h"

class APawn;
class APlayerController;
class AGameHUD;
class AGameSession;
class FLanNetConnection;

UCLASS()
class AGameMode : public AActor
{
	GENERATED_BODY()
public:
	virtual UClass* GetDefaultPawnClass() const;
	virtual UClass* GetPlayerControllerClass() const;
	virtual UClass* GetHUDClass() const;
	virtual bool AllowsPlayerControllerInput() const { return true; }
	virtual bool AllowsMouseCapture() const { return true; }
	FString GetDefaultScriptPath() const;
	void ApplyScriptPath(const FString& InScriptPath);
	void SpawnPlayer(APawn*& OutPawn, APlayerController*& OutController);

	AGameSession* InitGameSession();
	AGameSession* GetGameSession() const { return GameSession; }
	bool RegisterHostPlayer(APlayerController* HostController);

	FLanLoginResult PreLogin(const FLanLoginRequest& Request);
	APlayerController* Login(FLanNetConnection* Connection);
	APlayerController* RestorePlayerForTravel(FLanNetConnection* Connection);
	void PostLogin(APlayerController* NewPlayer);
	virtual void RestartPlayer(APlayerController* NewPlayer);
	APawn* SpawnDefaultPawnAtTransform(APlayerController* NewPlayer, const FTransform& SpawnTransform);
	virtual void Logout(APlayerController* Exiting);

	FTransform ChoosePlayerStartTransform(APlayerController* Player);
	void OnSessionActorDestroyed(AActor* Actor);

private:
	AGameSession* GameSession = nullptr;
	int32 NextPlayerStartIndex = 0;
};
