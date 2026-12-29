dofile("../../tests/game_strings.lua")
local moves=0
local blending=false
local lastDuration=0
local reached=false
local realClock=os.clock
local requested=0
local clock=0
os.clock=function() return clock end
function ModLog(s) assert(not s:find_lua("stopped"),s) end
function v(x,y,z)
    return {get_x=function()return x end,get_y=function()return y end,get_z=function()return z end}
end
local p,t=v(10,40,20),v(10,0,50)
local toggles={}
local cam={
    enable_functionality=function(self,name,enabled,immediate)
        assert(immediate and name~="MOUSE_ALL_FUNCTIONS")
        toggles[name]=enabled
    end,
    position=function() return p end,
    target=function() return t end,
    move_to=function(self,pos,target,time,linear,fov,queue)
        assert((time==0 or (time==.6 and not linear and fov==0) or (blending and linear and math.abs(time-.04)<.00001)) and not queue)
        lastDuration=time
        if arg[1]=="link" and pos:get_x()==58 and fov==85 then reached=true end
        requested=fov
        p,t=pos,target
        moves=moves+1
    end
}
local tick
bm={camera=function()return cam end, is_multiplayer=function()return true end,
    repeat_real_callback=function(self,callback) tick=callback end}
local script="../../mod/battlefield_vr.lua"
dofile(script)
assert(not tick)
bm.is_multiplayer=function()return false end
dofile(script)
if arg[1]=="link" then
    function bm:get_terrain_height(x,z) return 2 end
    local deadline = realClock()+10
    while realClock()<deadline and not (reached and p:get_x()==10 and t:get_y()==0) do
        tick()
    end
    assert(reached and moves>=133 and moves<=169 and p:get_x()==10 and t:get_y()==0, "Bridge stopped before restoring camera")
    return
end
local function send(msg)
    local f=assert(io.open("BattlefieldVR/pose.txt","w"))
    f:write("BVR1 "..msg.."\n")
    f:close()
    tick()
end
-- Desktop mode must acknowledge the battle without seizing the camera.
send("99 1 1 0 0 0 0 0 0 105 1 1")
send("99 2 3 0 0 0 0 0 0 105 1 2")
local pulse=assert(io.open("BattlefieldVR/reply.txt"))
assert(pulse:read("*l"):find_lua("BVR1 99 2 3 "))
pulse:close()
send("99 3 0 0 0 0 0 0 0 105 1 3")
assert(moves==0 and next(toggles)==nil)
send("100 1 1 0 0 0 0 0 0 105 1 1")
send("101 2 4 0 0 0 0 0 0 105 1 2")
assert(next(toggles)==nil)
send("100 2 4 0 0 0 0 0 0 105 1 2")
pulse=assert(io.open("BattlefieldVR/reply.txt"))
assert(pulse:read("*l"):find_lua("BVR1 100 2 4 "))
pulse:close()
assert(toggles.MOUSE_ZOOM_CAMERA==false and toggles.MOUSE_HEIGHT_UP_DOWN==false)
assert(toggles.KEYS_FORWARD_BACKWARDS==nil and toggles.KEYS_STRAFE_LEFT_RIGHT==nil)
send("100 3 3 0 0 0 0 0 0 105 1 3")
assert(toggles.MOUSE_ZOOM_CAMERA and toggles.MOUSE_HEIGHT_UP_DOWN and moves==0)
send("100 4 4 0 0 0 0 0 0 105 1 4")
assert(toggles.MOUSE_ZOOM_CAMERA==false and toggles.MOUSE_HEIGHT_UP_DOWN==false)
print("PASS  Direct stick input restores height without seizing the desktop camera")
send("100 5 0 0 0 0 0 0 0 105 1 5")
assert(toggles.MOUSE_ZOOM_CAMERA and toggles.MOUSE_HEIGHT_UP_DOWN)
send("102 1 1 0 0 0 0 0 0 105 1 1")
send("102 2 5 0 0 0 0 0 0 105 1 2")
assert(toggles.KEYS_PITCH_UP_DOWN==false and toggles.KEYS_HEIGHT_UP_DOWN==nil)
send("102 3 0 0 0 0 0 0 0 105 1 3")
assert(toggles.KEYS_PITCH_UP_DOWN and moves==0)
send("103 1 1 0 0 0 0 0 0 105 1 1")
send("103 2 5 0 0 0 0 0 0 105 1 2")
clock=1.2;tick();clock=0
assert(toggles.KEYS_PITCH_UP_DOWN and moves==0)
print("PASS  fixed screen reserves pitch only and restores it after exit or timeout")
send("101 1 1 0 0 0 0 0 0 105 1 1")
send("101 2 4 0 0 0 0 0 0 105 1 2")
clock=1.2
tick()
assert(moves==0 and toggles.MOUSE_ZOOM_CAMERA and toggles.MOUSE_HEIGHT_UP_DOWN)
clock=0
toggles={}
print("PASS  Scroll walking leaves WASD enabled and restores wheel zoom on stop and timeout")
send("2 1 2 0 0 0 0 0 1 105 1 1")
assert(moves==0)
send("2 1 1 0 0 0 0 0 0 105 1 1")
send("2 2 2 -0.32 1 2 0 0 1 105 1 2")
assert(p:get_x()==9.68 and p:get_y()==41 and p:get_z()==22)
assert(toggles.MOUSE_ZOOM_CAMERA==false and toggles.EDGE_ALL_FUNCTIONS==false)
assert(toggles.KEYS_PAN_LEFT_RIGHT==false)
assert(t:get_z()==62)
tick()
send("2 3 2 1 -1 0 1 0 0 105 1 4")
send("2 3 2 0 0 0 9 0 0 105 1 3")
assert(moves==1)
send("2 3 2 0.32 1 2 1 0 0 105 1 3")
assert(p:get_x()==10.32 and t:get_x()==50.32)
local ack=assert(io.open("BattlefieldVR/reply.txt"))
assert(ack:read("*l")=="BVR1 2 3 2 0.000000 1.000000 3")
ack:close()
clock=2
tick()
assert(moves==3 and p:get_x()==10 and t:get_y()==0)
assert(toggles.MOUSE_ZOOM_CAMERA and toggles.EDGE_ALL_FUNCTIONS)
send("2 4 2 0 0 0 1 0 0 105 1 4")
assert(moves==3)
send("7 1 1 0 0 0 0 0 0 105 1 1")
clock=10
send("7 2 2 0 0 0 1 0 0 105 -1 2")
assert(t:get_x()==-30)
send("7 3 0 0 0 0 0 0 0 105 1 3")
assert(t:get_x()==10 and t:get_y()==0)
assert(toggles.MOUSE_ZOOM_CAMERA and toggles.KEYS_HEIGHT_UP_DOWN)
assert(toggles.KEYS_PAN_LEFT_RIGHT)
send("8 1 1 0 0 0 0 0 0 78 1 1")
send("8 2 2 0 0 0 0 0 1 78 1 2")
local paused=moves
send("8 3 2 0 0 0 0 0 1 78 1 3")
assert(moves==paused)
local stable=assert(io.open("BattlefieldVR/reply.txt"))
assert(stable:read("*l"):find_lua("BVR1 8 3 2"))
stable:close()
p=v(17,40,20)
send("8 4 2 0 0 0 0 0 1 78 1 4")
assert(moves==paused+1 and p:get_x()==10)
send("8 5 2 0 0 0 0 0 1 94 1 5")
assert(moves==paused+2 and requested==94)
send("8 6 0 0 0 0 0 0 0 94 1 6")
send("89 1 1 0 0 0 0 0 0 78 1 1")
for seq=2,3 do
    local offset=seq==2 and -.32 or .32
    send("89 "..seq.." 2 "..offset.." 0 0 0 0 1 78 1 0 -1 -1 -1 -1 0 10 0 24 3 0 0 0 0 0 12 "..seq)
    local f=assert(io.open("BattlefieldVR/reply.txt"))
    local msg=f:read("*l")
    f:close()
    assert(msg:find_lua(string.format(" EYE %.5f 40.00000 20.00000",10+offset),1,true))
    assert(math.abs(p:get_x()-10-offset)<.00001 and t:get_x()==p:get_x() and lastDuration==0)
end
send("89 4 0 0 0 0 0 0 0 78 1 4")
do
    local old=bm.get_terrain_height
    function bm:get_terrain_height(x,z) return 10+(x-10)*.4 end
    send("90 1 1 0 0 0 0 0 0 78 1 1")
    local function rig(i,x,epoch)
        clock=clock+.014
        send(string.format("90 %d 2 %d -50 0 0 0 1 78 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 100 0 0 100 0 0 100 0 0 100 42 0 0 0 .62 .07 0 %d 13 %d",i,x,epoch,i))
        local f=assert(io.open("BattlefieldVR/reply.txt"))
        local msg=f:read("*l")
        f:close()
        return msg
    end
    assert(rig(2,0,2):find_lua(" RIG 2 0"))
    local x,y=p:get_x(),p:get_y()
    local msg=rig(4,2,2)
    assert(msg:find_lua(" RIG 2 1 PRIOR 2 0") and math.abs(p:get_x()-x-.62)<.0001)
    assert(math.abs(p:get_y()-y-.07)<.0001 and p:get_y()>=13.12)
    assert(rig(6,2,2):find_lua(" RIG 6 0"))
    assert(rig(7,3,7):find_lua(" RIG 7 0"))
    clock=clock+.12
    assert(rig(8,4,7):find_lua(" RIG 8 0"))
    send("90 9 0 0 0 0 0 0 0 78 1 9")
    bm.get_terrain_height=old
    print("PASS  independent Lua eye cycle survives skipped packets, slope, head roll, recenter and stale mate")
end
do
    local function clocked(i)
        send(string.format("92 %d 2 %d 0 0 0 0 1 78 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 100 0 0 100 0 0 100 0 0 100 42 0 0 0 .62 0 0 2 14 %d",i,i, i))
    end
    send("92 1 1 0 0 0 0 0 0 78 1 1")
    local initial=moves
    for i=1,450 do
        clock=clock+1/90
        if i%2==1 then clocked(i+1) else tick() end
        assert(math.abs(p:get_x()-(10+2*math.ceil(i/2)+(i%2==1 and -.31 or .31)))<.001)
    end
    assert(moves-initial==450)
    local file=assert(io.open("BattlefieldVR/reply.txt"))
    local msg=file:read("*l");file:close()
    assert(msg:find_lua(" EXTRA 224 ") and msg:find_lua(" RIG 450 0 PRIOR 448 1") and msg:find_lua(" OLDER 448 0"),msg)
    tick();tick();assert(moves-initial==450)
    clocked(452);clocked(453);tick()
    assert(math.abs(p:get_x()-462.69)<.001)
    tick();assert(math.abs(p:get_x()-463.31)<.001)
    local count=moves
    tick();assert(moves==count)
    clocked(454);clock=clock+.1;tick()
    assert(math.abs(p:get_x()-463.69)<.001)
    clock=clock+1.1;tick()
    assert(p:get_x()==10 and p:get_y()==40)
    print("PASS  450 battle ticks with 225 pose packets produce 225 distinct eye pairs and stop on stale input")
end
print("PASS  paired Lua eye destinations and parallel camera targets")
print("PASS  stable camera keeps heartbeat without repeated cuts, recovers drift and changes FoV")
blending=true
send("81 1 1 0 0 0 0 0 0 78 1 1")
local function blend(seq,x,z)
    send("81 "..seq.." 2 0 0 0 "..x.." 0 "..z.." 78 1 0 -1 -1 -1 -1 0 10 0 24 3 0 0 0 0 0 140 "..seq)
end
blend(2,0,1)
assert(lastDuration==0)
blend(3,.1,.9949874)
assert(math.abs(lastDuration-.04)<.00001)
-- The previous target has been reached. A new nearby heading still blends.
blend(4,.2,.9797959)
assert(math.abs(lastDuration-.04)<.00001)
blend(5,.9,.4358899)
assert(lastDuration==0)
send("81 6 0 0 0 0 0 0 0 78 1 6")
blending=false
print("PASS  Short linear camera turn between UI ticks and immediate first pose, large cut and restore")
local original=io.open
local blocked=true
io.open=function(path,mode)
    if blocked and path=="BattlefieldVR/reply.txt" and mode=="w" then return nil,"busy" end
    return original(path,mode)
end
send("9 1 1 0 0 0 0 0 0 105 1 1")
blocked=false
tick()
local a=assert(original("BattlefieldVR/reply.txt"))
assert(a:read("*l")=="BVR1 9 1 1 -1.000000 -1.000000 1")
a:close()
blocked=true
send("9 2 2 1 0 0 0 0 1 105 1 2")
local count=moves
for i=1,6 do tick() end
blocked=false
tick()
assert(moves==count)
a=assert(original("BattlefieldVR/reply.txt"))
assert(a:read("*l")=="BVR1 9 2 2 -1.000000 -1.000000 2")
a:close()
send("9 3 0 0 0 0 0 0 0 105 1 3")
assert(t:get_x()==10 and t:get_y()==0)
print("PASS  delayed handshake and reply retry without duplicate camera motion")
core={get_ui_root=function() return {} end,get_screen_resolution=function() return 2000,1500 end}
local function list(items)
    return {count=function() return #items end,item=function(_,i) return items[i] end}
end
local card={Visible=function() return true end,Position=function() return 700,1200 end,
    Width=function() return 150 end,Height=function() return 200 end,Id=function() return "54" end}
function UIComponent(item) return item end
function find_uicomponent(_,panel,cards,key)
    assert(panel=="battle_orders" and cards=="cards_panel" and key=="review_DY")
    return {Visible=function() return true end,ChildCount=function() return 1 end,
        Find=function(_,i) assert(i==0) return card end}
end
local living=15
local unit={unique_ui_id=function() return 54 end,position=function() return v(101,2,203) end,
    number_of_men_alive=function() return living end}
function bm:get_player_alliance()
    return {armies=function() return list({{units=function() return list({unit}) end}}) end}
end
function bm:get_terrain_height(x,z) return 2 end
send("11 1 1 0 0 0 0 0 0 105 1 0 -1 -1 1")
send("11 2 2 0 0 0 0 0 1 105 1 1 .40 .30 2")
assert(p:get_x()==10)
send("11 3 2 0 0 0 0 0 1 110 1 2 .40 .85 3")
assert(p:get_x()==101 and p:get_y()>=12 and p:get_z()<203 and requested==110)
send("11 4 2 4 0 0 0 0 1 100 1 2 .40 .85 4")
assert(p:get_x()==105 and requested==100)
send("11 5 2 0 0 0 0 0 1 105 1 3 -1 -1 5")
assert(p:get_x()==10 and p:get_y()==40)
living=0
send("11 6 2 0 0 0 0 0 1 105 1 4 .4 .85 6")
assert(p:get_x()==10)
send("11 7 0 0 0 0 0 0 0 105 1 4 -1 -1 7")
assert(t:get_y()==0 and requested==0)
print("PASS  unit-card focus, movement afterwards, dead units, reset and game FoV requests")
do
    living=15
    local id="54"
    card.Position=function() return 1000,250 end
    card.Id=function() return id end
    local seq=1
    send("12 1 1 0 0 0 0 0 0 105 1 0 -1 -1 1")
    local function tap(serial,kind,u,y)
        seq=seq+1
        send(string.format("12 %d 2 0 0 0 0 0 1 105 1 %d %.4f %.4f .5 .2 0 10 0 24 3 %d 0 19 -620 0 11 %d",seq,serial,u,y,kind,seq))
    end
    tap(1,-1,.516,.209)
    assert(p:get_x()==10)
    tap(2,-2,.517,.201)
    assert(p:get_x()==101)
    unit.position=function() return v(150,2,203) end
    tap(3,-2,.517,.201)
    assert(p:get_x()==101) -- triple tap does not refocus
    tap(4,0,-1,-1)
    id="55"
    tap(5,-1,.516,.209)
    id="54"
    tap(6,-2,.517,.201)
    assert(p:get_x()==10) -- changed card at same position
    tap(7,-2,.54,.24)
    assert(p:get_x()==150) -- A, B, B
    tap(8,0,-1,-1)
    tap(9,-1,.516,.209)
    tap(11,-2,.517,.201)
    tap(12,-1,.517,.201)
    tap(13,-2,.31,.201)
    tap(14,-2,.517,.201)
    assert(p:get_x()==10) -- missing serial, new gesture, off-card
    living=0
    tap(15,-2,.517,.201)
    assert(p:get_x()==10)
    send("12 40 0 0 0 0 0 0 0 105 1 0")
    print("PASS  Touch pair with recorded drift, triple tap, changing cards, missed actions and dead units")
end
do
    -- Partial VR. The game flies to a double-clicked card by itself. If it did
    -- not, the script does, once, and never for a dead unit or empty space.
    living=15
    card.Position=function() return 1000,250 end
    card.Id=function() return "54" end
    unit.position=function() return v(400,2,500) end
    p,t=v(10,40,20),v(10,0,50)
    clock=50
    local seq=1
    send("77 1 1 0 0 0 0 0 0 105 1 0 -1 -1 -1 -1 0 0 0 0 0 0 0 0 0 0 11 1")
    local function beat(serial,x,y)
        seq=seq+1
        send(string.format("77 %d 5 0 0 0 0 0 0 105 1 %d %.4f %.4f 0 0 0 10 0 100 3 -2 0 0 0 0 11 %d",seq,serial,x,y,seq))
    end
    local before=moves
    beat(1,.516,.209)
    clock=50.2 tick() assert(moves==before)
    clock=50.4 tick() assert(moves==before+1 and math.abs(p:get_x()-400)<90 and math.abs(p:get_z()-500)<90 and t:get_x()==400 and t:get_z()==500)
    clock=50.9 beat(1,.516,.209) clock=51.5 tick() assert(moves==before+1)
    p,t=v(10,40,20),v(10,0,50)
    clock=52 beat(2,.516,.209) p=v(60,30,80) clock=52.5 beat(2,.516,.209) assert(moves==before+1)
    p=v(10,40,20)
    clock=53 beat(3,.1,.1) clock=53.5 beat(3,.1,.1) assert(moves==before+1)
    living=0
    clock=54 beat(4,.516,.209) clock=54.5 beat(4,.516,.209) assert(moves==before+1)
    living=15
    send("77 90 0 0 0 0 0 0 0 105 1 90")
    clock=0
    p,t=v(10,40,20),v(10,0,50)
    print("PASS  Partial VR double-click on a unit card, by the game or by the script")
end
local ui={}
for _,name in ipairs({"battle_orders","porthole_parent","winds_of_magic","info_panel_parent","army_ability_container","BOP_frame","radar_holder"}) do
    ui[name]={x=0,y=0,alpha=255,Address=function() return name end,Visible=function() return true end,
        Width=function() return 900 end,Height=function() return 250 end,Position=function(self) return 550+self.x,1250+self.y end,
        GetDockOffset=function(self) return self.x,self.y end,
        SetDockOffset=function(self,x,y) self.x,self.y=x,y end,
        PropagateOpacity=function(self,a) self.alpha=a end,Opacity=function(self) return self.alpha end}
end
function find_uicomponent(_,parent,name) assert(parent=="hud_battle") return ui[name] end
send("13 1 1 0 0 0 0 0 0 105 1 1")
local seq=1
local function update(y,mx,my,overview,inset)
    clock=clock+.06;seq=seq+1
    send(string.format("13 %d 2 0 %d 0 0 0 1 105 1 0 -1 -1 %.2f %.2f %d 6 %d 40 3 %d",seq,y,mx,my,overview,inset or 230,seq))
end
for i=1,10 do update(-58,.1,.1,0) end
assert(ui.battle_orders.y==-90 and ui.battle_orders.alpha==102)
assert(ui.porthole_parent.x==460 and ui.winds_of_magic.x==-460 and ui.army_ability_container.x==-460)
assert(p:get_y()==5)
update(-55,.5,.9,0)
assert(p:get_y()>7 and p:get_y()<=8 and ui.battle_orders.alpha==255)
for i=1,20 do update(-55,.1,.1,0) end
assert(ui.battle_orders.alpha==102 and ui.battle_orders.y==-90)
update(-55,.1,.1,1)
assert(ui.battle_orders.alpha==255)
for i=1,15 do update(-55,.1,.1,0) end
assert(ui.battle_orders.alpha<255)
function bm:get_terrain_height() return 11 end
update(-55,.1,.1,0,-1)
assert(p:get_y()==14)
for _,panel in pairs(ui) do assert(panel.x==0 and panel.y==0 and panel.alpha==255) end
function bm:get_terrain_height() return 2 end
for i=1,12 do update(-55,.1,.1,0) end
assert(p:get_y()<8.01 and ui.battle_orders.alpha<255)
print("PASS  live default HUD restore and descending a slope without permanent altitude gain")
local selected,shown,spellOn=true,true,true
local casts,disabled=0,false
local spellButton={
    Address=function() return "spell-1" end,
    IsDisabled=function()return disabled end,
    SimulateLClick=function() casts=casts+1 end,
    Id=function()return "button_spell" end,Visible=function() return spellOn end,
    Position=function()return 1540,820 end,Width=function()return 60 end,Height=function()return 60 end}
local slot={Visible=function()return true end,ChildCount=function()return 1 end,Find=function()return spellButton end}
local spellParent={Visible=function()return shown end}
local overcasts,overcast=0,nil
local overcastButton={Visible=function()return true end,IsDisabled=function()return false end,
    Address=function()return "overcast" end,SimulateLClick=function() overcasts=overcasts+1 end,
    Position=function()return 1551,1000 end,Width=function()return 38 end,Height=function()return 38 end}
local portrait=ui.porthole_parent
function portrait:Position() return 240,800 end
function portrait:Width() return 240 end
function portrait:Height() return 240 end
local uses,available=0,true
local ability={Id=function()return "button_ability3" end,Visible=function()return true end,
    Address=function()return "ability1" end,IsDisabled=function()return not available end,
    SimulateLClick=function() uses=uses+1 end,
    Width=function()return 60 end,Height=function()return 60 end,Position=function()return 330,820 end}
local abilityParent={Visible=function()return true end}
local abilitySlot={Visible=function()return true end,ChildCount=function()return 1 end,Find=function()return ability end}
local wheel=ui.winds_of_magic
function wheel:Position() return 1450,800 end
function wheel:Width() return 240 end
function wheel:Height() return 240 end
function card:CallbackId() return "UnitCard" end
function card:CurrentState() return selected and "selected_hover" or "active" end
function find_uicomponent(root,parent,name,group,item)
    if name=="radar_holder" and group=="radar_group" and item=="radar" then
        return {Visible=function()return true end,Position=function()return 1700,50 end,
            Width=function()return 180 end,Height=function()return 180 end}
    end
    if parent=="hud_battle" then return ui[name] end
    if root==portrait and parent=="ability_parent" then return abilityParent end
    if root==abilityParent and parent=="button_slot3" then return abilitySlot end
    if root==wheel and parent=="spell_parent" then return spellParent end
    if root==wheel and parent=="button_toggle_overcharge" then return overcast end
    if root==spellParent and parent=="button_slot1" then return slot end
    if parent=="battle_orders" then
        return {Visible=function() return true end,ChildCount=function() return 1 end,Find=function()return card end}
    end
end
local function readSpells()
    clock=clock+.1
    update(-55,.1,.1,0)
    local f=assert(io.open("BattlefieldVR/reply.txt"))
    local line=f:read("*l")
    f:close()
    return line:match(" S .+")
end
assert(readSpells():match("^ S 2000 1500 1570 920 278 1 1570 850 28 K %d+ M 2000 1500 1700 50 180 180"))
selected=false;assert(not readSpells())
selected=true;spellOn=false;assert(not readSpells())
spellOn=true;shown=false;assert(not readSpells())
shown=true
local token=assert(readSpells():match(" K (%d+)"))
local function click(id,slotId,revision)
    seq=seq+1
    send(string.format("13 %d 2 0 -55 0 0 0 1 105 1 %d -1 -1 .3 .3 0 6 230 40 3 %d %s %d",seq,id,slotId or 1,revision or token,seq))
end
click(1);assert(casts==1)
click(1);assert(casts==1)
disabled=true;assert(readSpells():match("^ S 2000 1500 1570 920 278 0 K %d+ G 1 1570 850 28"))
click(2);assert(casts==1)
disabled=false;selected=false;click(3);assert(casts==1)
selected=true
local both=readSpells()
local abilityToken=assert(both:match(" L 2000 1500 360 920 278 1 360 850 28 K (%d+) I "))
click(4,16,token);assert(uses==0)
click(5,16,abilityToken);assert(uses==1 and casts==1)
click(5,16,abilityToken);assert(uses==1)
available=false;click(6,16,abilityToken);assert(uses==1)
assert(readSpells():match(" L 2000 1500 360 920 278 0 K %d+ G 1 360 850 28"))
available=true;readSpells();click(7,16,abilityToken);assert(uses==1)
-- The overcast button sits on the wheel, not among the spell slots.
do
    overcast=overcastButton
    local line=readSpells()
    local fresh=assert(line:match("^ S 2000 1500 1570 920 278 2 1570 850 28 1570 1019 19 K (%d+) X 1 "),line)
    click(8,2,fresh);assert(overcasts==1 and casts==1)
    click(8,2,fresh);assert(overcasts==1)
    click(9,3,fresh);assert(overcasts==1)
    spellOn=false;assert(not readSpells(),"the button alone is no spell wheel")
    spellOn=true;overcast=nil;readSpells()
    print("PASS  overcast button on the wheel can be pressed next to the spells")
end
-- Army abilities stand above the wheel. The window grows up to them, and they
-- can be used from the wrist like the spells.
do
    local panel=ui.army_ability_container
    local find_before,count_before,child_before=find_uicomponent,panel.ChildCount,panel.Find
    local used,ready=0,true
    local function part(id,x,y,w,h,parts,timer)
        local c={id=id,timer=timer}
        function c:Id() return id end
        function c:Address() return id end
        function c:Visible() return true end
        function c:IsDisabled() return not ready end
        function c:SimulateLClick() used=used+1 end
        function c:Position() return x,y end
        function c:Width() return w end
        function c:Height() return h end
        function c:ChildCount() return #(parts or {}) end
        function c:Find(i) return parts[i+1] end
        return c
    end
    local near=part("button_ability_one",1600,650,80,80,nil,true)
    local high=part("button_ability_two",1530,560,80,80,nil,true)
    local far=part("button_ability_far",900,560,80,80,nil,true)
    local holder=part("button_holder_two",1520,550,100,100,{high},true)
    local all=part("army_ability_parent",1500,540,200,220,{near,holder,far})
    function panel:ChildCount() return 1 end
    function panel:Find() return all end
    function find_uicomponent(root,name,...)
        if name=="dy_time_remaining" then return type(root)=="table" and root.timer and {} or nil end
        return find_before(root,name,...)
    end
    local line=readSpells()
    -- The wheel's square begins at 781. The top button ends at 600-57.
    local fresh=assert(line:match("^ S 2000 1500 1570 920 278 3 1570 850 28 1640 690 38 1570 600 38 K (%d+) Y 238 "),line)
    click(20,2,fresh);assert(used==1 and casts==1)
    click(21,3,fresh);assert(used==2)
    ready=false
    line=readSpells()
    assert(line:match("^ S 2000 1500 1570 920 278 1 1570 850 28 K %d+ G 2 1640 690 38 1570 600 38 Y 238 "),line)
    spellOn=false;assert(not readSpells(),"army abilities alone open no wheel");spellOn=true
    find_uicomponent,panel.ChildCount,panel.Find=find_before,count_before,child_before
    readSpells()
    print("PASS  the window above the spell wheel reaches the army abilities, and they can be used")
end
-- Rest the cursor on the spell. The game opens its tooltip near the root,
-- with a stale outer size, a frame inside it and unrelated widgets around it.
do
    local function box(id,x,y,w,h,parts,on)
        local c={parts=parts or {},on=on~=false}
        function c:Id() return id end
        function c:Address() return id end
        function c:Visible() return self.on end
        function c:Position() return x,y end
        function c:Width() return w end
        function c:Height() return h end
        function c:ChildCount() return #self.parts end
        function c:Find(i) return self.parts[i+1] end
        return c
    end
    local tip=box("special_ability_tooltip",1100,300,411,1893,{box("main_tooltip_body",1100,300,411,520),box("hidden_page",0,0,900,900,nil,false)},false)
    local odd=box("popup_details",900,200,300,200,nil,false)
    local root=box("root",0,0,2000,1500,{box("hud_battle",0,0,2000,1500,{box("tooltip_anchor",0,0,1,1)}),box("menu_bar",0,0,800,60),tip,odd})
    local before=core.get_ui_root
    core.get_ui_root=function() return root end
    local function hover(x,y)
        clock=clock+.1
        update(-55,x,y,0)
        local f=assert(io.open("BattlefieldVR/reply.txt"))
        local line=f:read("*l");f:close()
        return line:match(" H [%d ]+")
    end
    for i=1,12 do assert(not hover(.1,.1)) end
    tip.on=true
    assert(not hover(.1,.1))
    -- update() sends two decimals. .79 and .57 land inside the icon.
    local seen=hover(.79,.57)
    assert(seen and seen:find_lua(" H 2000 1500 1100 300 411 520",1,true),seen)
    tip.on=false;assert(not hover(.79,.57))
    odd.on=true;seen=hover(.79,.57)
    assert(seen and seen:find_lua(" H 2000 1500 900 200 300 200",1,true),seen)
    odd.on=false
    -- A spell without enough magic still explains itself.
    tip.on,disabled=true,true;hover(.1,.1);seen=hover(.79,.57)
    assert(seen and seen:find_lua(" H 2000 1500 1100 300 411 520",1,true),seen)
    tip.on,disabled=false,false
    for i=1,25 do assert(not hover(.79,.57)) end
    core.get_ui_root=before
    print("PASS  game tooltip found on hover only, with its true size, also under an unknown name")
end
print("PASS  live portrait buttons, wrong wheel, duplicate, unavailable and stale slot rejected")
print("PASS  live radar bounds, direct spell click, stale selection, duplicate and disabled buttons")
print("PASS  Lua spell bounds require selection, visible spell panel and visible button")
send("13 99 0 0 0 0 0 0 0 105 1 99")
for _,panel in pairs(ui) do assert(panel.x==0 and panel.y==0 and panel.alpha==255) end
assert(p:get_y()==40)
do
    -- The add-on hides the interface with the K key and the script reports it.
    function bm:show_ui() error("the K key does this now") end
    living=15
    unit.position=function() return v(101,2,203) end
    send("91 1 1 0 0 0 0 0 0 105 1 1")
    local function track(seq,serial)
        clock=clock+.05
        send(string.format("91 %d 2 0 0 0 0 0 1 105 1 %d -1 -1 .5 .8 0 10 230 24 3 -3 0 %d",seq,serial,seq))
        local file=assert(io.open("BattlefieldVR/reply.txt"))
        local line=file:read("*l");file:close()
        return line
    end
    selected=false;assert(track(2,1):find_lua(" FOLLOW 1 %-1"))
    selected=true
    local start=track(3,2)
    assert(start:find_lua(" FOLLOW 2 1") and math.abs(p:get_y()-4.2)<.01,start)
    assert(math.abs(p:get_x()-101)<.01 and math.abs(p:get_z()-199.5)<.01)
    unit.position=function() return v(102,2,203) end
    assert(track(4,2):find_lua(" FOLLOW 2 1") and p:get_x()>101 and p:get_x()<102)
    -- The stick height arrives as an ordinary offset and stays on the unit.
    clock=clock+.05
    send("91 40 2 0 1.5 0 0 0 1 105 1 2 -1 -1 .5 .8 0 10 230 24 3 -3 0 40")
    assert(math.abs(p:get_y()-5.7)<.01,p:get_y())
    clock=clock+.05
    send("91 41 2 0 -9 0 0 0 1 105 1 2 -1 -1 .5 .8 0 10 230 24 3 -3 0 41")
    assert(p:get_y()>=3.6-.001 and p:get_y()<4,p:get_y())
    print("PASS  shoulder view starts a little higher, follows the stick height and never goes below ground")
    assert(track(45,3):find_lua(" FOLLOW 3 0") and p:get_x()==10 and p:get_y()==40)
    assert(track(46,4):find_lua(" FOLLOW 4 1"))
    living=0;assert(track(47,4):find_lua(" FOLLOW 4 %-2") and p:get_x()==10)
    living=15
    local function stereo(seq)
        clock=clock+.02
        send(string.format("91 %d 2 0 0 0 0 0 1 78 1 5 -1 -1 .5 .8 0 10 230 24 3 -3 0 100 0 0 100 0 0 100 0 0 100 42 0 0 0 .064 0 0 8 13 %d",seq,seq))
    end
    stereo(48)
    local x=p:get_x()
    assert(math.abs(x-101.968)<.001)
    unit.position=function() return v(106,2,203) end
    stereo(49)
    assert(math.abs(p:get_x()-x-.064)<.001)
    clock=clock+1.1;tick()
    assert(p:get_x()==10 and p:get_y()==40)
    print("PASS  paired shoulder eyes share a single moving unit sample and restore on timeout")
    assert(toggles.KEYS_CONTEXT_CAMERA)
    print("PASS  shoulder follow requires selection, tracks a live unit and restores on toggle or death")
end
send("16 1 1 0 0 0 0 0 0 105 1 1")
local samples=0
function bm:get_terrain_height(x,z)
    samples=samples+1
    return 2
end
local function aim(index,sy)
    send(string.format("16 %d 2 0 0 0 0 0 1 105 1 0 -1 -1 .3 .3 0 10 230 24 3 0 0 0 %.1f 10 %d",index,sy,index))
    local f=assert(io.open("BattlefieldVR/reply.txt"))
    local line=f:read("*l");f:close()
    return assert(tonumber(line:match(" T ([%d.]+)")))
end
local range=aim(2,-.5)
assert(range>=7.59 and range<7.65 and samples<=21)
local initial=samples
assert(aim(3,-.5)==range and samples==initial+1)
clock=clock+.08;assert(aim(4,1)==80)
clock=clock+.08;assert(aim(5,-4)==2)
function bm:get_terrain_height() error("unavailable") end
clock=clock+.08;assert(aim(6,-1)==20)
print("PASS  bounded terrain ray, sample interval, sky, minimum range and fallback")
function bm:get_terrain_height() return 48 end
clock=clock+.08;aim(7,-1)
assert(p:get_y()==51)
clock=clock+.08
send("16 8 2 0 2 0 0 0 1 105 1 0 -1 -1 .3 .3 0 10 230 24 3 0 0 8")
assert(p:get_y()>52 and p:get_y()<=53)
send("16 9 0 0 0 0 0 0 0 105 1 9")
assert(p:get_y()==40)
print("PASS  immediate ascent while pinned against a rising hillside")
send("17 1 1 0 0 0 0 0 0 105 1 1")
local original_move=cam.move_to
function cam:move_to(pos,target,...)
    original_move(self,v(pos:get_x(),math.min(60,pos:get_y()),pos:get_z()),target,...)
end
function bm:get_terrain_height() return 2 end
local function height(i,y)
    clock=clock+.03
    send(string.format("17 %d 2 0 %d 0 0 0 1 105 1 0 -1 -1 .3 .3 0 10 230 24 3 0 0 %d",i,y,i))
    return p:get_y()
end
for i=2,30 do assert(height(i,20+i*5)==60) end
assert(height(31,168)==58)
cam.move_to=original_move
send("17 32 0 0 0 0 0 0 0 105 1 32")
assert(p:get_y()==40)
print("PASS  simulated sustained engine ceiling and first downward command")
send("18 1 1 0 0 0 0 0 0 105 1 1")
for i=2,17 do
    clock=clock+.08
    send(string.format("18 %d 2 0 0 0 0 0 1 105 1 0 -1 -1 -1 -1 0 10 230 24 3 0 0 %d",i,i))
end
assert(ui.battle_orders.y==-150 and ui.battle_orders.alpha==61)
clock=clock+.08
send("18 18 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 18")
assert(ui.battle_orders.alpha==255)
send("18 19 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 -50 -100 0 11 19")
assert(ui.battle_orders.x==-100 and ui.battle_orders.y==-300)
local reply=assert(io.open("BattlefieldVR/reply.txt"))
assert(reply:read("*l"):find_lua(" B 2000 1500 450 950 900 250"))
reply:close()
local lastMoves=moves
send("18 20 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .8 1 10 230 24 3 0 0 -50 -100 1 11 20")
assert(moves==lastMoves and ui.battle_orders.x==0 and ui.battle_orders.y==0)
p=v(99,999,99)
send("18 21 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 -50 -100 0 11 21")
assert(moves==lastMoves+1 and p:get_y()==40 and p:get_x()==10 and ui.battle_orders.x==-100)
print("PASS  live card bounds, horizontal and vertical movement, suspend during Tab and restore position")
send("18 22 0 0 0 0 0 0 0 105 1 22")
assert(ui.battle_orders.y==0 and ui.battle_orders.alpha==255)
print("PASS  raised 10 percent cards, 24 percent idle with pointer absent, hover wake and restore")
do
    local function mock(name,x,y,w,h,fixed)
        local item=ui[name]
        item.w,item.h=w,h
        function item:Width() return self.w end
        function item:Height() return self.h end
        function item:Position() return x+self.x,y+self.y end
        function item:SetCanResizeWidth(b) self.rw=b end
        function item:SetCanResizeHeight(b) self.rh=b end
        function item:Resize(width,height,children)
            assert(type(children)=="boolean" and width>0 and height>0)
            if fixed and not (self.rw and self.rh) then return end
            self.w,self.h=width,height
        end
        return item
    end
    local strip=mock("battle_orders",550,1250,900,250)
    function strip:ChildCount() return 1 end
    function strip:Find() return {Visible=function() return true end,Position=function() return 310,1040 end,
        Width=function() return 140 end,Height=function() return 70 end} end
    local left=mock("porthole_parent",10,1200,240,240,true)
    local right=mock("winds_of_magic",1730,1200,240,240)
    local stats=mock("info_panel_parent",10,750,280,460)
    send("19 1 1 0 0 0 0 0 0 105 1 1")
    local function layout(i,values,map)
        clock=clock+.1
        send(string.format("19 %d 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .8 0 10 230 24 3 0 0 %s 42 -50 -100 %d 11 %d",i,values,map or 0,i))
        local f=assert(io.open("BattlefieldVR/reply.txt"))
        local line=f:read("*l");f:close()
        return line
    end
    local change="125 30 -10 75 -40 50 150 90 -25 110"
    for i=2,10 do
        local line=layout(i,change)
        assert(line:find_lua(" B 2000 1500 450 950 900 250"),line)
        assert(line:find_lua(" BAR 2000 1500 292 "),line)
        assert(line:find_lua(" P 2000 1500 530 770 180 180"),line)
        assert(line:find_lua(" W 2000 1500 1190 860 360 360"),line)
        assert(line:find_lua(" D 2000 1500 650 298 308 506"),line)
        assert(not left.rw and not left.rh)
    end
    local bad=layout(11,"125 30 -10 75 -40 50 201 90 -25 110")
    assert(bad:find_lua("BVR1 19 10 "))
    local edge=layout(12,"125 -1000 1000 75 1000 -1000 150 90 -25 110")
    assert(edge:find_lua(" P 2000 1500 0 1320 180 180") and edge:find_lua(" W 2000 1500 1640 71 360 360"),edge)
    layout(13,change,1)
    assert(strip.w==900 and left.w==240 and right.h==240 and stats.w==280)
    assert(strip.x==0 and left.x==0 and right.x==0 and stats.y==0)
    layout(14,change)
    assert(strip.w==900 and stats.h==506)
    layout(15,change,1)
    -- Fixed frame and independent docked controls. Resize never propagates
    -- here, so a parent-only implementation fails this test.
    local function part(parent,id,x,y,w,h)
        parent.parts=parent.parts or {}
        function parent:ChildCount() return #self.parts end
        function parent:Find(i) return self.parts[i+1] end
        local c={x=x,y=y,w=w,h=h,Visible=function() return true end,
            Id=function() return id end,Address=function(self) return tostring(self) end,
            Width=left.Width,Height=left.Height,GetDockOffset=left.GetDockOffset,SetDockOffset=left.SetDockOffset,
            Resize=left.Resize,SetCanResizeWidth=left.SetCanResizeWidth,SetCanResizeHeight=left.SetCanResizeHeight}
        function c:Position()
            local px,py=parent:Position()
            return px+self.x,py+self.y
        end
        table.insert(parent.parts,c)
        return c
    end
    local pane=part(strip,"battle_orders_pane",0,0,900,250)
    local cards=part(pane,"card_panel_docker",0,0,900,180)
    local row=part(cards,"review_DY",0,24,900,160)
    -- Cards own a picture, numbers and a health bar, and keep their spacing.
    local function art(node,w,h)
        node.iw,node.ih,node.ix,node.iy,node.mode=w,h,0,0,"normal"
        function node:CurrentState() return self.mode end
        function node:NumCurrentStateImages() return 1 end
        function node:GetCurrentStateImageDimensions() return self.iw,self.ih end
        function node:GetCurrentStateImageDockOffset() return self.ix,self.iy end
        function node:SetCurrentStateImageDockOffset(i,x,y) self.ix,self.iy=x,y end
        function node:CanResizeCurrentStateImageWidth() return true end
        function node:CanResizeCurrentStateImageHeight() return true end
        function node:ResizeCurrentStateImage(i,w,h) self.iw,self.ih=w,h end
    end
    local units={}
    local function unit(i)
        local card=part(row,"unit_card",(i-1)*66,0,60,140)
        art(card,60,140)
        local health=part(card,"health_bar",4,130,52,6)
        function health:Resize(w,h) self.w,self.h=w,h end
        local picture=part(card,"unit_picture",2,20,56,100);art(picture,56,100)
        units[i]={card=card,health=health,picture=picture}
    end
    for i=1,12 do unit(i) end
    -- The bar only moves. Its cards, orders and plate stay the game's own.
    local function bar_native()
        for i,u in ipairs(units) do
            assert(u.card.w==60 and u.card.iw==60 and u.card.h==140 and u.card.x==(i-1)*66 and u.card.y==0)
            assert(u.picture.w==56 and u.picture.ih==100 and u.picture.x==2 and u.health.y==130 and u.health.h==6)
        end
        assert(strip.w==900 and strip.h==250 and cards.y==0 and row.h==160)
    end
    local plate=part(pane,"bottom_bar",-120,176,1140,74)
    local orders=part(pane,"orders_parent",150,185,600,60)
    local attack=part(orders,"button_melee",56,0,54,54)
    local mask=part(left,"porthole_mask",2,0,236,240)
    mask.iw,mask.ih,mask.ix,mask.iy=236,240,-20,2
    function mask:CurrentState() return "on" end
    function mask:NumCurrentStateImages() return 1 end
    function mask:GetCurrentStateImageDimensions(i) assert(i==0) return self.iw,self.ih end
    function mask:GetCurrentStateImageDockOffset(i) assert(i==0) return self.ix,self.iy end
    function mask:SetCurrentStateImageDockOffset(i,x,y) self.ix,self.iy=x,y end
    function mask:CanResizeCurrentStateImageWidth(i) return self.aw end
    function mask:CanResizeCurrentStateImageHeight(i) return self.ah end
    function mask:SetCanResizeCurrentStateImageWidth(i,b) self.aw=b end
    function mask:SetCanResizeCurrentStateImageHeight(i,b) self.ah=b end
    function mask:ResizeCurrentStateImage(i,w,h) assert(self.aw and self.ah) self.iw,self.ih=w,h end
    local detail=part(stats,"info_panel_background",-12,-20,304,500)
    local wheelFrame=part(right,"frame",0,0,240,240)
    local magic=part(right,"spell_parent",0,20,224,200)
    local slot=part(magic,"button_slot1",80,-28,72,72)
    local army=mock("army_ability_container",1930,1200,32,32,true)
    army.y=-250
    local tower=part(army,"army_ability_parent",-48,-248,80,280)
    local half="50 30 -10 50 -40 50 50 90 -25 50"
    for i=16,23 do
        local line=layout(i,half)
        assert(mask.w==118 and mask.iw==118 and mask.ix==-10 and not mask.aw and not mask.ah)
        assert(slot.w==36 and slot.x==40 and slot.y==-14 and wheelFrame.h==120)
        assert(tower.h==140 and tower.y==-124 and army.y==right.y-125)
        assert(line:find_lua(" A 2000 1500 ") and line:find_lua(" D 2000 1500 644 288 152 250"),line)
        assert(detail.w==152 and attack.w==54 and attack.x==56 and plate.h==74)
        if i==16 then part(slot,"button_spell",6,6,60,60) end
        bar_native()
    end
    assert(slot.parts[1].w==30)
    print("PASS  unit bar keeps the game's own cards, spacing, health bars and orders at every saved size")
    layout(246,"100 0 0 100 0 0 100 0 0 100")
    bar_native()
    assert(slot.w==72 and attack.w==54 and mask.iw==236 and mask.ix==-20 and cards.y==0)
    local saved="55 -7 174 55 -231 -96 70 -105 148 50"
    for i=247,251 do
        local reply=layout(i,saved)
        assert(mask.w==130 and mask.ih==132 and plate.h==74 and attack.w==54)
        assert(tower.h==196 and slot.w==50 and slot.parts[1].w==42 and detail.w==152)
        assert(reply:find_lua(" D 2000 1500 ") and reply:find_lua(" A 2000 1500 "))
    end
    -- Spells dock on the middle of the wheel and arrive while it is large.
    -- They have to stay on the ring at each size, in both directions, also
    -- after the game rearranges them for another caster or a hover.
    local ring=part(right,"wheel_ring",0,0,240,240)
    local gems={}
    local function gem(i,x,y,ring,gems)
        local g=part(ring,"button_slot"..i,x,y,48,48);gems[i]={node=g,x=x,y=y}
        art(g,48,48)
        g.owner=ring
        function g:Position()
            local px,py=ring:Position()
            return px+math.floor((ring.w-self.w)*.5)+self.x,py+math.floor((ring.h-self.h)*.5)+self.y
        end
    end
    local worst,army_worst=0,0
    local function ring_fit(r)
        local rx,ry=right:Position()
        for i,g in ipairs(gems) do
            local x,y=g.node:Position()
            local cx,cy=x+g.node.w*.5-rx-right.w*.5,y+g.node.h*.5-ry-right.h*.5
            worst=math.max(worst,math.abs(cx-g.x*r),math.abs(cy-g.y*r),math.abs(g.node.w-48*r),math.abs(g.node.iw-48*r))
        end
        local ax,ay=army:Position()
        army_worst=math.max(army_worst,math.abs(ax-rx-200*r),math.abs(ay-ry+250*r))
    end
    local n=260
    local function sized(scale)
        for i=1,4 do n=n+1;layout(n,"55 -7 174 55 -231 -300 "..scale.." -105 148 50") end
        ring_fit(scale*.01)
    end
    sized(135)
    for i=1,6 do gem(i,math.floor(90*math.cos(i)),math.floor(90*math.sin(i)),ring,gems) end
    for scale=135,50,-5 do sized(scale) end
    for scale=50,150,5 do sized(scale) end
    for i,g in ipairs(gems) do
        g.x,g.y=math.floor(70*math.cos(i+.5)),math.floor(70*math.sin(i+.5))
        g.node.x,g.node.y=g.x,g.y
    end
    gems[2].node.mode,gems[2].node.iw,gems[2].node.ih="hover",48,48
    sized(150)
    for scale=150,50,-5 do sized(scale) end
    gems[2].node.mode="normal"
    for scale=50,100,5 do sized(scale) end
    gems[2].node.mode="hover"
    sized(100);sized(85)
    print(string.format("      spells within %.1f px of the ring, army slots within %.1f px of the wheel",worst,army_worst))
    assert(worst<=2 and army_worst<=1)
    print("PASS  spells and army slots stay on the wheel at every size, after new spells, another caster and hover")
    -- No caster selected. The wheel hides and the army slots keep their place.
    local seen=right.Visible
    local ax,ay=army:Position()
    function right:Visible() return false end
    for i=1,8 do n=n+1;layout(n,"55 -7 174 55 -231 -300 85 -105 148 50") end
    local bx,by=army:Position();assert(ax==bx and ay==by)
    right.Visible=seen
    -- Slot pictures end far above the wheel. Close that space once, in scale.
    art(tower,80,280);tower.mode="normal"
    local drop
    for scale=50,150,5 do
        for i=1,2 do n=n+1;layout(n,"55 -7 174 55 -231 -300 "..scale.." -105 148 50") end
        local _,ry=right:Position();local _,y=army:Position()
        local d=(y-ry)/(scale*.01)+250
        drop=drop or d;assert(d>150 and math.abs(d-drop)<3,d)
    end
    print("PASS  army slots rest above the wheel, in scale, and hold still while the wheel is hidden")
    sized=nil
    -- The portrait's abilities also appear after it was resized. They have to
    -- keep their place on its rim.
    local face=part(left,"ability_ring",20,20,200,200)
    local skills,off={},0
    local function rim(r)
        local lx,ly=left:Position()
        for i,g in ipairs(skills) do
            local x,y=g.node:Position()
            local cx,cy=x+g.node.w*.5-lx-120*r,y+g.node.h*.5-ly-120*r
            off=math.max(off,math.abs(cx-g.x*r),math.abs(cy-g.y*r),math.abs(g.node.w-48*r),math.abs(g.node.iw-48*r))
        end
    end
    local function portrait_size(scale)
        for i=1,4 do n=n+1;layout(n,"55 -7 174 "..scale.." -231 -300 100 -105 148 50") end
        rim(scale*.01)
    end
    portrait_size(50)
    for i=1,4 do gem(i,-90+i*20,-80+i*10,face,skills) end
    for scale=50,150,5 do portrait_size(scale) end
    for scale=150,50,-5 do portrait_size(scale) end
    assert(off<=2,off)
    print(string.format("PASS  portrait abilities stay within %.1f px of the rim at every size",off))
    -- Six panels in one packet. The timer and the minimap only move.
    local timer=mock("BOP_frame",778,-4,443,69)
    local map=mock("radar_holder",1682,0,318,244)
    part(timer,"docked_holder",40,20,360,110)
    local function six(values)
        n=n+1;clock=clock+.1
        send(string.format("19 %d 2 0 0 0 0 0 1 105 1 0 -1 -1 .5 .1 0 10 230 10 3 0 0 100 0 0 100 0 0 100 0 0 100 %s 43 0 0 0 11 %d",n,values,n))
        local f=assert(io.open("BattlefieldVR/reply.txt"))
        local line=f:read("*l");f:close();return line
    end
    local reply=six("0 0 0 0")
    assert(reply:find_lua(" U 2000 1500 778 0 443 126",1,true) and reply:find_lua(" N 2000 1500 1682 0 318 244",1,true),reply)
    reply=six("-100 200 -300 150")
    assert(timer.x==-200 and timer.y==300 and map.x==-600 and map.y==225 and timer.w==443 and map.h==244)
    assert(reply:find_lua(" U 2000 1500 578 296 443 130",1,true) and reply:find_lua(" N 2000 1500 1082 225 318 244",1,true),reply)
    for i=1,20 do reply=six("-100 200 -300 150") end
    assert(reply:find_lua(" FADE 10 ",1,true) or reply:find_lua(" FADE 10",1,true),reply)
    assert(strip.alpha==26)
    assert(not reply:find_lua("GAMEMENU",1,true))
    local lookup,menuShown=find_uicomponent,true
    function find_uicomponent(root,name,...)
        if name=="esc_menu" then return {Visible=function() return menuShown end} end
        return lookup(root,name,...)
    end
    reply=six("-100 200 -300 150");assert(reply:find_lua(" GAMEMENU",1,true),reply)
    menuShown=false
    reply=six("-100 200 -300 150");assert(not reply:find_lua("GAMEMENU",1,true),reply)
    find_uicomponent=lookup
    print("PASS  exit menu is reported while it is open")
    -- Unit groups: frames with a number appear beside the cards.
    do
        local frames,barShown,picked={},true,true
        local function node(id,parts,extra)
            local c={Id=function() return id end,Visible=function() return true end,CallbackId=function() return "" end,
                ChildCount=function() return #parts end,Find=function(_,i) return parts[i+1] end}
            for k,f in pairs(extra or {}) do c[k]=f end
            return c
        end
        local function frame(n)
            return node("group_frame",{node("basic_frame",{}),node("top_parent",{
                node("dy_number",{},{GetStateText=function() return tostring(n) end}),node("button_holder",{})})})
        end
        local unitCard=node("54",{node("dy_number",{},{GetStateText=function() return "9" end})},
            {CallbackId=function() return "UnitCard" end,CurrentState=function() return picked and "selected" or "active" end})
        local row=node("review_DY",{unitCard},{Visible=function() return barShown end})
        function find_uicomponent(root,name,panel,list)
            if name=="esc_menu" or name=="esc_menu_battle" then return false end
            if name=="battle_orders" and panel=="cards_panel" then
                if list then return row end
                return node("cards_panel",{row,node("tab_group_over_card",frames)},{Visible=function() return barShown end})
            end
            return lookup(root,name,panel,list)
        end
        local shownBar=strip.Visible
        strip.Visible=function() return barShown end
        local function look() for i=1,8 do reply=six("0 0 0 0") end return reply end
        assert(look():find_lua(" GROUPS 0 0 1",1,true) and reply:find_lua(" UI 1",1,true),reply)
        frames={frame(1),frame(3)};assert(look():find_lua(" GROUPS 5 1 1",1,true),reply)
        picked=false;frames={frame(9)};assert(look():find_lua(" GROUPS 256 1 0",1,true),reply)
        frames={};assert(look():find_lua(" GROUPS 0 1 0",1,true),reply)
        barShown=false;assert(look():find_lua(" UI 0",1,true) and not reply:find_lua("GROUPS",1,true),reply)
        strip.Visible=shownBar;find_uicomponent=lookup
        print("PASS  unit group numbers read from the game, hidden interface reported")
    end
    six("0 0 0 0");assert(timer.x==0 and map.y==0)
    print("PASS  battle timer and minimap move as whole panels, unit bar fades to 10 percent")
    for i=1,4 do n=n+1;layout(n,"55 -7 174 55 -231 -300 100 -105 148 50") end
    for i=1,4 do n=n+1;layout(n,"55 -7 174 55 -231 -300 100 -105 148 50") end
    for i,g in ipairs(gems) do assert(g.node.x==g.x and g.node.y==g.y and g.node.w==48,"gem "..i) end
    print("PASS  mixed layout with 55 percent strip and portrait, 70 percent wheel and 50 percent stats")
    n=n+1
    send(string.format("19 %d 0 0 0 0 0 0 0 105 1 %d",n,n))
    assert(mask.w==236 and mask.ih==240 and detail.w==304 and slot.parts[1].w==60)
    assert(army.y==-250 and tower.h==280 and attack.x==56 and cards.y==0)
    print("PASS  nested fixed orders, portrait artwork, generated spells, separate army stack and stats overflow at half scale")
    assert(strip.w==900 and left.w==240 and right.h==240 and stats.w==280)
    assert(strip.x==0 and left.x==0 and right.x==0 and stats.y==0)
    print("PASS  native resize with children, fixed panels, independent bounds, no compounding, malformed scale, Tab and exit")
end
print("PASS  WH3 panel layout, idle fade, hover, full overview, terrain floor, scroll reversal and restoration")
print("PASS  battle camera with stub API, multiplayer exclusion, packets, axes, timeout and restoration")
