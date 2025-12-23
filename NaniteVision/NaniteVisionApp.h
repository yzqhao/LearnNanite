
#include <array>
#include "../common/d3dApp.h"
#include "../math/Color.h"
#include "../math/Vec3.h"
#include "../math/Vec4.h"
#include "../common/d3dUtil.h"
#include "../common/UploadBuffer.h"

struct Data
{
	Math::Vec3 v1;
	Math::Vec2 v2;
};

class NaniteVisionApp : public D3DApp
{
public:
	NaniteVisionApp(HINSTANCE hInstance);
	~NaniteVisionApp();

	virtual bool Initialize()override;

private:
	virtual void OnResize()override;
	virtual void Update(const GameTimer& gt)override;
	virtual void Draw(const GameTimer& gt)override;

	virtual void OnMouseDown(WPARAM btnState, int x, int y)override;
	virtual void OnMouseUp(WPARAM btnState, int x, int y)override;
	virtual void OnMouseMove(WPARAM btnState, int x, int y)override;

	void BuildBoxGeometry();
	void BuildShadersAndInputLayout();
	void BuildPSO();

	void BuildDescriptorHeaps();
	void BuildBuffers();
	void BuildRootSignature();

	void DoComputeWork();

private:

	ID3D12RootSignature* mRootSignature = nullptr;
	ID3D12DescriptorHeap* mCbvHeap = nullptr;

	UINT mCbvSrvDescriptorSize = 0;

	ID3DBlob* mcsByteCode = nullptr;

	std::vector<D3D12_INPUT_ELEMENT_DESC> mInputLayout;

	ID3D12PipelineState* mPSO = nullptr;

	const int NumDataElements = 32;

	ID3D12Resource* mInputBufferA = nullptr;
	ID3D12Resource* mInputUploadBufferA = nullptr;
	ID3D12Resource* mInputBufferB = nullptr;
	ID3D12Resource* mInputUploadBufferB = nullptr;
	ID3D12Resource* mOutputBuffer = nullptr;
	ID3D12Resource* mReadBackBuffer = nullptr;

};

