#pragma once

#include "RoundSession.h"
#include "Components/SkeletalMeshComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "HairStrandsInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "RHI.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

// Additional strands only. The original Hair_S_Messy and its cards remain a
// complete fallback if the accent is unavailable or strands are disabled.
inline void InstallMoriLocks(FRoundSession& Session,USkeletalMeshComponent* Head,bool SoftGlints)
{
    if(!IsHairStrandsBindingEnable()||!IsHairStrandsEnabled(EHairStrandsShaderType::Strands,GMaxRHIShaderPlatform)) return;
    const FString Base=TEXT("/Game/MetaHumans/Daigo/Grooms/Hair_Mori_Locks");
    if(!FPackageName::DoesPackageExist(Base)||!FPackageName::DoesPackageExist(Base+TEXT("_Binding"))) return;
    auto* Asset=LoadObject<UGroomAsset>(nullptr,*(Base+TEXT(".Hair_Mori_Locks")));
    auto* Binding=LoadObject<UGroomBindingAsset>(nullptr,*(Base+TEXT("_Binding.Hair_Mori_Locks_Binding")));
    if(!Asset||!Binding)return;
#if WITH_EDITOR
    // The editor can return a UPackage before the bind buffers are ready.
    // Resolve just this pair once at load time, before testing compatibility.
    FAssetCompilingManager::Get().FinishCompilationForObjects({Asset,Binding});
#endif
    if(Binding->GetGroom()!=Asset||Binding->GetTargetSkeletalMesh()!=Head->GetSkeletalMeshAsset()||
       Asset->GetHairGroupsMaterials().Num()!=2) return;
    if(!UGroomBindingAsset::IsBindingAssetValid(Binding,false,Session.IsCheck)||
       !UGroomBindingAsset::IsCompatible(Asset,Binding,Session.IsCheck)||
       !UGroomBindingAsset::IsCompatible(Head->GetSkeletalMeshAsset(),Binding,Session.IsCheck))return;
    auto* Layer=NewObject<UGroomComponent>(Session.Set);
    Session.Set->AddInstanceComponent(Layer);
    Layer->SetupAttachment(Head);
    Layer->SetMobility(EComponentMobility::Movable);
    Layer->SetCastShadow(true);
    Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Layer->SetCanEverAffectNavigation(false);
    Layer->SimulationSettings.bOverrideSettings=true;
    Layer->SimulationSettings.SolverSettings.bEnableSimulation=false;
    Layer->SetGroomAsset(Asset,Binding,false);
    if(Layer->BindingAsset!=Binding){
        Layer->DestroyComponent();
        return;
    }
    Layer->SetStableRasterization(true);
    Layer->SetVisibility(false);
    Layer->RegisterComponent();
    for(int32 I=0;I<2;++I) {
        const auto& Slot=Asset->GetHairGroupsMaterials()[I];
        auto* Dye=UMaterialInstanceDynamic::Create(Slot.Material.Get(),Layer);
        if(!Dye) continue;
        const bool Silver=Slot.SlotName==FName(TEXT("MoriSilver"));
        Dye->SetScalarParameterValue(TEXT("hairMelanin"),Silver?(SoftGlints?.776f:.715f):.957f);
        Dye->SetScalarParameterValue(TEXT("hairRedness"),.03f);
        Dye->SetScalarParameterValue(TEXT("HairRoughness"),Silver?(SoftGlints?.46f:.61f):.423f);
        Dye->SetScalarParameterValue(TEXT("WhiteAmount"),Silver?(SoftGlints?.14f:.218f):0.f);
        Dye->SetScalarParameterValue(TEXT("MelaninVariationFine"),Silver?.07f:.044f);
        Dye->SetScalarParameterValue(TEXT("MelaninVariationRough"),Silver?.13f:.055f);
        if(SoftGlints){
            // Preserve isolated grey strands without a bright band across the temple.
            Dye->SetScalarParameterValue(TEXT("RoughnessVariation"),.14f);
            Dye->SetScalarParameterValue(TEXT("Spec0"),.33f);
            Dye->SetScalarParameterValue(TEXT("Spec1"),.50f);
        }
        Layer->SetMaterial(I,Dye);
    }
    Session.Faces[0].Hair.Add(Layer);
    if(Session.IsCheck)UE_LOG(LogTideway,Display,TEXT("OMR Mori strand layer bound to Daigo"));
}
