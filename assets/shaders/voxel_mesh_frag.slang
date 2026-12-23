/**
 * @file voxel_mesh_frag.slang
 * @author dario
 * @date 01 Nov 2026
 */

// own module since intel drivers crash compiling it from the mesh module
import voxel;
import lighting;

[shader("fragment")]
[earlydepthstencil]
FSOutput meshQuadFragmentMain(QuadVSOutput input)
{
    return shadeQuad(input);
}
