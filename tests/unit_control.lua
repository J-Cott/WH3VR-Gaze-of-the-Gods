-- Unit control against the real "Derpy's Third-Person Battles" modules.
-- Run from a clone of github.com/DerpyNewb/derpy-third-person-battles:
--   lua5.1 tools/third_person_harness.lua "Modding Files/source/third_person" <this file>
-- with WH3VR set to the folder of this project. Its harness supplies the game.
local ROOT=os.getenv("WH3VR") or "."
local T={}
local pose,reply_text,log
local real_open=io.open
io.open=function(path,mode)
    if not tostring(path):match("^BattlefieldVR/") then return real_open(path,mode) end
    local name=path:match("[^/]+$")
    if name=="pose.txt" then
        if not pose then return nil end
        return {read=function() return pose end,close=function() return true end}
    end
    return {write=function(self,text)
        if name=="reply.txt" then reply_text=text elseif name=="session.log" then log[#log+1]=text end
        return true
    end,close=function() return true end}
end
function ModLog(s) log=log or {};if s:match("stopped") or s:match("unavailable") then error(s) end end
local seq,action,kind,serials
local state={}
local function send(mode,d)
    seq=seq+1
    local function f(x) return string.format("%.6f",x) end
    if mode~=2 then pose=string.format("BVR1 7 %d %d 0 0 0 0 0 1 78 -1 0 0 0 0 0 0 0 0 100 0 0 0 %d",seq,mode,seq);return end
    local yaw=math.rad(state.yaw or 0)            -- turned with the stick
    local look=math.rad((state.yaw or 0)+(state.head or 0))
    local pitch=math.rad(state.pitch or 0)
    local fx,fy,fz=math.sin(look)*math.cos(pitch),math.sin(pitch),math.cos(look)*math.cos(pitch)
    local h=state.at or {0,0,0}
    local base=string.format("BVR1 7 %d 2 %s %s %s %.7f %.7f %.7f 78 -1 %d -1 -1 -1 -1 0 0 0 100 30 %d 0 100 0 0 100 0 0 100 0 0 100 0 0 0 0 43 0 0 0 0.032000 0.000000 0.000000 1 15 %d",
        seq,f(h[1]),f(h[2]),f(h[3]),fx,fy,fz,action,kind,seq)
    if d then
        local p=d.point or {fx,fy,fz}
        base=base..string.format(" U %d %.2f %.2f %.2f %.4f %.3f %.3f %.3f %.4f %.4f %.4f %d %d %d %d %d %d",
            d.bits or 0,d.mx or 0,d.my or 0,d.zoom or 0,yaw,0.2,-0.3,0.35,p[1],p[2],p[3],serials.swing,d.heavy and 1 or 0,
            serials.pick,serials.cast,1,seq)
    end
    assert(#base<=511,#base)
    pose=base
end
local function run(frames,d)
    for _=1,frames do send(2,d);H.step(1/60) end
end
local function follow() return tonumber(reply_text:match(" FOLLOW %d+ (%-?%d+)")) end
local function unit_reply() return reply_text:match(" UNIT (.*)$") end
local function begin(opts)
    H.fresh(opts)
    H.root.children=H.root.children
    log,reply_text,pose,seq,action,kind={},"",nil,0,0,0
    serials={swing=0,pick=0,cast=0};state={}
    H.cam.move_to(H.cam,v(0,40,-60),v(0,20,0))
    dofile(ROOT.."/mod/battlefield_vr_unit.lua")
    dofile(ROOT.."/mod/battlefield_vr.lua")
    send(1);H.step(1/60)
    run(5)
end
local function take()
    action,kind=action+1,-4
    run(2,{})
    kind=0
    run(5,{})
    assert(follow()==2,"not taken: "..tostring(reply_text).." "..table.concat(log))
    assert(H.E.F.on)
end
local LORD={general=true,type="wh_main_emp_cha_general",men=1}
local FOE={type="wh_foe",x=0,z=2,men=1}
local function check_eye(x,y,z,tol,what)
    local e=H.eye
    assert(near(e.x,x,tol) and near(e.y,y,tol) and near(e.z,z,tol),
        string.format("%s: eye %.3f %.3f %.3f, wanted %.3f %.3f %.3f",what,e.x,e.y,e.z,x,y,z))
end

function T.camera_is_behind_the_man_for_both_eyes()
    begin({units={LORD}})
    take()
    run(60,{})
    local a=H.eye.x
    run(1,{})
    local b=H.eye.x
    assert(near(math.abs(a-b),.032,.001),"eyes "..a.." "..b)
    check_eye(b,1.8+.15+4.2*.17,-4.2,.03,"third person")
    assert(near(H.view,78,.01),"lens "..H.view)
    -- Every camera command of a frame agrees, whichever script came last.
    assert(H.look.z>H.eye.z+39)
end
function T.head_moves_and_turns_the_view_without_the_controller()
    begin({units={LORD}});take();run(60,{})
    local before=H.eye
    state.at={.10,.20,.30}
    run(4,{mx=0,my=0})
    assert(near(H.eye.y-before.y,.20,.001) and near(H.eye.z-before.z,.30,.001),"head "..(H.eye.y-before.y).." "..(H.eye.z-before.z))
    state.head=90
    run(4,{})
    assert(near(H.eye.z,before.z+.30,.01),"turning the head must not orbit "..H.eye.z)
    assert(H.look.x*H.eye.x~=0 and math.abs(H.look.x-H.eye.x)>39)
    state.head,state.yaw,state.at=0,90,{0,0,0}
    run(4,{})
    assert(math.abs(H.eye.z)<.2 and math.abs(math.abs(H.eye.x)-4.2)<.2,"the stick goes round the man "..H.eye.x.." "..H.eye.z)
end
function T.left_stick_walks_where_the_player_looks()
    begin({units={LORD}});take();run(10,{})
    H.calls={}
    run(30,{mx=0,my=1})
    local s=H.last("steer")
    assert(s,"no walk")
    assert(H.E.F.moving)
    local yaw=H.P.heading(H.units[1]._models[1])
    assert(near(yaw,0,.05),"heading "..tostring(yaw))
    state.head=60
    run(60,{mx=0,my=1})
    yaw=H.P.heading(H.units[1]._models[1])
    assert(near(math.abs(yaw),math.rad(60),.05),"heading "..tostring(yaw))
    state.head=0
    run(60,{mx=.5,my=.5})
    yaw=H.P.heading(H.units[1]._models[1])
    assert(near(math.abs(yaw),math.rad(45),.06),"diagonal "..tostring(yaw))
    run(10,{})
    assert(not H.E.F.moving)
end
function T.a_swing_strikes_at_once_and_a_wide_one_is_heavy()
    begin({units={LORD},enemies={FOE},features={input=true,anim=true,wheel=true,strike=true,steer=true,mailbox=true}});take();run(10,{})
    H.calls={}
    serials.swing=1
    run(6,{})
    assert(H.count("play")>=1,"no swing")
    local n=H.E.F.swings
    assert(n==1,"swings "..n)
    run(20,{})
    assert(H.E.F.swings==1,"one swing for one movement")
    run(120,{})
    serials.swing=2
    local stamina=H.E.F.stamina
    run(6,{heavy=true})
    assert(H.E.F.swings==2,"second swing "..H.E.F.swings)
    -- A blow that lands is felt in the hand.
    H.land_in(.5,H.enemies[1]._models[1])
    run(150,{})
    assert(tonumber(unit_reply():match("^%S+ %S+ %S+ %S+ (%d+)"))>0,"no hit felt")
    assert(H.E.F.stamina<stamina-.2,"heavy costs stamina "..stamina.." "..H.E.F.stamina)
end
function T.swings_follow_each_other_quickly()
    begin({units={LORD},enemies={FOE}});take();run(10,{})
    assert(H.E.S.swing_cooldown<=.8)
    for i=1,3 do serials.swing=i;run(300,{}) end
    assert(H.E.F.swings==3,H.E.F.swings)
end
function T.buttons_reach_the_mod()
    begin({units={LORD}});take();run(10,{})
    assert(not H.E.first_person)
    run(3,{bits=64});run(3,{})
    assert(H.E.first_person,"first person")
    run(120,{})
    check_eye(H.eye.x,1.8*.92,.33,.03,"eyes of the man")
    assert(unit_reply():match("^%d+ 100"))
    run(3,{bits=64});run(3,{})
    assert(not H.E.first_person)
    run(30,{zoom=1});run(30,{zoom=1});run(30,{zoom=1})
    assert(H.E.first_person,"zoomed all the way in")
    run(40,{zoom=-1});run(4,{})
    assert(not H.E.first_person,"and out")
end
function T.block_is_held_by_the_grip()
    begin({units={LORD}});take();run(10,{})
    run(5,{bits=16})
    assert(H.E.F.block_want==true)
    run(5,{})
    assert(not H.E.F.block_want)
end
function T.leaving_gives_everything_back()
    begin({units={LORD}});take();run(30,{})
    action,kind=action+1,-4
    run(2)
    kind=0
    assert(follow()==0 and not H.E.F.on)
    H.eye=nil
    run(3)
    check_eye(H.eye.x,40,-60,.2,"the player's own camera")
    assert(not H.E.S.vr and H.E.S.swing_cooldown>=4)
    -- Without the headset the mod works from the keyboard as before.
    pose=nil
    H.step(2)
    H.tap("F2");H.step(.1)
    assert(H.E.F.on)
    H.down("W");H.step(.2);H.up("W")
    assert(H.E.S.swing_cooldown>=4 and H.E.S.bars)
end
function T.the_keyboard_start_is_taken_over()
    begin({units={LORD}})
    H.down("F2");run(2);H.up("F2");run(3)
    assert(H.E.F.on and H.E.S.vr,"adopted")
    assert(unit_reply(),"told the headset")
    run(60,{})
    check_eye(H.eye.x,1.8+.15+4.2*.17,-4.2,.05,"camera")
end
function T.vr_off_ends_unit_control()
    begin({units={LORD}});take();run(5,{})
    pose="BVR1 7 "..(seq+1).." 0 0 0 0 0 0 1 78 -1 "..(seq+1)
    H.step(1/60)
    assert(not H.E.F.on)
end
function T.lost_unit_ends_it_and_the_camera_waits()
    begin({units={LORD}});take();run(5,{})
    H.units[1]._routing=true
    run(4,{})
    assert(not H.E.F.on and not unit_reply())
    assert(math.abs(H.eye.y)<4,"camera waits "..H.eye.y)
end
function T.missing_mods_are_named()
    H.fresh({units={LORD}})
    begin({units={LORD}})
    local E=_G.DERPY_TP
    _G.DERPY_TP=nil
    action,kind=action+1,-4
    run(2,{});assert(follow()==-3)
    _G.DERPY_TP={F={on=false}};_G.memreader_plus=nil
    action=action+1
    run(2,{});assert(follow()==-4,follow())
end
function T.the_laser_aims_shots()
    begin({units={{general=true,type="wh_main_emp_cha_captain_0",men=1,range=120,ammo=20}},enemies={{type="wh_foe",x=30,z=30,men=60}}})
    take();run(10,{})
    assert(H.E.F.ranged,"starts ranged")
    local s=math.sqrt(.5)
    run(10,{point={s*math.cos(.05),-math.sin(.05),s*math.cos(.05)}})
    local a=H.E.rig.yaw
    assert(near(math.abs(a),math.pi/4,.02),"aim "..a)
    local far=tonumber(unit_reply():match("^%S+ %S+ %S+ %S+ %S+ %S+ %S+ (%S+)"))
    assert(far>20 and far<140,"distance "..far)
end
function T.whole_regiments_walk_too()
    begin({units={{general=true,men=80}},mct={combat_one_man=false}})
    take();H.calls={}
    run(60,{mx=.3,my=.9})
    assert(H.count("uc:goto_location")>=1 and H.count("uc:goto_location")<4,H.count("uc:goto_location"))
end
function T.abilities_are_picked_aimed_and_cast()
    begin({units={{general=true,type="wh_main_emp_cha_general",men=1,abilities={"wh_main_character_abilities_foe_seeker","wh_main_spell_fire_fireball"}}},
        enemies={{type="wh_foe",x=0,z=30,men=60}}})
    take();run(10,{})
    local first=unit_reply():match("^%S+ %S+ %S+ %S+ %S+ %S+ (%d+)")
    assert(first=="1")
    H.calls={}
    serials.pick=1;run(20,{})
    local slot,_,name=unit_reply():match("^%S+ %S+ %S+ %S+ %S+ %S+ (%d+) (%S+) (%S+)")
    assert(slot=="2" or slot=="1",slot)
    assert(#name>1 and not name:match("%s"))
    serials.cast=1;run(4,{})
    assert(H.E.F.armed or #H.casts>0 or H.count("uc:perform_special_ability")+H.count("uc:perform_special_ability_at_position")+H.count("cast")>0,"nothing cast")
    if H.E.F.armed then
        run(3,{point={0,-.05,.99875}})
        local armed=H.E.F.armed
        run(3,{bits=2});run(3,{})
        assert(not H.E.F.armed,"B cancels")
    end
end
function T.the_exit_menu_gets_the_mouse_back()
    begin({units={LORD}});take();run(10,{})
    assert(H.E.F.dragging and H.E.F.ui_off)
    local real=find_uicomponent
    find_uicomponent=function(root,...)
        if (...)=="esc_menu" then return {Visible=function() return true end} end
        return real(root,...)
    end
    run(45,{mx=0,my=1,bits=1})
    find_uicomponent=real
    assert(reply_text:match("GAMEMENU"))
    assert(not H.E.F.dragging and not H.E.F.ui_off and not H.E.F.moving)
    run(20,{})
    assert(H.E.F.dragging and H.E.F.ui_off)
end
return T
