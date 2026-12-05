#pragma once

#include "UI/UserWidget.h"
#include "LobbyWidgets.generated.h"

class ALobbyPawn;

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
