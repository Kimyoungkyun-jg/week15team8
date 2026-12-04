#pragma once

#include "GameFramework/Actor.h"
#include "PlayerStart.generated.h"

class FLineBatcher;
class UBillboardComponent;
class UStaticMeshComponent;

UCLASS()
class APlayerStart : public AActor
{
	GENERATED_BODY()
public:
	APlayerStart();
	void DrawDebug(FLineBatcher& LineBatcher) const;

private:
	UBillboardComponent* BillboardComponent = nullptr;
	UStaticMeshComponent* ArrowComponent = nullptr;
};
