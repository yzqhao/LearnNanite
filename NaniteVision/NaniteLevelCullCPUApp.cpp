
#include "NaniteLevelCullCPUApp.h"

#pragma comment(lib, "winmm.lib")

static int sCurrentMipLevelIndex = 9;
static unsigned int mipLevels[] = { 0,1,2,3,4,5,6,7,8,10 };
static bool USE_MANUAL_LOD_LEVEL = false;

#define _4MB 4194304
#define _1MB 1048576
#define _20MB 1048576 * 20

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
// Nanite Begin
//
static float lodScale, lodScaleHW;
#define NANITE_MAX_BVH_NODE_FANOUT_BITS						2
#define NANITE_MAX_BVH_NODE_FANOUT_MASK						((1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)-1)
#define NANITE_MAX_BVH_NODE_FANOUT							(1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)
#define NANITE_BVH_NODE_ENABLE_MASK							((1 << NANITE_MAX_BVH_NODE_FANOUT)-1)
#define HIERARCHY_NODE_SLICE_SIZE	((4 + 4 + 4 + 1) * 4 * NANITE_MAX_BVH_NODE_FANOUT)

#define NANITE_MAX_CLUSTERS_PER_GROUP_BITS					9
#define NANITE_MAX_GROUP_PARTS_BITS							5
#define NANITE_MAX_RESOURCE_PAGES_BITS						16 // 2GB of 32kb root pages or 4GB of 64kb streaming pages
typedef unsigned int uint;
struct FHierarchyNodeSlice
{
    uint Index;
    uint ChildIndex;
    float	LODBounds[4];
    float	BoxBoundsCenter[3];
    float	BoxBoundsExtent[3];
    float	MinLODError;
    float	MaxParentLODError;
    uint	ChildStartReference;
    uint	NumChildren;
    uint	StartPageIndex;
    uint	NumPages;
    bool	bEnabled;
    bool	bLoaded;
    bool	bLeaf;
};

static uint BitFieldExtractU32(uint Data, uint Size, uint Offset)
{
    Size &= 31;
    Offset &= 31;
    return (Data >> Offset) & ((1u << Size) - 1u);
}
static float dot(float* inA, float* inB) {
    return inA[0] * inB[0] + inA[1] * inB[1] + inA[2] * inB[2];
}

static float sProjectionMatrix[16];
static float sModelMatrix[16]; // 4x4 model matrix (column-major, matching HLSL mul(matrix, vec))

static void MulMatrix4x4Vector4(const float* m, const float* v, float* out)
{
    // Column-major: m[col*4+row], same layout as HLSL matrices
    out[0] = m[0]*v[0] + m[4]*v[1] + m[8]*v[2]  + m[12]*v[3];
    out[1] = m[1]*v[0] + m[5]*v[1] + m[9]*v[2]  + m[13]*v[3];
    out[2] = m[2]*v[0] + m[6]*v[1] + m[10]*v[2] + m[14]*v[3];
    out[3] = m[3]*v[0] + m[7]*v[1] + m[11]*v[2] + m[15]*v[3];
}

static float GetProjectionScales(float* inViewForward, float* inSphere) {
    float* Center = inSphere;
    float Radius = inSphere[3];

    float ZNear = 10.0f;

    float DistToClusterSq = dot(Center, Center);
    float zVS = dot(inViewForward, Center);

    float XSq = DistToClusterSq - zVS * zVS;
    float xVS = sqrt(max(0.0f, XSq));

    float DistToTSq = DistToClusterSq - Radius * Radius;
    float DistToT = sqrt(max(0.0f, DistToTSq));

    float DistToCluster = sqrt(DistToClusterSq);
    float cosTheta = DistToT / DistToCluster;
    float sinTheta = Radius / DistToCluster;

    float Ty = (-sinTheta * xVS + cosTheta * zVS) / (DistToCluster);

    float MinZ = max(zVS - Radius, ZNear);

    float MinCosAngle = Ty;

    if (zVS + Radius > ZNear)
        return MinZ * MinCosAngle;
    else
        return 0.0f;
}
static uint32_t float16_to_float32(uint16_t h) {
    uint32_t sign = (h >> 15) & 0x1;
    uint32_t exponent = (h >> 10) & 0x1F;
    uint32_t mantissa = h & 0x3FF;

    uint32_t f;

    if (exponent == 0) {
        if (mantissa == 0) {
            // 零
            f = sign << 31;
        }
        else {
            // 非规格化数转换（使用MSVC的_BitScanReverse替代__builtin_clz）
            unsigned long leading_zero_pos;  // 存储最高位1的位置（从0开始）
            // 查找mantissa中最高位1的位置（mantissa是10位，范围0~1023）
            _BitScanReverse(&leading_zero_pos, mantissa);

            // 计算左移位数：将最高位1移到第9位（10位的最高位）
            int shift = 9 - leading_zero_pos;
            mantissa <<= shift;
            // 调整指数（float32偏移127，float16偏移15，补偿左移的位数）
            exponent = 127 - 15 - shift + 1;
            mantissa &= 0x7FFFFF;  // 保留23位尾数位
            f = (sign << 31) | (exponent << 23) | mantissa;
        }
    }
    else if (exponent == 0x1F) {
        // 无穷大或NaN
        if (mantissa == 0) {
            f = (sign << 31) | (0xFF << 23);  // 无穷大
        }
        else {
            f = (sign << 31) | (0xFF << 23) | (mantissa << 13);  // NaN
        }
    }
    else {
        // 规格化数：指数偏移转换（127-15=112）
        uint32_t new_exponent = exponent + 112;
        uint32_t new_mantissa = mantissa << 13;  // 尾数位扩展
        f = (sign << 31) | (new_exponent << 23) | new_mantissa;
    }

    return f;
}
static FHierarchyNodeSlice sBVHNodes[84];
struct Cluster {
    float* mPositions;
    uint* mIndexes;
    float LODBounds[4];//bounding sphere
    float LODError;//
    float EdgeLength;//
    unsigned short mIndexCount;
    uint mIndex;
    uint mPositionCount;
    std::unique_ptr<MeshGeometry> mGeo;
};
struct NextClusterSelectionArgs {
    uint mNextArgOffset;
    uint mNextArgCount;
    bool mIsNextArgOffsetInited;
};

struct ClusterInfo
{
    uint BaseAddress;      // cluster数据在 ByteAddressBuffer 中的基址
    uint IndexDataOffset;  // 索引数据的偏移
    uint IndexCount;       // 索引数量（顶点数）
    Math::Vec4 LODBounds;  // 包围球
    float LODError;        // LOD 误差阈值
    float EdgeLength;      // 边长
};

static std::vector<std::vector<Cluster*>> sNaniteMesh;
static float asfloat(uint32_t integerBits) {
    return *reinterpret_cast<float*>(&integerBits);
}
static uint MurmurMix(uint Hash)
{
    Hash ^= Hash >> 16;
    Hash *= 0x85ebca6b;
    Hash ^= Hash >> 13;
    Hash *= 0xc2b2ae35;
    Hash ^= Hash >> 16;
    return Hash;
}
static void IntToColor(uint Index, float* inOutColor)
{
    uint Hash = MurmurMix(Index);
    inOutColor[0] = float((Hash >> 0) & 255) / 255.0f;
    inOutColor[1] = float((Hash >> 8) & 255) / 255.0f;
    inOutColor[2] = float((Hash >> 16) & 255) / 255.0f;
}
static float GetFrameTime() {
    static unsigned long lastTime = 0, timeSinceComputerStart = 0;
    timeSinceComputerStart = timeGetTime();
    unsigned long frameTime = lastTime == 0 ? 0 : timeSinceComputerStart - lastTime;
    lastTime = timeSinceComputerStart;
    return float(frameTime) / 1000.0f;
}
static FHierarchyNodeSlice UnpackHierarchyNodeSlice(uint* RawData0, uint* RawData1, uint* RawData2, uint RawData3, FHierarchyNodeSlice& Node)
{
    const uint* Misc0 = RawData1;
    const uint* Misc1 = RawData2;
    const uint  Misc2 = RawData3;
    Node.LODBounds[0] = asfloat(RawData0[0]);
    Node.LODBounds[1] = asfloat(RawData0[1]);
    Node.LODBounds[2] = asfloat(RawData0[2]);
    Node.LODBounds[3] = asfloat(RawData0[3]);

    Node.BoxBoundsCenter[0] = asfloat(Misc0[0]);
    Node.BoxBoundsCenter[1] = asfloat(Misc0[1]);
    Node.BoxBoundsCenter[2] = asfloat(Misc0[2]);

    Node.BoxBoundsExtent[0] = asfloat(Misc1[0]);
    Node.BoxBoundsExtent[1] = asfloat(Misc1[1]);
    Node.BoxBoundsExtent[2] = asfloat(Misc1[2]);

    Node.MinLODError = asfloat(float16_to_float32(Misc0[3]));
    Node.MaxParentLODError = asfloat(float16_to_float32(Misc0[3] >> 16));
    Node.ChildStartReference = Misc1[3];						// When changing this, remember to also update StoreHierarchyNodeChildStartReference
    Node.bLoaded = (Misc1[3] != 0xFFFFFFFFu);

    Node.NumChildren = BitFieldExtractU32(Misc2, NANITE_MAX_CLUSTERS_PER_GROUP_BITS, 0);
    Node.NumPages = BitFieldExtractU32(Misc2, NANITE_MAX_GROUP_PARTS_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS);
    Node.StartPageIndex = BitFieldExtractU32(Misc2, NANITE_MAX_RESOURCE_PAGES_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS + NANITE_MAX_GROUP_PARTS_BITS);
    Node.bEnabled = Misc2 != 0u;
    Node.bLeaf = Misc2 != 0xFFFFFFFFu;

    return Node;
}
static void GetHierarchyNodeSlice(unsigned char* fileContent, uint NodeIndex, uint ChildIndex, FHierarchyNodeSlice& inOutNode)
{
    const uint BaseAddress = NodeIndex * HIERARCHY_NODE_SLICE_SIZE;
    uint RawData0[4], RawData1[4], RawData2[4], RawData3;
    uint uint4Size = sizeof(RawData0);
    memcpy(RawData0, fileContent + BaseAddress + 16 * ChildIndex, uint4Size);
    memcpy(RawData1, fileContent + BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 16) + 16 * ChildIndex, sizeof(RawData1));
    memcpy(RawData2, fileContent + BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 32) + 16 * ChildIndex, sizeof(RawData2));
    memcpy(&RawData3, fileContent + BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 48) + 4 * ChildIndex, sizeof(uint));
    //const uint4 RawData0 = InputBuffer.Load4(BaseAddress + 16 * ChildIndex);
    //const uint4 RawData1 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 16) + 16 * ChildIndex);
    //const uint4 RawData2 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 32) + 16 * ChildIndex);
    //const uint  RawData3 = InputBuffer.Load(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 48) + 4 * ChildIndex);

    UnpackHierarchyNodeSlice(RawData0, RawData1, RawData2, RawData3, inOutNode);
}

static float cameraPosition[] = { 330.0f, 330.0f, -330.0f, 1.0f };
static float targetPosition[] = { 0.0f, 0.0f, 0.0f, 1.0f };
static void PerspectiveProjectionMatrix(float* inOutMatrix, float inAngleX, float inAspect, float inNearZ, float inFarZ) {
    memset(inOutMatrix, 0, sizeof(float) * 16);
    float angleInRadius = inAngleX * 3.1415926f / 180.0f;
    float halfAngle = angleInRadius / 2.0f;
    float tanHalfAngle = tanf(halfAngle);

    float R = inNearZ * tanHalfAngle;
    float L = -R;
    float nearPlaneWidth = R - L;
    float nearPlaneHeight = nearPlaneWidth / inAspect;
    float T = nearPlaneHeight / 2.0f;
    float B = -T;

    inOutMatrix[0] = 2.0f * inNearZ / nearPlaneWidth;//nearPlaneHeight * inAspect: 2T * inAspect : 2 * inNearZ * tanHalfAngle * inAspect
    inOutMatrix[5] = 2.0f * inNearZ / nearPlaneHeight;//2T : 2 * inNearZ * tanHalfAngle
    inOutMatrix[10] = inFarZ / (inFarZ - inNearZ);
    inOutMatrix[11] = inNearZ * inFarZ / (inNearZ - inFarZ);
    inOutMatrix[14] = 1.0f;
}
static bool ShouldVisitChild(float* inViewDirection, FHierarchyNodeSlice inHierarchyNodeSlice) {
    // GPU: float4 boundingSpherePositionWS = mul(ModelMatrix, float4(boundingSphere, 1.0f));
    float boundingSphereModelSpace[4] = {
        inHierarchyNodeSlice.LODBounds[0],
        inHierarchyNodeSlice.LODBounds[1],
        inHierarchyNodeSlice.LODBounds[2],
        1.0f
    };
    float boundingSpherePositionWS[4];
    MulMatrix4x4Vector4(sModelMatrix, boundingSphereModelSpace, boundingSpherePositionWS);

    // GPU: boundingSpherePositionWS = float4(boundingSpherePositionWS.xyz - Nanite_ViewOrigin.xyz, 1.0f);
    boundingSpherePositionWS[0] -= cameraPosition[0];
    boundingSpherePositionWS[1] -= cameraPosition[1];
    boundingSpherePositionWS[2] -= cameraPosition[2];
    boundingSpherePositionWS[3] = inHierarchyNodeSlice.LODBounds[3]; // radius stays the same

    //QEM : Quadric Error Metrics,METIS
    float projectionScale = GetProjectionScales(inViewDirection, boundingSpherePositionWS);
    float threshold = lodScale * inHierarchyNodeSlice.MaxParentLODError;
    if (projectionScale <= threshold) {
        //projectionScales.y>minLODError
        return true;
    }
    return false;
}

static void Store4(int* data, int index, int v1, int v2, int v3, int v4)
{
    data[index++] = v1;
    data[index++] = v2;
    data[index++] = v3;
    data[index++] = v4;
}
static void Store4(std::vector<int>& data, int index, int v1, int v2, int v3, int v4)
{
    data[index++] = v1;
    data[index++] = v2;
    data[index++] = v3;
    data[index++] = v4;
}
static void Store2(int* data, int index, int v1, int v2)
{
    data[index++] = v1;
    data[index++] = v2;
}
static void Store2(std::vector<int>& data, int index, int v1, int v2)
{
    data[index++] = v1;
    data[index++] = v2;
}

void StoreCluster(uint& inClusterOffset, const FHierarchyNodeSlice& inHierarchyNodeSlice, int* mainAndPostNodeAndClusterBatches)
{
    uint clusterCount = inHierarchyNodeSlice.NumChildren;
    // 解包页索引与 Cluster 偏移（ChildStartReference 高 24 位是页索引，低 8 位是偏移）
    uint pageIndex = inHierarchyNodeSlice.ChildStartReference >> 8;
    uint localClusterOffset = inHierarchyNodeSlice.ChildStartReference & 0xFFu;
    uint localClusterPageIndexEnd = localClusterOffset + clusterCount;
    // 遍历所有 Cluster，写入 OutMainAndPostNodeAndClusterBatches
    for (uint localClusterPageIndex = localClusterOffset; localClusterPageIndex < localClusterPageIndexEnd; localClusterPageIndex++)
    {
        // 每个 Cluster 存一个 uint2（页索引，局部 Cluster 索引），占 8 字节
        Store2(mainAndPostNodeAndClusterBatches, inClusterOffset * 2, pageIndex, localClusterPageIndex);
        inClusterOffset++;
    }
}
uint VisitBVHNode(const FHierarchyNodeSlice& inHierarchyNodeSlice,
    NextClusterSelectionArgs& inNextClusterSelectionArgs,
    uint& inNodeOffset, //shared space
    uint& inClusterOffset,
    int* mainAndPostNodeAndClusterBatches)
{
    float viewDirection[] = { targetPosition[0] - cameraPosition[0],targetPosition[1] - cameraPosition[1],targetPosition[2] - cameraPosition[2] };
    float magnitude = sqrtf(viewDirection[0] * viewDirection[0] + viewDirection[1] * viewDirection[1] + viewDirection[2] * viewDirection[2]);
    viewDirection[0] = viewDirection[0] / magnitude;
    viewDirection[1] = viewDirection[1] / magnitude;
    viewDirection[2] = viewDirection[2] / magnitude;

    bool bShouldVisitChild = ShouldVisitChild(viewDirection, inHierarchyNodeSlice);
    if (USE_MANUAL_LOD_LEVEL)
        bShouldVisitChild = true;
    // 情况1：需要进入子节点，且是内部节点，且子节点已加载
    if (bShouldVisitChild && !inHierarchyNodeSlice.bLeaf && inHierarchyNodeSlice.ChildStartReference != 0u)
    {
        if (!inNextClusterSelectionArgs.mIsNextArgOffsetInited)
        {
            inNextClusterSelectionArgs.mIsNextArgOffsetInited = true;
            inNextClusterSelectionArgs.mNextArgOffset = inNodeOffset;
        }
        mainAndPostNodeAndClusterBatches[inNodeOffset + 1024 * 2] = inHierarchyNodeSlice.ChildStartReference;  // 1024*2 = 2048 indices = 8192 bytes
        inNextClusterSelectionArgs.mNextArgCount++;
        inNodeOffset++;
    }
    else	// 情况2：当前节点精度足够，直接存储Cluster
    {
        if (bShouldVisitChild)
        {
            if (USE_MANUAL_LOD_LEVEL)
            {
                if (mipLevels[sCurrentMipLevelIndex] == inHierarchyNodeSlice.NumPages)
                {
                    StoreCluster(inClusterOffset, inHierarchyNodeSlice, mainAndPostNodeAndClusterBatches);
                    return inHierarchyNodeSlice.NumChildren;
                }
            }
            else
            {
                StoreCluster(inClusterOffset, inHierarchyNodeSlice, mainAndPostNodeAndClusterBatches);
                return inHierarchyNodeSlice.NumChildren;
            }
        }
    }
    return 0;
}

void ExecuteNodeAndClusterCullPass(int level, std::vector<int>& inWorkArg, std::vector<int>& outWorkArg, FQueueState& queuestate, std::vector<int>& mainAndPostNodeAndClusterBatches)
{
    uint totalClusterCount = 0u;

    NextClusterSelectionArgs nextClusterSelectionArgs;
    nextClusterSelectionArgs.mIsNextArgOffsetInited = false;
    nextClusterSelectionArgs.mNextArgOffset = 0u;
    nextClusterSelectionArgs.mNextArgCount = 0u;

    uint dataOffset = 5u;      //数据从第5位开始写
    uint currentArgOffset = 0u;
    uint currentStartIndexDataOffset = inWorkArg[dataOffset];
    uint currentArgCount = inWorkArg[dataOffset + 1];
    //cluster => uint2(pageIndex,clusterIndex) => 8byte

    //OutMainAndPostNodeAndClusterBatches:c0,c1 ... cn,1024 => node, 0,1,10,18,20
    uint currentWorkIndirectNodeOffset = currentStartIndexDataOffset + currentArgCount;
    uint clusterOffset = queuestate.mClusterWriteOffset;
    //while(true){
    for (uint i = 0; i < currentArgCount; i++)
    {
        uint currentNodeIndex = mainAndPostNodeAndClusterBatches[2048 + (currentStartIndexDataOffset + i)];
        FHierarchyNodeSlice hierarchyNodeSlice;
        hierarchyNodeSlice = sBVHNodes[currentNodeIndex * 4 + 0];
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset, &mainAndPostNodeAndClusterBatches[0]);
        hierarchyNodeSlice = sBVHNodes[currentNodeIndex * 4 + 1];
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset, &mainAndPostNodeAndClusterBatches[0]);
        hierarchyNodeSlice = sBVHNodes[currentNodeIndex * 4 + 2];
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset, &mainAndPostNodeAndClusterBatches[0]);
        hierarchyNodeSlice = sBVHNodes[currentNodeIndex * 4 + 3];
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset, &mainAndPostNodeAndClusterBatches[0]);
    }

    queuestate.mTotalClusterCount = clusterOffset;
    queuestate.mClusterWriteOffset = clusterOffset;
    Store4(outWorkArg, 0, 384, clusterOffset, 0, 0);
    Store4(outWorkArg, dataOffset,
        currentStartIndexDataOffset + currentArgCount, currentWorkIndirectNodeOffset - currentStartIndexDataOffset - currentArgCount, 0u, 0u);
    Store4(outWorkArg, dataOffset*2,
        currentWorkIndirectNodeOffset, currentStartIndexDataOffset, currentArgCount, 0u);
}

void ExecuteClusterCullPass(std::vector<int>& workArg,
    std::vector<int>& mainAndPostNodeAndClusterBatches,
    std::vector<int>& visibleClustersSWHW)
{
    // GPU: uint clusterCount = WorkArg.Load2(0).y;
    uint clusterCount = workArg[1];
    uint visibleClusterCount = 0;

    float viewDirection[] = { targetPosition[0] - cameraPosition[0], targetPosition[1] - cameraPosition[1], targetPosition[2] - cameraPosition[2] };
    float magnitude = sqrtf(viewDirection[0] * viewDirection[0] + viewDirection[1] * viewDirection[1] + viewDirection[2] * viewDirection[2]);
    viewDirection[0] /= magnitude;
    viewDirection[1] /= magnitude;
    viewDirection[2] /= magnitude;

    for (uint i = 0; i < clusterCount; i++)
    {
        // GPU: uint2 packedCluster = MainAndPostNodeAndClusterBatches.Load2(i * 8u);
        uint pageIndex = mainAndPostNodeAndClusterBatches[i * 2];
        uint clusterIndex = mainAndPostNodeAndClusterBatches[i * 2 + 1];
        Cluster* cluster = sNaniteMesh[pageIndex][clusterIndex];

        // GPU: float4 boundingSpherePositionWS = mul(ModelMatrix, float4(boundingSphere, 1.0f));
        float centerModel[4] = { cluster->LODBounds[0], cluster->LODBounds[1], cluster->LODBounds[2], 1.0f };
        float centerWS[4];
        MulMatrix4x4Vector4(sModelMatrix, centerModel, centerWS);

        // GPU: boundingSpherePositionWS = float4(boundingSpherePositionWS.xyz - Nanite_ViewOrigin.xyz, 1.0f);
        float boundingSpherePos[4];
        boundingSpherePos[0] = centerWS[0] - cameraPosition[0];
        boundingSpherePos[1] = centerWS[1] - cameraPosition[1];
        boundingSpherePos[2] = centerWS[2] - cameraPosition[2];
        boundingSpherePos[3] = cluster->LODBounds[3]; // radius

        // GPU: float2 projectionScales = GetProjectionScales(...)
        float projectionScale = GetProjectionScales(viewDirection, boundingSpherePos);
        float threshold = lodScale * cluster->LODError;

        // GPU: if (projectionScales.x > clusterInfo.LODError * lodScale)
        if (projectionScale > threshold)
        {
            visibleClustersSWHW[visibleClusterCount * 2] = pageIndex;
            visibleClustersSWHW[visibleClusterCount * 2 + 1] = clusterIndex;
            visibleClusterCount++;
        }
    }

    // GPU: WorkArg.Store(4, visibleClusterCount)
    workArg[1] = visibleClusterCount;
}

//
// Nanite END
//

//
//NaniteLevelCullCPUApp
//
NaniteLevelCullCPUApp::NaniteLevelCullCPUApp(HINSTANCE hInstance)
	: D3DApp(hInstance)
{
    mClientWidth = 1280;
    mClientHeight = 720;

    mMainAndPostNodeAndClusterBatches.resize(_1MB);
    mVisibleClustersSWHW.resize(_1MB);
}

NaniteLevelCullCPUApp::~NaniteLevelCullCPUApp()
{
}

void NaniteLevelCullCPUApp::ClearBuffer()
{
    for (int i = 0; i < 2; ++i) {
        mWorkArg[i].resize(1024);
        for (int j = 0; j < 1024; ++j)
            mWorkArg[i][j] = j==6 ? 1 : 0;
    }

    mVisBuffer64.resize(mClientWidth);
    for (int i = 0; i < mClientWidth; ++i) {
        mVisBuffer64[i].resize(mClientHeight);
        for (int j = 0; j < mClientHeight; ++j) {
            mVisBuffer64[i][j] = 0xFFFFFFFF00000000llu;
        }
    }
    for (int i = 0; i < mMainAndPostNodeAndClusterBatches.size(); ++i)
        mMainAndPostNodeAndClusterBatches[i] = 0;
    for (int i = 0; i < mVisibleClustersSWHW.size(); ++i)
        mVisibleClustersSWHW[i] = 0;

    mQueueState.mClusterWriteOffset = 0;
    mQueueState.mTotalClusterCount = 0;
}

void NaniteLevelCullCPUApp::Rasterize(int vertexCnt, int instanceCnt)
{
    int triangleCnt = vertexCnt / 3;
    for (int insId = 0; insId < instanceCnt; ++insId)
    {
        uint pageIndex = mVisibleClustersSWHW[insId * 2];
        uint clusterIndex = mVisibleClustersSWHW[insId * 2 + 1];
        Cluster* cluster = sNaniteMesh[pageIndex][clusterIndex];
        mClustersToDraw.push_back(cluster);
    }
}

bool NaniteLevelCullCPUApp::Initialize()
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

	// Execute the initialization commands.
	ThrowIfFailed(mCommandList->Close());
	ID3D12CommandList* cmdsLists[] = { mCommandList };
	mCommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

	// Wait until initialization is complete.
	FlushCommandQueue();


	return true;
}

std::unique_ptr<MeshGeometry> NaniteLevelCullCPUApp::BuildGeometry(Vertex* vertexData, unsigned int vCount, unsigned int* indexData, unsigned int triangleCount)
{
    std::unique_ptr<MeshGeometry> geo = std::make_unique<MeshGeometry>();

    const UINT vbByteSize = (UINT)vCount * sizeof(Vertex);
    const UINT ibByteSize = (UINT)triangleCount * 3 * sizeof(unsigned int);

    ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
    CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertexData, vbByteSize);

    ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
    CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indexData, ibByteSize);

    geo->VertexBufferGPU = d3dUtil::CreateDefaultBuffer(md3dDevice,
        mCommandList, vertexData, vbByteSize, geo->VertexBufferUploader);

    geo->IndexBufferGPU = d3dUtil::CreateDefaultBuffer(md3dDevice,
        mCommandList, indexData, ibByteSize, geo->IndexBufferUploader);

    geo->VertexByteStride = sizeof(Vertex);
    geo->VertexBufferByteSize = vbByteSize;
    geo->IndexFormat = DXGI_FORMAT_R32_UINT;
    geo->IndexBufferByteSize = ibByteSize;

    geo->IndexCount = triangleCount * 3;

    return std::move(geo);
}

// DXGI_FORMAT_R8G8B8A8_UNORM memory layout: byte0=R, byte1=G, byte2=B, byte3=A
// Little-endian uint: R at bits 0-7, G at bits 8-15, B at bits 16-23, A at bits 24-31
#define COLOR_XRGB(r,g,b)   ((unsigned)(((0xffu)<<24)|(((b)&0xff)<<16)|(((g)&0xff)<<8)|((r)&0xff)))

void NaniteLevelCullCPUApp::InitScene()
{
    int inWidth = mClientWidth;
    int inHeight = mClientHeight;

    DirectX::XMVECTOR pos = DirectX::XMVectorSet(cameraPosition[0], cameraPosition[1], cameraPosition[2], 1.0f);//position of camera in 3d space
    DirectX::XMVECTOR targ = DirectX::XMVectorSet(targetPosition[0], targetPosition[1], targetPosition[2], 1.0f);//Direction camera is looking
    DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);//Direction that is up

    mGlobalConsts.mView = DirectX::XMMatrixTranspose(DirectX::XMMatrixLookAtLH(pos, targ, up));

    PerspectiveProjectionMatrix(sProjectionMatrix, 90.0f, float(inWidth) / float(inHeight), 10.0f, 10000.0f);
    memcpy(&mGlobalConsts.mProj, sProjectionMatrix, sizeof(sProjectionMatrix));


    lodScale = (0.5f * sProjectionMatrix[5] * float(inHeight));
    lodScaleHW = (0.5f * sProjectionMatrix[5] * float(inHeight)) / 32.0f;

    // Initialize model matrix: rotation around X axis by PI (same as GPU's ModelMatrix)
    // GPU: DirectX::XMMatrixTranspose(DirectX::XMMatrixRotationX(3.1415926f))
    // After transpose, the matrix is column-major, matching HLSL convention
    DirectX::XMMATRIX modelMatrixXM = DirectX::XMMatrixTranspose(DirectX::XMMatrixRotationX(3.1415926f));
    DirectX::XMStoreFloat4x4(reinterpret_cast<DirectX::XMFLOAT4X4*>(sModelMatrix), modelMatrixXM);

    memset(sBVHNodes, 0, sizeof(sBVHNodes));
    size_t fileSize = 0;
    unsigned char* fileContent = d3dUtil::LoadFileContent("Res/mitsuba.bvh", fileSize);
    for (unsigned int i = 0; i < 21; i++) {
        for (unsigned int j = 0; j < 4; j++) {
            int index = 4 * i + j;
            GetHierarchyNodeSlice(fileContent, i, j, sBVHNodes[index]);
        }
    }
    delete[] fileContent;
    unsigned int positionSize = 0, positionSizeMin = 0, positionSizeMax = 0;
    fileContent = d3dUtil::LoadFileContent("Res/mitsuba.nanitemesh", fileSize);
    {
        unsigned int pageCount = 0;
        memcpy(&pageCount, fileContent, sizeof(pageCount));
        for (unsigned int pageIndex = 0; pageIndex < pageCount; pageIndex++) {
            uint pageBaseAddressOffset;// = ClusterPageData.Load(4u + inPageIndex * 4u);
            uint clusterCountOnPage;// = ClusterPageData.Load(pageBaseAddressOffset);//4u
            memcpy(&pageBaseAddressOffset, fileContent + 4 + pageIndex * 4, sizeof(unsigned int));
            memcpy(&clusterCountOnPage, fileContent + pageBaseAddressOffset, sizeof(clusterCountOnPage));
            std::vector<Cluster*> pageClusters;
            for (unsigned int clusterIndex = 0; clusterIndex < clusterCountOnPage; clusterIndex++) {
                uint clusterDataOffset;// = ClusterPageData.Load(pageBaseAddressOffset + 4u + 4u * inClusterIndex);
                uint clusterIndexDataOffset;// = ClusterPageData.Load(clusterBaseAddressOffset);
                uint clusterIndexCount;// = ClusterPageData.Load(clusterBaseAddressOffset + 4u);
                uint clusterLODBounds[4];// = ClusterPageData.Load4(clusterBaseAddressOffset + 8u);
                uint clusterLODErrorAndEdgeLength;// = ClusterPageData.Load(clusterBaseAddressOffset + 24u);
                memcpy(&clusterDataOffset, fileContent + pageBaseAddressOffset + 4u + 4u * clusterIndex, sizeof(clusterCountOnPage));
                uint clusterBaseAddressOffset = pageBaseAddressOffset + 4u + clusterCountOnPage * 4u + clusterDataOffset;
                memcpy(&clusterIndexDataOffset, fileContent + clusterBaseAddressOffset, sizeof(clusterIndexDataOffset));
                memcpy(&clusterIndexCount, fileContent + clusterBaseAddressOffset + 4u, sizeof(clusterIndexCount));
                memcpy(&clusterLODBounds, fileContent + clusterBaseAddressOffset + 8u, sizeof(uint) * 4);
                memcpy(&clusterLODErrorAndEdgeLength, fileContent + clusterBaseAddressOffset + 24u, sizeof(clusterLODErrorAndEdgeLength));
                Cluster* cluster = new Cluster;
                cluster->mIndexCount = clusterIndexCount;
                cluster->LODBounds[0] = asfloat(clusterLODBounds[0]);
                cluster->LODBounds[1] = asfloat(clusterLODBounds[1]);
                cluster->LODBounds[2] = asfloat(clusterLODBounds[2]);
                cluster->LODBounds[3] = asfloat(clusterLODBounds[3]);
                cluster->LODError = asfloat(float16_to_float32(clusterLODErrorAndEdgeLength));
                cluster->EdgeLength = asfloat(float16_to_float32(clusterLODErrorAndEdgeLength >> 16));
                unsigned int positionCount = (clusterIndexDataOffset - (28u)) / 12;
                cluster->mPositions = new float[positionCount * 3];
                memcpy(cluster->mPositions, fileContent + clusterBaseAddressOffset + 28u, positionCount * sizeof(float) * 3);
                unsigned char clusterColor[3];
                float hdrColor[3];
                IntToColor(clusterIndex, hdrColor);
                clusterColor[0] = unsigned char(255.0f * (hdrColor[0] * 0.8f + 0.2f));
                clusterColor[1] = unsigned char(255.0f * (hdrColor[1] * 0.8f + 0.2f));
                clusterColor[2] = unsigned char(255.0f * (hdrColor[2] * 0.8f + 0.2f));
                Vertex* vertices = new Vertex[positionCount];
                for (unsigned int i = 0; i < positionCount; i += 1) {
                    vertices[i].x = cluster->mPositions[i * 3];
                    vertices[i].y = cluster->mPositions[i * 3 + 1];
                    vertices[i].z = cluster->mPositions[i * 3 + 2];
                    vertices[i].color = COLOR_XRGB(clusterColor[0], clusterColor[1], clusterColor[2]);
                }
                cluster->mPositionCount = positionCount;
                cluster->mIndexes = new uint[clusterIndexCount];
                memcpy(cluster->mIndexes, fileContent + clusterBaseAddressOffset + clusterIndexDataOffset, clusterIndexCount * sizeof(uint));
                unsigned int* indexes = new unsigned int[clusterIndexCount];
                unsigned int triangleCount = clusterIndexCount / 3;
                for (unsigned int i = 0; i < triangleCount; i += 1) {
                    unsigned int c = cluster->mIndexes[3 * i + 2];
                    cluster->mIndexes[3 * i + 2] = cluster->mIndexes[3 * i];
                    cluster->mIndexes[3 * i] = c;
                }
                memcpy(indexes, cluster->mIndexes, clusterIndexCount * sizeof(uint));
                cluster->mGeo = BuildGeometry(vertices, positionCount, indexes, triangleCount);
                cluster->mIndex = clusterIndex;
                pageClusters.push_back(cluster);
            }
            sNaniteMesh.push_back(pageClusters);
        }
    }
    delete[] fileContent;
}

void NaniteLevelCullCPUApp::OnMouseDown(WPARAM btnState, int x, int y)
{
}

void NaniteLevelCullCPUApp::OnMouseUp(WPARAM btnState, int x, int y)
{
}

void NaniteLevelCullCPUApp::OnMouseMove(WPARAM btnState, int x, int y)
{
}

void NaniteLevelCullCPUApp::OnResize()
{
	D3DApp::OnResize();
}

void NaniteLevelCullCPUApp::OnKeyboardInput(const GameTimer& gt)
{
    const float dt = gt.DeltaTime();
    static const float moveSpeed = 100.0f;


}

void NaniteLevelCullCPUApp::Update(const GameTimer& gt)
{
    OnKeyboardInput(gt);

    float viewDirection[] = { targetPosition[0] - cameraPosition[0],targetPosition[1] - cameraPosition[1],targetPosition[2] - cameraPosition[2] };
    float magnitude = sqrtf(viewDirection[0] * viewDirection[0] + viewDirection[1] * viewDirection[1] + viewDirection[2] * viewDirection[2]);
    viewDirection[0] = viewDirection[0] / magnitude;
    viewDirection[1] = viewDirection[1] / magnitude;
    viewDirection[2] = viewDirection[2] / magnitude;
    bool mbForward = false, mbRight = false, mbLeft = false, mbBackward = false;
    if (GetAsyncKeyState('W') & 0x8000) {
        mbForward = true;
    }
    else {
        mbForward = false;
    }
    if (GetAsyncKeyState('D') & 0x8000) {
        mbRight = true;
    }
    else {
        mbRight = false;
    }
    if (GetAsyncKeyState('A') & 0x8000) {
        mbLeft = true;
    }
    else {
        mbLeft = false;
    }
    if (GetAsyncKeyState('S') & 0x8000) {
        mbBackward = true;
    }
    else {
        mbBackward = false;
    }
    if (GetAsyncKeyState(VK_UP) & 0x8000) {
        sCurrentMipLevelIndex++;
        sCurrentMipLevelIndex = sCurrentMipLevelIndex > 10 ? 0 : sCurrentMipLevelIndex;
    }
    if (GetAsyncKeyState(VK_DOWN) & 0x8000) {
        sCurrentMipLevelIndex--;
        sCurrentMipLevelIndex = sCurrentMipLevelIndex < 0 ? 10 : sCurrentMipLevelIndex;
    }
    float speed = 100.0f;
    Math::Vec3 mViewCenter(targetPosition[0], targetPosition[1], targetPosition[2]);
    Math::Vec3 mPosition(cameraPosition[0], cameraPosition[1], cameraPosition[2]);
    Math::Vec3 forwardDirection = mViewCenter - mPosition;
    Math::Vec3 mUp(0.0f, 1.0f, 0.0f);
    forwardDirection.Normalize();
    float deltatime = GetFrameTime();
    Math::Vec3 leftDirection = forwardDirection.Cross(mUp);
    leftDirection.Normalize();
    if (mbForward) {
        Math::Vec3 delta = forwardDirection * deltatime * speed;
        mPosition = mPosition + delta;
        mViewCenter = mViewCenter + delta;
    }
    if (mbBackward) {
        Math::Vec3 delta = forwardDirection * deltatime * speed;
        mPosition = mPosition - delta;
        mViewCenter = mViewCenter - delta;
    }
    if (mbLeft) {
        Math::Vec3 delta = leftDirection * deltatime * speed;
        mPosition = mPosition + delta;
        mViewCenter = mViewCenter + delta;
    }
    if (mbRight) {
        Math::Vec3 delta = leftDirection * deltatime * speed;
        mPosition = mPosition - delta;
        mViewCenter = mViewCenter - delta;
    }
    cameraPosition[0] = mPosition.x;
    cameraPosition[1] = mPosition.y;
    cameraPosition[2] = mPosition.z;

    DirectX::XMVECTOR pos = DirectX::XMVectorSet(cameraPosition[0], cameraPosition[1], cameraPosition[2], 1.0f);
    DirectX::XMVECTOR targ = DirectX::XMVectorSet(targetPosition[0], targetPosition[1], targetPosition[2], 1.0f);
    DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    mGlobalConsts.mView = DirectX::XMMatrixTranspose(DirectX::XMMatrixLookAtLH(pos, targ, up));
    mGlobalConsts.mWorld = DirectX::XMMatrixRotationAxis(DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), -DirectX::XM_PI);

    ClearBuffer();
    int inputArgIndex = 0;
    int outArgIndex = 1;
    int lastNodeAndClusterCullOutPutIndex = 0;
    for (int level = 0; level < 4; ++level) {
        ExecuteNodeAndClusterCullPass(level, mWorkArg[inputArgIndex], mWorkArg[outArgIndex], mQueueState, mMainAndPostNodeAndClusterBatches);
        lastNodeAndClusterCullOutPutIndex = outArgIndex; // match GPU logic
        inputArgIndex = (inputArgIndex + 1) % 2;
        outArgIndex = (outArgIndex + 1) % 2;
    }

    ExecuteClusterCullPass(mWorkArg[lastNodeAndClusterCullOutPutIndex], mMainAndPostNodeAndClusterBatches, mVisibleClustersSWHW);

    int inDirectArg0 = mWorkArg[lastNodeAndClusterCullOutPutIndex][0]; // 384 (vertex count)
    int inDirectArg1 = mWorkArg[lastNodeAndClusterCullOutPutIndex][1]; // visibleClusterCount (set by ClusterCull)
    mClustersToDraw.clear();
    Rasterize(inDirectArg0, inDirectArg1);

    mObjectCB->CopyData(0, mGlobalConsts);
}

void NaniteLevelCullCPUApp::Draw(const GameTimer& gt)
{
	// Reuse the memory associated with command recording.
	// We can only reset when the associated command lists have finished execution on the GPU.
	ThrowIfFailed(mDirectCmdListAlloc->Reset());

	// A command list can be reset after it has been added to the command queue via ExecuteCommandList.
	// Reusing the command list reuses memory.
	ThrowIfFailed(mCommandList->Reset(mDirectCmdListAlloc, mPSOs["color"]));

    ID3D12DescriptorHeap* descriptorHeaps[] = { mDescriptorHeap };
    mCommandList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

	// Set the viewport and scissor rect.  This needs to be reset whenever the command list is reset.
	mCommandList->RSSetViewports(1, &mScreenViewport);
    mCommandList->RSSetScissorRects(1, &mScissorRect);

    // Indicate a state transition on the resource usage.
    mCommandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(CurrentBackBuffer(),
        D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET));

	// Clear the back buffer and depth buffer.
	mCommandList->ClearRenderTargetView(CurrentBackBufferView(), Math::Color::BLACK.getPtr(), 0, nullptr);
	mCommandList->ClearDepthStencilView(DepthStencilView(), D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

	// Specify the buffers we are going to render to.
	mCommandList->OMSetRenderTargets(1, &CurrentBackBufferView(), true, &DepthStencilView());

    {
        SCOPED_EVENT(mCommandList, L"DrawClusters");
        for (uint i = 0; i < mClustersToDraw.size(); i++)
        {
            SCOPED_EVENT(mCommandList, L"DrawPreCluster");
            Cluster* cluster = mClustersToDraw[i];
            mCommandList->SetPipelineState(mPSOs["color"]);
            mCommandList->SetGraphicsRootSignature(mRootSignatures["color"]);

            mCommandList->IASetVertexBuffers(0, 1, &cluster->mGeo->VertexBufferView());
            mCommandList->IASetIndexBuffer(&cluster->mGeo->IndexBufferView());
            mCommandList->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            mCommandList->SetGraphicsRootDescriptorTable(0, mDescriptorHeap->GetGPUDescriptorHandleForHeapStart());

            mCommandList->DrawIndexedInstanced(cluster->mGeo->IndexCount, 1, 0, 0, 0);
        }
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

void NaniteLevelCullCPUApp::BuildShadersAndInputLayout()
{
	HRESULT hr = S_OK;

    mDxcByteCodes["colorVS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\color.hlsl", nullptr, 0, L"VS", L"vs_6_6");
    mDxcByteCodes["colorPS"] = d3dUtil::DxcCompileShader(L"NaniteVision\\color.hlsl", nullptr, 0, L"PS", L"ps_6_6");

	mInputLayout =
	{
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
	};

}

void NaniteLevelCullCPUApp::BuildPSO()
{
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc;
        ZeroMemory(&psoDesc, sizeof(D3D12_GRAPHICS_PIPELINE_STATE_DESC));
        psoDesc.InputLayout = { mInputLayout.data(), (uint)mInputLayout.size() };
        psoDesc.pRootSignature = mRootSignatures["color"];
        psoDesc.VS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["colorVS"]->GetBufferPointer()),
            mDxcByteCodes["colorVS"]->GetBufferSize()
        };
        psoDesc.PS =
        {
            reinterpret_cast<BYTE*>(mDxcByteCodes["colorPS"]->GetBufferPointer()),
            mDxcByteCodes["colorPS"]->GetBufferSize()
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
        ThrowIfFailed(md3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&mPSOs["color"])));
    }
}

void NaniteLevelCullCPUApp::BuildDescriptorHeaps()
{
    D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
    srvHeapDesc.NumDescriptors = 1;
    srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ThrowIfFailed(md3dDevice->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&mDescriptorHeap)));
}

void NaniteLevelCullCPUApp::BuildConstantBuffers()
{
    mObjectCB = std::make_unique<UploadBuffer<ObjectConstants>>(md3dDevice, 1, true);

    UINT objCBByteSize = d3dUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));

    D3D12_GPU_VIRTUAL_ADDRESS cbAddress = mObjectCB->Resource()->GetGPUVirtualAddress();
    // Offset to the ith object constant buffer in the buffer.
    int CBufIndex = 0;
    cbAddress += CBufIndex * objCBByteSize;

    D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc;
    cbvDesc.BufferLocation = cbAddress;
    cbvDesc.SizeInBytes = d3dUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));

    mCbvOffset = 0;
    CD3DX12_CPU_DESCRIPTOR_HANDLE hCbvCpuDescriptor = CD3DX12_CPU_DESCRIPTOR_HANDLE(mDescriptorHeap->GetCPUDescriptorHandleForHeapStart(), mCbvOffset, mCbvSrvDescriptorSize);
    md3dDevice->CreateConstantBufferView(
        &cbvDesc,
        hCbvCpuDescriptor);
}

void NaniteLevelCullCPUApp::BuildRootSignature()
{
    {
        CD3DX12_ROOT_PARAMETER slotRootParameter[1];

        // Create a single descriptor table of CBVs.
        CD3DX12_DESCRIPTOR_RANGE cbvTable;
        cbvTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);
        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable);

        // A root signature is an array of root parameters.
        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(1, slotRootParameter, 0, nullptr,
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
            IID_PPV_ARGS(&mRootSignatures["color"])));
    }
}

void NaniteLevelCullCPUApp::BuildBuffers()
{
    
}
