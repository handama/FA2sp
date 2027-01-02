#include "../Ext/CLoading/AssetLookup.h"
#include "VoxelDrawer.h"
#include "../Ext/CLoading/Body.h"

void VoxelDrawer::Initalize()
{
    CncImgCreate();
    CncImgSetMaxFacing(32);
}

void VoxelDrawer::Finalize()
{
    CncImgRelease();
}

bool VoxelDrawer::LoadVPLFile(FString name)
{
    bool result = false;
    DWORD dwSize;
    if (auto pBuffer = (unsigned char*)CLoadingExt::GetExtension()->ReadWholeFile(name, &dwSize))
    {
        result = CncImgLoadVPLFile(pBuffer);
        GameDeleteArray(pBuffer, dwSize);
    }
    return result;
}

bool VoxelDrawer::LoadVXLFile(FString name, bool useDepthBuffer, int shadowIndex)
{
    bool result = false;
    DWORD dwSize;
    if (auto pBuffer = (unsigned char*)CLoadingExt::GetExtension()->ReadWholeFile(name, &dwSize))
    {
        if (CncImgIsVXLLoaded())
            CncImgClearCurrentVXL();
        CncImgSetVoxelDepthBuffer(useDepthBuffer);
        CncImgSetVoxelShadowIndex(shadowIndex);
        result = CncImgLoadVXLFile(pBuffer);
        GameDeleteArray(pBuffer, dwSize);
    }
    return result;
}

bool VoxelDrawer::LoadHVAFile(FString name)
{
    bool result = false;
    DWORD dwSize;
    if (auto pBuffer = (unsigned char*)CLoadingExt::GetExtension()->ReadWholeFile(name, &dwSize))
    {
        result = CncImgLoadHVAFile(pBuffer);
        GameDeleteArray(pBuffer, dwSize);
    }
    return result;
}

static bool ReadVoxelFrame(unsigned int nIndex, unsigned char*& pBuffer, int& width,
    int& height, int& x, int& y, bool Shadow)
{
    if (Shadow)
        CncImgGetShadowImageFrame(nIndex, &width, &height, &x, &y);
    else
        CncImgGetImageFrame(nIndex, &width, &height, &x, &y);
    if (width < 0 || height < 0)
        return false;
    if (Shadow)
        return CncImgGetShadowImageData(nIndex, &pBuffer);
    return CncImgGetImageData(nIndex, &pBuffer);
}

bool VoxelDrawer::GetImageData(unsigned int nFacing, unsigned char*& pBuffer, int& width,
    int& height, int& x, int& y, const int F, const int L, const int H, bool Shadow, int fireAngle, bool mainBody, int slopeIndex)
{
    AssetLookup::WorkTimer timer(AssetLookup::Work::Voxel);
    const unsigned int nIndex = ExtConfigs::ExtFacings ? nFacing : nFacing * 4;
    if (!CncImgYRPrepareVXLCache(nIndex, F, L, H, fireAngle, mainBody && !ExtConfigs::InGameDisplay_Shadow_OnGround, slopeIndex))
        return false;
    return ReadVoxelFrame(nIndex, pBuffer, width, height, x, y, Shadow);
}

bool VoxelDrawer::GetImageAndShadow(unsigned int facing, unsigned char*& image, VoxelRectangle& rect,
    unsigned char*& shadow, VoxelRectangle& shadowRect, bool mainBody, int fireAngle, int slopeIndex)
{
    AssetLookup::WorkTimer timer(AssetLookup::Work::Voxel);
    const unsigned int index = ExtConfigs::ExtFacings ? facing : facing * 4;
    const bool vanilla = !ExtConfigs::InGameDisplay_Shadow_OnGround;
    if (!CncImgYRPrepareVXLCache(index, 0, 0, 0, fireAngle, vanilla, slopeIndex) ||
        !ReadVoxelFrame(index, image, rect.W, rect.H, rect.X, rect.Y, false))
        return false;

    // One prepare produces both buffers. Attached parts can request a different
    // projection for their shadow, in which case the second prepare is required.
    if (vanilla && !mainBody && !CncImgYRPrepareVXLCache(index, 0, 0, 0, fireAngle, false, slopeIndex))
        return false;
    return ReadVoxelFrame(index, shadow, shadowRect.W, shadowRect.H, shadowRect.X, shadowRect.Y, true);
}

bool VoxelDrawer::GetImageData(unsigned int nFacing, unsigned char*& pBuffer, VoxelRectangle& rect,
    const int F, const int L, const int H, bool Shadow, int fireAngle, bool mainBody, int slopeIndex)
{
    return GetImageData(nFacing, pBuffer, rect.W, rect.H, rect.X, rect.Y, F, L, H, Shadow, fireAngle, mainBody, slopeIndex);
}

bool VoxelDrawer::IsVPLLoaded()
{
    return CncImgIsVPLLoaded();
}
