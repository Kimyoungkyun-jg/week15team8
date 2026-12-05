#pragma once

#include "Game/World/InteractableActor.h"
#include "SaferoomDoorActor.generated.h"

class ASurvivorCharacter;
struct FInteraction;

UCLASS()
class ASaferoomDoorActor : public AInteractableActor
{
	GENERATED_BODY()
public:
	ASaferoomDoorActor();
	void BeginPlay() override;
	void Tick(float DeltaTime) override;
	bool GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction) override;

private:
	void ToggleDoor();
	float ClosedYaw = 0.0f;
	float OpenYaw = 90.0f;
	float CurrentYaw = 0.0f;
	float TargetYaw = 0.0f;
	bool bOpen = false;
};
