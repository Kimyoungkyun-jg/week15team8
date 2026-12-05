#include "EnginePCH.h"
#include "Game/Survivor/SurvivorCharacter.h"

#include "Engine/Level.h"
#include "Engine/World.h"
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
		bool bSoulSync = false;
		EItemId GrantedWeapon = EItemId::None;
	};

	constexpr FAugmentCard AvailableCards[] = {
		{ EAugment::HumanShield, "human_shield" },
		{ EAugment::HealingFactor, "healing_factor" },
		{ EAugment::SpecialForces, "special_forces" },
		{ EAugment::StrongStrong, "strong_strong" },
		{ EAugment::AmmoSupply, "ammo_supply" },
		{ EAugment::DoubleJump, "double_jump" },
		{ EAugment::SelfRevive, "self_revive" },
		{ EAugment::ShotgunSupply, "shotgun_supply", false, EItemId::Shotgun },
		{ EAugment::AssaultRifleSupply, "assault_rifle_supply", false, EItemId::AssaultRifle },
		{ EAugment::SniperRifleSupply, "sniper_rifle_supply", false, EItemId::Sniper },
		{ EAugment::SMGSupply, "smg_supply", false, EItemId::SMG },
		{ EAugment::AndThenThereWereNone, "and_then_there_were_none" },
		{ EAugment::GlassCannon, "glass_cannon" },
		{ EAugment::GlassKnife, "glass_knife" },
		{ EAugment::BetterLuckNextTime, "better_luck_next_time" },
		{ EAugment::Doomguy, "doomguy", true },
		{ EAugment::JohnWick, "john_wick", true },
		{ EAugment::Mercy, "mercy", true },
		{ EAugment::Genji, "genji", true },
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
	return GetItemDef(Item).MagSize + Bonus;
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
