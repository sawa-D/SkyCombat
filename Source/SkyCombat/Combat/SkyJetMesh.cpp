#include "SkyJetMesh.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "MeshDescriptionBuilder.h"
#include "StaticMeshAttributes.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    /** One slice of the body: position along X, half width, half height and centre height (cm). */
    struct FSection
    {
        double X, Width, Height, Z;
    };

    struct FJetBuilder
    {
        FMeshDescription Mesh;
        FMeshDescriptionBuilder Builder;
        FPolygonGroupID Group;

        FJetBuilder()
        {
            FStaticMeshAttributes(Mesh).Register();
            Builder.SetMeshDescription(&Mesh);
            Group = Builder.AppendPolygonGroup(TEXT("Body"));
        }

        /** Flat or smooth triangle; the winding is fixed so that it faces the way its normals point. */
        void Triangle(const FVector (&Points)[3], const FVector (&Normals)[3])
        {
            const FVector Face = (Points[1] - Points[2]) ^ (Points[0] - Points[2]);
            if (Face.IsNearlyZero())
            {
                return;
            }
            const bool bFlip = (Face | (Normals[0] + Normals[1] + Normals[2])) < 0.0;
            FVertexInstanceID Ids[3];
            for (int32 Index = 0; Index < 3; ++Index)
            {
                const FVector Normal = Normals[Index].GetSafeNormal();
                const FVector Tangent = (FMath::Abs(Normal.X) < 0.9 ? FVector::XAxisVector : FVector::YAxisVector).Cross(Normal).GetSafeNormal();
                Ids[Index] = Builder.AppendInstance(Builder.AppendVertex(Points[Index]));
                Builder.SetInstanceTangentSpace(Ids[Index], Normal, Tangent, 1.f);
                Builder.SetInstanceUV(Ids[Index], FVector2D(Points[Index].X, Points[Index].Y) * 0.001);
            }
            Builder.AppendTriangle(Ids[0], Ids[bFlip ? 2 : 1], Ids[bFlip ? 1 : 2], Group);
        }

        void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Normal)
        {
            Triangle({ A, B, C }, { Normal, Normal, Normal });
            Triangle({ A, C, D }, { Normal, Normal, Normal });
        }

        /** Tube through the sections, with oval slices around an axis at Y. */
        void Body(TConstArrayView<FSection> Sections, double Y)
        {
            constexpr int32 Sides = 14;
            for (int32 Slice = 0; Slice + 1 < Sections.Num(); ++Slice)
            {
                for (int32 Side = 0; Side < Sides; ++Side)
                {
                    FVector Points[4], Normals[4];
                    for (int32 Corner = 0; Corner < 4; ++Corner)
                    {
                        const FSection& Section = Sections[Slice + (Corner >= 2 ? 1 : 0)];
                        const double Angle = UE_DOUBLE_TWO_PI * (Side + (Corner == 1 || Corner == 2 ? 1 : 0)) / Sides;
                        const double Sin = FMath::Sin(Angle), Cos = FMath::Cos(Angle);
                        Points[Corner] = FVector(Section.X, Y + Cos * Section.Width, Section.Z + Sin * Section.Height);
                        Normals[Corner] = FVector(0.0, Cos / FMath::Max(Section.Width, 1.0), Sin / FMath::Max(Section.Height, 1.0)).GetSafeNormal();
                    }
                    Triangle({ Points[0], Points[1], Points[2] }, { Normals[0], Normals[1], Normals[2] });
                    Triangle({ Points[0], Points[2], Points[3] }, { Normals[0], Normals[2], Normals[3] });
                }
            }
        }

        /** Flat wing from four corners (root front, tip front, tip back, root back), thick at the root. */
        void Wing(const FVector& RootFront, const FVector& TipFront, const FVector& TipBack, const FVector& RootBack, double Thickness)
        {
            const FVector Up = ((TipFront - RootFront) ^ (RootBack - RootFront)).GetSafeNormal();
            const FVector Root = (RootFront + RootBack) * 0.5 , Tip = (TipFront + TipBack) * 0.5;
            const FVector RootTop = Root + Up * Thickness, RootLow = Root - Up * Thickness;
            const FVector TipTop = Tip + Up * Thickness * 0.3, TipLow = Tip - Up * Thickness * 0.3;
            for (const double Sign : { 1.0, -1.0 })
            {
                const FVector& InnerRidge = Sign > 0.0 ? RootTop : RootLow;
                const FVector& OuterRidge = Sign > 0.0 ? TipTop : TipLow;
                Quad(RootFront, TipFront, OuterRidge, InnerRidge, Up * Sign);
                Quad(InnerRidge, OuterRidge, TipBack, RootBack, Up * Sign);
            }
            Quad(TipFront, TipTop, TipBack, TipLow, Tip - Root);
        }
    };
}

UStaticMesh* SkyJetMesh::Get()
{
    static TStrongObjectPtr<UStaticMesh> Shared;
    if (Shared.IsValid())
    {
        return Shared.Get();
    }

    FJetBuilder Jet;
    // Body, canopy and the two engines.
    Jet.Body({ { 850, 1, 1, -10 }, { 760, 22, 20, -8 }, { 600, 48, 46, 0 }, { 350, 68, 68, 5 }, { 50, 100, 70, 5 }, { -350, 115, 62, 5 }, { -620, 70, 40, 5 }, { -720, 10, 10, 5 } }, 0.0);
    Jet.Body({ { 560, 2, 2, 40 }, { 470, 32, 40, 48 }, { 330, 38, 52, 55 }, { 120, 30, 38, 58 }, { -60, 4, 6, 60 } }, 0.0);
    for (const double Side : { -1.0, 1.0 })
    {
        Jet.Body({ { 260, 42, 48, -20 }, { 0, 55, 58, -18 }, { -500, 58, 56, -10 }, { -700, 50, 50, -8 }, { -800, 40, 40, -8 }, { -790, 30, 30, -8 }, { -700, 1, 1, -8 } }, Side * 78.0);
        // Air intake front.
        Jet.Body({ { 260, 1, 1, -20 }, { 262, 42, 48, -20 } }, Side * 78.0);
        // Main wing, strake, tail wing and slanted fin.
        Jet.Wing(FVector(210, Side * 90, 0), FVector(-230, Side * 560, -6), FVector(-370, Side * 560, -6), FVector(-430, Side * 90, 0), 14.0);
        Jet.Wing(FVector(480, Side * 40, 8), FVector(200, Side * 150, 4), FVector(0, Side * 150, 4), FVector(0, Side * 40, 8), 6.0);
        Jet.Wing(FVector(-520, Side * 110, -6), FVector(-740, Side * 340, -10), FVector(-850, Side * 340, -10), FVector(-790, Side * 110, -6), 8.0);
        Jet.Wing(FVector(-330, Side * 110, 40), FVector(-610, Side * 200, 300), FVector(-730, Side * 200, 300), FVector(-680, Side * 110, 40), 8.0);
    }

    UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), TEXT("SkyJet"), RF_Transient);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Body"), TEXT("Body")));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = false;
    Params.bFastBuild = true;
    Params.bMarkPackageDirty = false;
    Mesh->BuildFromMeshDescriptions({ &Jet.Mesh }, Params);
    Shared.Reset(Mesh);
    return Mesh;
}
