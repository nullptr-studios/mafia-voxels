/**
 * @file shadow_views.slang
 * @author dario
 * @date 19 Oct 2026
 */

// must match renderer::shadows::k_max_shadow_views
static const uint kMaxShadowViews = 228;

struct ShadowUBO
{
    float4x4 viewProjection[kMaxShadowViews];
    float4x4 inverseViewProjection[kMaxShadowViews];
};

[[vk::binding(0, 0)]]
ConstantBuffer<ShadowUBO> gShadow;
