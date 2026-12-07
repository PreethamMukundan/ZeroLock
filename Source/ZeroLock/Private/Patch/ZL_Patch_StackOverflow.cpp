// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_StackOverflow.h"

#include "Animation/ZL_DeadlockAnimSet.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GAS/BaseCharAbilitySystemComponent.h"
#include "GAS/ZL_GameplayTags.h"
#include "Patch/ZL_Patch_Corruption.h"
#include "Patch/ZL_PatchDebug.h"
#include "ZeroLock/ZeroLockCharacter.h"

UZL_Patch_StackOverflow::UZL_Patch_StackOverflow()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	// Third ability (Patch kit 2026-12-06: Packet Loss, Rollback, Stack Overflow, Blue Screen).
	AbilityInputID = EGASAbilityInputID::Ability_2;
	Slot = EGameplayAbilitySlot::AbilitySlot3;
	CooldownTags.AddTag(ZerolockGameplayTagsForBinding::TAG_COOLDOWN_PATCH_STACKOVERFLOW);
	CooldownDuration = 14.0f;
	AbilityName = TEXT("Stack Overflow");
	AbilityDescription = TEXT("Detonate every Glitched stack on enemies within 10 m: 20 spirit damage plus 30 per stack, and they crash: silenced for 1.5 s.");
}

void UZL_Patch_StackOverflow::FindTargets(AZeroLockCharacter* Hero, int32 Level, float& OutRadius, TArray<AZeroLockCharacter*>& OutTargets) const
{
	OutTargets.Reset();
	OutRadius = Radius.GetValueAtLevel(Level) * GetAbilityRangeScale();
	const UBaseCharAbilitySystemComponent* HeroASC = Hero ? Hero->GetMyAbilitySystemComp() : nullptr;
	UWorld* World = Hero ? Hero->GetWorld() : nullptr;
	if (!HeroASC || !World)
	{
		return;
	}
	const FVector Origin = Hero->GetActorLocation();
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ZL_Patch_StackOverflow), false, Hero);
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_GameTraceChannel1),
		FCollisionShape::MakeSphere(OutRadius), QueryParams);

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AZeroLockCharacter* Villan = Cast<AZeroLockCharacter>(Overlap.GetActor());
		if (!IsValid(Villan) || Villan == Hero || Villan->bIsDead || Hero->IsOnSameTeam(Villan) || OutTargets.Contains(Villan))
		{
			continue;
		}
		// Tags, not GetStacks: the Glitched effect itself only replicates to the victim's owner, its granted tag to
		// everyone. Untouchable is a tag check too (IsUntouchable would send its trigger event from a query).
		const UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
		if (!VillanASC || !VillanASC->HasMatchingGameplayTag(ZerolockGameplayTagsForBinding::TAG_DEBUFFSTACK_GLITCHED)
			|| VillanASC->HasMatchingGameplayTag(ZerolockGameplayTagsForBinding::TAG_UNTOUCHABLE))
		{
			continue;
		}
		FHitResult Block;
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(ZL_Patch_StackOverflowLOS), false, Hero);
		LosParams.AddIgnoredActor(Villan);
		if (World->LineTraceSingleByChannel(Block, Origin, Villan->GetActorLocation(), ECC_WorldStatic, LosParams))
		{
			continue;
		}
		OutTargets.Add(Villan);
	}
}

bool UZL_Patch_StackOverflow::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	AZeroLockCharacter* Hero = ActorInfo ? Cast<AZeroLockCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	float PopRadius = 0.0f;
	TArray<AZeroLockCharacter*> Targets;
	FindTargets(Hero, GetAbilityLevel(Handle, ActorInfo), PopRadius, Targets);
	if (Targets.Num() == 0)
	{
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Stack Overflow: no glitched enemy in sight within %.0f, not cast"), PopRadius), FColor::Silver, bDrawDebug);
		return false;
	}
	return true;
}

void UZL_Patch_StackOverflow::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// Checked again before committing: on the server this is the real check (a client that predicted a target the
	// server doesn't see gets its cast and cooldown rolled back).
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	const int32 Level = GetAbilityLevel();
	float PopRadius = 0.0f;
	TArray<AZeroLockCharacter*> Targets;
	FindTargets(Hero, Level, PopRadius, Targets);
	if (!Hero || Targets.Num() == 0 || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UZL_DeadlockAnimSet::PlayAbilityMontage(this, CastMontage, CastMontageKey);
	UBaseCharAbilitySystemComponent* HeroASC = Hero->GetMyAbilitySystemComp();
	const FVector Origin = Hero->GetActorLocation();
	ZLKitCue::Play(HeroASC, CastCue, Origin, Hero->GetActorRotation(), PopRadius);

	if (HasAuthority(&ActivationInfo) && HeroASC)
	{
		int32 Popped = 0;
		for (AZeroLockCharacter* Villan : Targets)
		{
			UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
			const int32 Stacks = UZL_GE_Patch_Glitched::GetStacks(VillanASC);
			if (!VillanASC || Stacks <= 0 || HeroASC->IsUntouchable(VillanASC))
			{
				continue;
			}
			++Popped;
			const float Damage = BaseDamage.GetValueAtLevel(Level) + DamagePerStack.GetValueAtLevel(Level) * Stacks;
			UZL_GE_Patch_Glitched::Clear(VillanASC);
			ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Stack Overflow popped %s: %d stacks -> %.0f spirit"), *ZLPatchDebug::Name(Villan), Stacks, Damage), FColor::Orange, bDrawDebug);
			ZLPatchDebug::Line(GetWorld(), Origin, Villan->GetActorLocation(), FColor::Orange, bDrawDebug);
			ZLKitCue::Play(VillanASC, PopCue, Villan->GetActorLocation(), (Villan->GetActorLocation() - Origin).GetSafeNormal2D().Rotation(), Stacks * 50.0f);
			HeroASC->ApplySpiritDamage(VillanASC, Damage, this);
			// The pop crashes them: silence + the glitch on their screen (tuned on Patch's Corruption passive).
			UZL_Patch_Corruption::Crash(Hero, Villan);
		}

		ZLPatchDebug::Sphere(GetWorld(), Origin, PopRadius, Popped > 0 ? FColor::Orange : FColor::White, bDrawDebug);
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Stack Overflow: r %.0f, %d popped"), PopRadius, Popped), FColor::Orange, bDrawDebug);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
