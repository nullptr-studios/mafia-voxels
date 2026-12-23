/**
 * @file gi_frame.slang
 * @author dario
 * @date 29 Nov 2026
 */

import gi_clip_common;

[[vk::binding(24, 0)]]
StructuredBuffer<GiClipFrame> gGiClipFrame;

static const float kGiClipConeLift = 1.5;

float giClipCellAt(GiClipFrame frame, float3 worldPosition)
{
    return frame.levels[0].w * exp2(min(giClipLevelSoft(frame, worldPosition), float(frame.size.y - 1u)));
}

float giIntensity()
{
    return gGiClipFrame[0].camera.w;
}

bool giClipCovers(float3 worldPosition)
{
    const GiClipFrame frame = gGiClipFrame[0];
    return frame.size.z != 0u && giClipLevelSoft(frame, worldPosition) < float(kGiClipMaxLevels);
}

float giContactReach(float3 worldPosition)
{
    return kGiClipConeLift * giClipCellAt(gGiClipFrame[0], worldPosition);
}
