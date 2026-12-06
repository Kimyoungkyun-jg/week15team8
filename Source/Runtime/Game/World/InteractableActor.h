#pragma once

#include "GameFramework/Actor.h"
#include "InteractableActor.generated.h"

class ASurvivorCharacter;
struct FInteraction;

// E로 상호작용하는 맵 물체의 부모 (픽업, 문, 레버, 발전기 …).
// 크로스헤어 레이에 맞은 액터가 이 클래스면 GetInteraction으로 상호작용을 받아 시작한다.
UCLASS()
class AInteractableActor : public AActor
{
	GENERATED_BODY()

public:
	virtual bool CanInteract(const ASurvivorCharacter& User) const { return false; }

	// User가 지금 상호작용할 수 있으면 OutInteraction을 채우고 true.
	virtual bool GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction) { return false; }

	// 한 번에 한 사람만 상호작용한다. 진행 중인 사람이 있으면 다른 사람은 시작할 수 없다.
	bool IsInUse() const { return CurrentUser != nullptr; }
	void SetCurrentUser(ASurvivorCharacter* User) { CurrentUser = User; }

protected:
	ASurvivorCharacter* CurrentUser = nullptr;
};
