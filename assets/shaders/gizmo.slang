/**
 * @file gizmo.slang
 * @author Xein
 * @date 21 Dec 2026
 *
 * The editor's transform gizmo, drawn by GizmoPass over the finished image.
 *
 * Lines arrive as six corners each and are widened here into screen-space
 * quads, so their width is in output pixels whatever the distance. Triangles
 * are flat shaded from the camera direction. Every draw runs twice against
 * the scene depth: once where the gizmo is hidden (`occluded` = 1, stippled
 * and faded) and once where it is in front (`occluded` = 0, solid).
 */

struct GizmoPush
{
    float4x4 viewProjection;
    // xyz camera position, w 1 when orthographic
    float4 eye;
    // xyz camera forward
    float4 forward;
    // output size in pixels
    float2 viewport;
    // 1 for the draw behind the scene, 0 for the one in front
    float occluded;
    float pad0;
};

[[vk::push_constant]]
GizmoPush gPush;

// lines fade over this many pixels at their sides
static const float kEdgeSoftness = 1.0;
static const float kDashOn = 6.0;
static const float kDashPeriod = 10.0;
static const float kOccludedAlpha = 0.6;
static const float kMinClipW = 1e-4;

// hidden parts keep two diagonals out of every four
bool stippledOut(float2 pixel)
{
    return gPush.occluded > 0.5 && ((int(pixel.x) + int(pixel.y)) % 4) >= 2;
}

float occludedAlpha()
{
    return gPush.occluded > 0.5 ? kOccludedAlpha : 1.0;
}

// ---- lines

struct LineInput
{
    [[vk::location(0)]] float3 a;
    [[vk::location(1)]] float3 b;
    [[vk::location(2)]] float4 color;
    // x end (0 start, 1 end), y side (-1 or 1), z width in pixels, w 1 when dotted
    [[vk::location(3)]] float4 params;
};

struct LineOutput
{
    float4 position : SV_Position;
    [[vk::location(0)]] float4 color : COLOR0;
    // x pixels along the line from its start, y pixels across from its centre
    [[vk::location(1)]] noperspective float2 local : TEXCOORD0;
    // x half width in pixels, y 1 when dotted
    [[vk::location(2)]] nointerpolation float2 style : TEXCOORD1;
};

// moves a clip-space end in front of the eye so it can be divided by w
float4 clipToEye(float4 self, float4 other)
{
    if (self.w >= kMinClipW)
    {
        return self;
    }
    return lerp(self, other, (kMinClipW - self.w) / (other.w - self.w));
}

[shader("vertex")]
LineOutput lineVertex(LineInput input)
{
    LineOutput output;
    output.color = input.color;

    float4 clipA = mul(gPush.viewProjection, float4(input.a, 1.0));
    float4 clipB = mul(gPush.viewProjection, float4(input.b, 1.0));
    if (clipA.w < kMinClipW && clipB.w < kMinClipW)
    {
        // all behind the eye: every corner on one point, nothing rasterises
        output.position = float4(2.0, 2.0, 0.0, 1.0);
        output.local = float2(0.0, 0.0);
        output.style = float2(0.0, 0.0);
        return output;
    }
    clipA = clipToEye(clipA, clipB);
    clipB = clipToEye(clipB, clipA);

    const float2 halfViewport = gPush.viewport * 0.5;
    const float2 screenA = clipA.xy / clipA.w * halfViewport;
    const float2 screenB = clipB.xy / clipB.w * halfViewport;
    const float2 delta = screenB - screenA;
    const float len = length(delta);
    const float2 dir = len > 1e-4 ? delta / len : float2(1.0, 0.0);
    const float2 across = float2(-dir.y, dir.x);

    const float halfWidth = max(input.params.z * 0.5, 0.5);
    const float sideReach = halfWidth + kEdgeSoftness;
    const bool atEnd = input.params.x > 0.5;
    const float side = input.params.y;

    // square caps half the width long so ring segments meet without gaps
    const float2 offset = across * side * sideReach + dir * (atEnd ? halfWidth : -halfWidth);
    float4 clip = atEnd ? clipB : clipA;
    clip.xy += offset / halfViewport * clip.w;

    output.position = clip;
    output.local = float2(atEnd ? len + halfWidth : -halfWidth, side * sideReach);
    output.style = float2(halfWidth, input.params.w);
    return output;
}

[shader("fragment")]
float4 lineFragment(LineOutput input) : SV_Target0
{
    if (stippledOut(input.position.xy))
    {
        discard;
    }
    if (input.style.y > 0.5)
    {
        const float phase = input.local.x - floor(input.local.x / kDashPeriod) * kDashPeriod;
        if (phase >= kDashOn)
        {
            discard;
        }
    }

    // full inside the width, fading to nothing over the outer pixel
    const float coverage = saturate(input.style.x + kEdgeSoftness * 0.5 - abs(input.local.y));
    float4 color = input.color;
    color.a *= coverage * occludedAlpha();
    if (color.a <= 0.0)
    {
        discard;
    }
    return color;
}

// ---- triangles

struct TriangleInput
{
    [[vk::location(0)]] float3 position;
    [[vk::location(1)]] float3 normal;
    [[vk::location(2)]] float4 color;
};

struct TriangleOutput
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 world : TEXCOORD0;
    [[vk::location(1)]] nointerpolation float3 normal : NORMAL0;
    [[vk::location(2)]] nointerpolation float4 color : COLOR0;
};

[shader("vertex")]
TriangleOutput triangleVertex(TriangleInput input)
{
    TriangleOutput output;
    output.position = mul(gPush.viewProjection, float4(input.position, 1.0));
    output.world = input.position;
    output.normal = input.normal;
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 triangleFragment(TriangleOutput input) : SV_Target0
{
    if (stippledOut(input.position.xy))
    {
        discard;
    }

    const float3 viewDir = gPush.eye.w > 0.5 ? normalize(gPush.forward.xyz) : normalize(input.world - gPush.eye.xyz);
    float3 normal = input.normal;
    // a plane square seen from behind lights like its front
    if (dot(normal, -viewDir) < 0.0)
    {
        normal = -normal;
    }
    const float shade = 0.55 + 0.45 * saturate(dot(normal, -viewDir));

    float4 color = input.color;
    color.rgb *= shade;
    color.a *= occludedAlpha();
    return color;
}
