#pragma once

#include "../common/d3dUtil.h"

struct GlobalConstants
{
    union {
        struct {
            float mProjectionMatrix[16];
            float mViewMatrix[16];
            float mModelMatrix[16];
            unsigned int mMisc0[4];//0xFFFFFFFFu
            float mCameraPositionWS[4];
            float mViewDirectionWS[4];
        };
        float mData[1024];
    };
    void SetProjectionMatrix(float inAngleX, float inAspect, float inNearZ, float inFarZ);
    void SetViewMatrix(DirectX::XMMATRIX& inMatrix);
    void SetModelMatrix(DirectX::XMMATRIX& inMatrix);
    void SetMisc0(unsigned int x, unsigned int y, unsigned int z, unsigned int w);
    void SetCameraPositionWS(float inX, float inY, float inZ, float inW = 0.0f);
    void SetCameraViewDirectionWS(float inX, float inY, float inZ, float inW = 0.0f);
};