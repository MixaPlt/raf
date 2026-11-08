#include "RafVehiclePartComponent.h"
#include "RafVehicle.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

URafVehiclePartComponent::URafVehiclePartComponent()
{
	// the vehicle's Parts component updates every part in one place, so parts don't tick themselves
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;

	// replicates health, the on/off state and the state of subclasses
	SetIsReplicatedByDefault(true);

	// no shape of its own: it only groups the part's pieces, and with no body, welding can pass through it later
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
}

FName URafVehiclePartComponent::GetPartId() const
{
	if (!PartId.IsNone())
	{
		return PartId;
	}

	// every copy of an attachment Blueprint has the same component names, so a part in an attachment is named after
	// the component its attachment is mounted on. That attachment exists on every machine, so the name matches too
	const AActor* const Owner = GetOwner();
	const USceneComponent* const OwnerRoot = Owner ? Owner->GetRootComponent() : nullptr;
	const USceneComponent* const Mount = OwnerRoot ? OwnerRoot->GetAttachParent() : nullptr;

	if (Mount && Mount->GetOwner() != Owner)
	{
		return FName(*FString::Printf(TEXT("%s.%s"), *Mount->GetName(), *GetName()));
	}

	return GetFName();
}

void URafVehiclePartComponent::SetIsOn(bool bNewIsOn)
{
	// clients get the state through replication. Actors have authority while they're constructed,
	// so calling this from a constructor sets the starting state
	const AActor* const Owner = GetOwner();
	if ((Owner && !Owner->HasAuthority()) || bIsOn == bNewIsOn)
	{
		return;
	}

	bIsOn = bNewIsOn;
	OnSwitched.Broadcast(bIsOn);
}

void URafVehiclePartComponent::ApplyDamage(float Amount)
{
	// clients get health through replication
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	const float NewHealth = FMath::Clamp(Health - Amount, 0.0f, MaxHealth);
	if (NewHealth == Health)
	{
		return;
	}

	const bool bWasBroken = IsBroken();
	Health = NewHealth;
	OnHealthChanged.Broadcast(Health, MaxHealth);

	if (IsBroken() != bWasBroken)
	{
		UE_LOG(LogRaf, Log, TEXT("Vehicle part '%s' on '%s' %s"),
			*GetPartId().ToString(), *GetNameSafe(Owner), IsBroken() ? TEXT("broke") : TEXT("works again"));
	}
}

ARafVehicle* URafVehiclePartComponent::GetVehicle() const
{
	return Cast<ARafVehicle>(GetAttachmentRootActor());
}

void URafVehiclePartComponent::ResetInputs()
{
	LinkedInputValues.Reset();
}

void URafVehiclePartComponent::AddInputValue(FName Input, float Value)
{
	LinkedInputValues.FindOrAdd(Input) += Value;
}

float URafVehiclePartComponent::GetInputValue(FName Input) const
{
	FRafVehiclePartInputs Inputs;
	GetInputs(Inputs);

	const FRafVehiclePartInput* const Info = Inputs.FindByPredicate([Input](const FRafVehiclePartInput& Each)
	{
		return Each.Name == Input;
	});

	if (!Info)
	{
		return 0.0f;
	}

	const float* const LinkedValue = LinkedInputValues.Find(Input);
	return FMath::Clamp(LinkedValue ? *LinkedValue : Info->DefaultValue, Info->MinValue, Info->MaxValue);
}

void URafVehiclePartComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafVehiclePartComponent, bIsOn);
	DOREPLIFETIME(URafVehiclePartComponent, Health);
}

void URafVehiclePartComponent::InitializeComponent()
{
	Super::InitializeComponent();

	Health = MaxHealth;
}

void URafVehiclePartComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* const Owner = GetOwner();
	if (Owner && Owner->HasAuthority())
	{
		Owner->OnTakePointDamage.AddDynamic(this, &URafVehiclePartComponent::OnOwnerTakePointDamage);
	}
}

void URafVehiclePartComponent::OnRafLoaded_Implementation()
{
	// MaxHealth may have been tuned down since the save
	Health = FMath::Clamp(Health, 0.0f, MaxHealth);

	// the host's own effects follow these, as a client's follow the RepNotifies
	OnSwitched.Broadcast(bIsOn);
	OnHealthChanged.Broadcast(Health, MaxHealth);

	if (IsBroken())
	{
		UE_LOG(LogRaf, Log, TEXT("Vehicle part '%s' on '%s' was saved broken"), *GetPartId().ToString(), *GetNameSafe(GetOwner()));
	}
}

void URafVehiclePartComponent::OnRep_IsOn()
{
	OnSwitched.Broadcast(bIsOn);
}

void URafVehiclePartComponent::OnRep_Health()
{
	OnHealthChanged.Broadcast(Health, MaxHealth);
}

void URafVehiclePartComponent::OnOwnerTakePointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation, UPrimitiveComponent* HitComponent, FName BoneName, FVector ShotFromDirection, const UDamageType* DamageType, AActor* DamageCauser)
{
	// a part's pieces are attached under it, so the first part above the hit component is the one that was hit.
	// Every part of the actor hears the hit, and only that one takes it
	for (USceneComponent* Component = HitComponent; Component; Component = Component->GetAttachParent())
	{
		if (const URafVehiclePartComponent* const Part = Cast<URafVehiclePartComponent>(Component))
		{
			if (Part == this)
			{
				ApplyDamage(Damage);
			}

			return;
		}
	}
}
