/**
 * @file voxel_mesh_window.slang
 * @author dario
 * @date 19 Oct 2026
 */

// never import this from a task stage
import voxel_mesh_common;

groupshared uint sFirstEntry;
groupshared uint sQuads[kMeshletQuads];

uint windowQuad(uint index)
{
    return sQuads[index];
}

struct WindowSink : IQuadSink
{
    uint next;
    uint windowStart;

    [mutating]
    void quad(uint packedQuad)
    {
        if (next - windowStart < kMeshletQuads)
        {
            sQuads[next - windowStart] = packedQuad;
        }
        ++next;
    }
}
