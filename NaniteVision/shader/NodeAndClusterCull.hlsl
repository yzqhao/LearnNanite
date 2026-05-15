//BVH 并行遍历与可见 Cluster 选择
cbuffer globalConstants : register(b0)
{
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    float4x4 ModelMatrix;
    uint4 GlobalConstants_Misc0; //x=>MipLevel
    float4 Nanite_ViewOrigin; //=>FNaniteView
    float4 Nanite_ViewForward; //=>FNaniteView.ViewForward
};
struct FQueueState
{
    uint mTotalClusterCount;
	// 0
    uint mClusterWriteOffset;
	// 1
};
ByteAddressBuffer HierarchyBuffer : register(t0); // BVH压缩数据，对应.bvh文件
ByteAddressBuffer CurrentIndirectArgs : register(t1); //当前轮次需要处理的 BVH 节点索引列表（间接绘制参数）
//PackedHierarchyNode : 208 bytes => 52 uint => 13 uint(child) x 4
RWByteAddressBuffer OutResult : register(u0); //本轮遍历的结果（下一轮的节点偏移、Cluster 数量等）
RWStructuredBuffer<FQueueState> QueueState : register(u1); //全局队列状态（总 Cluster 数、Cluster 写入偏移）
RWByteAddressBuffer OutMainAndPostNodeAndClusterBatches : register(u2); //核心输出缓冲区 —— 前半部分存可见 Cluster，后半部分存下一轮的 BVH 子节点

#define USE_MANUAL_LOD_LEVEL 0u
#define NANITE_MAX_BVH_NODE_FANOUT_BITS						2
#define NANITE_MAX_BVH_NODE_FANOUT_MASK						((1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)-1)
#define NANITE_MAX_BVH_NODE_FANOUT							(1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)
#define NANITE_BVH_NODE_ENABLE_MASK							((1 << NANITE_MAX_BVH_NODE_FANOUT)-1)
#define HIERARCHY_NODE_SLICE_SIZE	((4 + 4 + 4 + 1) * 4 * NANITE_MAX_BVH_NODE_FANOUT)  //单个BVH子节点切片的字节大小（压缩存储的单位）

#define NANITE_MAX_CLUSTERS_PER_GROUP_BITS					9
#define NANITE_MAX_GROUP_PARTS_BITS							5
#define NANITE_MAX_RESOURCE_PAGES_BITS						16 // 2GB of 32kb root pages or 4GB of 64kb streaming pages

struct FHierarchyNodeSlice
{
    float4 LODBounds;
    float3 BoxBoundsCenter;
    float3 BoxBoundsExtent;
    float MinLODError;
    float MaxParentLODError;
    uint ChildStartReference; // Can be node (index) or cluster (page:cluster)  子节点/Cluster 引用（高24位=页索引，低8位=页内偏移）
	uint NumChildren;          // 子节点/Cluster 数量
    uint StartPageIndex;       // 起始资源页索引
    uint NumPages;             // 占用资源页数量/mip level
    bool bEnabled;             // 节点是否启用
    bool bLoaded;              // 节点关联的资源是否已加载
    bool bLeaf;                // 是否是叶子节点（true=Cluster，false=内部BVH节点）};
};

uint BitFieldExtractU32(uint Data, uint Size, uint Offset)
{
	// Shift amounts are implicitly &31 in HLSL, so they should be optimized away on most platforms
	// In GLSL shift amounts < 0 or >= word_size are undefined, so we better be explicit
    Size &= 31;
    Offset &= 31;
    return (Data >> Offset) & ((1u << Size) - 1u);
}

//存储可见 Cluster
void StoreCluster(inout uint inClusterOffset, FHierarchyNodeSlice inHierarchyNodeSlice)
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
        OutMainAndPostNodeAndClusterBatches.Store2(inClusterOffset * 8u, uint2(pageIndex, localClusterPageIndex));
        inClusterOffset++;
    }
}

FHierarchyNodeSlice UnpackHierarchyNodeSlice(uint4 RawData0, uint4 RawData1, uint4 RawData2, uint RawData3)
{
    const uint4 Misc0 = RawData1;
    const uint4 Misc1 = RawData2;
    const uint Misc2 = RawData3;

    FHierarchyNodeSlice Node;
    Node.LODBounds = asfloat(RawData0);

    Node.BoxBoundsCenter = asfloat(Misc0.xyz);
    Node.BoxBoundsExtent = asfloat(Misc1.xyz);

    Node.MinLODError = f16tof32(Misc0.w);
    Node.MaxParentLODError = f16tof32(Misc0.w >> 16);
    Node.ChildStartReference = Misc1.w; // When changing this, remember to also update StoreHierarchyNodeChildStartReference
    Node.bLoaded = (Misc1.w != 0xFFFFFFFFu);

    Node.NumChildren = BitFieldExtractU32(Misc2, NANITE_MAX_CLUSTERS_PER_GROUP_BITS, 0);
    Node.NumPages = BitFieldExtractU32(Misc2, NANITE_MAX_GROUP_PARTS_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS);
    Node.StartPageIndex = BitFieldExtractU32(Misc2, NANITE_MAX_RESOURCE_PAGES_BITS, NANITE_MAX_CLUSTERS_PER_GROUP_BITS + NANITE_MAX_GROUP_PARTS_BITS);
    Node.bEnabled = Misc2 != 0u;
    Node.bLeaf = Misc2 != 0xFFFFFFFFu;

    return Node;
}

FHierarchyNodeSlice GetHierarchyNodeSlice(ByteAddressBuffer InputBuffer, uint NodeIndex, uint ChildIndex)
{
    const uint BaseAddress = NodeIndex * HIERARCHY_NODE_SLICE_SIZE;

    const uint4 RawData0 = InputBuffer.Load4(BaseAddress + 16 * ChildIndex);
    const uint4 RawData1 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 16) + 16 * ChildIndex);
    const uint4 RawData2 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 32) + 16 * ChildIndex);
    const uint RawData3 = InputBuffer.Load(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 48) + 4 * ChildIndex);
	
    return UnpackHierarchyNodeSlice(RawData0, RawData1, RawData2, RawData3);
}

//frustum volumen vs sphere,bvh node and cluster
//view space,world space
//计算包围球的屏幕投影尺度
//基于透视投影的几何关系，计算包围球在屏幕上的投影大小，投影越大，需要的 LOD 精度越高。
float2 GetProjectionScales(float4 inSphereWS)
{
    if (ProjectionMatrix[3][3] >= 1.0f)
    { //not ortho
        return float2(1.0f, 1.0f);
    }
	//translated world
	//min z(0.1) * 0.1,max(0.9) z * 100.0
    // 2. 透视投影：计算包围球在屏幕上的投影尺度
    float3 center = inSphereWS.xyz;
    float radius = inSphereWS.w;
    // 计算球心到相机的距离
    float distanceToSphereCenterSq = dot(center, center);
    float distanceToSphereCenter = sqrt(distanceToSphereCenterSq);
    // 计算球心在视图空间的 Z 坐标
    float zVS = dot(Nanite_ViewForward.xyz, center);
    // 计算球心在视图空间的 X 坐标（垂直于视线方向）
    float xVSSq = distanceToSphereCenterSq - zVS * zVS;
    float xVS = sqrt(max(0.0f, xVSSq));
    // 计算到切线点的距离（用于投影尺度）
    float distanceToTangentPointSq = distanceToSphereCenterSq - radius * radius;
    float distanceToTangentPoint = sqrt(max(0.0f, distanceToTangentPointSq));
    // 计算投影尺度的上下界
    float sinTheta = radius / distanceToSphereCenter;
    float cosTheta = distanceToTangentPoint / distanceToSphereCenter;
    float a = (-sinTheta * xVS + cosTheta * zVS) / distanceToSphereCenter;
    float b = (sinTheta * xVS + cosTheta * zVS) / distanceToSphereCenter;
    // 限制最小 Z 距离（避免近裁剪面问题）
    float minZ = max(10.0f, zVS - radius);  //10.0f near plane
    float maxZ = max(10.0f, zVS + radius);
    if (zVS + radius > 10.0f)
        return float2(minZ * a, maxZ * b);
    return float2(0.0f, 0.0f);
}

//判断当前节点的精度是否足够
bool ShouldVisitChild(FHierarchyNodeSlice inHierarchyNodeSlice)
{
	// 1. 计算包围球在屏幕上的投影尺度
    float3 boundingSphere = inHierarchyNodeSlice.LODBounds.xyz;	// 包围球球心
    float4 boundingSpherePositionWS = mul(ModelMatrix, float4(boundingSphere, 1.0f));
	// 球心左边：转换到相机空间。是包围球，只有1个点，直接减去相机位置就是转换到相机空间
    boundingSpherePositionWS = float4(boundingSpherePositionWS.xyz - Nanite_ViewOrigin.xyz, 1.0f);
	//QEM : Quadric Error Metrics,METIS
    float2 projectionScales = GetProjectionScales(float4(boundingSpherePositionWS.xyz, inHierarchyNodeSlice.LODBounds.w));
    float lodScale = Nanite_ViewOrigin.w;
    float threshold = lodScale * inHierarchyNodeSlice.MaxParentLODError;
	// 2. LOD决策：如果投影尺度 ≤ 父节点最大误差，说明需要进入子节点
    if (projectionScales.x <= threshold)
    {
		//projectionScales.y>minLODError
        return true;
    }
    return false;
}

struct NextClusterSelectionArgs
{
    uint mNextArgOffset;
    uint mNextArgCount;
    bool mIsNextArgOffsetInited;
};

uint VisitBVHNode(FHierarchyNodeSlice inHierarchyNodeSlice,
	inout NextClusterSelectionArgs inNextClusterSelectionArgs,
	inout uint inNodeOffset, //shared space
	inout uint inClusterOffset)
{
	//inHierarchyNodeSlice => BVH Node index
	//					   => Clusters
	//BVH Node index : true => inHierarchyNodeSlice.ChildStartReference , false => stop
	//Clusters : true => StoreCluster , false => stop
    bool bShouldVisitChild = ShouldVisitChild(inHierarchyNodeSlice);
    if (USE_MANUAL_LOD_LEVEL == 1u)
    {
        bShouldVisitChild = true;
    }
	// 情况1：需要进入子节点，且是内部节点，且子节点已加载
    if (bShouldVisitChild && !inHierarchyNodeSlice.bLeaf && inHierarchyNodeSlice.ChildStartReference != 0u)
    {
        if (!inNextClusterSelectionArgs.mIsNextArgOffsetInited)
        {
            inNextClusterSelectionArgs.mIsNextArgOffsetInited = true;
            inNextClusterSelectionArgs.mNextArgOffset = inNodeOffset;
        }
        OutMainAndPostNodeAndClusterBatches.Store(inNodeOffset * 4 + 1024 * 8, inHierarchyNodeSlice.ChildStartReference);
        inNextClusterSelectionArgs.mNextArgCount++;
        inNodeOffset++;
    }
    else	// 情况2：当前节点精度足够，直接存储Cluster
    {
        if (bShouldVisitChild)
        {
            if (USE_MANUAL_LOD_LEVEL == 1u)
            {
                if (GlobalConstants_Misc0.x == inHierarchyNodeSlice.NumPages)
                {
                    StoreCluster(inClusterOffset, inHierarchyNodeSlice);
                    return inHierarchyNodeSlice.NumChildren;
                }
            }
            else
            {
                StoreCluster(inClusterOffset, inHierarchyNodeSlice);
                return inHierarchyNodeSlice.NumChildren;
            }
        }
    }
    return 0;
}

//View Direction (World Space),depth
//Translated World
//View Matrix : RotationScale + Translate + ViewForward
//Projection Matrix,fov : y => x : x,y,z
[numthreads(1, 1, 1)] //1 -> wave : 32
void CS()
{
    //hierarchy node -> cluster :index , work graph
    //hierarchy node -> child node -> OutResult
    //0->1091 : 1092 uint => 52 uint bvh node => 4 child [13 uint]
    uint totalClusterCount = 0u;

    NextClusterSelectionArgs nextClusterSelectionArgs;
    nextClusterSelectionArgs.mIsNextArgOffsetInited = false;
    nextClusterSelectionArgs.mNextArgOffset = 0u;
    nextClusterSelectionArgs.mNextArgCount = 0u;

    uint dataOffset = 20u;      //数据从第5位开始写
    uint currentArgOffset = 0u;
    uint currentStartIndexDataOffset = CurrentIndirectArgs.Load(dataOffset);
    uint currentArgCount = CurrentIndirectArgs.Load(dataOffset + 4);
	//cluster => uint2(pageIndex,clusterIndex) => 8byte
	
	//OutMainAndPostNodeAndClusterBatches:c0,c1 ... cn,1024 => node, 0,1,10,18,20
    uint currentWorkIndirectNodeOffset = currentStartIndexDataOffset + currentArgCount;
    uint clusterOffset = QueueState[0].mClusterWriteOffset;
	//while(true){
    for (uint i = 0; i < currentArgCount; i++)
    {
        uint currentNodeIndex = OutMainAndPostNodeAndClusterBatches.Load(2048 * 4 + (currentStartIndexDataOffset + i) * 4);
        FHierarchyNodeSlice hierarchyNodeSlice = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 0u);
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset);
        hierarchyNodeSlice = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 1u);
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset);
        hierarchyNodeSlice = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 2u);
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset);
        hierarchyNodeSlice = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 3u);
        totalClusterCount += VisitBVHNode(hierarchyNodeSlice, nextClusterSelectionArgs, currentWorkIndirectNodeOffset, clusterOffset);
    }

    QueueState[0].mTotalClusterCount = clusterOffset;
    QueueState[0].mClusterWriteOffset = clusterOffset;
    OutResult.Store4(0, uint4(384u, clusterOffset, 0u, 0u));
    OutResult.Store4(dataOffset, uint4(currentStartIndexDataOffset + currentArgCount,
		currentWorkIndirectNodeOffset - currentStartIndexDataOffset - currentArgCount, 0u, 0u));
}