// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_Patch_Corruption.h"

#include "Engine/World.h"
#include "Patch/ZL_PatchDebug.h"
#include "GAS/BaseCharAbilitySystemComponent.h"
#include "GAS/ZL_GameplayTags.h"
#include "GAS/ZL_StatusTimerAbility.h"
#include "Items/ZL_GE_ItemStats.h"
#include "ZeroLock/ZeroLockCharacter.h"

UZL_GE_Patch_Glitched::UZL_GE_Patch_Glitched()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(5.0f));
	// The setters are editor-only, and a native effect needs these in game builds too.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackExpirationPolicy = EGameplayEffectStackingExpirationPolicy::ClearEntireStack;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = 20;
}

int32 UZL_GE_Patch_Glitched::GetStacks(const UAbilitySystemComponent* TargetASC)
{
	return TargetASC ? TargetASC->GetGameplayEffectCount(UZL_GE_Patch_Glitched::StaticClass(), nullptr) : 0;
}

void UZL_GE_Patch_Glitched::Clear(UAbilitySystemComponent* TargetASC)
{
	if (TargetASC)
	{
		TargetASC->RemoveActiveGameplayEffectBySourceEffect(UZL_GE_Patch_Glitched::StaticClass(), nullptr);
	}
}

UZL_Patch_Corruption::UZL_Patch_Corruption()
{
	StackTriggers = { EZL_ProcTrigger::BulletHit };
	AbilityName = TEXT("Corruption");
	AbilityDescription = TEXT("Bullets glitch enemies: every Glitched stack deals 5 spirit damage (up to 5 stacks, fading 5 s after the last). Stack Overflow pops them and crashes the enemy.");
}

void UZL_Patch_Corruption::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// Intentionally not calling Super: it waits for weapon hits through an effect; this passive watches damage dealt.
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (UBaseCharAbilitySystemComponent* ASC = Hero ? Hero->GetMyAbilitySystemComp() : nullptr)
	{
		DamageDealtHandle = ASC->OnDamageDealt.AddUObject(this, &UZL_Patch_Corruption::OnDamageDealt);
	}
}

void UZL_Patch_Corruption::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (DamageDealtHandle.IsValid())
	{
		AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
		if (UBaseCharAbilitySystemComponent* ASC = Hero ? Hero->GetMyAbilitySystemComp() : nullptr)
		{
			ASC->OnDamageDealt.Remove(DamageDealtHandle);
		}
		DamageDealtHandle.Reset();
	}
	LastStackTime.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UZL_Patch_Corruption::OnDamageDealt(AZeroLockCharacter* Villan, float Damage, EZL_ProcTrigger Trigger, const UObject* DamageSource)
{
	AZeroLockCharacter* Hero = Cast<AZeroLockCharacter>(GetAvatarActorFromActorInfo());
	if (!Hero || !Hero->HasAuthority() || !IsValid(Villan) || !StackTriggers.Contains(Trigger))
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* Last = LastStackTime.Find(Villan); Last && Now - *Last < StackCooldownPerTarget)
	{
		return;
	}
	LastStackTime.Add(Villan, Now);
	AddGlitchInternal(Hero, Villan, 1, GetAbilityLevel());
}

const UZL_Patch_Corruption* UZL_Patch_Corruption::FindPassive(AZeroLockCharacter* Hero, int32& OutLevel)
{
	// Hero's own passive carries the tuning (BP overrides); without it the class defaults apply.
	OutLevel = 0;
	if (UBaseCharAbilitySystemComponent* HeroASC = Hero ? Hero->GetMyAbilitySystemComp() : nullptr)
	{
		for (const FGameplayAbilitySpec& Spec : HeroASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->IsA<UZL_Patch_Corruption>())
			{
				const UZL_Patch_Corruption* Passive = Cast<UZL_Patch_Corruption>(Spec.GetPrimaryInstance());
				OutLevel = Spec.Level;
				return Passive ? Passive : Cast<UZL_Patch_Corruption>(Spec.Ability);
			}
		}
	}
	return GetDefault<UZL_Patch_Corruption>();
}

int32 UZL_Patch_Corruption::AddGlitch(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Count)
{
	if (!Hero || !Hero->GetMyAbilitySystemComp() || !Hero->HasAuthority())
	{
		return 0;
	}
	int32 Level = 0;
	return FindPassive(Hero, Level)->AddGlitchInternal(Hero, Villan, Count, Level);
}

void UZL_Patch_Corruption::Crash(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan)
{
	if (!Hero || !Hero->GetMyAbilitySystemComp() || !Hero->HasAuthority() || !IsValid(Villan))
	{
		return;
	}
	int32 Level = 0;
	FindPassive(Hero, Level)->CrashInternal(Hero, Villan, Level);
}

void UZL_Patch_Corruption::CrashInternal(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Level) const
{
	UBaseCharAbilitySystemComponent* HeroASC = Hero->GetMyAbilitySystemComp();
	UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
	const float Duration = CrashDuration.GetValueAtLevel(Level);
	if (!VillanASC || Villan->bIsDead || Duration <= 0.0f || HeroASC->IsUntouchable(VillanASC))
	{
		return;
	}
	const FRotator Facing = (Villan->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D().Rotation();
	ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("CRASH %s: silenced %.1fs"), *ZLPatchDebug::Name(Villan), Duration), FColor::Red);
	ZLPatchDebug::Sphere(Hero->GetWorld(), Villan->GetActorLocation(), 90.0f, FColor::Red);
	ZLItemStatus::Apply(HeroASC, VillanASC, EZL_ItemStatus::Silence, Duration);
	UZL_StatusTimerAbility::SendStatusTimer(Hero, VillanASC, ZLItemStatus::GetTag(EZL_ItemStatus::Silence), Duration);
	ZLKitCue::Play(VillanASC, CrashedCue, Villan->GetActorLocation(), Facing);
}

int32 UZL_Patch_Corruption::AddGlitchInternal(AZeroLockCharacter* Hero, AZeroLockCharacter* Villan, int32 Count, int32 Level) const
{
	if (!IsValid(Villan) || Villan == Hero || Villan->bIsDead || Hero->IsOnSameTeam(Villan) || Count <= 0)
	{
		return 0;
	}
	UBaseCharAbilitySystemComponent* HeroASC = Hero->GetMyAbilitySystemComp();
	UBaseCharAbilitySystemComponent* VillanASC = Villan->GetMyAbilitySystemComp();
	if (!HeroASC || !VillanASC || HeroASC->IsUntouchable(VillanASC))
	{
		return 0;
	}
	// Crashed enemies don't stack (the silence tag is the crash; any other silence also blocks stacking, which is fine).
	if (VillanASC->HasMatchingGameplayTag(ZLItemStatus::GetTag(EZL_ItemStatus::Silence)))
	{
		ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Glitch on %s ignored (silenced/crashed)"), *ZLPatchDebug::Name(Villan)), FColor::Silver);
		return UZL_GE_Patch_Glitched::GetStacks(VillanASC);
	}

	const FGameplayEffectSpecHandle Spec = HeroASC->MakeOutgoingSpec(UZL_GE_Patch_Glitched::StaticClass(), 1.0f, HeroASC->MakeEffectContext());
	if (!Spec.IsValid())
	{
		return 0;
	}
	Spec.Data->SetDuration(FMath::Max(GlitchDecayTime, 0.1f), true);
	Spec.Data->DynamicGrantedTags.AddTag(ZerolockGameplayTagsForBinding::TAG_DEBUFFSTACK_GLITCHED);
	// At the cap a new stack only refreshes the fade timer (and deals no damage).
	const int32 Cap = FMath::Max(MaxStacks, 1);
	const int32 Before = UZL_GE_Patch_Glitched::GetStacks(VillanASC);
	HeroASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, VillanASC);
	for (int32 Index = 1; Index < Count && UZL_GE_Patch_Glitched::GetStacks(VillanASC) < Cap; ++Index)
	{
		HeroASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, VillanASC);
	}
	// The GE stack limit is 20; trim back to the cap if the refresh pushed past it.
	const int32 Stacks = FMath::Min(UZL_GE_Patch_Glitched::GetStacks(VillanASC), Cap);
	if (UZL_GE_Patch_Glitched::GetStacks(VillanASC) > Cap)
	{
		VillanASC->RemoveActiveGameplayEffectBySourceEffect(UZL_GE_Patch_Glitched::StaticClass(), nullptr, UZL_GE_Patch_Glitched::GetStacks(VillanASC) - Cap);
	}
	const int32 Added = FMath::Max(Stacks - FMath::Min(Before, Cap), 0);

	const float Damage = StackDamage.GetValueAtLevel(Level) * Added;
	if (Damage > 0.0f)
	{
		HeroASC->ApplySpiritDamage(VillanASC, Damage, this);
	}

	const FRotator Facing = (Villan->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D().Rotation();
	ZLPatchDebug::Msg(Hero, FString::Printf(TEXT("Glitch +%d on %s -> %d/%d, %.0f spirit"), Added, *ZLPatchDebug::Name(Villan),
		Stacks, Cap, Damage));
	ZLPatchDebug::Text(Hero->GetWorld(), Villan->GetActorLocation() + FVector(0, 0, 120), FString::Printf(TEXT("GLITCH %d/%d"), Stacks, Cap), FColor::Magenta, false, 1.0f);
	if (Added > 0)
	{
		ZLKitCue::Play(VillanASC, StackCue, Villan->GetActorLocation(), Facing);
	}
	return Stacks;
}
