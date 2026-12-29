-- Control one man or a whole unit from inside the headset.
-- The fighting is done by "Derpy's Third-Person Battles" (MIT, (c) 2026
-- DerpyNewb) with memreader Plus. This file only connects it to VR: it hands
-- over the controllers in place of the keyboard and mouse, and it places the
-- head-tracked camera for both eyes instead of the mod's own flat one.
-- Every hook leaves the mod exactly as it was while VR is off.
local M={}
_G.WH3VR_UNIT=M
local sin,cos,atan2,sqrt,abs,floor,min,max=math.sin,math.cos,math.atan2,math.sqrt,math.abs,math.floor,math.min,math.max
local PI=math.pi
-- Metres from the man to the third-person camera, and how it is reached.
local NEAR,FAR,START=2.2,26,4.2
-- Seconds between two swings at least. The mod waits 4 s by default, which is
-- far too long for a sword in the hand. A blow still has to land first.
local SWING_GAP=.8
local bit={attack=1,mode=2,jump=4,sprint=8,block=16,lock=32,view=64,fly=128,cancel=256}
local order={"attack","mode","jump","sprint","block","lock","view","fly"}
local E,hooked                      -- The mod, and the copy of it that carries the hooks
local input={bits=0,mx=0,my=0,zoom=0,yaw=0}
local seen=-1e9                     -- os.clock() of the last packet from the headset
local at,tall,lean                  -- The played man: place, height, and where he looks from
local eye={}                        -- Camera of the last frame, repeated by the mod's own call
local aim,moving,facing             -- World ray of the right hand, heading of the walk and of a blow
local origin,serial,turned,distance
local pulse,vr_keys={},nil
local swing,swings
local counts={}
local slot,named,name_at=1,"",0
local hits,hurts,health=0,0,nil
local menu=false
local tell=function() end

local function mod()
    local e=_G.DERPY_TP
    if type(e)=="table" and type(e.F)=="table" and e.main and e.rig and e.P and e.combat and e.move and e.heavy and
       e.hud and e.parry and e.S and e.S.keys and e.main.start and e.main.stop and e.rig.update and e.P.held then return e end
end
-- 0 ready, otherwise the reason why no unit can be controlled.
function M.missing()
    if not _G.DERPY_TP then return -3 end
    local e=mod()
    if not e or e.disabled then return _G.memreader_plus and -5 or -4 end
    return 0
end
function M.on()
    local e=_G.DERPY_TP
    return type(e)=="table" and type(e.F)=="table" and e.F.on==true and mod()~=nil
end
local function live() return os.clock()-seen<.6 end
M.live=live

local function has(name)
    return floor(input.bits/bit[name])%2==1
end
-- The key of an action that the player left without one.
local spare,spares={},0
local function key(name)
    local keys=E.S.keys
    if keys[name]==nil then
        -- A table is its own identity. Negative numbers are no real key.
        spares=spares-1
        spare[name]=spare[name] or {spares}
        keys[name]=spare[name]
    end
    return keys[name]
end
local function press(name)
    local p=pulse[name] or {n=0}
    p.n=min(3,p.n+1);pulse[name]=p
end
-- One frame down and at least one frame up for every press, so that none of
-- them can melt into the next.
local function step_pulses()
    for _,p in pairs(pulse) do
        if p.on then p.on=false elseif p.n>0 then p.on,p.n=true,p.n-1 end
    end
end
local function held(vk)
    if vk==nil then return false end
    if menu then return vk==key("look_free") end
    for name,p in pairs(pulse) do if p.on and vk==key(name) then return true end end
    for i=1,#order do
        local name=order[i]
        -- Guns would hand over to the game's own aiming screen, which is flat.
        if has(name) and vk==key(name) and not (name=="mode" and E.F.arty) then return true end
    end
    -- The mod only asks for whole keys. The real direction of the stick is
    -- handed over further down, in the walk itself.
    if input.mx~=0 or input.my~=0 then
        local ax,ay=abs(input.mx),abs(input.my)
        if input.my>0 and ay>=ax*.41 and vk==key("forward") then return true end
        if input.my<0 and ay>=ax*.41 and vk==key("back") then return true end
        if input.mx>0 and ax>ay*.41 and vk==key("right") then return true end
        if input.mx<0 and ax>ay*.41 and vk==key("left") then return true end
    end
    return false
end
local function settings()
    local S=E.S
    if S.vr then return end
    S.vr=true
    S.swing_cooldown=min(S.swing_cooldown or 4,SWING_GAP)
    S.lag=min(S.lag or .45,.3)
    S.smooth,S.aim_zoom,S.bars,S.man_bars=0,0,false,false
end
local function clean_screen(on)
    -- The mod's own page is flat and belongs to the screen. The headset has
    -- its own bars and names. CA's interface comes back for the exit menu.
    local F=E.F
    local off=not on
    if F.ui_off~=off then
        F.ui_off=off
        F.cursor_shown=nil
    end
end
local function hook(e)
    if hooked==e then return end
    hooked=e
    local P,R,C=e.P,e.rig,e.combat
    local was_held,was_begin,was_delta,was_wheel=P.held,P.look_begin,P.look_delta,P.wheel
    P.held=function(vk)
        if live() and E.F.on and held(vk) then return true end
        if type(vk)=="table" and vk[1]<0 then return false end
        return was_held(vk)
    end
    -- The head turns the view. Leave the desktop cursor in peace.
    P.look_delta=function(...)
        if live() then return 0,0 end
        return was_delta(...)
    end
    if was_wheel then P.wheel=function(...)
        local n=was_wheel(...)
        return live() and 0 or n
    end end
    local start=e.main.start
    e.main.start=function(...)
        start(...)
        if e.F.on and live() then M.begun() end
    end
    local show=e.hud.show
    e.hud.show=function(on)
        show(on)
        if on and live() and e.F.on then show(false) end
    end
    local cross=C.crosshair
    C.crosshair=function(on) return cross(on and not live()) end
    local button=e.heavy.button
    e.heavy.button=function(clicked,down)
        local s=swing
        if s and live() then
            swing=nil
            local F=e.F
            if os.clock()-s.at<.45 and not F.ranged and not F.arty then
                F.charge=nil
                local strong=s.heavy and e.S.heavy and e.P.features.strike and not e.P.features.net and
                             (F.model or F.single)~=nil and (F.stamina or 0)>=(e.S.heavy_cost or 1)
                return true,strong or false
            end
        end
        return button(clicked,down)
    end
    local drive=e.move.drive
    e.move.drive=function(now,kf,kr,run,speed)
        if not live() or not moving then return drive(now,kf,kr,run,speed) end
        if kf~=0 or kr~=0 then
            kf,kr=input.my,input.mx
            local size=sqrt(kf*kf+kr*kr)
            if size<.01 then kf,kr=0,0
            else
                run=run and size>.55
                if not (e.F.model or e.F.single) then
                    -- A new order for every new direction of a whole unit.
                    local a=floor(atan2(kr,kf)/(PI/8)+.5)*(PI/8)
                    kf,kr=floor(cos(a)*100+.5)/100,floor(sin(a)*100+.5)/100
                end
            end
        end
        local yaw=R.yaw
        R.yaw=moving
        local ok,err=pcall(drive,now,kf,kr,run,speed)
        R.yaw=yaw
        if not ok then error(err,0) end
    end
    local kick=e.parry.kick
    e.parry.kick=function(real,ex,ey,ez,lx,ly,lz)
        local a,b,c,d,f,g=kick(real,ex,ey,ez,lx,ly,lz)
        if live() then return ex,ey,ez,lx,ly,lz end
        return a,b,c,d,f,g
    end
    -- The mod shakes its camera when a blow of his lands or is parried. In
    -- the headset the controller shakes instead.
    local jolt=e.parry.jolt
    if jolt then e.parry.jolt=function(...)
        hits=hits+1
        return jolt(...)
    end end
    local angle=R.angle
    R.angle=function(...)
        if live() and eye.fov then return eye.fov end
        return angle(...)
    end
    local update=R.update
    R.update=function(now,dt,x,y,z,ranged,melee,got_y,height,centre,aiming)
        if not live() then return update(now,dt,x,y,z,ranged,melee,got_y,height,centre,aiming) end
        local a,b,c,d,f,g=update(now,dt,x,y,z,ranged,melee,nil,height,centre,false)
        step_pulses()
        at={R.sx,R.sy,R.sz}
        lean=height~=nil
        local body=e.body and e.F.unit and e.body(e.F.unit)
        tall=height or (body and body[2]) or 1.8
        if facing then R.yaw,R.want_yaw,R.pitch,R.want_pitch=facing,facing,0,0 end
        if aim then R.ex,R.ey,R.ez,R.lx,R.ly,R.lz=aim[1],aim[2],aim[3],aim[1]+aim[4]*30,aim[2]+aim[5]*30,aim[3]+aim[6]*30 end
        -- Repeat the camera that this frame already has. Only the headset moves it.
        if eye.p then
            local p,q=eye.p,eye.dir
            return p[1],p[2],p[3],p[1]+q[1]*40,p[2]+q[2]*40,p[3]+q[3]*40
        end
        return a,b,c,d,f,g
    end
end
-- Called once a unit is under control while the headset is on.
function M.begun()
    E=mod()
    if not E then return end
    hook(E)
    settings()
    pulse,swing,slot,named,name_at={},nil,1,"",0
    at,aim,moving,facing,origin,turned,distance=nil,nil,nil,nil,nil,0,distance or START
    serial,health=nil,nil
    M.most,M.face,M.push=1,nil,0
    -- The camera waits for the first packet that belongs to this unit.
    input={bits=0,mx=0,my=0,zoom=0,yaw=0}
    eye={}
    clean_screen(false)
    pcall(E.hud.show,false)
end
-- The unit was taken over with the mod's own key while the headset is on.
function M.adopt(report)
    if E and E==mod() and E.S.vr then seen=os.clock();return end
    tell=report or tell
    E=mod()
    if not E then return end
    seen=os.clock()
    M.begun()
    tell("Unit control taken over from the keyboard")
end
function M.start(report)
    tell=report or tell
    local why=M.missing()
    if why~=0 then return why end
    E=mod()
    hook(E)
    seen=os.clock()
    if not E.F.on then
        local ok,err=pcall(E.main.start)
        if not ok then tell("Unit control unavailable "..tostring(err)) end
    end
    if not E.F.on then return -1 end
    if not E.S.vr then M.begun() end
    local F=E.F
    tell("Unit control on | "..tostring(F.utype)..(F.model and " one man" or F.single_steer and " single" or " whole unit"))
    return 2
end
function M.stop(why)
    seen=-1e9;swing=nil;pulse={}
    if E and E.F.on then
        clean_screen(true)
        local ok,err=pcall(E.main.stop,why)
        if not ok then tell("Unit control stop "..tostring(err)) end
        tell("Unit control off | "..tostring(why))
    end
    -- The next session reads the player's own choices again.
    if E and E.S.vr then
        E.S.vr=nil
        pcall(function() E.S=E.settings(get_mct and get_mct(),E.K,E.T) end)
    end
    at,eye=nil,{}
end

-- The part of the packet that belongs to unit control: buttons, left stick,
-- zoom, heading of the room, right hand (place from the head, direction),
-- then counters for swings, ability picks and casts, and the room's reset.
function M.packet(a)
    if #a~=16 then return false end
    if abs(a[2])>1 or abs(a[3])>1 or abs(a[4])>1 or abs(a[5])>7 then return false end
    for i=6,8 do if abs(a[i])>10 then return false end end
    if abs(a[9]*a[9]+a[10]*a[10]+a[11]*a[11]-1)>.02 then return false end
    seen=os.clock()
    input.bits,input.mx,input.my,input.zoom,input.yaw=a[1],a[2],a[3],a[4],a[5]
    input.hand={a[6],a[7],a[8]};input.point={a[9],a[10],a[11]}
    local function fresh(name,n)
        local old=counts[name]
        counts[name]=n
        return old and n~=old and n-old or 0
    end
    local s=fresh("swing",a[12])
    if s~=0 then swing={at=seen,heavy=a[13]==1};swings=(swings or 0)+1 end
    if E and E.F.on then
        local pick=fresh("pick",a[14])
        if pick~=0 then M.choose(pick) end
        if fresh("cast",a[15])~=0 then press("ability_"..slot) end
    end
    input.place=a[16]
    return true
end
function M.choose(way)
    local H=E.hud
    local last=0
    for n=1,10 do if H.key(n) then last=n end end
    if last==0 then slot,named=1,"No_abilities";return end
    slot=slot+(way>0 and 1 or -1)
    if slot<1 or slot>last then
        if E.abilities and E.abilities.cancel then pcall(E.abilities.cancel) end
        if H.next_page then H.next_page() end
        last=0
        for n=1,10 do if H.key(n) then last=n end end
        slot=way>0 and 1 or max(1,last)
    end
    name_at=0
end
local function ability(now)
    if now<name_at then return end
    name_at=now+.25
    local H=E.hud
    local id=H.key(slot)
    if not id then slot=1;id=H.key(1) end
    if not id then named="-";return end
    local ok,text=pcall(function() return common.get_localised_string("unit_abilities_onscreen_name_"..id) end)
    if not ok or type(text)~="string" or text=="" then
        -- No name in the game's own language: make its key readable.
        text=tostring(id):gsub("^wh%d?_?%a*_","")
    end
    text=text:gsub("[^%w'%-]+","_")
    named=(text=="" or text=="_") and "Ability" or text:sub(1,40)
end

-- Where the head is, in the battle. off and dir are the headset in the frame
-- of the room; orient turns the room's axes into the battle's.
function M.place(off,dir,orient,now)
    if not at or not E.F.on or not input.hand then return end
    local ahead=orient(sin(input.yaw),0,cos(input.yaw))
    local heading=atan2(ahead[1],ahead[3])
    local look=dir[1]*dir[1]+dir[3]*dir[3]>.0025 and atan2(dir[1],dir[3]) or moving or heading
    if not origin or serial~=input.place then
        origin,serial={off[1],off[2],off[3]},input.place
        -- Stand behind the man in the direction the player was looking.
        turned=look-heading
    end
    local dt=max(.001,min(.1,now-(M.time or now)))
    M.time=now
    if input.zoom~=0 and not lean then
        distance=max(NEAR,min(FAR,distance*math.exp(-input.zoom*dt*1.7)))
        -- Pushed all the way in: out of the man's own eyes.
        if distance<=NEAR and input.zoom>0 then
            M.push=(M.push or 0)+dt
            if M.push>.25 then press("view");M.push=-1 end
        else M.push=0 end
    elseif lean and input.zoom<-.5 then
        M.push=(M.push or 0)+dt
        if M.push>.35 then press("view");M.push,distance=-1,max(distance,START) end
    else M.push=0 end
    local head={off[1]-origin[1],off[2]-origin[2],off[3]-origin[3]}
    local p
    if lean then
        -- The mod keeps the eye 0.35 m in front of the face. Follow the head
        -- slowly, so that looking around does not swing the whole view.
        local big=max(0,tall-2.2)*.16
        local x,z=sin(look),cos(look)
        local f=M.face
        if not f then f={x,z} else
            local k=1-math.exp(-dt/.45)
            f={f[1]+(x-f[1])*k,f[2]+(z-f[2])*k}
        end
        M.face=f
        local reach=.33+big
        p={at[1]+f[1]*reach+head[1],at[2]+tall*.92+head[2],at[3]+f[2]*reach+head[3]}
        p[2]=max(p[2],bm:get_terrain_height(p[1],p[3])+.25)
    else
        M.face=nil
        local h=heading+turned
        local back=distance+max(0,tall-2)*.9
        p={at[1]-sin(h)*back+head[1],at[2]+tall+.15+distance*.17+head[2],at[3]-cos(h)*back+head[3]}
        p[2]=max(p[2],bm:get_terrain_height(p[1],p[3])+1.1)
    end
    local hand,point=orient(unpack(input.hand)),orient(unpack(input.point))
    aim={p[1]+hand[1],p[2]+hand[2],p[3]+hand[3],point[1],point[2],point[3]}
    moving=look
    -- Shots and aimed spells follow the hand. Blows go where the player looks.
    local F=E.F
    local pointing=(F.ranged or F.armed~=nil) and point[1]*point[1]+point[3]*point[3]>.0025
    facing=pointing and atan2(point[1],point[3]) or look
    return p
end
function M.moved(p,dir,fov) eye.p,eye.dir,eye.fov=p,dir,fov end
function M.menu(open)
    if menu==open then return end
    menu=open
    if E and E.F.on then clean_screen(open) end
end
-- What the headset shows and feels. Runs with every reply.
local reach_at,reach=0,0
function M.state(now)
    local F,P=E.F,E.P
    local man=F.model or F.single
    local hp=0
    pcall(function()
        hp=F.unit:unary_hitpoints()
        if man and P.model_hp then
            local own=P.model_hp(man)
            if health and own<health-.5 then hurts=hurts+1 end
            health=own
            M.most=max(M.most or 1,own)
            if F.model then hp=own/M.most end
        end
    end)
    ability(now)
    if F.ranged or F.armed then
        if now>=reach_at then
            reach_at=now+.06
            local ok,x,y,z=pcall(E.combat.aim_point,F.armed and F.armed.range and F.armed.range>0 and F.armed.range or max(30,F.unit:missile_range()))
            if ok and x and aim then
                reach=max(1,min(400,sqrt((x-aim[1])^2+(y-aim[2])^2+(z-aim[3])^2)))
            else reach=0 end
        end
    else reach=0 end
    local ammo=-1
    pcall(function()
        if F.unit:missile_range()>0 then
            local all=F.unit:starting_ammo()
            ammo=all>0 and floor(F.unit:ammo_left()/all*100+.5) or 0
        end
    end)
    local flags=(lean and 1 or 0)+(F.ranged and 2 or 0)+(F.armed and 4 or 0)+(F.block and 8 or 0)+
                (F.single and 16 or 0)+(F.target and 32 or 0)+(F.sprinting and 64 or 0)+(F.can_jump and 128 or 0)
    if E.hud.can and slot then
        local ok,can=pcall(E.hud.can,slot)
        if ok and can then flags=flags+256 end
    end
    return string.format(" UNIT %d %d %d %d %d %d %d %.2f %s",flags,floor(max(0,min(1,hp))*100+.5),
        floor(max(0,min(1,F.stamina or 0))*100+.5),ammo,hits,hurts,slot,reach,named~="" and named or "-")
end
