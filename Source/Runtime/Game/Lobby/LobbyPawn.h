#pragma once

#include "GameFramework/DefaultPawn.h"
#include "LobbyPawn.generated.h"

UCLASS()
class ALobbyPawn : public ADefaultPawn
{
	GENERATED_BODY()
public:
	void BeginPlay() override;
	UFUNCTION(Server, Reliable)
	void ServerSetName(FString InName);
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bInReady);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastTravel(FString MapPath);
	const FString& GetPlayerName() const { return PlayerName; }
	bool IsReady() const { return bReady; }

private:
	UPROPERTY(Replicated)
	FString PlayerName;
	UPROPERTY(Replicated)
	bool bReady = false;
};
