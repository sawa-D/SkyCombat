// Shape of the enemy jet, built from numbers so that the project needs no model file yet.

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace SkyJetMesh
{
    /** Nose along +X, about 16 m long. Shared by all jets; built on first use. */
    SKYCOMBAT_API UStaticMesh* Get();
}
