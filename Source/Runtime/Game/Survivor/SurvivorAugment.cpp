#include "EnginePCH.h"
#include "Game/Survivor/SurvivorCharacter.h"

#include "Engine/Level.h"
#include "Engine/World.h"
#include "Collision/CollisionQueryParams.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Game/ItemTable.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/World/PickupActor.h"
#include "GameFramework/PlayerController.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

namespace
{
	using EAugment = EEscapeAugment;

	struct FAugmentCard
	{
		EAugment Id;
		const char* Key;
		const char* Name;
		bool bSoulSync = false;
		EItemId GrantedWeapon = EItemId::None;
	};

	constexpr FAugmentCard AvailableCards[] = {
		{ EAugment::HumanShield, "human_shield", "인간 방패" },
		{ EAugment::HealingFactor, "healing_factor", "힐링 팩터" },
		{ EAugment::SpecialForces, "special_forces", "특전사" },
		{ EAugment::StrongStrong, "strong_strong", "스트롱 스트롱" },
		{ EAugment::AmmoSupply, "ammo_supply", "탄약 보급" },
		{ EAugment::DoubleJump, "double_jump", "더블 점프" },
		{ EAugment::SelfRevive, "self_revive", "자가 소생" },
		{ EAugment::ShotgunSupply, "shotgun_supply", "샷건 보급", false, EItemId::Shotgun },
		{ EAugment::AssaultRifleSupply, "assault_rifle_supply", "소총 보급", false, EItemId::AssaultRifle },
		{ EAugment::SniperRifleSupply, "sniper_rifle_supply", "저격소총 보급", false, EItemId::Sniper },
		{ EAugment::SMGSupply, "smg_supply", "SMG 보급", false, EItemId::SMG },
		{ EAugment::AndThenThereWereNone, "and_then_there_were_none", "그리고 아무도 없었다" },
		{ EAugment::GlassCannon, "glass_cannon", "외강내유" },
		{ EAugment::GlassKnife, "glass_knife", "유리칼" },
		{ EAugment::BetterLuckNextTime, "better_luck_next_time", "꽝!" },
		{ EAugment::Doomguy, "doomguy", "둠가이", true },
		{ EAugment::JohnWick, "john_wick", "존윅", true },
		{ EAugment::Mercy, "mercy", "메르시", true },
		{ EAugment::Genji, "genji", "겐지", true },
		{ EAugment::PushAway, "push_away", "저리가!" },
		{ EAugment::QuickReflexes, "quick_reflexes", "순발력" },
		{ EAugment::BigMagazine, "big_magazine", "큰 탄알집" },
		{ EAugment::RapidFire, "rapid_fire", "속사" },
		{ EAugment::FleetFoot, "fleet_foot", "빠른발" },
		{ EAugment::VampireMag, "vampire_mag", "흡혈 탄창" },
	};
	constexpr float OfferTimeout = 45.0f;
	constexpr float HealingInterval = 1.0f;
	constexpr float HealingPerTick = 10.0f;
	constexpr float AmmoSupplyInterval = 2.0f;
	constexpr int32 AmmoSupplyPerTick = 30;
	constexpr int32 JohnWickMagazineBonus = 10;
	constexpr int32 MaxGenjiStacks = 100;

	const FAugmentCard* FindAugment(EAugment Augment)
	{
		for (const FAugmentCard& Card : AvailableCards)
			if (Card.Id == Augment) return &Card;
		return nullptr;
	}

	uint32 AugmentSource(EAugment Augment)
	{
		return EStatSource::AugmentBase + static_cast<uint32>(Augment);
	}

	EEscapeAugment DrawCard(TArray<EEscapeAugment>& Pool)
	{
		static std::mt19937 Random(std::random_device{}());
		const int32 Index = std::uniform_int_distribution<int32>(0, Pool.Num() - 1)(Random);
		const EEscapeAugment Card = Pool[Index];
		Pool.RemoveAt(Index);
		return Card;
	}

	APickupActor* FindPickup(UWorld& World, uint32 UUID)
	{
		for (ULevel* Level : World.GetLevels())
			for (AActor* Actor : Level->GetActors())
				if (Actor && Actor->GetUUID() == UUID)
					return Cast<APickupActor>(Actor);
		return nullptr;
	}
}

const char* GetEscapeAugmentKey(EEscapeAugment Augment)
{
	const FAugmentCard* Card = FindAugment(Augment);
	return Card ? Card->Key : "";
}

const char* GetEscapeAugmentName(EEscapeAugment Augment)
{
	const FAugmentCard* Card = FindAugment(Augment);
	return Card ? Card->Name : "";
}

void ASurvivorCharacter::OnDebugSpawnAugmentPickup()
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || !CanAct()) return;

	// 오버레이를 닫고 바로 상호작용할 수 있도록 조준선 위에 둔다.
	constexpr float PickupScale = 0.3f;
	constexpr float SurfaceGap = 0.4f;
	const FRay Ray{ GetAimOrigin(), GetAimDirection() };
	float Distance = std::min(1.5f, GameTuning::InteractTraceDistance);
	FHitResult Hit;
	if (World->RaycastSingle(Ray, Hit, Distance, ECollisionChannel::Visibility, FCollisionQueryParams(this)))
		Distance = Hit.Distance - SurfaceGap;
	if (Distance <= SurfaceGap) return;

	const FTransform Transform(FQuat::Identity(), Ray.PointAt(Distance), FVector(PickupScale));
	auto* Pickup = Cast<APickupActor>(World->SpawnActorDeferred(APickupActor::StaticClass(), NAME_None, &Transform));
	if (!Pickup) return;
	Pickup->PickupKey = "Augment";
	World->FinishSpawningActor(Pickup);
}

void ASurvivorCharacter::OnDebugGrantAugment(EEscapeAugment Augment)
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !CanAct() || !CanAcquireAugment(Augment)) return;

	AcquireAugment(Augment);
	PublishAugmentOffer(Augment);
}

bool ASurvivorCharacter::CanStartAugmentOffer() const
{
	return !HasAugmentOffer() && std::any_of(std::begin(AvailableCards), std::end(AvailableCards),
		[this](const FAugmentCard& Card) { return CanAcquireAugment(Card.Id); });
}

bool ASurvivorCharacter::CanAcquireAugment(EEscapeAugment Augment) const
{
	const FAugmentCard* Card = FindAugment(Augment);
	if (!Card || HasAugment(Augment)) return false;
	if (!Card->bSoulSync) return true;
	return std::none_of(OwnedAugments.begin(), OwnedAugments.end(), [](EEscapeAugment Owned)
	{
		const FAugmentCard* OwnedCard = FindAugment(Owned);
		return OwnedCard && OwnedCard->bSoulSync;
	});
}

TArray<EEscapeAugment> ASurvivorCharacter::GetAvailableAugments() const
{
	TArray<EEscapeAugment> Pool;
	for (const FAugmentCard& Card : AvailableCards)
	{
		if (CanAcquireAugment(Card.Id) && std::find(AugmentCards.begin(), AugmentCards.end(), Card.Id) == AugmentCards.end())
			Pool.Add(Card.Id);
	}
	return Pool;
}

void ASurvivorCharacter::BeginAugmentOffer(APickupActor& Pickup)
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !CanAct() || !CanStartAugmentOffer() || Pickup.IsTakenBy(this)) return;
	if (Pickup.Type != EPickupType::Augment || Pickup.GetWorld() != GetWorld()) return;

	TArray<EEscapeAugment> Pool = GetAvailableAugments();
	if (Pool.IsEmpty()) return;
	for (EEscapeAugment& Card : AugmentCards)
	{
		if (Pool.IsEmpty()) break;
		Card = DrawCard(Pool);
	}
	AugmentRerollFlags = Pool.IsEmpty() ? 0 : EscapeAugmentRerollAvailable;
	LastAugmentOfferId = LastAugmentOfferId == std::numeric_limits<int32>::max() ? 1 : LastAugmentOfferId + 1;
	AugmentOfferId = LastAugmentOfferId;
	AugmentPickupUUID = Pickup.GetUUID();
	AugmentOfferTimeLeft = OfferTimeout;
	Weapon->SetTrigger(false);
	Weapon->SetAiming(false);
	StopJumping();
	PublishAugmentOffer(EEscapeAugment::None);
}

void ASurvivorCharacter::ServerAugmentAction_Implementation(int32 OfferId, int32 Action, int32 Slot, int32 ExpectedCard)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || !HasAugmentOffer() || OfferId != AugmentOfferId) return;

	const auto Request = static_cast<EEscapeAugmentAction>(Action);
	if (Request == EEscapeAugmentAction::Cancel || GetLifeState() != ELifeState::Alive)
	{
		CloseAugmentOffer();
		return;
	}
	if (Slot < 0 || Slot >= EscapeAugmentOfferSize) return;
	const EEscapeAugment Card = AugmentCards[Slot];
	if (Card == EEscapeAugment::None || static_cast<int32>(Card) != ExpectedCard) return;

	APickupActor* Pickup = FindPickup(*World, AugmentPickupUUID);
	if (!Pickup || Pickup->IsTakenBy(this) ||
		(Pickup->GetActorLocation() - GetAimOrigin()).Size() > GameTuning::InteractTraceDistance + 0.75f)
	{
		CloseAugmentOffer();
		return;
	}

	if (Request == EEscapeAugmentAction::Reroll)
	{
		const int32 SlotFlag = 1 << Slot;
		if (AugmentRerollFlags & SlotFlag) return;
		TArray<EEscapeAugment> Pool = GetAvailableAugments();
		if (Pool.IsEmpty()) return;
		AugmentCards[Slot] = DrawCard(Pool);
		AugmentRerollFlags |= SlotFlag;
		PublishAugmentOffer(EEscapeAugment::None);
		return;
	}

	if (Request != EEscapeAugmentAction::Select || !CanAcquireAugment(Card) || !Pickup->ClaimAugment(*this)) return;
	AcquireAugment(Card);
	CloseAugmentOffer(Card);
}

void ASurvivorCharacter::PublishAugmentOffer(EEscapeAugment Selected, EEscapeAugment Removed)
{
	LastAcquiredAugment = Selected;
	++AugmentRevision;
	if (GetWorld()->IsNetServer() && GetController() && !GetController()->IsLocalController())
	{
		ClientAugmentState(AugmentOfferId, static_cast<int32>(AugmentCards[0]), static_cast<int32>(AugmentCards[1]),
			static_cast<int32>(AugmentCards[2]), AugmentRerollFlags, static_cast<int32>(Selected), static_cast<int32>(Removed));
	}
}

void ASurvivorCharacter::ClientAugmentState_Implementation(int32 OfferId, int32 First, int32 Second, int32 Third,
	int32 RerollFlags, int32 Selected, int32 Removed)
{
	if (!GetWorld() || !GetWorld()->IsNetClient()) return;
	AugmentOfferId = OfferId;
	AugmentCards = { static_cast<EEscapeAugment>(First), static_cast<EEscapeAugment>(Second), static_cast<EEscapeAugment>(Third) };
	AugmentRerollFlags = RerollFlags;
	LastAcquiredAugment = static_cast<EEscapeAugment>(Selected);
	const int32 RemovedIndex = OwnedAugments.Find(static_cast<EEscapeAugment>(Removed));
	if (RemovedIndex != INDEX_NONE) OwnedAugments.RemoveAt(RemovedIndex);
	if (FindAugment(LastAcquiredAugment) && !HasAugment(LastAcquiredAugment))
		OwnedAugments.Add(LastAcquiredAugment);
	++AugmentRevision;
}

void ASurvivorCharacter::CloseAugmentOffer(EEscapeAugment Selected)
{
	if (!HasAugmentOffer()) return;
	AugmentCards = {};
	AugmentOfferId = 0;
	AugmentPickupUUID = 0;
	AugmentRerollFlags = 0;
	AugmentOfferTimeLeft = 0.0f;
	PublishAugmentOffer(Selected);
}

void ASurvivorCharacter::TickAugmentOffer(float DeltaTime)
{
	if (!HasAugmentOffer()) return;
	AugmentOfferTimeLeft -= DeltaTime;
	if (AugmentOfferTimeLeft <= 0.0f) CloseAugmentOffer();
}

void ASurvivorCharacter::TickPeriodicAugments(float DeltaTime)
{
	if (GetLifeState() != ELifeState::Alive) return;
	if (HasAugment(EAugment::HealingFactor))
	{
		HealingFactorElapsed += DeltaTime;
		const float Intervals = std::floor(HealingFactorElapsed / HealingInterval);
		if (Intervals > 0.0f)
		{
			HealingFactorElapsed -= Intervals * HealingInterval;
			Health->Heal(Intervals * HealingPerTick);
		}
	}
	if (HasAugment(EAugment::AmmoSupply))
	{
		AmmoSupplyElapsed += DeltaTime;
		const int32 Intervals = static_cast<int32>(AmmoSupplyElapsed / AmmoSupplyInterval);
		if (Intervals > 0)
		{
			AmmoSupplyElapsed -= Intervals * AmmoSupplyInterval;
			Inventory->AddAmmo(Intervals * AmmoSupplyPerTick);
		}
	}
}

void ASurvivorCharacter::AcquireAugment(EEscapeAugment Augment)
{
	const FAugmentCard* Card = FindAugment(Augment);
	if (!Card) return;
	const float PreviousMaximum = Health->GetMaxHealth();
	OwnedAugments.Add(Augment);
	ApplyAugment(Augment);
	if (Augment == EAugment::HumanShield) Health->Heal(Health->GetMaxHealth() - PreviousMaximum);
	if (Augment == EAugment::Doomguy || Augment == EAugment::JohnWick)
		UpdateWeaponAugments(Inventory->GetCurrent().Id);
	if (Card->GrantedWeapon != EItemId::None)
	{
		const FInventorySlot Dropped = Inventory->Give(MakeFullSlot(Card->GrantedWeapon), false);
		if (!Dropped.IsEmpty())
			APickupActor::SpawnDropped(GetWorld(), GetActorLocation() + FVector(0.0f, 0.6f, 0.0f), Dropped);
	}
}

void ASurvivorCharacter::RestoreAugments(const TArray<int32>& Augments)
{
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	for (int32 Value : Augments)
	{
		const EEscapeAugment Augment = static_cast<EEscapeAugment>(Value);
		if (FindAugment(Augment) && !HasAugment(Augment)) AcquireAugment(Augment);
	}
	++AugmentRevision;
	RestoredAugmentSyncDelay = 1.0f;
}

void ASurvivorCharacter::ApplyAugment(EEscapeAugment Augment)
{
	const uint32 Source = AugmentSource(Augment);
	switch (Augment)
	{
	case EEscapeAugment::SpecialForces:
		Stats->AddModifier(Source, EStat::ReloadSpeed, 0.5f);
		Stats->AddModifier(Source, EStat::Spread, 1.0f);
		break;
	case EEscapeAugment::GlassCannon:
		Stats->AddModifier(Source, EStat::Damage, 1.0f);
		Stats->AddModifier(Source, EStat::DamageTaken, -0.5f);
		break;
	case EAugment::HumanShield:
		Stats->AddModifier(Source, EStat::MaxHealth, 10.0f);
		break;
	case EAugment::Genji:
		if (GenjiStacks > 0)
		{
			const float Bonus = GenjiStacks * 0.01f;
			Stats->AddModifier(Source, EStat::AttackSpeed, Bonus);
			Stats->AddModifier(Source, EStat::MoveSpeed, Bonus);
			Stats->AddModifier(Source, EStat::Damage, Bonus);
		}
		break;
	default:
		break;
	}
}

void ASurvivorCharacter::UpdateWeaponAugments(EItemId Equipped)
{
	if (HasAugment(EAugment::Doomguy))
	{
		const uint32 Source = AugmentSource(EAugment::Doomguy);
		if (Equipped == EItemId::Shotgun)
		{
			Stats->AddModifier(Source, EStat::MoveSpeed, 0.5f);
			Stats->AddModifier(Source, EStat::AttackSpeed, 0.5f);
			Stats->AddModifier(Source, EStat::Damage, 1.0f);
			Stats->AddModifier(Source, EStat::ReloadSpeed, 0.5f);
		}
		else Stats->RemoveSource(Source);
	}
	if (HasAugment(EAugment::JohnWick))
	{
		const uint32 Source = AugmentSource(EAugment::JohnWick);
		if (Equipped == EItemId::Pistol)
		{
			Stats->AddModifier(Source, EStat::MoveSpeed, 0.5f);
			Stats->AddModifier(Source, EStat::AttackSpeed, 0.5f);
			Stats->AddModifier(Source, EStat::Damage, 1.0f);
			Stats->AddModifier(Source, EStat::ReloadSpeed, 0.5f);
		}
		else Stats->RemoveSource(Source);
	}
}

int32 ASurvivorCharacter::GetMagazineCapacity(EItemId Item) const
{
	const int32 Bonus = Item == EItemId::Pistol && HasAugment(EAugment::JohnWick) ? JohnWickMagazineBonus : 0;
	const int32 Capacity = GetItemDef(Item).MagSize + Bonus;
	// 큰 탄알집: 1.5배, 소수점은 올린다 (샷건 8 → 12, 권총 15 → 23)
	return HasAugment(EAugment::BigMagazine) ? (Capacity * 3 + 1) / 2 : Capacity;
}

void ASurvivorCharacter::OnMeleeKills(int32 Count)
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || Count <= 0 ||
		!HasAugment(EAugment::Genji) || GenjiStacks >= MaxGenjiStacks) return;
	GenjiStacks += std::min(Count, MaxGenjiStacks - GenjiStacks);
	ApplyAugment(EAugment::Genji);
}

bool ASurvivorCharacter::CanSelfRevive() const
{
	return Health && Health->IsDowned() && !Health->IsBeingRevived() && HasAugment(EAugment::SelfRevive);
}

void ASurvivorCharacter::UseSelfRevive()
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !CanSelfRevive()) return;
	OwnedAugments.RemoveAt(OwnedAugments.Find(EAugment::SelfRevive));
	Health->Revive();
	PublishAugmentOffer(EAugment::None, EAugment::SelfRevive);
}
