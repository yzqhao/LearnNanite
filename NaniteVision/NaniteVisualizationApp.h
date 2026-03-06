#pragma once
#include <array>
#include "../common/d3dApp.h"
#include "../math/Color.h"
#include "../math/Vec3.h"
#include "../math/Vec4.h"
#include "../common/d3dUtil.h"
#include "../common/UploadBuffer.h"
#include "../../../common/d3dx12.h"
#include "GlobalConstants.h"

class NaniteVisualizationApp : public D3DApp
{
public:
	NaniteVisualizationApp(HINSTANCE hInstance);
	~NaniteVisualizationApp();

	virtual bool Initialize()override;

private:
	virtual void OnResize()override;
	virtual void Update(const GameTimer& gt)override;
	virtual void Draw(const GameTimer& gt)override;

	virtual void OnMouseDown(WPARAM btnState, int x, int y)override;
	virtual void OnMouseUp(WPARAM btnState, int x, int y)override;
    virtual void OnMouseMove(WPARAM btnState, int x, int y)override;

    void OnKeyboardInput(const GameTimer& gt);

	void BuildShadersAndInputLayout();
	void BuildPSO();
    void BuildBuffers();
    void BuildScreenFullGeometry();

	void BuildDescriptorHeaps();
	void BuildConstantBuffers();
	void BuildRootSignature();

    void InitScene();

private:

    void ExecuteNodeAndClusterCullPass(int inLevel,
        D3DResource* inWorkArgs, D3DResource* outWorkArgs, CD3DX12_GPU_DESCRIPTOR_HANDLE inOutResult,
        D3DResource* inOutMainAndPostNodeAndClusterBatches);

    UINT mCbvSrvDescriptorSize = 0;

    ID3D12DescriptorHeap* mDescriptorHeap = nullptr;

    std::unordered_map<std::string, ID3DBlob*> mByteCodes;
    std::unordered_map<std::string, IDxcBlob*> mDxcByteCodes;
    std::unordered_map<std::string, ID3D12RootSignature*> mRootSignatures;
    std::unordered_map<std::string, ID3D12PipelineState*> mPSOs;
    std::unordered_map<std::string, CD3DX12_GPU_DESCRIPTOR_HANDLE> mGPUViews;
    ID3D12CommandSignature* mCommandSignature = nullptr;

    D3DResource* mQueueState = nullptr;
    D3DResource* mVisBuffer64 = nullptr;
    D3DResource* mWorkArgs[2];
    D3DResource* mHierarchyBuffer = nullptr;
    D3DResource* mClusterPageData = nullptr;
    D3DResource* mMainAndPostNodeAndClusterBatches = nullptr;
    D3DResource* mVisibleClustersSWHW = nullptr;
    D3DResource* mVisualizeBuffer = nullptr;
    
	std::vector<D3D12_INPUT_ELEMENT_DESC> mInputLayout;

    GlobalConstants mGlobalConstants;
    std::unique_ptr<UploadBuffer<GlobalConstants>> mObjectCB = nullptr;
    UINT mCbvOffset;

    std::unique_ptr<MeshGeometry> mScreenFullGeo = nullptr;

	float mTheta = 1.5f * M_PI;
	float mPhi = M_PI / 4;
	float mRadius = 5.0f;

	POINT mLastMousePos;

};

