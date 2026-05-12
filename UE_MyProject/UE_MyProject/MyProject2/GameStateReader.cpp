#include "GameStateReader.h"
#include "Blueprint/UserWidget.h"
#include "Components/ProgressBar.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Common/UdpSocketBuilder.h"
#include "Interfaces/IPv4/IPv4Endpoint.h"
#include "IPAddress.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "UObject/UnrealType.h"
#include "UObject/ConstructorHelpers.h"

AGameStateReader::AGameStateReader()
{
    PrimaryActorTick.bCanEverTick = true;
    SyncSocket = nullptr;

    static ConstructorHelpers::FClassFinder<UUserWidget> BaseHealthBarFinder(TEXT("/Game/UI/WBP_UnitHealthBar"));
    if (BaseHealthBarFinder.Succeeded())
    {
        BaseHealthBarClass = BaseHealthBarFinder.Class;
    }
}

void AGameStateReader::BeginPlay()
{
    Super::BeginPlay();
    InitSyncSocket();
    EnsureBaseActorsCached();
}

void AGameStateReader::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ShutdownSyncSocket();
    Super::EndPlay(EndPlayReason);
}

void AGameStateReader::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    SyncUnitsFromFile();
    UpdateUnitVisuals(DeltaTime);
}

float AGameStateReader::ConvertLogicPosToWorldX(float LogicPos) const
{
    return -1600.0f + (LogicPos / 100.0f) * 3200.0f;
}

void AGameStateReader::SyncUnitsFromFile()
{
    if (SyncSocket == nullptr)
    {
        return;
    }

    uint32 PendingDataSize = 0;
    while (SyncSocket->HasPendingData(PendingDataSize))
    {
        TArray<uint8> ReceivedData;
        ReceivedData.SetNumUninitialized(static_cast<int32>(FMath::Min(PendingDataSize, 65507u)));

        int32 BytesRead = 0;
        if (SyncSocket->Recv(ReceivedData.GetData(), ReceivedData.Num(), BytesRead) && BytesRead > 0)
        {
            ReceivedData.SetNum(BytesRead);
            ReceivedData.Add(0);
            FString MessageText = FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(ReceivedData.GetData())));
            MessageText.TrimStartAndEndInline();
            HandleSyncMessage(MessageText);
        }
    }
}

void AGameStateReader::InitSyncSocket()
{
    if (SyncSocket != nullptr)
    {
        return;
    }

    const FIPv4Endpoint Endpoint(FIPv4Address::Any, 40002);
    SyncSocket = FUdpSocketBuilder(TEXT("ServerToUESyncSocket"))
        .AsNonBlocking()
        .AsReusable()
        .BoundToEndpoint(Endpoint)
        .WithReceiveBufferSize(1024 * 1024);
}

void AGameStateReader::ShutdownSyncSocket()
{
    if (SyncSocket != nullptr)
    {
        SyncSocket->Close();
        ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(SyncSocket);
        SyncSocket = nullptr;
    }
}

void AGameStateReader::HandleSyncMessage(const FString& MessageText)
{
    TArray<FString> Params;
    MessageText.ParseIntoArray(Params, TEXT("|"), false);

    if (Params.Num() <= 0)
    {
        return;
    }

    if (Params[0] == TEXT("END"))
    {
        for (const TPair<int32, AActor*>& Pair : SpawnedUnits)
        {
            if (IsValid(Pair.Value))
            {
                Pair.Value->Destroy();
            }
        }

        SpawnedUnits.Empty();
        UnitVisualStates.Empty();
        return;
    }

    if (Params[0] != TEXT("UESTATE") || Params.Num() < 14)
    {
        return;
    }

    int32 LeftBaseHp = FCString::Atoi(*Params[4]);
    int32 RightBaseHp = FCString::Atoi(*Params[5]);
    int32 LeftBaseMaxHp = FCString::Atoi(*Params[6]);
    int32 RightBaseMaxHp = FCString::Atoi(*Params[7]);

    EnsureBaseActorsCached();
    SyncBaseData(LeftBaseHp, RightBaseHp, LeftBaseMaxHp, RightBaseMaxHp);

    TSet<int32> CurrentFrameUnitIds;
    FString UnitsText = Params[13];

    if (UnitsText != TEXT("NONE") && !UnitsText.IsEmpty())
    {
        TArray<FString> UnitRows;
        UnitsText.ParseIntoArray(UnitRows, TEXT(";"), true);

        for (const FString& UnitData : UnitRows)
        {
            TArray<FString> Fields;
            UnitData.ParseIntoArray(Fields, TEXT(","), true);

            if (Fields.Num() < 6)
            {
                continue;
            }

            int32 UnitId = FCString::Atoi(*Fields[0]);
            FString UnitType = Fields[1];
            int32 TeamIndex = FCString::Atoi(*Fields[2]);
            float LogicPos = FCString::Atof(*Fields[3]);
            float Hp = FCString::Atof(*Fields[4]);
            float MaxHp = FCString::Atof(*Fields[5]);

            CurrentFrameUnitIds.Add(UnitId);

            float WorldX = ConvertLogicPosToWorldX(LogicPos);
            float WorldY = 0.0f;
            float WorldZ = 50.0f;

            FVector UnitLocation(WorldX, WorldY, WorldZ);
            FString TeamText = (TeamIndex == 1) ? TEXT("LEFT") : TEXT("RIGHT");

            AActor** FoundActorPtr = SpawnedUnits.Find(UnitId);
            bool bIsNewSpawn = false;

            if (FoundActorPtr == nullptr || *FoundActorPtr == nullptr || !IsValid(*FoundActorPtr))
            {
                if (UnitClass == nullptr)
                {
                    return;
                }

                AActor* SpawnedUnit = GetWorld()->SpawnActor<AActor>(UnitClass, UnitLocation, FRotator::ZeroRotator);

                if (SpawnedUnit == nullptr)
                {
                    continue;
                }

                SpawnedUnits.Add(UnitId, SpawnedUnit);
                FoundActorPtr = SpawnedUnits.Find(UnitId);
                bIsNewSpawn = true;
            }

            AActor* UnitActor = *FoundActorPtr;
            if (!IsValid(UnitActor))
            {
                continue;
            }

            FUnitVisualState& VisualState = UnitVisualStates.FindOrAdd(UnitId);
            VisualState.Actor = UnitActor;
            VisualState.TargetLocation = UnitLocation;

            if (bIsNewSpawn)
            {
                UnitActor->SetActorLocation(UnitLocation);
            }

            ApplyUnitSyncData(UnitActor, UnitType, TeamText, Hp, MaxHp, bIsNewSpawn);
        }
    }

    TArray<int32> NeedRemoveIds;

    for (const TPair<int32, AActor*>& Pair : SpawnedUnits)
    {
        int32 UnitId = Pair.Key;
        AActor* UnitActor = Pair.Value;

        if (!CurrentFrameUnitIds.Contains(UnitId))
        {
            if (IsValid(UnitActor))
            {
                UnitActor->Destroy();
            }

            NeedRemoveIds.Add(UnitId);
        }
    }

    for (int32 UnitId : NeedRemoveIds)
    {
        SpawnedUnits.Remove(UnitId);
        UnitVisualStates.Remove(UnitId);
    }
}

void AGameStateReader::UpdateUnitVisuals(float DeltaTime)
{
    for (TPair<int32, FUnitVisualState>& Pair : UnitVisualStates)
    {
        AActor* UnitActor = Pair.Value.Actor.Get();
        if (!IsValid(UnitActor))
        {
            continue;
        }

        const FVector CurrentLocation = UnitActor->GetActorLocation();
        const FVector NewLocation = FMath::VInterpTo(CurrentLocation, Pair.Value.TargetLocation, DeltaTime, UnitInterpSpeed);
        UnitActor->SetActorLocation(NewLocation);
    }
}

void AGameStateReader::ApplyUnitSyncData(AActor* UnitActor, const FString& UnitType, const FString& TeamText, float Hp, float MaxHp, bool bIsNewSpawn) const
{
    if (!IsValid(UnitActor))
    {
        return;
    }

    SetFloatPropertyByName(UnitActor, TEXT("CurrentHP"), Hp);
    SetFloatPropertyByName(UnitActor, TEXT("MaxHP"), MaxHp);

    struct FApplySyncDataParams
    {
        FString InUnitType;
        FString InTeam;
        float InCurrentHP;
        float InMaxHP;
    };

    FApplySyncDataParams Params;
    Params.InUnitType = UnitType;
    Params.InTeam = TeamText;
    Params.InCurrentHP = Hp;
    Params.InMaxHP = MaxHp;

    if (bIsNewSpawn)
    {
        if (UFunction* InitFunc = UnitActor->FindFunction(TEXT("InitFromSyncData")))
        {
            UnitActor->ProcessEvent(InitFunc, &Params);
        }
    }

    if (UFunction* ApplyFunc = UnitActor->FindFunction(TEXT("ApplySyncData")))
    {
        UnitActor->ProcessEvent(ApplyFunc, &Params);
    }

    SyncHealthBarWidget(UnitActor, Hp, MaxHp);
}

void AGameStateReader::SyncHealthBarWidget(AActor* UnitActor, float Hp, float MaxHp) const
{
    TArray<UWidgetComponent*> WidgetComponents;
    UnitActor->GetComponents<UWidgetComponent>(WidgetComponents);

    for (UWidgetComponent* WidgetComponent : WidgetComponents)
    {
        if (!IsValid(WidgetComponent))
        {
            continue;
        }

        UUserWidget* UserWidget = WidgetComponent->GetUserWidgetObject();
        if (!IsValid(UserWidget))
        {
            continue;
        }

        SetFloatPropertyByName(UserWidget, TEXT("CurrentHP"), Hp);
        SetFloatPropertyByName(UserWidget, TEXT("MaxHP"), MaxHp);

        if (UFunction* UpdateFunc = UserWidget->FindFunction(TEXT("UpdateHealth")))
        {
            UserWidget->ProcessEvent(UpdateFunc, nullptr);
        }

        UProgressBar* ProgressBar = nullptr;
        if (FObjectProperty* ProgressBarProperty = FindFProperty<FObjectProperty>(UserWidget->GetClass(), TEXT("ProgressBar_55")))
        {
            ProgressBar = Cast<UProgressBar>(ProgressBarProperty->GetObjectPropertyValue_InContainer(UserWidget));
        }

        if (IsValid(ProgressBar))
        {
            const float Percent = (MaxHp > 0.0f) ? FMath::Clamp(Hp / MaxHp, 0.0f, 1.0f) : 0.0f;
            ProgressBar->SetPercent(Percent);
        }
    }
}

bool AGameStateReader::SetFloatPropertyByName(UObject* TargetObject, const FName PropertyName, float Value) const
{
    if (!IsValid(TargetObject))
    {
        return false;
    }

    if (FFloatProperty* FloatProperty = FindFProperty<FFloatProperty>(TargetObject->GetClass(), PropertyName))
    {
        FloatProperty->SetPropertyValue_InContainer(TargetObject, Value);
        return true;
    }

    if (FDoubleProperty* DoubleProperty = FindFProperty<FDoubleProperty>(TargetObject->GetClass(), PropertyName))
    {
        DoubleProperty->SetPropertyValue_InContainer(TargetObject, static_cast<double>(Value));
        return true;
    }

    return false;
}

void AGameStateReader::EnsureBaseActorsCached()
{
    if (LeftBaseActor.IsValid() && RightBaseActor.IsValid())
    {
        return;
    }

    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        AStaticMeshActor* StaticMeshActor = *It;
        if (!IsValid(StaticMeshActor))
        {
            continue;
        }

        if (!LeftBaseActor.IsValid() && IsBaseActorWithMaterial(StaticMeshActor, TEXT("M_Base_Blue")))
        {
            LeftBaseActor = StaticMeshActor;
        }

        if (!RightBaseActor.IsValid() && IsBaseActorWithMaterial(StaticMeshActor, TEXT("M_Base_Red")))
        {
            RightBaseActor = StaticMeshActor;
        }
    }
}

void AGameStateReader::SyncBaseData(int32 LeftBaseHp, int32 RightBaseHp, int32 LeftBaseMaxHp, int32 RightBaseMaxHp)
{
    if (LeftBaseActor.IsValid())
    {
        UWidgetComponent* LeftWidgetComponent = FindOrAddHealthBarComponent(LeftBaseActor.Get(), TEXT("LeftBaseHealthBar"));
        if (IsValid(LeftWidgetComponent))
        {
            if (UUserWidget* LeftWidget = LeftWidgetComponent->GetUserWidgetObject())
            {
                SetFloatPropertyByName(LeftWidget, TEXT("CurrentHP"), static_cast<float>(LeftBaseHp));
                SetFloatPropertyByName(LeftWidget, TEXT("MaxHP"), static_cast<float>(LeftBaseMaxHp));
            }
        }

        SyncHealthBarWidget(LeftBaseActor.Get(), static_cast<float>(LeftBaseHp), static_cast<float>(LeftBaseMaxHp));
    }

    if (RightBaseActor.IsValid())
    {
        UWidgetComponent* RightWidgetComponent = FindOrAddHealthBarComponent(RightBaseActor.Get(), TEXT("RightBaseHealthBar"));
        if (IsValid(RightWidgetComponent))
        {
            if (UUserWidget* RightWidget = RightWidgetComponent->GetUserWidgetObject())
            {
                SetFloatPropertyByName(RightWidget, TEXT("CurrentHP"), static_cast<float>(RightBaseHp));
                SetFloatPropertyByName(RightWidget, TEXT("MaxHP"), static_cast<float>(RightBaseMaxHp));
            }
        }

        SyncHealthBarWidget(RightBaseActor.Get(), static_cast<float>(RightBaseHp), static_cast<float>(RightBaseMaxHp));
    }
}

bool AGameStateReader::IsBaseActorWithMaterial(AActor* Actor, const TCHAR* MaterialName) const
{
    const AStaticMeshActor* StaticMeshActor = Cast<AStaticMeshActor>(Actor);
    if (!IsValid(StaticMeshActor))
    {
        return false;
    }

    const UStaticMeshComponent* StaticMeshComponent = StaticMeshActor->GetStaticMeshComponent();
    if (!IsValid(StaticMeshComponent))
    {
        return false;
    }

    const int32 MaterialCount = StaticMeshComponent->GetNumMaterials();
    for (int32 Index = 0; Index < MaterialCount; ++Index)
    {
        const UMaterialInterface* Material = StaticMeshComponent->GetMaterial(Index);
        if (IsValid(Material) && Material->GetName() == MaterialName)
        {
            return true;
        }
    }

    return false;
}

UWidgetComponent* AGameStateReader::FindOrAddHealthBarComponent(AActor* OwnerActor, const FName ComponentName) const
{
    if (!IsValid(OwnerActor))
    {
        return nullptr;
    }

    TArray<UWidgetComponent*> WidgetComponents;
    OwnerActor->GetComponents<UWidgetComponent>(WidgetComponents);

    for (UWidgetComponent* WidgetComponent : WidgetComponents)
    {
        if (IsValid(WidgetComponent) && WidgetComponent->GetFName() == ComponentName)
        {
            return WidgetComponent;
        }
    }

    if (!BaseHealthBarClass)
    {
        return nullptr;
    }

    UWidgetComponent* WidgetComponent = NewObject<UWidgetComponent>(OwnerActor, ComponentName);
    if (!IsValid(WidgetComponent))
    {
        return nullptr;
    }

    WidgetComponent->SetupAttachment(OwnerActor->GetRootComponent());
    WidgetComponent->SetWidgetClass(BaseHealthBarClass);
    WidgetComponent->SetWidgetSpace(EWidgetSpace::Screen);
    WidgetComponent->SetDrawSize(FVector2D(180.0f, 32.0f));
    WidgetComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 220.0f));
    WidgetComponent->RegisterComponent();

    return WidgetComponent;
}
