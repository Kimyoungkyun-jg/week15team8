#include "EnginePCH.h"
#include "SkySphere.h"
#include "Asset/AssetManager.h"

ASkySphere::ASkySphere()
{
	SkySphereComponent = CreateDefaultSubobject<USkySphereComponent>("USkySphereComponent");
	SetRootComponent(SkySphereComponent);

	// 에디터에서 선택할 수 있도록 아이콘 빌보드를 붙인다. 게임에서는 숨긴다.
	BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("UBillboardComponent");
	BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetHiddenInGame(true);
	BillboardComponent->SetupAttachment(SkySphereComponent);

	UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
	UTexture2D* Icon = UAssetManager::Get().LoadTexture("Engine/Icons/Sky.png");
	if (Base && Icon)
	{
		UMaterial* IconMat = UMaterial::CreateInstance(Base);
		IconMat->Textures[0] = Icon;
		BillboardComponent->SetMaterial(0, IconMat);
	}
}
