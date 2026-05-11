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

class NaniteCPUApp : public D3DApp
{
public:
	NaniteCPUApp(HINSTANCE hInstance);
	~NaniteCPUApp();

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

	void BuildDescriptorHeaps();
	void BuildConstantBuffers();
	void BuildRootSignature();

    void InitScene();

private:

    struct Vertex {
        float x, y, z;
        unsigned int color;
    };
    std::unique_ptr<MeshGeometry> BuildGeometry(Vertex* vertexData, unsigned int vCount, unsigned int* indexData, unsigned int triangleCount);

    UINT mCbvSrvDescriptorSize = 0;
    ID3D12DescriptorHeap* mDescriptorHeap = nullptr;

    std::unordered_map<std::string, IDxcBlob*> mDxcByteCodes;
    std::unordered_map<std::string, ID3D12RootSignature*> mRootSignatures;
    std::unordered_map<std::string, ID3D12PipelineState*> mPSOs;

    std::vector<D3D12_INPUT_ELEMENT_DESC> mInputLayout;

    struct ObjectConstants
    {
        DirectX::XMMATRIX mWorld;
        DirectX::XMMATRIX mView;
        DirectX::XMMATRIX mProj;
    };
    std::unique_ptr<UploadBuffer<ObjectConstants>> mObjectCB = nullptr;
    UINT mCbvOffset;

    ObjectConstants mGlobalConsts;

    std::vector<struct Cluster*> mClustersToDraw;
};

