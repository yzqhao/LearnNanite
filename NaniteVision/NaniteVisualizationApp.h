
#include <array>
#include "../common/d3dApp.h"
#include "../math/Color.h"
#include "../math/Vec3.h"
#include "../math/Vec4.h"
#include "../common/d3dUtil.h"
#include "../common/UploadBuffer.h"
#include "../../../common/d3dx12.h"

struct D3DResource 
{
    ID3D12Resource* mResource;
    D3D12_RESOURCE_STATES mState;
    D3DResource(D3D12_RESOURCE_STATES inState = D3D12_RESOURCE_STATE_COMMON) :mResource(nullptr), mState(inState) {}
    void OnChangeToState(D3D12_RESOURCE_STATES inState) { mState = inState; }
};

struct GlobalConstants {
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

struct MeshGeometry
{
    // System memory copies.  Use Blobs because the vertex/index format can be generic.
    // It is up to the client to cast appropriately.  
    ID3DBlob* VertexBufferCPU = nullptr;
    ID3DBlob* IndexBufferCPU = nullptr;

    ID3D12Resource* VertexBufferGPU = nullptr;
    ID3D12Resource* IndexBufferGPU = nullptr;

    ID3D12Resource* VertexBufferUploader = nullptr;
    ID3D12Resource* IndexBufferUploader = nullptr;

    // Data about the buffers.
    uint VertexByteStride = 0;
    uint VertexBufferByteSize = 0;
    DXGI_FORMAT IndexFormat = DXGI_FORMAT_R16_UINT;
    uint IndexBufferByteSize = 0;

    uint IndexCount = 0;

    D3D12_VERTEX_BUFFER_VIEW VertexBufferView()const
    {
        D3D12_VERTEX_BUFFER_VIEW vbv;
        vbv.BufferLocation = VertexBufferGPU->GetGPUVirtualAddress();
        vbv.StrideInBytes = VertexByteStride;
        vbv.SizeInBytes = VertexBufferByteSize;

        return vbv;
    }

    D3D12_INDEX_BUFFER_VIEW IndexBufferView()const
    {
        D3D12_INDEX_BUFFER_VIEW ibv;
        ibv.BufferLocation = IndexBufferGPU->GetGPUVirtualAddress();
        ibv.Format = IndexFormat;
        ibv.SizeInBytes = IndexBufferByteSize;

        return ibv;
    }

    // We can free this memory after we finish upload to the GPU.
    void DisposeUploaders()
    {
        VertexBufferUploader = nullptr;
        IndexBufferUploader = nullptr;
    }
};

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

