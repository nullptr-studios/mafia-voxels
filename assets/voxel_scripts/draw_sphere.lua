--[[
 * @file draw_sphere.lua
 * @author Xein
 * @date 27 Sep 2026
]]

---@class DrawSphere : FillVolume
local M = {}

function M:editShape()
    local s = self:getSize()
    self:fillEllipsoid(vec3(0, 0, 0), vec3(s.x - 1, s.y - 1, s.z - 1), self:getId())
end

return M
