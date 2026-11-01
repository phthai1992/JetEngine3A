#include "TestFramework.h"
#include "ForgeGpuBudgetProbe.h"
JET_TEST("Selected GPU reserves and releases the P1 asset pool without submissions") {
    JET_CHECK(RunForgeGpuBudgetProbe()==0);
}
