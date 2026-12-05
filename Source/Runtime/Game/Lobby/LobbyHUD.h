#pragma once

#include "GameFramework/GameHUD.h"
#include "LobbyHUD.generated.h"

UCLASS()
class AMainMenuHUD : public AGameHUD
{
	GENERATED_BODY()
public:
	AMainMenuHUD();
};

UCLASS()
class ALobbyHUD : public AGameHUD
{
	GENERATED_BODY()
public:
	ALobbyHUD();
};
