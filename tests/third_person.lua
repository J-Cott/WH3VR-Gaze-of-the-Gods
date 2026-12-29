-- A stand-in for "Derpy's Third-Person Battles": the parts that the VR bridge
-- touches, with one man who walks in a wide circle by himself.
local F,P,K={on=false},{},{forward=1,back=2,left=3,right=4,attack=5,mode=6,jump=7,sprint=8,block=9,lock=10,look_free=10,view=11,fly=12}
for n=1,10 do K["ability_"..n]=20+n end
local E={F=F,P=P,S={keys=K,swing_cooldown=4,lag=.45},rig={},combat={},move={},heavy={},hud={},parry={},main={}}
_G.DERPY_TP=E
local down={}
function P.held(vk) return down[vk]==true end
function P.look_delta() return 9,9 end
function P.look_begin() end
function P.model_hp() return 80 end
local unit={unary_hitpoints=function() return .8 end,missile_range=function() return 0 end}
function E.settings() return {keys=K,swing_cooldown=4,lag=.45} end
function E.body() return {.5,1.8} end
function E.main.start() F.on,F.unit,F.model,F.stamina=true,unit,{},.7 end
function E.main.stop() F.on=false end
function E.combat.crosshair() end
function E.combat.aim_point() return 0,0,0 end
function E.heavy.button(a) return a,false end
function E.move.drive() end
function E.hud.show() end
function E.hud.key(n) return n<4 and "spell_"..n or nil end
common={get_localised_string=function(k) return "Wind of Test" end}
function E.parry.kick(_,...) return ... end
function E.parry.jolt() end
local R=E.rig
function R.angle() return -1 end
local last
function R.update(now,dt,x,y,z)
    R.sx,R.sy,R.sz=x,y,z
    -- Its own flat camera, far from where the headset wants to be.
    return x,y+9,z-30,x,y,z
end
local n=0
function THIRD_PERSON(word)
    if word=="lose" then F.on=false return end
    if word=="key" then E.main.start() return end
    if word=="hit" then E.parry.jolt(0,0,.01) return end
    if not F.on then return end
    n=n+1
    local t=n/90*.12
    E.combat.crosshair(true)
    E.heavy.button(false,false)
    E.move.drive(0,0,0,true,1)
    local a,b,c,d,e,f=R.update(os.clock(),1/90,20*math.sin(t),0,20-20*math.cos(t),false,false,0,F.first and 1.8 or nil,true,false)
    a,b,c,d,e,f=E.parry.kick(0,a,b,c,d,e,f)
    bm:camera():move_to(v(a,b,c),v(d,e,f),0,false,R.angle(),false)
end
