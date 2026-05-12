#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameStateReader.generated.h"

UCLASS()
class MYPROJECT2_API AGameStateReader : public AActor
{
    GENERATED_BODY()

public:
    AGameStateReader();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
    virtual void Tick(float DeltaTime) override;

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battle Sync")
    TSubclassOf<AActor> UnitClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battle Sync")
    TSubclassOf<class UUserWidget> BaseHealthBarClass;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Battle Sync")
    float UnitInterpSpeed = 28.0f;

private:
    struct FUnitVisualState
    {
        TWeakObjectPtr<AActor> Actor;
        FVector TargetLocation = FVector::ZeroVector;
    };

    TMap<int32, AActor*> SpawnedUnits;
    TMap<int32, FUnitVisualState> UnitVisualStates;
    TWeakObjectPtr<AActor> LeftBaseActor;
    TWeakObjectPtr<AActor> RightBaseActor;
    class FSocket* SyncSocket;

    void SyncUnitsFromFile();
    void InitSyncSocket();
    void ShutdownSyncSocket();
    void HandleSyncMessage(const FString& MessageText);
    void UpdateUnitVisuals(float DeltaTime);

    float ConvertLogicPosToWorldX(float LogicPos) const;

    void ApplyUnitSyncData(AActor* UnitActor, const FString& UnitType, const FString& TeamText, float Hp, float MaxHp, bool bIsNewSpawn) const;
    void SyncHealthBarWidget(AActor* UnitActor, float Hp, float MaxHp) const;
    bool SetFloatPropertyByName(UObject* TargetObject, const FName PropertyName, float Value) const;
    void EnsureBaseActorsCached();
    void SyncBaseData(int32 LeftBaseHp, int32 RightBaseHp, int32 LeftBaseMaxHp, int32 RightBaseMaxHp);
    bool IsBaseActorWithMaterial(AActor* Actor, const TCHAR* MaterialName) const;
    class UWidgetComponent* FindOrAddHealthBarComponent(AActor* OwnerActor, const FName ComponentName) const;
};
