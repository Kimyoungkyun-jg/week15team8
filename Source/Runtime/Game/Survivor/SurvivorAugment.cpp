#include "EnginePCH.h"
#include "Game/Survivor/SurvivorCharacter.h"

#include "Engine/Level.h"
#include "Engine/World.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/World/PickupActor.h"
#include "GameFramework/PlayerController.h"
#include <algorithm>
#include <limits>
#include <random>

namespace
{
	constexpr EEscapeAugment AvailableCards[] = { EEscapeAugment::SpecialForces, EEscapeAugment::GlassCannon };
	constexpr float OfferTimeout = 45.0f;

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
	switch (Augment)
	{
	case EEscapeAugment::SpecialForces: return "special_forces";
	case EEscapeAugment::GlassCannon: return "glass_cannon";
	default: return "";
	}
}

bool ASurvivorCharacter::CanStartAugmentOffer() const
{
	return !HasAugmentOffer() && OwnedAugments.Num() < static_cast<int32>(std::size(AvailableCards));
}

TArray<EEscapeAugment> ASurvivorCharacter::GetAvailableAugments() const
{
	TArray<EEscapeAugment> Pool;
	for (EEscapeAugment Augment : AvailableCards)
	{
		if (!OwnedAugments.Contains(Augment) && std::find(AugmentCards.begin(), AugmentCards.end(), Augment) == AugmentCards.end())
			Pool.Add(Augment);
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

	if (Request != EEscapeAugmentAction::Select || OwnedAugments.Contains(Card) || !Pickup->ClaimAugment(*this)) return;
	OwnedAugments.Add(Card);
	ApplyAugment(Card);
	CloseAugmentOffer(Card);
}

void ASurvivorCharacter::PublishAugmentOffer(EEscapeAugment Selected)
{
	LastAcquiredAugment = Selected;
	++AugmentRevision;
	if (GetWorld()->IsNetServer() && GetController() && !GetController()->IsLocalController())
	{
		ClientAugmentState(AugmentOfferId, static_cast<int32>(AugmentCards[0]), static_cast<int32>(AugmentCards[1]),
			static_cast<int32>(AugmentCards[2]), AugmentRerollFlags, static_cast<int32>(Selected));
	}
}

void ASurvivorCharacter::ClientAugmentState_Implementation(int32 OfferId, int32 First, int32 Second, int32 Third,
	int32 RerollFlags, int32 Selected)
{
	if (!GetWorld() || !GetWorld()->IsNetClient()) return;
	AugmentOfferId = OfferId;
	AugmentCards = { static_cast<EEscapeAugment>(First), static_cast<EEscapeAugment>(Second), static_cast<EEscapeAugment>(Third) };
	AugmentRerollFlags = RerollFlags;
	LastAcquiredAugment = static_cast<EEscapeAugment>(Selected);
	if (LastAcquiredAugment != EEscapeAugment::None && !OwnedAugments.Contains(LastAcquiredAugment))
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

void ASurvivorCharacter::ApplyAugment(EEscapeAugment Augment)
{
	const uint32 Source = EStatSource::AugmentBase + static_cast<uint32>(Augment);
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
	default:
		break;
	}
}
