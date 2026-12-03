#include "EnginePCH.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/HealthComponent.h"
#include "Game/ItemTable.h"

UWeaponComponent::UWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UWeaponComponent::SetTrigger(bool bDown)
{
	bTriggerDown = bDown;
	// TODO 단발 무기는 누른 순간 한 번 TryFireOnce
}

void UWeaponComponent::Reload()
{
	// TODO
}

void UWeaponComponent::CancelReload()
{
	ReloadTimeLeft = 0.0f;
}

void UWeaponComponent::TryShove()
{
	// TODO 쿨타임 확인, 전방 2m·90° 좀비 기절(1초)·밀어내기(1.5m), 헌터 구출. 보스 제외
	//      좀비 쪽에 Stun(Seconds, PushVector) 같은 함수가 필요하다
}

void UWeaponComponent::SetAiming(bool bValue)
{
	// TODO bCanAim 무기일 때만, 카메라 FOV 변경
}

float UWeaponComponent::GetReloadProgress() const
{
	if (ReloadDuration <= 0.0f) return 0.0f;
	return 1.0f - ReloadTimeLeft / ReloadDuration;
}

void UWeaponComponent::SetDownedPistol(bool bEnable)
{
	// TODO 켤 때 DownedPistol = MakeFullSlot(Pistol)
}

void UWeaponComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	// TODO 쿨타임·재장전 타이머, 자동 무기 연사
}

ASurvivorCharacter* UWeaponComponent::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetOwner());
}

FInventorySlot* UWeaponComponent::GetActiveWeaponSlot()
{
	// TODO
	return nullptr;
}

void UWeaponComponent::TryFireOnce()
{
	// TODO
}

void UWeaponComponent::FireGun(const FItemDef& Def, FInventorySlot& Slot)
{
	// TODO
}

void UWeaponComponent::SwingMelee(const FItemDef& Def)
{
	// TODO
}

void UWeaponComponent::FinishReload()
{
	// TODO 탄약에서 장탄을 채운다. 기존 장탄은 버리지 않는다. 권총은 탄약 무제한
}

float UWeaponComponent::GetSpreadDeg(const FItemDef& Def) const
{
	// TODO Stats->ApplyReduce(EStat::Spread, Def.SpreadDeg)
	return Def.SpreadDeg;
}

void UWeaponComponent::DealDamage(AActor* Target, float Amount)
{
	// TODO 대미지 스탯 적용, Source는 맞은 쪽이 생존자면 Survivor(아군 사격)
	if (UHealthComponent* Health = FindHealth(Target))
	{
		FDamageInfo Info;
		Info.Amount = Amount;
		Info.Source = EDamageSource::Survivor;
		Info.Instigator = GetOwner();
		Health->ApplyDamage(Info);
	}
}
