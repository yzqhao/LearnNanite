
#include "NaniteVisualizationApp.h"

static int sCurrentMipLevelIndex = 9;
static unsigned int mipLevels[] = { 0,1,2,3,4,5,6,7,8,10 };

static D3D12_RESOURCE_BARRIER InitResourceBarrier(
    ID3D12Resource* inResource, D3D12_RESOURCE_STATES inPrevState,
    D3D12_RESOURCE_STATES inNextState)
{
    D3D12_RESOURCE_BARRIER d3d12ResourceBarrier;
    memset(&d3d12ResourceBarrier, 0, sizeof(d3d12ResourceBarrier));
    d3d12ResourceBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    d3d12ResourceBarrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    d3d12ResourceBarrier.Transition.pResource = inResource;
    d3d12ResourceBarrier.Transition.StateBefore = inPrevState;
    d3d12ResourceBarrier.Transition.StateAfter = inNextState;
    d3d12ResourceBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return d3d12ResourceBarrier;
}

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

static std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> GetStaticSamplers()
{
    // Applications usually only need a handful of samplers.  So just define them all up front
    // and keep them available as part of the root signature.  

    const CD3DX12_STATIC_SAMPLER_DESC pointWrap(
        0, // shaderRegister
        D3D12_FILTER_MIN_MAG_MIP_POINT, // filter
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_WRAP); // addressW

    const CD3DX12_STATIC_SAMPLER_DESC pointClamp(
        1, // shaderRegister
        D3D12_FILTER_MIN_MAG_MIP_POINT, // filter
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP); // addressW

    const CD3DX12_STATIC_SAMPLER_DESC linearWrap(
        2, // shaderRegister
        D3D12_FILTER_MIN_MAG_MIP_LINEAR, // filter
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_WRAP); // addressW

    const CD3DX12_STATIC_SAMPLER_DESC linearClamp(
        3, // shaderRegister
        D3D12_FILTER_MIN_MAG_MIP_LINEAR, // filter
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP); // addressW

    const CD3DX12_STATIC_SAMPLER_DESC anisotropicWrap(
        4, // shaderRegister
        D3D12_FILTER_ANISOTROPIC, // filter
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_WRAP,  // addressW
        0.0f,                             // mipLODBias
        8);                               // maxAnisotropy

    const CD3DX12_STATIC_SAMPLER_DESC anisotropicClamp(
        5, // shaderRegister
        D3D12_FILTER_ANISOTROPIC, // filter
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressU
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressV
        D3D12_TEXTURE_ADDRESS_MODE_CLAMP,  // addressW
        0.0f,                              // mipLODBias
        8);                                // maxAnisotropy

    return {
        pointWrap, pointClamp,
        linearWrap, linearClamp,
        anisotropicWrap, anisotropicClamp };
}

//
//NaniteVisualizationApp
//
NaniteVisualizationApp::NaniteVisualizationApp(HINSTANCE hInstance)
	: D3DApp(hInstance)
{
}

NaniteVisualizationApp::~NaniteVisualizationApp()
{
}

bool NaniteVisualizationApp::Initialize()
{
	if (!D3DApp::Initialize())
		return false;

    ThrowIfFailed(mCommandList->Reset(mDirectCmdListAlloc, nullptr));

    mCbvSrvDescriptorSize = md3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    InitScene();
    BuildBuffers();
    BuildDescriptorHeaps();
    BuildConstantBuffers();
	BuildRootSignature();
	BuildShadersAndInputLayout();
	BuildPSO();
    BuildScreenFullGeometry();

	// Execute the initialization commands.
	ThrowIfFailed(mCommandList->Close());
	ID3D12CommandList* cmdsLists[] = { mCommandList };
	mCommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

	// Wait until initialization is complete.
	FlushCommandQueue();


	return true;
}

void NaniteVisualizationApp::InitScene()
{
    DirectX::XMVECTOR mPosition = DirectX::XMVectorSet(330.0f, 330.0f, -330.0f, 1.0f);
    DirectX::XMVECTOR mFocusPoint = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
    DirectX::XMMATRIX viewMatrix = DirectX::XMMatrixTranspose(DirectX::XMMatrixLookAtLH(mPosition, mFocusPoint, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)));

    float viewDirection[] = { -330.0f,-330.0f,330.0f };
    float magnitude = sqrtf(viewDirection[0] * viewDirection[0] + viewDirection[1] * viewDirection[1] + viewDirection[2] * viewDirection[2]);
    viewDirection[0] = viewDirection[0] / magnitude;
    viewDirection[1] = viewDirection[1] / magnitude;
    viewDirection[2] = viewDirection[2] / magnitude;
    //571.576782f
    //float x = viewDirection[0] * 571.576782f;
    //float y = viewDirection[1] * 571.576782f;
    //float z = viewDirection[2] * 571.576782f;
    DirectX::XMMATRIX modelMatrix = DirectX::XMMatrixTranspose(DirectX::XMMatrixRotationX(3.1415926f));
    mGlobalConstants.SetProjectionMatrix(90.0f, float(mClientWidth) / float(mClientHeight), 10.0f, 1000.0f);
    mGlobalConstants.SetViewMatrix(viewMatrix);
    mGlobalConstants.SetModelMatrix(modelMatrix);
    mGlobalConstants.SetMisc0(mipLevels[sCurrentMipLevelIndex], 0, 0, 0);
    float lodScale = (0.5f * mGlobalConstants.mProjectionMatrix[5] * float(mClientHeight)) / 1.0f;
    float lodScaleHW = (0.5f * mGlobalConstants.mProjectionMatrix[5] * float(mClientHeight)) / 32.0f;//CVAR
    mGlobalConstants.SetCameraPositionWS(330.0f, 330.0f, -330.0f, lodScale);
    mGlobalConstants.SetCameraViewDirectionWS(viewDirection[0], viewDirection[1], viewDirection[2], lodScaleHW);
}

void NaniteVisualizationApp::OnMouseDown(WPARAM btnState, int x, int y)
{
	mLastMousePos.x = x;
	mLastMousePos.y = y;

	SetCapture(mhMainWnd);
}

void NaniteVisualizationApp::OnMouseUp(WPARAM btnState, int x, int y)
{
	ReleaseCapture();
}

void NaniteVisualizationApp::OnMouseMove(WPARAM btnState, int x, int y)
{
	if ((btnState & MK_LBUTTON) != 0)
	{
		// Make each pixel correspond to a quarter of a degree.
		float dx = MATH_DEG_TO_RAD(0.25f * static_cast<float>(x - mLastMousePos.x));
		float dy = MATH_DEG_TO_RAD(0.25f * static_cast<float>(y - mLastMousePos.y));

		// Update angles based on input to orbit camera around box.
		mTheta += dx;
		mPhi += dy;

		// Restrict the angle mPhi.
		mPhi = Clamp(mPhi, 0.1f, M_PI - 0.1f);
	}
	else if ((btnState & MK_RBUTTON) != 0)
	{
		// Make each pixel correspond to 0.005 unit in the scene.
		float dx = 0.005f * static_cast<float>(x - mLastMousePos.x);
		float dy = 0.005f * static_cast<float>(y - mLastMousePos.y);

		// Update the camera radius based on input.
		mRadius += dx - dy;

		// Restrict the radius.
		mRadius = Clamp(mRadius, 3.0f, 15.0f);
	}

	mLastMousePos.x = x;
	mLastMousePos.y = y;
}

void NaniteVisualizationApp::OnResize()
{
	D3DApp::OnResize();
}

void NaniteVisualizationApp::OnKeyboardInput(const GameTimer& gt)
{
    const float dt = gt.DeltaTime();
    static const float moveSpeed = 100.0f;

    if (GetAsyncKeyState('W') & 0x8000)
    {
        mGlobalConstants.mCameraPositionWS[0] += mGlobalConstants.mViewDirectionWS[0] * moveSpeed * dt;
        mGlobalConstants.mCameraPositionWS[1] += mGlobalConstants.mViewDirectionWS[1] * moveSpeed * dt;
        mGlobalConstants.mCameraPositionWS[2] += mGlobalConstants.mViewDirectionWS[2] * moveSpeed * dt;
    }
    if (GetAsyncKeyState('S') & 0x8000)
    {
        mGlobalConstants.mCameraPositionWS[0] -= mGlobalConstants.mViewDirectionWS[0] * moveSpeed * dt;
        mGlobalConstants.mCameraPositionWS[1] -= mGlobalConstants.mViewDirectionWS[1] * moveSpeed * dt;
        mGlobalConstants.mCameraPositionWS[2] -= mGlobalConstants.mViewDirectionWS[2] * moveSpeed * dt;
    }
}

void NaniteVisualizationApp::Update(const GameTimer& gt)
{
    OnKeyboardInput(gt);
    mObjectCB->CopyData(0, mGlobalConstants);
}

void NaniteVisualizationApp::ExecuteNodeAndClusterCullPass(int inLevel,
    D3DResource* inWorkArgs, D3DResource* inOutResult, CD3DX12_GPU_DESCRIPTOR_HANDLE outResultHand,
    D3DResource* inOutMainAndPostNodeAndClusterBatches)
{
    D3D12_RESOURCE_BARRIER barriers[2];
    barriers[0] = InitResourceBarrier(inOutMainAndPostNodeAndClusterBatches->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    barriers[1] = InitResourceBarrier(inOutResult->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    mCommandList->ResourceBarrier(_countof(barriers), barriers);

    mCommandList->SetPipelineState(mPSOs["NodeAndClusterCull"]);
    mCommandList->SetComputeRootSignature(mRootSignatures["NodeAndClusterCull"]);

    //mCommandList->SetComputeRootConstantBufferView(0, mGlobalConstantBuffer->mResource->GetGPUVirtualAddress());
    CD3DX12_GPU_DESCRIPTOR_HANDLE hCbvGpuDescriptor = CD3DX12_GPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetGPUDescriptorHandleForHeapStart(), mCbvOffset, mCbvSrvDescriptorSize);
    mCommandList->SetComputeRootDescriptorTable(0, hCbvGpuDescriptor);
    mCommandList->SetComputeRootShaderResourceView(1, mHierarchyBuffer->mResource->GetGPUVirtualAddress());
    mCommandList->SetComputeRootShaderResourceView(2, inWorkArgs->mResource->GetGPUVirtualAddress());
    mCommandList->SetComputeRootDescriptorTable(3, outResultHand);
    mCommandList->SetComputeRootDescriptorTable(4, mGPUViews["QueueStateUAV"]);
    mCommandList->SetComputeRootDescriptorTable(5, mGPUViews["MainAndPostNodeAndClusterBatchesUAV"]);
    
    mCommandList->Dispatch(1, 1, 1);//thread group

    barriers[0] = InitResourceBarrier(inOutMainAndPostNodeAndClusterBatches->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
    barriers[1] = InitResourceBarrier(inOutResult->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
    mCommandList->ResourceBarrier(_countof(barriers), barriers);
}


void NaniteVisualizationApp::Draw(const GameTimer& gt)
{
	// Reuse the memory associated with command recording.
	// We can only reset when the associated command lists have finished execution on the GPU.
	ThrowIfFailed(mDirectCmdListAlloc->Reset());

	// A command list can be reset after it has been added to the command queue via ExecuteCommandList.
	// Reusing the command list reuses memory.
	ThrowIfFailed(mCommandList->Reset(mDirectCmdListAlloc, mPSOs["box"]));

    ID3D12DescriptorHeap* descriptorHeaps[] = { mDescriptorHeap };
    mCommandList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

	{	//RasterClear
        D3D12_RESOURCE_BARRIER barriers[3];
        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[1] = InitResourceBarrier(mWorkArgs[0]->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[2] = InitResourceBarrier(mWorkArgs[1]->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);

        mCommandList->SetPipelineState(mPSOs["RasterClear"]);
        mCommandList->SetComputeRootSignature(mRootSignatures["RasterClear"]);

        mCommandList->SetComputeRootDescriptorTable(0, mGPUViews["VisBuffer64UAV"]);
        mCommandList->SetComputeRootDescriptorTable(1, mGPUViews["QueueStateUAV"]);
        mCommandList->SetComputeRootDescriptorTable(2, mGPUViews["WorkArg0UAV"]);
        mCommandList->SetComputeRootDescriptorTable(3, mGPUViews["WorkArg1UAV"]);

        mCommandList->DiscardResource(mVisBuffer64->mResource, nullptr);
        mCommandList->Dispatch(175, 60, 1);

        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[1] = InitResourceBarrier(mWorkArgs[0]->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[2] = InitResourceBarrier(mWorkArgs[1]->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);
	}

    D3DResource* lastNodeAndClusterCullOutPut = nullptr;
    CD3DX12_GPU_DESCRIPTOR_HANDLE hWorkArg;
    {   //NodeAndClusterCull
        //select lod => clusters
        int inputArgIndex = 0;
        int outArgIndex = 1;
        CD3DX12_GPU_DESCRIPTOR_HANDLE hWorkArgs[2] = { mGPUViews["WorkArg0UAV"], mGPUViews["WorkArg1UAV"] };
        for (int i = 0; i < 4; i++) {
            ExecuteNodeAndClusterCullPass(i, mWorkArgs[inputArgIndex], mWorkArgs[outArgIndex], hWorkArgs[outArgIndex], mMainAndPostNodeAndClusterBatches);
            lastNodeAndClusterCullOutPut = mWorkArgs[outArgIndex];
            hWorkArg = hWorkArgs[outArgIndex];
            inputArgIndex = (inputArgIndex + 1) % 2;
            outArgIndex = (outArgIndex + 1) % 2;
        }
    }

    {
        D3D12_RESOURCE_BARRIER barriers[2];
        barriers[0] = InitResourceBarrier(mVisibleClustersSWHW->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[1] = InitResourceBarrier(lastNodeAndClusterCullOutPut->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);

        mCommandList->SetPipelineState(mPSOs["ClusterPageData"]);
        mCommandList->SetComputeRootSignature(mRootSignatures["ClusterPageData"]);

        CD3DX12_GPU_DESCRIPTOR_HANDLE hCbvGpuDescriptor = CD3DX12_GPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetGPUDescriptorHandleForHeapStart(), mCbvOffset, mCbvSrvDescriptorSize);
        mCommandList->SetComputeRootDescriptorTable(0, hCbvGpuDescriptor);
        mCommandList->SetComputeRootShaderResourceView(1, mMainAndPostNodeAndClusterBatches->mResource->GetGPUVirtualAddress());
        mCommandList->SetComputeRootShaderResourceView(2, mClusterPageData->mResource->GetGPUVirtualAddress());
        mCommandList->SetComputeRootDescriptorTable(3, hWorkArg);
        mCommandList->SetComputeRootDescriptorTable(4, mGPUViews["VisibleClustersSWHWUAV"]);

        mCommandList->Dispatch(1, 1, 1);//thread group

        barriers[0] = InitResourceBarrier(mVisibleClustersSWHW->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[1] = InitResourceBarrier(lastNodeAndClusterCullOutPut->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);
    }

	// Set the viewport and scissor rect.  This needs to be reset whenever the command list is reset.
	mCommandList->RSSetViewports(1, &mScreenViewport);
    mCommandList->RSSetScissorRects(1, &mScissorRect);

    {   //HWRasterize
        D3D12_RESOURCE_BARRIER barriers[1];
        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);

        mCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        mCommandList->SetGraphicsRootSignature(mRootSignatures["HWRasterize"]);
        mCommandList->SetPipelineState(mPSOs["HWRasterize"]);

        CD3DX12_GPU_DESCRIPTOR_HANDLE hCbvGpuDescriptor = CD3DX12_GPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetGPUDescriptorHandleForHeapStart(), mCbvOffset, mCbvSrvDescriptorSize);
        mCommandList->SetGraphicsRootDescriptorTable(0, hCbvGpuDescriptor);
        mCommandList->SetGraphicsRootShaderResourceView(1, mClusterPageData->mResource->GetGPUVirtualAddress());
        mCommandList->SetGraphicsRootShaderResourceView(2, mVisibleClustersSWHW->mResource->GetGPUVirtualAddress());
        mCommandList->SetGraphicsRootDescriptorTable(3, mGPUViews["VisBuffer64UAV"]);
        //128 x 3 = 384
        //mCommandList->DrawInstanced(384, 1, 0, 0);
        mCommandList->ExecuteIndirect(mCommandSignature, 1, lastNodeAndClusterCullOutPut->mResource, 0, nullptr, 0);
        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);
    }

    {
        D3D12_RESOURCE_BARRIER barriers[2];
        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        barriers[1] = InitResourceBarrier(mVisualizeBuffer->mResource, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);

        mCommandList->SetPipelineState(mPSOs["Visualization"]);
        mCommandList->SetComputeRootSignature(mRootSignatures["Visualization"]);

        mCommandList->SetComputeRootDescriptorTable(0, mGPUViews["VisBuffer64SRV"]);
        mCommandList->SetComputeRootDescriptorTable(1, mGPUViews["VisualizeBufferUAV"]);

        mCommandList->Dispatch(175, 60, 1);

        barriers[0] = InitResourceBarrier(mVisBuffer64->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        barriers[1] = InitResourceBarrier(mVisualizeBuffer->mResource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_GENERIC_READ);
        mCommandList->ResourceBarrier(_countof(barriers), barriers);
    }

    // Indicate a state transition on the resource usage.
    mCommandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET));

	// Clear the back buffer and depth buffer.
	mCommandList->ClearRenderTargetView(CurrentBackBufferView(), Math::Color::WHITE.getPtr(), 0, nullptr);
	mCommandList->ClearDepthStencilView(DepthStencilView(), D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

	// Specify the buffers we are going to render to.
	mCommandList->OMSetRenderTargets(1, &CurrentBackBufferView(), true, &DepthStencilView());

    {   // ScreenFull
        mCommandList->SetPipelineState(mPSOs["ScreenFull"]);
        mCommandList->SetGraphicsRootSignature(mRootSignatures["ScreenFull"]);

        mCommandList->IASetVertexBuffers(0, 1, &mScreenFullGeo->VertexBufferView());
        mCommandList->IASetIndexBuffer(&mScreenFullGeo->IndexBufferView());
        mCommandList->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        mCommandList->SetGraphicsRootDescriptorTable(0, mGPUViews["VisualizeBufferSRV"]);

        mCommandList->DrawIndexedInstanced(mScreenFullGeo->IndexCount, 1, 0, 0, 0);
    }

	// Indicate a state transition on the resource usage.
	mCommandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(CurrentBackBuffer(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT));

	// Done recording commands.
	ThrowIfFailed(mCommandList->Close());

	// Add the command list to the queue for execution.
	ID3D12CommandList* cmdsLists[] = { mCommandList };
	mCommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

	ThrowIfFailed(mSwapChain->Present(0, 0));
	mCurrBackBuffer = (mCurrBackBuffer + 1) % SwapChainBufferCount;

	// Wait until frame commands are complete.  This waiting is inefficient and is
	// done for simplicity.  Later we will show how to organize our rendering code
	// so we do not have to wait per frame.
	FlushCommandQueue();
}

// 
// app define
//
void NaniteVisualizationApp::BuildScreenFullGeometry()
{
    mScreenFullGeo = std::make_unique<MeshGeometry>();

    std::vector<float> vertexData = {
        -3.0f, -1.0f, 0.0f, -1.0f, 1.0f,
        1.0f, 3.0f, 0.0f, 1.0f, -1.0f,
        1.0f, -1.0f, 0.0f, 1.0f, 1.0f
    };
    short indexData[3] = {0, 1, 2};

    const UINT vbByteSize = (UINT)vertexData.size() * sizeof(float);
    const UINT ibByteSize = (UINT)3 * sizeof(std::uint16_t);

    ThrowIfFailed(D3DCreateBlob(vbByteSize, &mScreenFullGeo->VertexBufferCPU));
    CopyMemory(mScreenFullGeo->VertexBufferCPU->GetBufferPointer(), vertexData.data(), vbByteSize);

    ThrowIfFailed(D3DCreateBlob(ibByteSize, &mScreenFullGeo->IndexBufferCPU));
    CopyMemory(mScreenFullGeo->IndexBufferCPU->GetBufferPointer(), indexData, ibByteSize);

    mScreenFullGeo->VertexBufferGPU = d3dUtil::CreateDefaultBuffer(md3dDevice,
        mCommandList, vertexData.data(), vbByteSize, mScreenFullGeo->VertexBufferUploader);

    mScreenFullGeo->IndexBufferGPU = d3dUtil::CreateDefaultBuffer(md3dDevice,
        mCommandList, indexData, ibByteSize, mScreenFullGeo->IndexBufferUploader);

    mScreenFullGeo->VertexByteStride = sizeof(float) * 5;
    mScreenFullGeo->VertexBufferByteSize = vbByteSize;
    mScreenFullGeo->IndexFormat = DXGI_FORMAT_R16_UINT;
    mScreenFullGeo->IndexBufferByteSize = ibByteSize;

    mScreenFullGeo->IndexCount = 3;
}

void NaniteVisualizationApp::BuildShadersAndInputLayout()
{
	HRESULT hr = S_OK;

    //mByteCodes["RasterClearCS"] = d3dUtil::CompileShader(L"NaniteVision\\shader\\RasterClear.hlsl", nullptr, "CS", "cs_5_1");
    mDxcByteCodes["RasterClearCS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\RasterClear.hlsl", nullptr, 0, L"CS", L"cs_6_0");
    mDxcByteCodes["NodeAndClusterCullCS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\NodeAndClusterCull.hlsl", nullptr, 0, L"CS", L"cs_6_0");
    mDxcByteCodes["ClusterCullCS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\ClusterCull.hlsl", nullptr, 0, L"CS", L"cs_6_0");

    mDxcByteCodes["HWRasterizeVS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\HWRasterize.hlsl", nullptr, 0, L"MainVS", L"vs_6_6");
    mDxcByteCodes["HWRasterizePS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\HWRasterize.hlsl", nullptr, 0, L"MainPS", L"ps_6_6");

    mDxcByteCodes["VisualizationCS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\Visualization.hlsl", nullptr, 0, L"CS", L"cs_6_0");

    mDxcByteCodes["ScreenFullVS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\ScreenFull.hlsl", nullptr, 0, L"MainVS", L"vs_6_6");
    mDxcByteCodes["ScreenFullPS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\shader\\ScreenFull.hlsl", nullptr, 0, L"MainPS", L"ps_6_6");

	mInputLayout =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
	};

}

void NaniteVisualizationApp::BuildPSO()
{
	{   //RasterClear
        D3D12_COMPUTE_PIPELINE_STATE_DESC computePsoDesc = {};
        computePsoDesc.pRootSignature = mRootSignatures["RasterClear"];
        computePsoDesc.CS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["RasterClearCS"]->GetBufferPointer()),
            mDxcByteCodes["RasterClearCS"]->GetBufferSize()
        };
        computePsoDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(md3dDevice->CreateComputePipelineState(&computePsoDesc, IID_PPV_ARGS(&mPSOs["RasterClear"])));
    }
    {   //NodeAndClusterCull
        D3D12_COMPUTE_PIPELINE_STATE_DESC computePsoDesc = {};
        computePsoDesc.pRootSignature = mRootSignatures["NodeAndClusterCull"];
        computePsoDesc.CS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["NodeAndClusterCullCS"]->GetBufferPointer()),
            mDxcByteCodes["NodeAndClusterCullCS"]->GetBufferSize()
        };
        computePsoDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(md3dDevice->CreateComputePipelineState(&computePsoDesc, IID_PPV_ARGS(&mPSOs["NodeAndClusterCull"])));
    }
    {   //ClusterPageData
        D3D12_COMPUTE_PIPELINE_STATE_DESC computePsoDesc = {};
        computePsoDesc.pRootSignature = mRootSignatures["ClusterPageData"];
        computePsoDesc.CS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["ClusterCullCS"]->GetBufferPointer()),
            mDxcByteCodes["ClusterCullCS"]->GetBufferSize()
        };
        computePsoDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(md3dDevice->CreateComputePipelineState(&computePsoDesc, IID_PPV_ARGS(&mPSOs["ClusterPageData"])));
	}
    {   //HWRasterize
        D3D12_INPUT_LAYOUT_DESC vertexDataLayoutDesc = {};
        vertexDataLayoutDesc.NumElements = 0;
        vertexDataLayoutDesc.pInputElementDescs = nullptr;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc;
        ZeroMemory(&psoDesc, sizeof(D3D12_GRAPHICS_PIPELINE_STATE_DESC));
        psoDesc.InputLayout = vertexDataLayoutDesc;
        psoDesc.pRootSignature = mRootSignatures["HWRasterize"];
        psoDesc.VS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["HWRasterizeVS"]->GetBufferPointer()),
            mDxcByteCodes["HWRasterizeVS"]->GetBufferSize()
        };
        psoDesc.PS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["HWRasterizePS"]->GetBufferPointer()),
            mDxcByteCodes["HWRasterizePS"]->GetBufferSize()
        };
        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.SampleMask = UINT_MAX;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 0;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_UNKNOWN;
        psoDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleDesc.Quality = 0;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;
        psoDesc.RasterizerState.FrontCounterClockwise = true;
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        ThrowIfFailed(md3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&mPSOs["HWRasterize"])));
    }
    {   //Visualization
        D3D12_COMPUTE_PIPELINE_STATE_DESC computePsoDesc = {};
        computePsoDesc.pRootSignature = mRootSignatures["Visualization"];
        computePsoDesc.CS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["VisualizationCS"]->GetBufferPointer()),
            mDxcByteCodes["VisualizationCS"]->GetBufferSize()
        };
        computePsoDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(md3dDevice->CreateComputePipelineState(&computePsoDesc, IID_PPV_ARGS(&mPSOs["Visualization"])));
    }
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc;
        ZeroMemory(&psoDesc, sizeof(D3D12_GRAPHICS_PIPELINE_STATE_DESC));
        psoDesc.InputLayout = { mInputLayout.data(), (uint)mInputLayout.size() };
        psoDesc.pRootSignature = mRootSignatures["ScreenFull"];
        psoDesc.VS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["ScreenFullVS"]->GetBufferPointer()),
            mDxcByteCodes["ScreenFullVS"]->GetBufferSize()
        };
        psoDesc.PS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["ScreenFullPS"]->GetBufferPointer()),
            mDxcByteCodes["ScreenFullPS"]->GetBufferSize()
        };
        psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.SampleMask = UINT_MAX;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = mBackBufferFormat;
        psoDesc.SampleDesc.Count = 1;
        psoDesc.SampleDesc.Quality = 0;
        psoDesc.DSVFormat = mDepthStencilFormat;
        ThrowIfFailed(md3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&mPSOs["ScreenFull"])));
    }
}

void CreateTexture2DUAV(ID3D12Device* pDevice, D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat, int inMipMapLevel)
{
    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
    uavDesc.Format = inFormat;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    uavDesc.Texture2D.MipSlice = inMipMapLevel;
    pDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
}

void CreateTexture2DSRV(ID3D12Device* pDevice, D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat, int inMipMapLevel)
{
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = inFormat;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MostDetailedMip = 0;
    srvDesc.Texture2D.MipLevels = 1;
    pDevice->CreateShaderResourceView(inResource, &srvDesc, inMemory);
}

void CreateRWStructuredBufferUAV(ID3D12Device* pDevice, D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, int inArraySize, int inElementSize, DXGI_FORMAT inFormat = DXGI_FORMAT_UNKNOWN)
{
    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
    uavDesc.Format = inFormat;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_NONE;
    uavDesc.Buffer.NumElements = inArraySize;
    uavDesc.Buffer.StructureByteStride = inElementSize;
    uavDesc.Buffer.FirstElement = 0;
    pDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
}

void CreateRWByteAddressBufferUAV(ID3D12Device* pDevice, D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat)
{
    D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
    uavDesc.Format = inFormat;
    uavDesc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
    uavDesc.Buffer.NumElements = inResource->GetDesc().Width / 4;
    uavDesc.Buffer.StructureByteStride = 0;
    uavDesc.Buffer.FirstElement = 0;
    uavDesc.Buffer.CounterOffsetInBytes = 0;
    pDevice->CreateUnorderedAccessView(inResource, nullptr, &uavDesc, inMemory);
}

void CreateRWByteAddressBufferSRV(ID3D12Device* pDevice, D3D12_CPU_DESCRIPTOR_HANDLE inMemory, ID3D12Resource* inResource, DXGI_FORMAT inFormat)
{
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = inFormat;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    srvDesc.Buffer.NumElements = inResource->GetDesc().Width / 4;
    srvDesc.Buffer.StructureByteStride = 0;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    pDevice->CreateShaderResourceView(inResource, &srvDesc, inMemory);
}

void NaniteVisualizationApp::BuildDescriptorHeaps()
{
    D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
    srvHeapDesc.NumDescriptors = 200;
    srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ThrowIfFailed(md3dDevice->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&mDescriptorHeap)));

	int viewCount = 0;

    CD3DX12_CPU_DESCRIPTOR_HANDLE hCpuDescriptor = CD3DX12_CPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetCPUDescriptorHandleForHeapStart(), viewCount, mCbvSrvDescriptorSize);
    CD3DX12_GPU_DESCRIPTOR_HANDLE hGpuDescriptor = CD3DX12_GPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetGPUDescriptorHandleForHeapStart(), viewCount, mCbvSrvDescriptorSize);
    //md3dDevice->CreateShaderResourceView(mQueueState->mResource, &srvDesc, hCpuDescriptor);
    //md3dDevice->CreateShaderResourceView(mVisBuffer64->mResource, &srvDesc, hCpuDescriptor.Offset(1, mCbvSrvDescriptorSize));
    //md3dDevice->CreateShaderResourceView(mWorkArgs[0]->mResource, &srvDesc, hCpuDescriptor.Offset(1, mCbvSrvDescriptorSize));
    //md3dDevice->CreateShaderResourceView(mWorkArgs[1]->mResource, &srvDesc, hCpuDescriptor.Offset(1, mCbvSrvDescriptorSize));

    D3D12_CPU_DESCRIPTOR_HANDLE descriptorHeapHandle = hCpuDescriptor;
    CreateRWStructuredBufferUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mQueueState->mResource, 1, 8);
    CreateTexture2DUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisBuffer64->mResource, DXGI_FORMAT_R32G32_UINT, 0);
    CreateTexture2DSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisBuffer64->mResource, DXGI_FORMAT_R32G32_UINT, 0);
    CreateRWByteAddressBufferUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mWorkArgs[0]->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mWorkArgs[1]->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mWorkArgs[0]->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mWorkArgs[1]->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mMainAndPostNodeAndClusterBatches->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mMainAndPostNodeAndClusterBatches->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisibleClustersSWHW->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateRWByteAddressBufferSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisibleClustersSWHW->mResource, DXGI_FORMAT_R32_TYPELESS);
    CreateTexture2DUAV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisualizeBuffer->mResource, DXGI_FORMAT_R32G32B32A32_FLOAT, 0);
    CreateTexture2DSRV(md3dDevice, hCpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize), mVisualizeBuffer->mResource, DXGI_FORMAT_R32G32B32A32_FLOAT, 0);

    // Save references to the GPU descriptors. 
    //mGPUViews["QueueStateSRV"] = hGpuDescriptor;
    //mGPUViews["VisBuffer64SRV"] = hGpuDescriptor.Offset(1, mCbvSrvDescriptorSize);
    //mGPUViews["WorkArg0SRV"] = hGpuDescriptor.Offset(1, mCbvSrvDescriptorSize);
    //mGPUViews["WorkArg1SRV"] = hGpuDescriptor.Offset(1, mCbvSrvDescriptorSize);
	viewCount = 0;
    mGPUViews["QueueStateUAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisBuffer64UAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisBuffer64SRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["WorkArg0UAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["WorkArg1UAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["WorkArg0SRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["WorkArg1SRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["MainAndPostNodeAndClusterBatchesUAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["MainAndPostNodeAndClusterBatchesSRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisibleClustersSWHWUAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisibleClustersSWHWSRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisualizeBufferUAV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
    mGPUViews["VisualizeBufferSRV"] = hGpuDescriptor.Offset(viewCount++, mCbvSrvDescriptorSize);
}

void NaniteVisualizationApp::BuildConstantBuffers()
{
    mObjectCB = std::make_unique<UploadBuffer<GlobalConstants>>(md3dDevice, 1, true);

    UINT objCBByteSize = d3dUtil::CalcConstantBufferByteSize(sizeof(GlobalConstants));

    D3D12_GPU_VIRTUAL_ADDRESS cbAddress = mObjectCB->Resource()->GetGPUVirtualAddress();
    // Offset to the ith object constant buffer in the buffer.
    int CBufIndex = 0;
    cbAddress += CBufIndex * objCBByteSize;

    D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc;
    cbvDesc.BufferLocation = cbAddress;
    cbvDesc.SizeInBytes = d3dUtil::CalcConstantBufferByteSize(sizeof(GlobalConstants));

    mCbvOffset = 100;
    CD3DX12_CPU_DESCRIPTOR_HANDLE hCbvCpuDescriptor = CD3DX12_CPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetCPUDescriptorHandleForHeapStart(), mCbvOffset, mCbvSrvDescriptorSize);
    md3dDevice->CreateConstantBufferView(
        &cbvDesc,
        hCbvCpuDescriptor);
}

void NaniteVisualizationApp::BuildRootSignature()
{
    {   //RasterClear
        CD3DX12_DESCRIPTOR_RANGE uavTable0;
        uavTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
        CD3DX12_DESCRIPTOR_RANGE uavTable1;
        uavTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1);
        CD3DX12_DESCRIPTOR_RANGE uavTable2;
        uavTable2.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 2);
        CD3DX12_DESCRIPTOR_RANGE uavTable3;
        uavTable3.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 3);

        CD3DX12_ROOT_PARAMETER slotRootParameter[4];
        slotRootParameter[0].InitAsDescriptorTable(1, &uavTable0);
        slotRootParameter[1].InitAsDescriptorTable(1, &uavTable1);
        slotRootParameter[2].InitAsDescriptorTable(1, &uavTable2);
        slotRootParameter[3].InitAsDescriptorTable(1, &uavTable3);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(4, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
        ID3DBlob* serializedRootSig = nullptr;
        ID3DBlob* errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            &serializedRootSig, &errorBlob);

        if (errorBlob != nullptr)
        {
            ::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(md3dDevice->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&mRootSignatures["RasterClear"])));
    }
    {   //NodeAndClusterCull
        CD3DX12_DESCRIPTOR_RANGE uavTable0;
        uavTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
        CD3DX12_DESCRIPTOR_RANGE uavTable1;
        uavTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1);
        CD3DX12_DESCRIPTOR_RANGE uavTable2;
        uavTable2.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 2);

        CD3DX12_DESCRIPTOR_RANGE srvTable0;
        srvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
        CD3DX12_DESCRIPTOR_RANGE srvTable1;
        srvTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);

        CD3DX12_DESCRIPTOR_RANGE cbvTable0;
        cbvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[6];
        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable0);
        slotRootParameter[1].InitAsShaderResourceView(0);
        slotRootParameter[2].InitAsShaderResourceView(1);
        //slotRootParameter[1].InitAsDescriptorTable(1, &srvTable0);
        //slotRootParameter[2].InitAsDescriptorTable(1, &srvTable1);
        slotRootParameter[3].InitAsDescriptorTable(1, &uavTable0);
        slotRootParameter[4].InitAsDescriptorTable(1, &uavTable1);
        slotRootParameter[5].InitAsDescriptorTable(1, &uavTable2);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(6, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
        ID3DBlob* serializedRootSig = nullptr;
        ID3DBlob* errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            &serializedRootSig, &errorBlob);

        if (errorBlob != nullptr)
        {
            ::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(md3dDevice->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&mRootSignatures["NodeAndClusterCull"])));
    }

    {   //ClusterPageData
        CD3DX12_DESCRIPTOR_RANGE uavTable0;
        uavTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
        CD3DX12_DESCRIPTOR_RANGE uavTable1;
        uavTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1);

        CD3DX12_DESCRIPTOR_RANGE cbvTable0;
        cbvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[5];
        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable0);
        slotRootParameter[1].InitAsShaderResourceView(0);
        slotRootParameter[2].InitAsShaderResourceView(1);
        slotRootParameter[3].InitAsDescriptorTable(1, &uavTable0);
        slotRootParameter[4].InitAsDescriptorTable(1, &uavTable1);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(5, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
        ID3DBlob* serializedRootSig = nullptr;
        ID3DBlob* errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            &serializedRootSig, &errorBlob);

        if (errorBlob != nullptr)
        {
            ::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(md3dDevice->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&mRootSignatures["ClusterPageData"])));
    }
	{
		// Root parameter can be a table, root descriptor or root constants.
		CD3DX12_ROOT_PARAMETER slotRootParameter[4];

		// Create a single descriptor table of CBVs.
		CD3DX12_DESCRIPTOR_RANGE cbvTable;
        cbvTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);

        CD3DX12_DESCRIPTOR_RANGE uavTable0;
        uavTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);

        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable);
        slotRootParameter[1].InitAsShaderResourceView(0);
        slotRootParameter[2].InitAsShaderResourceView(1);
        slotRootParameter[3].InitAsDescriptorTable(1, &uavTable0);

		// A root signature is an array of root parameters.
		CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(4, slotRootParameter, 0, nullptr,
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

		// create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
		ID3DBlob* serializedRootSig = nullptr;
		ID3DBlob* errorBlob = nullptr;
		HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
			&serializedRootSig, &errorBlob);

		if (errorBlob != nullptr)
		{
			::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
		}
		ThrowIfFailed(hr);

		ThrowIfFailed(md3dDevice->CreateRootSignature(
			0,
			serializedRootSig->GetBufferPointer(),
			serializedRootSig->GetBufferSize(),
			IID_PPV_ARGS(&mRootSignatures["HWRasterize"])));
	}
    {   //mCommandSignature
        D3D12_INDIRECT_ARGUMENT_DESC argumentDesc[1] = {};
        argumentDesc[0].Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;

        D3D12_COMMAND_SIGNATURE_DESC commandSignatureDesc = {};
        commandSignatureDesc.pArgumentDescs = argumentDesc;
        commandSignatureDesc.NumArgumentDescs = _countof(argumentDesc);
        commandSignatureDesc.ByteStride = sizeof(unsigned int) * 4;

        md3dDevice->CreateCommandSignature(&commandSignatureDesc, nullptr, IID_PPV_ARGS(&mCommandSignature));
    }
    {   //Visualization
        CD3DX12_DESCRIPTOR_RANGE uavTable0;
        uavTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);

        CD3DX12_DESCRIPTOR_RANGE srvTable0;
        srvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[2];
        slotRootParameter[0].InitAsDescriptorTable(1, &srvTable0);
        slotRootParameter[1].InitAsDescriptorTable(1, &uavTable0);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(2, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
        ID3DBlob* serializedRootSig = nullptr;
        ID3DBlob* errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            &serializedRootSig, &errorBlob);

        if (errorBlob != nullptr)
        {
            ::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(md3dDevice->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&mRootSignatures["Visualization"])));
    }
    {
        CD3DX12_ROOT_PARAMETER slotRootParameter[1];

        CD3DX12_DESCRIPTOR_RANGE texTable;
        texTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        slotRootParameter[0].InitAsDescriptorTable(1, &texTable, D3D12_SHADER_VISIBILITY_PIXEL);

        // A root signature is an array of root parameters.
        auto staticSamplers = GetStaticSamplers();
        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(1, slotRootParameter, staticSamplers.size(), staticSamplers.data(),
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // create a root signature with a single slot which points to a descriptor range consisting of a single constant buffer
        ID3DBlob* serializedRootSig = nullptr;
        ID3DBlob* errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            &serializedRootSig, &errorBlob);

        if (errorBlob != nullptr)
        {
            ::OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(md3dDevice->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&mRootSignatures["ScreenFull"])));
    }
}

static D3DResource* InitBufferResource(ID3D12Device* pDevice, UINT64 inBufferSize, UINT64 inAlignment=0llu, D3D12_RESOURCE_STATES inInitialState=D3D12_RESOURCE_STATE_COMMON)
{
    D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
    d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
    D3D12_RESOURCE_DESC d3d12ResourceDesc = {};
    d3d12ResourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d3d12ResourceDesc.Alignment = inAlignment;
    d3d12ResourceDesc.Width = inBufferSize;
    d3d12ResourceDesc.Height = 1;
    d3d12ResourceDesc.DepthOrArraySize = 1;
    d3d12ResourceDesc.MipLevels = 1;
    d3d12ResourceDesc.Format = DXGI_FORMAT_UNKNOWN;
    d3d12ResourceDesc.SampleDesc.Count = 1;
    d3d12ResourceDesc.SampleDesc.Quality = 0;
    d3d12ResourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    ID3D12Resource* bufferObject = nullptr;
    HRESULT hResult = pDevice->CreateCommittedResource(
        &d3dHeapProperties,
        D3D12_HEAP_FLAG_NONE,
        &d3d12ResourceDesc,
        inInitialState,
        nullptr,
        IID_PPV_ARGS(&bufferObject)
    );
    D3DResource* resource = new D3DResource(inInitialState);
    resource->mResource = bufferObject;
    return resource;
}

static void UploadDataToGPUBuffer(ID3D12Device* pDevice, ID3D12GraphicsCommandList* commandList, D3DResource* inTargetGPUBuffer, const unsigned char* inData, size_t inDataSize)
{
    D3D12_RESOURCE_DESC d3d12ResourceDesc = inTargetGPUBuffer->mResource->GetDesc();
    d3d12ResourceDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
    UINT64 memorySizeUsed = 0;
    UINT64 rowSizeInBytes = 0;
    UINT rowUsed = 0;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT subresourceFootprint;
    pDevice->GetCopyableFootprints(&d3d12ResourceDesc, 0, 1, 0, &subresourceFootprint, &rowUsed, &rowSizeInBytes, &memorySizeUsed);
    // 3 x 4 x 4 = 48bytes,32bytes,24bytes + 24bytes
    ID3D12Resource* tempBufferObject = nullptr;
    D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
    d3dHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;
    pDevice->CreateCommittedResource(
        &d3dHeapProperties,
        D3D12_HEAP_FLAG_NONE,
        &d3d12ResourceDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&tempBufferObject)
    );
    BYTE* pData;
    tempBufferObject->Map(0, nullptr, reinterpret_cast<void**>(&pData));
    BYTE* pDstTempBuffer = reinterpret_cast<BYTE*>(pData + subresourceFootprint.Offset);
    const BYTE* pSrcData = reinterpret_cast<const BYTE*>(inData);
    size_t dataToCopy = rowSizeInBytes > inDataSize ? inDataSize : rowSizeInBytes;
    for (UINT i = 0; i < rowUsed; i++) {
        memcpy(pDstTempBuffer + subresourceFootprint.Footprint.RowPitch * i, pSrcData + rowSizeInBytes * i, dataToCopy);
    }
    tempBufferObject->Unmap(0, nullptr);
    D3D12_RESOURCE_BARRIER barrier = InitResourceBarrier(inTargetGPUBuffer->mResource, inTargetGPUBuffer->mState, D3D12_RESOURCE_STATE_COPY_DEST);
    commandList->ResourceBarrier(1, &barrier);
    commandList->CopyBufferRegion(inTargetGPUBuffer->mResource, 0, tempBufferObject, 0, subresourceFootprint.Footprint.Width);
    barrier = InitResourceBarrier(inTargetGPUBuffer->mResource, D3D12_RESOURCE_STATE_COPY_DEST, inTargetGPUBuffer->mState);
    commandList->ResourceBarrier(1, &barrier);
}

void NaniteVisualizationApp::BuildBuffers()
{
    #define _4MB 4194304
	{
        mQueueState = InitBufferResource(md3dDevice, 8);
        mQueueState->mResource->SetName(L"Nanite.QueueState");
	}
    {
        mWorkArgs[0] = InitBufferResource(md3dDevice, _4MB);
        mWorkArgs[0]->mResource->SetName(L"sWorkArgs[0]");
        mWorkArgs[1] = InitBufferResource(md3dDevice, _4MB);
        mWorkArgs[1]->mResource->SetName(L"sWorkArgs[1]");
	}
	{	//mVisBuffer64
        D3D12_RESOURCE_DESC resourceDesc = {};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Alignment = 65536;
        resourceDesc.Width = mClientWidth;
        resourceDesc.Height = mClientHeight;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = DXGI_FORMAT_R32G32_UINT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.SampleDesc.Quality = 0;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        ID3D12Resource* resource;
        HRESULT hResult = md3dDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &resourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&resource)
        );
        resource->SetName(L"Nanite.VisBuffer64");
        mVisBuffer64 = new D3DResource(D3D12_RESOURCE_STATE_GENERIC_READ);
        mVisBuffer64->mResource = resource;
    }
    {	//mHierarchyBuffer
        /*
        D3DResource* resourceWrapper = InitBufferResource(md3dDevice, _4MB);
        resourceWrapper->mResource->SetName(L"Nanite.HierarchyBuffer");
        size_t fileSize = 0;
        unsigned char* fileContent = d3dUtil::LoadFileContent("Res/Data/mitsuba.bvh", fileSize);
        //upload data to gpu
        UploadDataToGPUBuffer(md3dDevice, mCommandList, resourceWrapper, fileContent, fileSize);
        delete[] fileContent;
        mHierarchyBuffer = resourceWrapper;*/
        size_t fileSize = 0;
        unsigned char* fileContent = d3dUtil::LoadFileContent("Res/mitsuba.bvh", fileSize);
        D3DResource* resource = new D3DResource(D3D12_RESOURCE_STATE_COMMON);
        ID3D12Resource* uploadBuffer = nullptr;
        mHierarchyBuffer = new D3DResource(D3D12_RESOURCE_STATE_COMMON);
        mHierarchyBuffer->mResource = d3dUtil::CreateDefaultBuffer(
            md3dDevice,
            mCommandList,
            fileContent,
            fileSize,
            uploadBuffer);
    }
    {	//ClusterPageData
        size_t fileSize = 0;
        unsigned char* fileContent = d3dUtil::LoadFileContent("Res/mitsuba.nanitemesh", fileSize);
        D3DResource* resource = new D3DResource(D3D12_RESOURCE_STATE_COMMON);
        ID3D12Resource* uploadBuffer = nullptr;
        mClusterPageData = new D3DResource(D3D12_RESOURCE_STATE_COMMON);
        mClusterPageData->mResource = d3dUtil::CreateDefaultBuffer(
            md3dDevice,
            mCommandList,
            fileContent,
            fileSize,
            uploadBuffer);
    }
    {	//mMainAndPostNodeAndClusterBatches
        mMainAndPostNodeAndClusterBatches = InitBufferResource(md3dDevice, _4MB);
        mMainAndPostNodeAndClusterBatches->mResource->SetName(L"Nanite.MainAndPostNodeAndClusterBatches");
    }
    {	//mVisibleClustersSWHW
        mVisibleClustersSWHW = InitBufferResource(md3dDevice, _4MB);
        mVisibleClustersSWHW->mResource->SetName(L"Nanite.VisbleClustersSWHW");
    }
    {	//mVisualizeBuffer
        D3D12_RESOURCE_DESC resourceDesc = {};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Alignment = 65536;
        resourceDesc.Width = mClientWidth;
        resourceDesc.Height = mClientHeight;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.SampleDesc.Quality = 0;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

        D3D12_HEAP_PROPERTIES d3dHeapProperties = {};
        d3dHeapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;//gpu
        ID3D12Resource* resource;
        HRESULT hResult = md3dDevice->CreateCommittedResource(
            &d3dHeapProperties,
            D3D12_HEAP_FLAG_NONE,
            &resourceDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&resource)
        );
        resource->SetName(L"Nanite.VisualizeBuffer");
        mVisualizeBuffer = new D3DResource(D3D12_RESOURCE_STATE_GENERIC_READ);
        mVisualizeBuffer->mResource = resource;
    }
}
