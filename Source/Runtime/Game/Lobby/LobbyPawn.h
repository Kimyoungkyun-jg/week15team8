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
	UFUNCTION(Server, Reliable)
	void ServerSelectCharacter(int32 Index);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastTravel(FString MapPath);
	const FString& GetPlayerName() const { return PlayerName; }
	bool IsReady() const { return bReady; }
	int32 GetCharacterIndex() const { return CharacterIndex; }
	void SetCharacterIndex(int32 Index);
	UFUNCTION()
	void OnRep_CharacterIndex();

private:
	UPROPERTY(Replicated)
	FString PlayerName;
	UPROPERTY(Replicated)
	bool bReady = false;
	UPROPERTY(ReplicatedUsing=OnRep_CharacterIndex)
	int32 CharacterIndex = 0;
};
