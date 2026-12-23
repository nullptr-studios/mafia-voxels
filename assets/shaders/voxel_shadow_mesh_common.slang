/**
 * @file voxel_shadow_mesh_common.slang
 * @author dario
 * @date 19 Oct 2026
 */

import shadow_views;

struct ShadowMeshPush
{
    uint instanceIndex;
    uint viewIndex;
    uint viewCount;
    uint directional;
};

[[vk::push_constant]]
ShadowMeshPush gPush;
