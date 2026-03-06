#include "GlobalConstants.h"

void GlobalConstants::SetProjectionMatrix(float inAngleX, float inAspect, float inNearZ, float inFarZ) {
    memset(mProjectionMatrix, 0, sizeof(float) * 16);
    float angleInRadius = inAngleX * 3.1415926f / 180.0f;
    float halfAngle = angleInRadius / 2.0f;
    float tanHalfAngle = tanf(halfAngle);

    float R = inNearZ * tanHalfAngle;
    float L = -R;
    float nearPlaneWidth = R - L;
    float nearPlaneHeight = nearPlaneWidth / inAspect;
    float T = nearPlaneHeight / 2.0f;
    float B = -T;

    mProjectionMatrix[0] = 2.0f * inNearZ / nearPlaneWidth;//nearPlaneHeight * inAspect: 2T * inAspect : 2 * inNearZ * tanHalfAngle * inAspect
    mProjectionMatrix[5] = 2.0f * inNearZ / nearPlaneHeight;//2T : 2 * inNearZ * tanHalfAngle
    mProjectionMatrix[10] = inFarZ / (inFarZ - inNearZ);
    mProjectionMatrix[14] = inNearZ * inFarZ / (inNearZ - inFarZ);
    mProjectionMatrix[11] = 1.0f;
}
void GlobalConstants::SetViewMatrix(DirectX::XMMATRIX& inMatrix) {
    DirectX::XMFLOAT4X4 tempMatrix;
    DirectX::XMStoreFloat4x4(&tempMatrix, inMatrix);
    tempMatrix._14 = 0.0f;
    tempMatrix._24 = 0.0f;
    tempMatrix._34 = 0.0f;
    DirectX::XMMATRIX view = DirectX::XMLoadFloat4x4(&tempMatrix);
    DirectX::XMStoreFloat4x4(&tempMatrix, XMMatrixTranspose(view));
    memcpy(mViewMatrix, &tempMatrix, sizeof(mProjectionMatrix));
}
void GlobalConstants::SetModelMatrix(DirectX::XMMATRIX& inMatrix) {
    DirectX::XMFLOAT4X4 tempMatrix;
    DirectX::XMStoreFloat4x4(&tempMatrix, inMatrix);
    DirectX::XMMATRIX view = DirectX::XMLoadFloat4x4(&tempMatrix);
    DirectX::XMStoreFloat4x4(&tempMatrix, XMMatrixTranspose(view));
    memcpy(mModelMatrix, &tempMatrix, sizeof(mProjectionMatrix));
}
void GlobalConstants::SetMisc0(unsigned int x, unsigned int y, unsigned int z, unsigned int w) {
    mMisc0[0] = x;
    mMisc0[1] = y;
    mMisc0[2] = z;
    mMisc0[3] = w;
}

void GlobalConstants::SetCameraPositionWS(float inX, float inY, float inZ, float inW) {
    mCameraPositionWS[0] = inX;
    mCameraPositionWS[1] = inY;
    mCameraPositionWS[2] = inZ;
    mCameraPositionWS[3] = inW;
}
void GlobalConstants::SetCameraViewDirectionWS(float inX, float inY, float inZ, float inW) {
    mViewDirectionWS[0] = inX;
    mViewDirectionWS[1] = inY;
    mViewDirectionWS[2] = inZ;
    mViewDirectionWS[3] = inW;
}
