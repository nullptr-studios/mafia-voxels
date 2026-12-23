/**
 * @file gi_sample.slang
 * @author dario
 * @date 25 Oct 2026
 */

import gi_common;
import gi_clip_common;
__exported import gi_frame;

[[vk::binding(25, 0)]]
Sampler3D gGiClipRadiance[kGiClipMaxLevels * kGiClipFaces];

[[vk::binding(26, 0)]]
Sampler3D gGiClipOpacity[kGiClipMaxLevels];

[[vk::binding(27, 0)]]
Sampler3D gGiClipAmbient[kGiClipMaxLevels * kGiClipFaces];

static const float kGiClipConeSpread = 1.1547;
static const uint kGiClipConeSteps = 10u;
static const float kGiClipConeBias = 0.0;
static const float kGiClipFaceWeight = 1e-4;
static const uint kGiClipSmoothLevels = 1u;

float4 giClipSample(GiClipFrame frame, uint level, float lod, float3 world, float3 direction)
{
    // repeat sampler does the toroidal wrap
    const float3 uvw = world / (frame.levels[level].w * float(frame.size.x));
    const float3 blocked = gGiClipOpacity[NonUniformResourceIndex(level)].SampleLevel(uvw, lod).xyz;
    const float3 weight = direction * direction;
    const float opacity = dot(weight, blocked);
    if (opacity <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const uint base = level * kGiClipFaces;
    float3 radiance = float3(0.0, 0.0, 0.0);
    [unroll]
    for (uint axis = 0u; axis < 3u; ++axis)
    {
        if (weight[axis] > kGiClipFaceWeight)
        {
            const uint face = base + axis * 2u + (direction[axis] > 0.0 ? 1u : 0u);
            radiance += weight[axis] * gGiClipRadiance[NonUniformResourceIndex(face)].SampleLevel(uvw, lod).rgb;
        }
    }
    return float4(radiance, opacity);
}

float4 giClipSmoothTap(float3 cell, float3 f, float cells, uint tap)
{
    const float3 after = 0.5 * (0.5 + f) * (0.5 + f);
    const float3 near = 1.0 - after;
    const float3 before = 0.5 * (0.5 - f) * (0.5 - f);
    const bool3 far = bool3((tap & 1u) != 0u, (tap & 2u) != 0u, (tap & 4u) != 0u);
    const float3 share = select(far, after, near);
    const float3 at = select(far, cell + 1.5, cell - 0.5 + (near - before) / near);
    return float4(at / cells, share.x * share.y * share.z);
}

float4 giClipSampleSmooth(GiClipFrame frame, uint level, float3 world, float3 direction)
{
    const float cells = float(frame.size.x);
    const float3 p = world / frame.levels[level].w;
    const float3 cell = floor(p);
    const float3 f = p - cell - 0.5;

    float3 blocked = float3(0.0, 0.0, 0.0);
    for (uint tap = 0u; tap < 8u; ++tap)
    {
        const float4 read = giClipSmoothTap(cell, f, cells, tap);
        blocked += read.w * gGiClipOpacity[NonUniformResourceIndex(level)].SampleLevel(read.xyz, 0.0).xyz;
    }
    const float3 weight = direction * direction;
    const float opacity = dot(weight, blocked);
    if (opacity <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const uint3 face =
        level * kGiClipFaces + uint3(direction.x > 0.0 ? 1u : 0u, direction.y > 0.0 ? 3u : 2u, direction.z > 0.0 ? 5u : 4u);
    float3 radiance = float3(0.0, 0.0, 0.0);
    for (uint tap = 0u; tap < 8u; ++tap)
    {
        const float4 read = giClipSmoothTap(cell, f, cells, tap);
        [unroll]
        for (uint axis = 0u; axis < 3u; ++axis)
        {
            if (weight[axis] > kGiClipFaceWeight)
            {
                radiance += read.w * weight[axis] *
                            gGiClipRadiance[NonUniformResourceIndex(face[axis])].SampleLevel(read.xyz, 0.0).rgb;
            }
        }
    }
    return float4(radiance, opacity);
}

float giClipSolidShare(GiClipFrame frame, uint level, float3 world)
{
    const float3 uvw = world / (frame.levels[level].w * float(frame.size.x));
    return gGiClipOpacity[NonUniformResourceIndex(level)].SampleLevel(uvw, 0.0).w;
}

float4 giClipCone<let Smooth : int>(GiClipFrame frame, float3 origin, float3 direction, float start, float base)
{
    const float cell = frame.levels[0].w;
    const float last = float(frame.size.y - 1u);
    float t = start;
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    for (uint step = 0u; step < kGiClipConeSteps && sum.a < 0.98; ++step)
    {
        const float3 point = origin + direction * t;
        const float held = giClipLevelSoft(frame, point);
        if (held >= float(kGiClipMaxLevels))
        {
            break;
        }
        const float diameter = max(kGiClipConeSpread * t, cell);
        const float wanted = clamp(log2(diameter / cell) - kGiClipConeBias, max(min(held, last), base), last + float(frame.size.w));
        float4 sample;
        if (wanted > last)
        {
            sample = giClipSample(frame, uint(last), wanted - last, point, direction);
        }
        else
        {
            const uint fine = uint(floor(wanted));
            const uint coarse = min(fine + 1u, uint(last));
            const float blend = wanted - float(fine);
            if (Smooth > 0 && fine <= kGiClipSmoothLevels && coarse != fine)
            {
                sample = float4(0.0, 0.0, 0.0, 0.0);
                if (giClipSolidShare(frame, coarse, point) > 0.0)
                {
                    sample = giClipSampleSmooth(frame, fine, point, direction);
                    if (blend > 0.0)
                    {
                        sample = lerp(sample, giClipSample(frame, coarse, 0.0, point, direction), blend);
                    }
                }
            }
            else if (blend > 0.0 && coarse != fine)
            {
                sample = giClipSample(frame, coarse, 0.0, point, direction);
                if (sample.a > 0.0)
                {
                    sample = lerp(giClipSample(frame, fine, 0.0, point, direction), sample, blend);
                }
            }
            else
            {
                sample = giClipSample(frame, fine, 0.0, point, direction);
            }
        }
        sum += (1.0 - sum.a) * sample;
        t += max(diameter, cell * exp2(wanted));
    }
    return sum;
}

float4 giClipGather<let Smooth : int>(GiClipFrame frame, float3 worldPosition, float3 normal, float turn, float base, float jitter)
{
    const float cell = frame.levels[0].w * exp2(base);
    const float3 origin = worldPosition + normal * (kGiClipConeLift * cell);
    const float side = normal.z >= 0.0 ? 1.0 : -1.0;
    const float a = -1.0 / (side + normal.z);
    const float b = normal.x * normal.y * a;
    const float3 tangent = float3(1.0 + side * normal.x * normal.x * a, side * b, -side * normal.x);
    const float3 bitangent = float3(b, side + normal.y * normal.y * a, -normal.y);

    const float start = jitter * cell;
    float4 cone = giClipCone<Smooth>(frame, origin, normal, start, base);
    float4 gathered = 0.25 * float4(cone.rgb, 1.0 - cone.a);
    const uint sides = Smooth > 0 ? 5u : 3u;
    const float spacing = 6.28318531 / float(sides);
    const float share = 0.75 / float(sides);
    for (uint i = 0u; i < sides; ++i)
    {
        const float angle = (float(i) + turn) * spacing;
        const float3 direction = normal * 0.5 + (tangent * cos(angle) + bitangent * sin(angle)) * 0.8660254;
        cone = giClipCone<Smooth>(frame, origin, direction, start, base);
        gathered += share * float4(cone.rgb, 1.0 - cone.a);
    }
    return gathered;
}

bool sampleGiClipmap(
    float3 worldPosition, float3 normal, float turn, out float3 irradiance, out float sky, float jitter = 0.0,
    bool denoised = false)
{
    irradiance = float3(0.0, 0.0, 0.0);
    sky = 0.0;
    const GiClipFrame frame = gGiClipFrame[0];
    if (frame.size.z == 0u)
    {
        return false;
    }
    const float soft = giClipLevelSoft(frame, worldPosition);
    if (soft >= float(kGiClipMaxLevels))
    {
        return false;
    }
    const float last = float(frame.size.y - 1u);
    const float base = floor(min(soft, last));
    const float fade = min(soft, last) - base;
    float4 gathered;
    if (denoised)
    {
        const float pick = frac(turn + jitter * 0.618034);
        gathered = giClipGather<0>(frame, worldPosition, normal, turn, fade > pick ? base + 1.0 : base, jitter);
    }
    else
    {
        gathered = giClipGather<1>(frame, worldPosition, normal, turn, base, jitter);
        if (fade > 0.0)
        {
            gathered = lerp(gathered, giClipGather<1>(frame, worldPosition, normal, turn, base + 1.0, jitter), fade);
        }
    }
    irradiance = gathered.rgb;
    sky = gathered.a;
    return true;
}

bool sampleGiClipmapCheap(float3 worldPosition, float3 normal, out float3 irradiance, out float sky)
{
    irradiance = float3(0.0, 0.0, 0.0);
    sky = 0.0;
    const GiClipFrame frame = gGiClipFrame[0];
    if (frame.size.z == 0u)
    {
        return false;
    }
    const float soft = giClipLevelSoft(frame, worldPosition);
    if (soft >= float(kGiClipMaxLevels))
    {
        return false;
    }
    const float base = ceil(min(soft, float(frame.size.y - 1u)));
    const float3 origin = worldPosition + normal * (kGiClipConeLift * frame.levels[0].w * exp2(base));
    const float4 cone = giClipCone<0>(frame, origin, normal, 0.0, base);
    irradiance = cone.rgb;
    sky = 1.0 - cone.a;
    return true;
}

bool giIrradianceCheap(float3 worldPosition, float3 normal, out float3 irradiance, out float sky)
{
    return sampleGiClipmapCheap(worldPosition, normal, irradiance, sky);
}

bool giIrradiance(float3 worldPosition, float3 normal, float turn, out float3 irradiance, out float sky)
{
    return sampleGiClipmap(worldPosition, normal, turn, irradiance, sky);
}

float4 giClipAmbientAt(GiClipFrame frame, uint level, float3 worldPosition, float3 normal)
{
    const float3 uvw = worldPosition / (frame.levels[level].w * float(frame.size.x));
    const float share = gGiClipOpacity[NonUniformResourceIndex(level)].SampleLevel(uvw, 0.0).w;
    const float3 weight = normal * normal;
    const uint base = level * kGiClipFaces;
    float3 irradiance = float3(0.0, 0.0, 0.0);
    [unroll]
    for (uint axis = 0u; axis < 3u; ++axis)
    {
        const uint face = base + axis * 2u + (normal[axis] > 0.0 ? 0u : 1u);
        irradiance += weight[axis] * gGiClipAmbient[NonUniformResourceIndex(face)].SampleLevel(uvw, 0.0).rgb;
    }
    return float4(irradiance, share);
}

bool sampleGiClipAmbient(float3 worldPosition, float3 normal, bool blendLevels, out float3 irradiance)
{
    irradiance = float3(0.0, 0.0, 0.0);
    const GiClipFrame frame = gGiClipFrame[0];
    if (frame.size.z == 0u)
    {
        return false;
    }
    const float soft = giClipLevelSoft(frame, worldPosition);
    if (soft >= float(kGiClipMaxLevels))
    {
        return false;
    }
    const float last = float(frame.size.y - 1u);
    const float level = min(soft, last);
    const uint fine = uint(floor(level));
    float4 ambient = giClipAmbientAt(frame, fine, worldPosition, normal);
    if (blendLevels && level > float(fine))
    {
        ambient = lerp(ambient, giClipAmbientAt(frame, fine + 1u, worldPosition, normal), level - float(fine));
    }
    if (ambient.a < 0.05)
    {
        return false;
    }
    irradiance = ambient.rgb / ambient.a;
    return true;
}

bool giHitIrradiance(float3 worldPosition, float3 normal, out float3 irradiance)
{
    return sampleGiClipAmbient(worldPosition, normal, true, irradiance);
}

bool giHitIrradianceNearest(float3 worldPosition, float3 normal, out float3 irradiance)
{
    return sampleGiClipAmbient(worldPosition, normal, false, irradiance);
}

float4 giFull(float3 worldPosition, float3 normal)
{
    float3 irradiance;
    float sky;
    return giIrradiance(worldPosition, normal, 0.0, irradiance, sky) ? float4(irradiance, sky) : float4(0.0, 0.0, 0.0, -1.0);
}

float4 giCheap(float3 worldPosition, float3 normal)
{
    float3 irradiance;
    float sky;
    return giIrradianceCheap(worldPosition, normal, irradiance, sky) ? float4(irradiance, sky) : float4(0.0, 0.0, 0.0, -1.0);
}
