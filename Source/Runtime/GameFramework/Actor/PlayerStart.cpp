#include "EnginePCH.h"
#include "GameFramework/Actor/PlayerStart.h"
#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/LineBatcher.h"
#include "Render/Material.h"

APlayerStart::APlayerStart()
{
	SetActorEnableCollision(false);

	BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("BillboardComponent");
	BillboardComponent->SetupAttachment(GetRootComponent());
	BillboardComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 1.25f));
	BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetIconSize(1.5f);
	BillboardComponent->SetHiddenInGame(true);
	BillboardComponent->bCastShadow = false;
	BillboardComponent->bReceiveShadow = false;

	UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
	UTexture2D* Icon = UAssetManager::Get().LoadTexture("Engine/Icons/PlayerStart.png");
	if (Base && Icon)
	{
		UMaterial* IconMaterial = UMaterial::CreateInstance(Base);
		if (IconMaterial)
		{
			IconMaterial->Textures[0] = Icon;
			BillboardComponent->SetMaterial(0, IconMaterial);
		}
	}

	ArrowComponent = CreateDefaultSubobject<UStaticMeshComponent>("ForwardArrowComponent");
	ArrowComponent->SetupAttachment(GetRootComponent());
	ArrowComponent->SetEditorArrow();
}

void APlayerStart::DrawDebug(FLineBatcher& LineBatcher) const
{
	constexpr float Radius = 0.5f;
	constexpr float HalfHeight = 1.0f;
	const FVector4 Color(80.0f / 255.0f, 190.0f / 255.0f, 1.0f, 1.0f);

	const FQuat Rotation = GetActorQuat();
	const FVector Center = GetActorLocation();
	const FVector Up = Rotation.GetUpVector();
	const FVector CapOffset = Up * (HalfHeight - Radius);
	LineBatcher.AddWireCapsule(Center + CapOffset, Center - CapOffset, Rotation.GetForwardVector(), Up, Radius, Color);
}
