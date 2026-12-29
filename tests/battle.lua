-- Host for the shipped battle script. One stdin line per game callback.
-- Prints the camera position and target that the next draw should use.
dofile("../../tests/game_strings.lua")
local clock=0
os.clock=function() return clock end
function ModLog(s) assert(not s:find("stopped"),s) end
function v(x,y,z)
    return {get_x=function()return x end,get_y=function()return y end,get_z=function()return z end}
end
local p,t=v(0,34,-6),v(0,20,34)
local cam={enable_functionality=function() end,position=function() return p end,target=function() return t end,
    move_to=function(self,pos,target) p,t=pos,target end}
local tick
bm={camera=function()return cam end,is_multiplayer=function()return false end,
    repeat_real_callback=function(self,callback) tick=callback end}
function bm:get_terrain_height(x,z) return 0 end
if arg[1]=="unit" then dofile("../../tests/third_person.lua") end
dofile("../../mod/battlefield_vr_unit.lua")
dofile("../../mod/battlefield_vr.lua")
local tick_all=tick
if THIRD_PERSON then
    local ours=tick
    -- The game runs both callbacks in any order.
    local turn=0
    tick_all=function()
        turn=turn+1
        if turn%2==0 then ours();THIRD_PERSON() else THIRD_PERSON();ours() end
    end
end
for line in io.lines() do
    if tonumber(line) then
    clock=tonumber(line)
    tick_all()
    io.write(string.format("%.6f %.6f %.6f %.6f %.6f %.6f\n",p:get_x(),p:get_y(),p:get_z(),t:get_x(),t:get_y(),t:get_z()))
    io.flush()
    elseif THIRD_PERSON then THIRD_PERSON(line:match("%S+")) end
end
