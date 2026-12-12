#pragma once

#include "../FA2sp.h"
#include "../Helpers/FString.h"
#include "../CncVxlRenderText.h"

#include <MFC/ppmfc_cstring.h>

struct VoxelRectangle
{
    int X, Y, W, H;
};

class VoxelDrawer
{
public:
    static void Initalize();
    static void Finalize();
    static bool LoadVPLFile(FString name);
    static bool LoadVXLFile(FString name, bool useDepthBuffer, int shadowIndex = 0);
    static bool LoadHVAFile(FString name);
    static bool GetImageData(unsigned int nFacing, unsigned char*& pBuffer,
        int& width, int& height, int& x, int& y, const int F = 0, const int L = 0, const int H = 0,
        bool Shadow = false, int fireAngle = 0, bool mainBody = true, int slopeIndex = 0);
    static bool GetImageData(unsigned int nFacing, unsigned char*& pBuffer,
        VoxelRectangle& rect, const int F = 0, const int L = 0, const int H = 0,
        bool Shadow = false, int fireAngle = 0, bool mainBody = true, int slopeIndex = 0);
    static bool GetImageAndShadow(unsigned int facing, unsigned char*& image, VoxelRectangle& rect,
        unsigned char*& shadow, VoxelRectangle& shadowRect, bool mainBody, int fireAngle, int slopeIndex);
    static bool IsVPLLoaded();
};
