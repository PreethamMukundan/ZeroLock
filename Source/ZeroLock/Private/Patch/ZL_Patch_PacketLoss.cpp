// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_PacketLoss.h"

#include "Animation/ZL_DeadlockAnimSet.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GAS/BaseCharAbilitySystemComponent.h"
#include "GAS/ZL_GameplayTags.h"
#include "Items/ZL_GE_ItemStats.h"
#include "Patch/ZL_Patch_Corruption.h"
#include "Patch/ZL_PatchDebug.h"
#include "TimerManager.h"
#include "ZeroLock/ZeroLockCharacter.h"

UZL_Patch_PacketLoss::UZL_Patch_PacketLoss()
{
	SurfaceMode = EZL_SurfaceTargetMode::Ground;
	MaxPlacementRange = 1600.0f;
	AbilityInputID = EGASAbilityInputID::Secondry_Attack;
	Slot = EGameplayAbilitySlot::AbilitySlot1;
	CooldownTags.AddTag(ZerolockGameplayTagsForBinding::TAG_COOLDOWN_PATCH_PACKETLOSS);
	CooldownDuration = 18.0f;
	AbilityName = TEXT("Packet Loss");
	AbilityDescription = TEXT("Corrupt an area for 5 s. Enemies inside stutter: slowed 25%, about 30% of their shots are dropped, and they gain a Glitched stack every 1.5 s.");
}

float UZL_Patch_PacketLoss::GetPreviewDiscRadius() const
{
	return ZoneRadius.GetValueAtLevel(GetAbilityLevel()) * GetAbilityRangeScale();
}

void UZL_Patch_PacketLoss::PlacementConfirmed(const FHitResult& Hit, const FTransform& Placement, const FGameplayAbilityTargetDataHandle& Data)
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	UZL_DeadlockAnimSet::PlayAbilityMontage(this, CastMontage, CastMontageKey);
	if (Hero && HasAuthority(&CurrentActivationInfo) && Hero->GetMyAbilitySystemComp())
	{
		const FVector Location = Hit.ImpactPoint;
		const int32 Level = GetAbilityLevel();
		const float Duration = FMath::Max(ZoneDuration.GetValueAtLevel(Level), PulseInterval);
		if (ZoneCue.IsSet())
		{
			FZL_KitCue Cue = ZoneCue;
			Cue.Duration = Duration;
			ZLKitCue::Play(Hero->GetMyAbilitySystemComp(), Cue, Location, FRotator::ZeroRotator, GetPreviewDiscRadius());
		}

		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Packet Loss zone: r %.0f for %.1fs"), GetPreviewDiscRadius(), Duration), FColor::Purple, bDrawDebug);
		// The ability ends now; the zone belongs to the hero's timers.
		const int32 NumPulses = FMath::Max(FMath::FloorToInt(Duration / PulseInterval), 1);
		TSharedRef<int32> PulseIndex = MakeShared<int32>(0);
		TSharedRef<FTimerHandle> TimerHandle = MakeShared<FTimerHandle>();
		TWeakObjectPtr<UZL_Patch_PacketLoss> WeakThis(this);
		Hero->GetWorldTimerManager().SetTimer(*TimerHandle, FTimerDelegate::CreateWeakLambda(Hero, [WeakThis, Hero, Location, PulseIndex, NumPulses, TimerHandle]()
		{
			const int32 Index = (*PulseIndex)++;
			if (!WeakThis.IsValid() || Hero->bIsDead || Index >= NumPulses)
			{
				Hero->GetWorldTimerManager().ClearTimer(*TimerHandle);
				return;
			}
			WeakThis->Pulse(Hero, Location, Index);
		}), PulseInterval, true, 0.0f);
	}
	Super::PlacementConfirmed(Hit, Placement, Data);
}

void UZL_Patch_PacketLoss::Pulse(AZeroLockCharacter* Hero, const FVector& Location, int32 PulseIndex)
{
	UBaseCharAbilitySystemComponent* HeroASC = Hero->GetMyAbilitySystemComp();
	if (!HeroASC)
	{
		return;
	}

	const int32 Level = GetAbilityLevel();
	const float Radius = ZoneRadius.GetValueAtLevel(Level) * GetAbilityRangeScale();
	const FVector Origin = Location + FVector(0.0f, 0.0f, 60.0f);
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ZL_Patch_PacketLoss), false, Hero);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_GameTraceChannel1),
		FCollisionShape::MakeSphere(Radius), QueryParams);

	const float Damage = SpiritDamagePerPulse.GetValueAtLevel(Level);
	const float Slow = SlowPercent.GetValueAtLevel(Level);
	const bool bStack = (PulseIndex + 1) % FMath::Max(StackEveryNPulses, 1) == 0;
	TSet<AZeroLockCharacter*> Hit;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AZeroLockCharacter* Villan = Cast<AZeroLockCharacter>(Overlap.GetActor());
		if (!IsValid(Villan) || Villan == Hero || Villan->bIsDead || Hero->IsOnSameTeam(Villan) || Hit.Contains(Villan))
		{
			continue;
		}
		UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
		if (!VillanASC || HeroASC->IsUntouchable(VillanASC))
		{
			continue;
		}
		Hit.Add(Villan);

		if (Damage > 0.0f)
		{
			HeroASC->ApplySpiritDamage(VillanASC, Damage, this);
			if (Villan->bIsDead)
			{
				continue;
			}
		}
		if (DisarmPerPulse > 0.0f)
		{
			ZLItemStatus::Apply(HeroASC, VillanASC, EZL_ItemStatus::Disarm, DisarmPerPulse);
		}
		if (Slow > 0.0f)
		{
			FGameplayEffectContextHandle Context = HeroASC->MakeEffectContext();
			Context.SetAbility(this);
			const FGameplayEffectSpecHandle Spec = HeroASC->MakeOutgoingSpec(UZL_GE_ItemStatsTimed::StaticClass(), 1.0f, Context);
			if (Spec.IsValid())
			{
				FZL_ItemStatValue SlowStat;
				SlowStat.Stat = EZL_ItemStat::MoveSlowPercent;
				SlowStat.Value = -Slow;
				// Just past the next pulse: it doesn't flicker off, and two pulses overlap (stack) only briefly.
				Spec.Data->SetDuration(PulseInterval + 0.03f, true);
				UZL_GE_ItemStats::SetMagnitudes(*Spec.Data, { SlowStat });
				HeroASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, VillanASC);
			}
		}
		if (bStack)
		{
			UZL_Patch_Corruption::AddGlitch(Hero, Villan, 1);
		}
		ZLKitCue::Play(VillanASC, PulseCue, Villan->GetActorLocation(), Villan->GetActorRotation());
	}

	ZLPatchDebug::Sphere(GetWorld(), Origin, Radius, Hit.Num() > 0 ? FColor::Red : FColor::Purple, bDrawDebug, PulseInterval);
	if (Hit.Num() > 0)
	{
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Packet Loss pulse %d: %d enemies (slow %.0f%%, disarm %.2fs%s)"), PulseIndex + 1,
			Hit.Num(), Slow, DisarmPerPulse, bStack ? TEXT(", +1 glitch") : TEXT("")), FColor::Purple, bDrawDebug);
	}
}
