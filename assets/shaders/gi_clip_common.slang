/**
 * @file gi_clip_common.slang
 * @author dario
 * @date 12 Nov 2026
 */

static const uint kGiClipMaxLevels = 6u;
static const uint kGiClipFaces = 6u;

struct GiClipFrame
{
    float4x4 inverseViewProjection;
    float4 camera;
    float4 levels[kGiClipMaxLevels];
    uint4 size;
};

int3 giClipWrap(int3 cell, int resolution)
{
    // unsigned since drivers get signed remainder of negative cell wrong
    return int3(uint3(cell + resolution * 65536) % uint(resolution));
}

uint giClipLevelAt(GiClipFrame frame, float3 world)
{
    const int resolution = int(frame.size.x);
    for (uint level = 0u; level < frame.size.y; ++level)
    {
        const float4 box = frame.levels[level];
        const int3 cell = int3(floor(world / box.w)) - int3(box.xyz);
        if (all(cell >= 1) && all(cell < resolution - 1))
        {
            return level;
        }
    }
    return kGiClipMaxLevels;
}

static const float kGiClipFade = 8.0;

float giClipLevelSoft(GiClipFrame frame, float3 world)
{
    const float reach = 0.5 * float(frame.size.x) - 3.0;
    const float3 offset = abs(world - frame.camera.xyz);
    const float distance = max(offset.x, max(offset.y, offset.z));
    for (uint level = 0u; level < frame.size.y; ++level)
    {
        const float inside = reach - distance / frame.levels[level].w;
        if (inside >= 0.0)
        {
            const bool last = level + 1u >= frame.size.y;
            return float(level) + (last ? 0.0 : saturate(1.0 - inside / kGiClipFade));
        }
    }
    return float(kGiClipMaxLevels);
}

bool giClipInner(GiClipFrame frame, uint level, int3 cell)
{
    if (level == 0u)
    {
        return false;
    }
    const int3 low = int3(frame.levels[level - 1u].xyz) >> 1;
    return all(cell >= low) && all(cell < low + int(frame.size.x) / 2);
}

int3 giClipFace(uint face)
{
    const int sign = (face & 1u) == 0u ? 1 : -1;
    const uint axis = face >> 1;
    return int3(axis == 0u ? sign : 0, axis == 1u ? sign : 0, axis == 2u ? sign : 0);
}

uint giClipPackFloat(float value, uint bits)
{
    const uint raw = asuint(max(value, 0.0));
    const int exponent = int((raw >> 23) & 0xFFu) - 112;
    if (exponent <= 0)
    {
        return 0u;
    }
    const uint mask = (1u << bits) - 1u;
    if (exponent >= 31)
    {
        return (30u << bits) | mask;
    }
    return (uint(exponent) << bits) | ((raw >> (23u - bits)) & mask);
}

uint giClipPackRadiance(float3 radiance)
{
    return giClipPackFloat(radiance.r, 6u) | (giClipPackFloat(radiance.g, 6u) << 11) | (giClipPackFloat(radiance.b, 5u) << 22);
}

float3 giClipCellCentre(GiClipFrame frame, uint level, int3 cell)
{
    return (float3(cell) + 0.5) * frame.levels[level].w;
}
