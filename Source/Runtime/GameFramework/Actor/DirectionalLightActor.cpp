#include "EnginePCH.h"
#include "DirectionalLightActor.h"

ADirectionalLightActor::ADirectionalLightActor()
{
    DirectionalLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>("UDirectionalLightComponent");
	SetupLightRoot(DirectionalLightComponent, "Engine/Icons/Directional.png");
    DirectionalLightComponent->SetRelativeRotation(FRotator(45.0f, 0.0f, 0.0f));

    // Icon 옆에 붙어서 빛의 방향을 알려주는 기즈모 arrow (로컬 x축)
    ArrowComponent = CreateDefaultSubobject<UStaticMeshComponent>("UArrowComponent");
    ArrowComponent->SetupAttachment(DirectionalLightComponent);
    ArrowComponent->SetEditorArrow();

}
