--[[
 * @file voxel.d.lua
 * @author Xein
 * @date 26 Sep 2026
]]

---@enum VoxelWriteValue
VoxelWrite = {
    Replace = 0,
    EmptyOnly = 1,
    SolidOnly = 2,
    Match = 3
}

---@class VoxelNode
---@field rebuilt_shape Signal0                Sent after a rebuild once editShape is done
---@field damaged       Signal2<integer, vec3> Sent when hits remove voxels with how many and where in the world
---@field broke_apart   Signal1<integer>       Sent when a piece breaks off with how many voxels it took
---@field emptied       Signal0                Sent when the last voxel is gone
---@field contact_begin Signal1<Node>          Sent when it starts touching another body
---@field contact_end   Signal1<Node>          Sent when it stops touching another body
---@field went_to_sleep Signal0                Sent when the body falls asleep
---@field woke_up       Signal0                Sent when the body wakes up
local VoxelNodeProxy = {}

---@return Asset
function VoxelNodeProxy:getModel() end

---@param model Asset
function VoxelNodeProxy:setModel(model) end

---@return Asset
function VoxelNodeProxy:getPalette() end

---@param palette Asset
function VoxelNodeProxy:setPalette(palette) end

---@return integer
function VoxelNodeProxy:paletteUid() end

function VoxelNodeProxy:editShape() end

---@param pos vec3
---@return integer
function VoxelNodeProxy:getVoxel(pos) end

---@return vec3
function VoxelNodeProxy:getSize() end

---@return vec3[] bounds Min then max or an empty list when there are no voxels
function VoxelNodeProxy:getBounds() end

---@return integer
function VoxelNodeProxy:getVoxelCount() end

---@param pos vec3
---@return vec3
function VoxelNodeProxy:worldToVoxel(pos) end

---@param pos vec3
---@return vec3
function VoxelNodeProxy:voxelToWorld(pos) end

---@param pos vec3
---@param id  integer
function VoxelNodeProxy:setVoxel(pos, id) end

---@param pos vec3
function VoxelNodeProxy:removeVoxel(pos) end

---@param min       vec3
---@param max       vec3
---@param id        integer
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:fillBox(min, max, id, mode, match_id) end

---@param center    vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:fillSphere(center, radius, id, mode, match_id) end

---@param a         vec3
---@param b         vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:fillCylinder(a, b, radius, id, mode, match_id) end

---@param a         vec3
---@param b         vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:fillLine(a, b, radius, id, mode, match_id) end

---@param min vec3
---@param max vec3
function VoxelNodeProxy:carveBox(min, max) end

---@param center vec3
---@param radius number
function VoxelNodeProxy:carveSphere(center, radius) end

---@param a      vec3
---@param b      vec3
---@param radius number
function VoxelNodeProxy:carveCylinder(a, b, radius) end

---@param a      vec3
---@param b      vec3
---@param radius number
function VoxelNodeProxy:carveLine(a, b, radius) end

---@param min vec3
---@param max vec3
---@param id  integer
function VoxelNodeProxy:paintBox(min, max, id) end

---@param center vec3
---@param radius number
---@param id     integer
function VoxelNodeProxy:paintSphere(center, radius, id) end

---@param from integer
---@param to   integer
function VoxelNodeProxy:replaceId(from, to) end

---@param point  vec3    Any point on the plane
---@param normal vec3
---@param side   integer 1 cuts where normal points and minus 1 cuts the other side
function VoxelNodeProxy:slice(point, normal, side) end

---@param pos      vec3    A voxel on the face
---@param normal   vec3    Snaps to the closest axis
---@param distance integer How many voxels to move it and negative pushes it in
function VoxelNodeProxy:extrudeFace(pos, normal, distance) end

---@param asset     Asset           A voxel model
---@param pos       vec3
---@param rotation? quat            Snaps to the closest right angle
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:stamp(asset, pos, rotation, mode, match_id) end

---@param min vec3
---@param max vec3
---@return integer region A number to hand to paste
function VoxelNodeProxy:copy(min, max) end

---@param region    integer         What copy gave back
---@param pos       vec3
---@param mode?     VoxelWriteValue What it is allowed to overwrite and Replace when left out
---@param match_id? integer         The only id that Match overwrites
function VoxelNodeProxy:paste(region, pos, mode, match_id) end

function VoxelNodeProxy:clearRegions() end

function VoxelNodeProxy:sleep() end

function VoxelNodeProxy:wake() end

---@return vec4 sphere Center in xyz and radius in w
function VoxelNodeProxy:localBoundingSphere() end

-- FillVolume, CarveVolume, PaintVolume, VoxelMesh and VoxelLine are pieces of a ProceduralVoxel
--   local M = {}
--   M.thickness = 2
--   function M:editShape()
--       local s = self:getSize()
--       self:fillBox(vec3(0, 0, 0), vec3(s.x - 1, s.y - 1, s.z - 1), self:getId())
--       self:carveBox(vec3(self.thickness, 0, 0), vec3(s.x - 1 - self.thickness, s.y - 1, s.z - 1 - self.thickness))
--   end
--
--   return M

---@class VoxelPiece
---@field drawn Signal0 Sent after editShape drew the grid again
local VoxelPieceProxy = {}

function VoxelPieceProxy:editShape() end

---@return vec3
function VoxelPieceProxy:getSize() end

---@param pos vec3
---@return integer
function VoxelPieceProxy:getVoxel(pos) end

---@param pos vec3
---@param id  integer
function VoxelPieceProxy:setVoxel(pos, id) end

---@param pos vec3
function VoxelPieceProxy:removeVoxel(pos) end

---@param min       vec3
---@param max       vec3
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillBox(min, max, id, mode, match_id) end

---@param min       vec3
---@param max       vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillRoundBox(min, max, radius, id, mode, match_id) end

---@param center    vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillSphere(center, radius, id, mode, match_id) end

---@param min       vec3
---@param max       vec3
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillEllipsoid(min, max, id, mode, match_id) end

---@param a         vec3
---@param b         vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillCylinder(a, b, radius, id, mode, match_id) end

---@param a         vec3
---@param b         vec3
---@param radius    number
---@param id        integer
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:fillCapsule(a, b, radius, id, mode, match_id) end

---@param min vec3
---@param max vec3
function VoxelPieceProxy:carveBox(min, max) end

---@param center vec3
---@param radius number
function VoxelPieceProxy:carveSphere(center, radius) end

---@param min vec3
---@param max vec3
---@param id  integer
function VoxelPieceProxy:paintBox(min, max, id) end

---@param asset     Asset           A voxel model
---@param pos       vec3
---@param rotation? quat            Snaps to the closest right angle
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:stamp(asset, pos, rotation, mode, match_id) end

---@param asset     Asset           A voxel model
---@param fit?      integer         0 crop, 1 stretch, 2 center
---@param anchor?   vec3            Per axis 0 min, 1 center, 2 max
---@param offset?   vec3            Shifts the tiles by this many voxels
---@param mirror?   vec3            Per axis, non zero flips every other tile
---@param mode?     VoxelWriteValue
---@param match_id? integer
function VoxelPieceProxy:tile(asset, fit, anchor, offset, mirror, mode, match_id) end

function VoxelPieceProxy:redraw() end

---@return Asset
function VoxelPieceProxy:getShapeScript() end

---@param script Asset
function VoxelPieceProxy:setShapeScript(script) end

---@return vec4[]
function VoxelPieceProxy:getClipPlanes() end

---@param planes vec4[]
function VoxelPieceProxy:setClipPlanes(planes) end

---@param plane vec4
function VoxelPieceProxy:addClipPlane(plane) end

function VoxelPieceProxy:clearClipPlanes() end

---@return vec3[] bounds Min then max or an empty list when it is not in a ProceduralVoxel
function VoxelPieceProxy:getShapeBounds() end

---@return Node?
function VoxelPieceProxy:getShape() end

---@return boolean
function VoxelPieceProxy:isMisaligned() end

---@class VoxelVolume: VoxelPiece
local VoxelVolumeProxy = {}

---@return integer
function VoxelVolumeProxy:getId() end

---@param id integer
function VoxelVolumeProxy:setId(id) end

---@param size vec3
function VoxelVolumeProxy:setSize(size) end

---@return VoxelWriteValue
function VoxelVolumeProxy:getMode() end

---@param mode VoxelWriteValue
function VoxelVolumeProxy:setMode(mode) end

---@return integer
function VoxelVolumeProxy:getMatchId() end

---@param match_id integer
function VoxelVolumeProxy:setMatchId(match_id) end

---@class VoxelMesh: VoxelPiece
local VoxelMeshProxy = {}

---@return Asset
function VoxelMeshProxy:getModel() end

---@param model Asset
function VoxelMeshProxy:setModel(model) end

---@return Asset
function VoxelMeshProxy:getPalette() end

---@param palette Asset
function VoxelMeshProxy:setPalette(palette) end

---@class VoxelLine: VoxelVolume
---@field flip boolean The model is mirrored across the line so the other side faces out
local VoxelLineProxy = {}

---@return Asset
function VoxelLineProxy:getModel() end

---@param model Asset
function VoxelLineProxy:setModel(model) end

---@return Asset
function VoxelLineProxy:getPalette() end

---@param palette Asset
function VoxelLineProxy:setPalette(palette) end

---@class VoxelBucket
local VoxelBucketProxy = {}

---@return integer
function VoxelBucketProxy:getId() end

---@param id integer
function VoxelBucketProxy:setId(id) end

---@return Node?
function VoxelBucketProxy:getShape() end

---@class VoxelGroup
local VoxelGroupProxy = {}

---@return Node?
function VoxelGroupProxy:getShape() end

---@class ProceduralVoxel: VoxelNode
local ProceduralVoxelProxy = {}

function ProceduralVoxelProxy:rebuild() end

---@param pos vec3
---@return Node?
function ProceduralVoxelProxy:getPieceAt(pos) end

---@return integer
function ProceduralVoxelProxy:getPieceCount() end
