#include "EnginePCH.h"
#include "BodySetup.h"

#include "PhysicsAsset.h"
#include "PhysicsCore.h"
#include "Components/ShapeComponent.h"
#include "Render/Mesh.h"
#include "UObject/Casts.h"
#include <geometry/PxTriangleMesh.h>

UBodySetup::~UBodySetup()
{
	if (TriangleMesh && FPhysicsCore::IsInitialized())
	{
		TriangleMesh->release();
	}
	TriangleMesh = nullptr;

	// 종료 순서에 따라 외부 소유자가 이미 해제된 경우를 방어한다
	UObject* OuterObject = GetOuter();
	if (!OuterObject || GUObjectArray.Find(OuterObject) == INDEX_NONE)
	{
		return;
	}

	if (UPhysicsAsset* Asset = Cast<UPhysicsAsset>(OuterObject))
	{
		Asset->BodySetups.Remove(this);
	}
	else if (UStaticMesh* Mesh = Cast<UStaticMesh>(OuterObject))
	{
		Mesh->ClearBodySetup(this);
	}
	else if (UShapeComponent* Shape = Cast<UShapeComponent>(OuterObject))
	{
		Shape->ClearShapeBodySetup(this);
	}
}
