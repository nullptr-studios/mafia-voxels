/**
 * @file glass_common.slang
 * @author dario
 * @date 21 Oct 2026
 */

static const float kGlassTintVoxels = 4.0;

static const float kDefaultIor = 1.5;

float3 glassPathFilter(float3 albedo, float alpha, float voxels)
{
    return pow(max(albedo, float3(0.01, 0.01, 0.01)), alpha * max(voxels, 0.0) / kGlassTintVoxels);
}

float glassScatter(float alpha, float roughness)
{
    return alpha * roughness;
}

float iorF0(float ior)
{
    const float r = (ior - 1.0) / (ior + 1.0);
    return r * r;
}

float glassIor(uint iorByte)
{
    return iorByte == 0u ? kDefaultIor : 1.0 + float(iorByte) / 100.0;
}
