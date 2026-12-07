// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_BlueScreen.h"

#include "Animation/ZL_DeadlockAnimSet.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GAS/BaseCharAbilitySystemComponent.h"
#include "GAS/ZL_GameplayTags.h"
#include "GAS/ZL_StatusTimerAbility.h"
#include "Items/ZL_GE_ItemStats.h"
#include "Patch/ZL_Patch_Corruption.h"
#include "Patch/ZL_PatchDebug.h"
#include "TimerManager.h"
#include "ZeroLock/ZeroLockCharacter.h"

UZL_Patch_BlueScreen::UZL_Patch_BlueScreen()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	AbilityInputID = EGASAbilityInputID::Ultimate;
	Slot = EGameplayAbilitySlot::UltimateSlot;
	CooldownTags.AddTag(ZerolockGameplayTagsForBinding::TAG_COOLDOWN_PATCH_BLUESCREEN);
	CooldownDuration = 100.0f;
	AbilityName = TEXT("Blue Screen");
	AbilityDescription = TEXT("Crash everything around you: enemies within 8 m freeze on a blue screen for 2 s, then take 80 spirit damage plus 35 per Glitched stack.");
}

void UZL_Patch_BlueScreen::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (!Hero || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UZL_DeadlockAnimSet::PlayAbilityMontage(this, CastMontage, CastMontageKey);
	ZLKitCue::Play(Hero->GetMyAbilitySystemComp(), CastCue, Hero->GetActorLocation(), Hero->GetActorRotation(),
		Radius.GetValueAtLevel(GetAbilityLevel()) * GetAbilityRangeScale());

	if (HasAuthority(&ActivationInfo))
	{
		UAbilityTask_WaitDelay* CrashTask = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(CrashDelay, 0.0f));
		CrashTask->OnFinish.AddDynamic(this, &UZL_Patch_BlueScreen::OnCrashDelayFinished);
		CrashTask->ReadyForActivation();
	}

	UAbilityTask_WaitDelay* EndTask = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(CrashDelay, 0.0f) + 0.05f);
	EndTask->OnFinish.AddDynamic(this, &UZL_Patch_BlueScreen::OnFinished);
	EndTask->ReadyForActivation();
}

void UZL_Patch_BlueScreen::OnCrashDelayFinished()
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (Hero && !Hero->bIsDead)
	{
		Crash(Hero);
	}
}

void UZL_Patch_BlueScreen::Crash(AZeroLockCharacter* Hero)
{
	UBaseCharAbilitySystemComponent* HeroASC = Hero->GetMyAbilitySystemComp();
	if (!HeroASC)
	{
		return;
	}

	const int32 Level = GetAbilityLevel();
	const float CrashRadius = Radius.GetValueAtLevel(Level) * GetAbilityRangeScale();
	const float Duration = FMath::Max(FreezeDuration.GetValueAtLevel(Level), 0.0f);
	const FVector Origin = Hero->GetActorLocation();

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ZL_Patch_BlueScreen), false, Hero);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_GameTraceChannel1),
		FCollisionShape::MakeSphere(CrashRadius), QueryParams);

	TSet<AZeroLockCharacter*> Crashed;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AZeroLockCharacter* Villan = Cast<AZeroLockCharacter>(Overlap.GetActor());
		if (!IsValid(Villan) || Villan == Hero || Villan->bIsDead || Hero->IsOnSameTeam(Villan) || Crashed.Contains(Villan))
		{
			continue;
		}
		UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
		if (!VillanASC || HeroASC->IsUntouchable(VillanASC))
		{
			continue;
		}
		Crashed.Add(Villan);

		const int32 Stacks = UZL_GE_Patch_Glitched::GetStacks(VillanASC);
		UZL_GE_Patch_Glitched::Clear(VillanASC);
		const float Damage = BaseDamage.GetValueAtLevel(Level) + DamagePerStack.GetValueAtLevel(Level) * Stacks;
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Blue Screen %s: stun %.1fs, %d stacks -> %.0f spirit on reboot"),
			*ZLPatchDebug::Name(Villan), Duration, Stacks, Damage), FColor::Blue, bDrawDebug);
		ZLPatchDebug::Text(GetWorld(), Villan->GetActorLocation() + FVector(0, 0, 130), TEXT(":( BLUE SCREEN"), FColor::Blue, bDrawDebug, Duration);

		if (Duration > 0.0f)
		{
			ZLItemStatus::Apply(HeroASC, VillanASC, EZL_ItemStatus::Stun, Duration);
			UZL_StatusTimerAbility::SendStatusTimer(Hero, VillanASC, ZerolockGameplayTagsForBinding::TAG_STATUS_BLUESCREEN, Duration); // HUD bar reads "BlueScreen"
			const FRotator Facing = (Villan->GetActorLocation() - Origin).GetSafeNormal2D().Rotation();
			for (const FZL_KitCue& Source : { CrashCue, ScreenCue })
			{
				if (Source.IsSet())
				{
					FZL_KitCue Cue = Source;
					Cue.Duration = Duration;
					ZLKitCue::Play(VillanASC, Cue, Villan->GetActorLocation(), Facing);
				}
			}
		}

		// The damage lands when the screen comes back (the ability has ended by then: hero timers).
		TWeakObjectPtr<UZL_Patch_BlueScreen> WeakThis(this);
		TWeakObjectPtr<AZeroLockCharacter> WeakVillan(Villan);
		auto Reboot = [WeakThis, Hero, WeakVillan, Damage]()
		{
			AZeroLockCharacter* Target = WeakVillan.Get();
			UBaseCharAbilitySystemComponent* SourceASC = Hero->GetMyAbilitySystemComp();
			if (WeakThis.IsValid() && Target && !Target->bIsDead && SourceASC && Target->GetMyAbilitySystemComp())
			{
				ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Blue Screen reboot %s: %.0f spirit"), *ZLPatchDebug::Name(Target), Damage), FColor::Blue);
				SourceASC->ApplySpiritDamage(Target->GetMyAbilitySystemComp(), Damage, WeakThis.Get());
			}
		};
		if (Duration <= 0.0f)
		{
			Reboot();
		}
		else
		{
			FTimerHandle TimerHandle;
			Hero->GetWorldTimerManager().SetTimer(TimerHandle, FTimerDelegate::CreateWeakLambda(Hero, Reboot), Duration, false);
		}
	}

	ZLPatchDebug::Sphere(GetWorld(), Origin, CrashRadius, Crashed.Num() > 0 ? FColor::Blue : FColor::White, bDrawDebug);
	ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Blue Screen: r %.0f, %d crashed"), CrashRadius, Crashed.Num()), FColor::Blue, bDrawDebug);
}

void UZL_Patch_BlueScreen::OnFinished()
{
	EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, false);
}

void UZL_Patch_BlueScreen::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// The client reaches its end first; replicating it would end the server's instance before the crash.
	if (bReplicateEndAbility && ActorInfo && !ActorInfo->IsNetAuthority())
	{
		bReplicateEndAbility = false;
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
