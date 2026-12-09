#include "RafGreyboxRoom.h"
#include "RafAirVolumeComponent.h"
#include "RafToggleInteractableComponent.h"
#include "RafToggleMoverComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ARafGreyboxRoom::ARafGreyboxRoom()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeFinder.Object;

	// inside dimensions of the room, as the greybox vehicle's
	constexpr float Length = 1200.0f;
	constexpr float Width = 600.0f;
	constexpr float Height = 360.0f;
	constexpr float Wall = 20.0f;

	// thicker than the walls, so the edge of the rock's bevel along the pocket's walls stays under it
	constexpr float Floor = 40.0f;

	// doorway in the back (-X) wall, the full height of the room
	constexpr float DoorWidth = 200.0f;
	constexpr float DoorThickness = 10.0f;

	const float OuterLength = Length + 2.0f * Wall;
	const float OuterWidth = Width + 2.0f * Wall;
	const float MiddleZ = Floor + Height * 0.5f;

	// floor and roof cover the full footprint; the floor's underside is the origin
	AddPiece(TEXT("Floor"), Cube, FVector(0.0f, 0.0f, Floor * 0.5f), FVector(OuterLength, OuterWidth, Floor));
	AddPiece(TEXT("Roof"), Cube, FVector(0.0f, 0.0f, Floor + Height + Wall * 0.5f), FVector(OuterLength, OuterWidth, Wall));

	// long walls run the full length
	const float SideY = Width * 0.5f + Wall * 0.5f;
	AddPiece(TEXT("LeftWall"), Cube, FVector(0.0f, -SideY, MiddleZ), FVector(OuterLength, Wall, Height));
	AddPiece(TEXT("RightWall"), Cube, FVector(0.0f, SideY, MiddleZ), FVector(OuterLength, Wall, Height));

	// end walls fit between the long walls; the back one leaves the doorway open
	const float EndX = Length * 0.5f + Wall * 0.5f;
	AddPiece(TEXT("FrontWall"), Cube, FVector(EndX, 0.0f, MiddleZ), FVector(Wall, Width, Height));
	const float PillarWidth = (Width - DoorWidth) * 0.5f;
	const float PillarY = DoorWidth * 0.5f + PillarWidth * 0.5f;
	AddPiece(TEXT("BackWallLeft"), Cube, FVector(-EndX, -PillarY, MiddleZ), FVector(Wall, PillarWidth, Height));
	AddPiece(TEXT("BackWallRight"), Cube, FVector(-EndX, PillarY, MiddleZ), FVector(Wall, PillarWidth, Height));

	// the door slides sideways inside the back wall, behind the right part of it
	const float DoorX = -Length * 0.5f + DoorThickness * 0.5f;
	const FVector DoorClosedLocation(DoorX, 0.0f, MiddleZ);
	Door = AddPiece(TEXT("Door"), Cube, DoorClosedLocation, FVector(DoorThickness, DoorWidth, Height));

	// the door is the interactable, and starts closed
	DoorToggle = CreateDefaultSubobject<URafToggleInteractableComponent>(TEXT("DoorToggle"));
	DoorToggle->SetupAttachment(Door);
	DoorToggle->PromptWhenOn = NSLOCTEXT("RafGreyboxRoom", "CloseDoor", "close door");
	DoorToggle->PromptWhenOff = NSLOCTEXT("RafGreyboxRoom", "OpenDoor", "open door");

	DoorMover = CreateDefaultSubobject<URafToggleMoverComponent>(TEXT("DoorMover"));
	FRafToggleMoverPart& DoorPart = DoorMover->Parts.AddDefaulted_GetRef();
	DoorPart.Component = Door->GetFName();
	DoorPart.ClosedLocation = DoorClosedLocation;
	DoorPart.OpenLocation = FVector(DoorX, DoorWidth, MiddleZ);

	// light the room from the ceiling
	InteriorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InteriorLight"));
	InteriorLight->SetupAttachment(Root);
	InteriorLight->SetRelativeLocation(FVector(0.0f, 0.0f, Floor + Height - 50.0f));
	InteriorLight->SetIntensityUnits(ELightUnits::Lumens);
	InteriorLight->SetIntensity(5000.0f);
	InteriorLight->SetAttenuationRadius(1500.0f);
	InteriorLight->SetCastShadows(false);

	// the room holds air: out to the outside of the walls, so the doorway is the water's edge, and from the floor's top to
	// the roof's underside
	AirVolume = CreateDefaultSubobject<URafAirVolumeComponent>(TEXT("AirVolume"));
	AirVolume->SetupAttachment(Root);

	AirVolumeBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AirVolumeBox"));
	AirVolumeBox->SetupAttachment(AirVolume);
	AirVolumeBox->SetMobility(EComponentMobility::Movable);
	AirVolumeBox->SetRelativeLocation(FVector(0.0f, 0.0f, MiddleZ));
	AirVolumeBox->InitBoxExtent(FVector(OuterLength, OuterWidth, Height) * 0.5f);
	AirVolumeBox->SetCollisionProfileName(URafAirVolumeComponent::ShapeCollisionProfile);
	AirVolumeBox->SetGenerateOverlapEvents(false);
	AirVolumeBox->SetCanEverAffectNavigation(false);
}

void ARafGreyboxRoom::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	DoorMover->SnapToState();
}

void ARafGreyboxRoom::BeginPlay()
{
	Super::BeginPlay();

	// DoorMover moves the door on every machine
	DoorToggle->OnToggled.AddDynamic(this, &ARafGreyboxRoom::OnDoorToggled);
}

void ARafGreyboxRoom::OnDoorToggled(bool bIsOpen)
{
	NotifyStateChanged();
}

UStaticMeshComponent* ARafGreyboxRoom::AddPiece(FName Name, UStaticMesh* Cube, const FVector& Center, const FVector& Size)
{
	UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Piece->SetupAttachment(Root);
	Piece->SetStaticMesh(Cube);
	Piece->SetMobility(EComponentMobility::Movable);
	Piece->SetRelativeLocation(Center);

	// the engine cube is 100 cm on each side
	Piece->SetRelativeScale3D(Size / 100.0f);

	// solid to everything, so characters walk on it, drops rest on it, and interaction traces hit it
	Piece->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Piece->SetCanEverAffectNavigation(false);
	Pieces.Add(Piece);
	return Piece;
}
