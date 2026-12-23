-- The shipped campaign script against a map with hills, the game's own camera
-- rules as measured in the game, and the screens which take the camera over.
if not arg or arg[1]~="host" then
    local clock=100
    os.clock=function() return clock end
    local notes={}
    function ModLog(s) notes[#notes+1]=s end
    local real=os.remove
    local multiplayer=true
    -- Heights count from the point in view (2, 3) or not (1). 3 has mountains.
    local mode=1
    local function hill(x,y)
        if mode==3 then return 3+2.2*math.sin(x*.21)+1.6*math.cos(y*.17+x*.05) end
        return .5*math.sin(x*.11)+.4*math.cos(y*.13)
    end
    local cam={436,254,6.3,0,4.75}
    local panels,visible,animation={},{},nil
    local tick
    local function camera_at()
        local x,y=cam[1]-cam[3]*math.sin(cam[4]),cam[2]-cam[3]*math.cos(cam[4])
        local over=mode>=2 and hill(cam[1],cam[2]) or 0
        local world=math.max(cam[5]+over,hill(x,y)+4)
        return x,world,y,math.atan2(cam[5],cam[3]),cam[4]
    end
    local moves=0
    cm={is_multiplayer=function() return multiplayer end,
        get_camera_position=function()
            local x,world,y=camera_at()
            return cam[1],cam[2],cam[3],cam[4],world-hill(x,y)
        end,
        set_camera_position=function(self,x,y,d,b,h)
            for _,v in ipairs({x,y,d,b,h}) do assert(v==v and math.abs(v)<1e6) end
            assert(d>0) moves=moves+1
            cam={x,y,d,b,h}
        end,
        repeat_real_callback=function(self,f,ms,name) assert(ms==1) tick=f end,
        is_any_cutscene_running=function() return panels.cutscene==true end,
        get_campaign_ui_manager=function() return {panels_open=panels,campaign_ui_panels_blocking_open={technology_panel=panels.technology_panel,units_recruitment=panels.units_recruitment}} end}
    local asked,searches=0,0
    local function component(id,x,y,w,h,kids)
        return {IsValid=function() return true end,Id=function() return id end,Visible=function() asked=asked+1 return visible[id]~=false end,Position=function() return x,y end,
            Width=function() return w end,Height=function() return h end,ChildCount=function() return kids and #kids or 0 end,
            Find=function(self,i) return kids[i+1] end}
    end
    function UIComponent(c) return c end
    local tips={component("tooltip_campaign",1700,800,200,120),component("tooltip_far",300,300,200,100)}
    local root=component("root",0,0,1920,1080,tips)
    local boxes={info_panel_holder=component("info_panel_holder",0,0,1920,1080,{component("card",20,760,300,300)}),
        faction_buttons_docker=component("faction_buttons_docker",1650,900,260,180,{}),
        resources_bar_holder=component("resources_bar_holder",560,0,800,60,{}),
        settlement_panel=component("settlement_panel",500,700,900,380,{})}
    boxes.hud_campaign=component("hud_campaign",0,0,1920,1080,{})
    function find_uicomponent(from,a,b) searches=searches+1 return boxes[b or a] end
    core={get_ui_root=function() return root end,get_screen_resolution=function() return 1920,1080 end}
    local function load_script() dofile("../../mod/battlefield_vr_campaign.lua") battlefield_vr_campaign() end
    load_script() assert(not tick) multiplayer=false load_script() assert(tick)
    local drawn={}
    local function send(text)
        local f=assert(io.open("BattlefieldVR/pose.txt","w")) f:write("BVR1 "..text.."\n") f:close()
        clock=clock+1/80 tick()
        f=assert(io.open("BattlefieldVR/reply.txt")) local line=f:read("*l") f:close()
        for _,s in ipairs(notes) do assert(not s:find("stopped"),s) end
        -- The add-on learns the true height of a drawn camera two frames on.
        local rig,eye=line:match(" RIG (%d+) (%d+)")
        local _,world=camera_at()
        table.insert(drawn,1,{rig=rig or 0,eye=eye or 0,y=world}) drawn[4]=nil
        return line
    end
    local mouse={.5,.5}
    -- Exactly what the add-on writes for a stereo pair.
    local function packet(id,seq,p,pitch,yaw,flat,ipd)
        local fx,fy,fz=math.sin(yaw)*math.cos(pitch),-math.sin(pitch),math.cos(yaw)*math.cos(pitch)
        local rx,rz=math.cos(yaw)*(ipd or .5),-math.sin(yaw)*(ipd or .5)
        return string.format("%d %d 2 %.6f %.6f %.6f %.7f %.7f %.7f 69 1 0 -1 -1 %.5f %.5f 0 10 200 100 3 0 0 %d %d %.6f 100 0 0 100 0 0 100 0 0 100 0 0 0 0 43 0 0 %d %.6f 0 %.6f 1 15 %d",
            id,seq,p[1],p[2],p[3],fx,fy,fz,mouse[1],mouse[2],(drawn[3] or {rig=0}).rig,(drawn[3] or {eye=0}).eye,(drawn[3] or {y=0}).y,flat or 0,rx,rz,seq)
    end
    local function numbers(line,tag,n)
        local at=line:find(" "..tag.." ",1,true) if not at then return end
        local out={} for v in line:sub(at+#tag+2):gmatch("%S+") do out[#out+1]=tonumber(v) if #out==n then break end end
        return out
    end
    for m=1,3 do
        mode=m
        drawn={}
        cam={436,254,6.3,0,4.75}
        local id,seq=50+m,1
        local r=send(id.." 1 1 0 0 0 0 0 0 105 1 0 -1 -1 -1 -1 0 0 0 0 0 0 0 0 0 0 11 1")
        assert(r:find("CAMPAIGN") and moves>=0)
        local eyes,first,worst,hops,run={},nil,0,0,0
        -- Stand still and look around. Neither eye may rise or sink.
        for i=1,1200 do
            seq=seq+1
            local yaw,pitch=.9*math.sin(i*.02),.45+.25*math.sin(i*.031)
            r=send(packet(id,seq,{0,7,0},pitch,yaw))
            local eye=numbers(r,"EYE",3) local rig=numbers(r,"RIG",2)
            assert(eye and rig and rig[1]==seq)
            local x,world,y,down,bearing=camera_at()
            assert(math.abs(x-eye[1])<.001 and math.abs(y-eye[3])<.001,"camera is not where the reply says")
            assert(math.abs(down-pitch)<.0005 and math.abs(bearing-yaw)<.0005,"wrong direction")
            eyes[rig[2]]=(eyes[rig[2]] or 0)+1
            if i==40 then first=world end
            if i>40 then
                local off=math.abs(world-first)
                -- On a mountain the line of sight hops from ridge to ridge.
                -- The add-on hides up to five wrong pictures in a row.
                if m<3 then worst=math.max(worst,off) assert(off<(m==1 and .02 or .1),m.." bobs by "..off)
                elseif off>.35 then hops,run=hops+1,run+1 assert(run<=5,"wrong for too long at "..i)
                else run,worst=0,math.max(worst,off) end
            end
        end
        assert(hops<50)
        assert(eyes[0]==600 and eyes[1]==600)
        if m>1 then print(string.format("      largest rise while looking around %.3f, pictures to hide %d of 1160",worst,hops)) end
        -- One command per eye, half the baseline to either side.
        local a=numbers(send(packet(id,seq+1,{0,7,0},.5,.3)),"EYE",3)
        local b=numbers(send(packet(id,seq+2,{0,7,0},.5,.3)),"EYE",3)
        assert(math.abs(math.sqrt((a[1]-b[1])^2+(a[3]-b[3])^2)-.5)<.001 and math.abs(a[2]-b[2])<.001)
        seq=seq+2
        -- A repeated packet draws the missing eye once, without a new reply.
        clock=clock+1/80 local before=moves tick() assert(moves==before+1) clock=clock+1/80 tick() assert(moves==before+1)
        -- Sink into the ground. Both eyes stay above the game's own limit.
        for i=1,200 do seq=seq+1 r=send(packet(id,seq,{i*.2,7-i*.1,0},.3,0)) end
        local lowest=99
        for i=1,120 do
            seq=seq+1 r=send(packet(id,seq,{40+i*.1,-20,0},.3,0))
            local x,world,y=camera_at() if i>60 then lowest=math.min(lowest,world-hill(x,y)) end
        end
        assert(lowest>4 and lowest<5,"floor "..lowest)
        local camp=numbers(r,"CAMP",2) assert(camp and camp[2]>3 and camp[2]<12)
        -- A place clicked in the game. The view must go there and stay in use.
        for i=1,20 do seq=seq+1 send(packet(id,seq,{0,7,0},.6,0)) end
        cam={600,400,14,0,12}
        for i=1,12 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        local eye=numbers(r,"EYE",3)
        assert(eye and math.abs(eye[1]-600)<1.5 and eye[3]<400 and eye[3]>375,r)
        for i=1,20 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        -- Another faction moving about must not drag the view along for ever.
        local place=numbers(r,"EYE",3)
        for i=1,400 do
            if i%20<9 then cam={650+i,300,14,0,12} end
            seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0))
        end
        local calm=0
        for i=1,200 do cam={700,300+i,14,0,12} seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) if not r:find("FLAT") then calm=calm+1 end end
        assert(calm>190,"calm "..calm)
        clock=clock+.9 seq=seq+1 send(packet(id,seq,{0,7,0},.6,0))
        for i=1,30 do clock=clock+.7 seq=seq+1 send(packet(id,seq,{0,7,0},.6,0)) end
        cam={600,400,14,0,12}
        for i=1,12 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        eye=numbers(r,"EYE",3) assert(eye and math.abs(eye[1]-600)<1.5,r)
        -- Full screens own the camera. Panels beside the map do not.
        panels.units_recruitment=true
        for i=1,20 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        assert(not r:find("FLAT")) panels.units_recruitment=nil
        for _,name in ipairs({"technology_panel","popup_pre_battle","cutscene"}) do
            panels[name]=true
            for i=1,12 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
            assert(r:find(" FLAT") and not r:find("EYE"),name)
            before=moves cam={100,100,20,1,20}
            for i=1,10 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0,1)) end
            assert(moves==before and cam[1]==100)
            panels[name]=nil
            for i=1,40 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
            local back=numbers(r,"EYE",3) assert(back and math.abs(back[1]-eye[1])<1.5 and math.abs(back[3]-eye[3])<1.5,name)
        end
        -- Interface boxes. The tooltip of an army far from them stays outside.
        panels.settlement_panel=true mouse={.9,.9}
        for i=1,120 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        local hud=numbers(r,"HUD",3) assert(hud and hud[1]==1920 and hud[2]==1080 and hud[3]>=2 and hud[3]<=8)
        local list=numbers(r,"HUD",3+5*hud[3])
        local function covered(x,y,group) for i=0,hud[3]-1 do local g,l,top,w,h=unpack(list,4+5*i,8+5*i)
            if x>=l and x<l+w and y>=top and y<top+h and (not group or g==group) then return true end end end
        -- Each box names the group that the headset may move.
        assert(covered(100,900,1) and covered(1800,1000,2) and covered(900,30,4) and covered(900,900,0) and covered(1750,820,2))
        assert(covered(100,900) and covered(1800,1000) and covered(900,30) and covered(900,900) and covered(1750,820))
        -- Away from the panels nobody looks for tooltips, and nothing is
        -- searched for again. A search takes the game several milliseconds.
        mouse={.5,.3} searches,asked=0,0
        for i=1,160 do seq=seq+1 r=send(packet(id,seq,{0,7,0},.6,0)) end
        assert(searches<=8 and asked<420,searches.." searches, "..asked.." components in two seconds")
        hud=numbers(r,"HUD",3) list=numbers(r,"HUD",3+5*hud[3])
        assert(not covered(1750,820) and covered(1800,1000,2) and covered(900,900,0))
        mouse={.5,.5}
        assert(not covered(350,350) and not covered(900,400)) panels.settlement_panel=nil
        -- Flat play and the desktop leave the camera to the game.
        before=moves seq=seq+1 r=send(id.." "..seq.." 5 0 0 0 0 0 0 105 1 0 -1 -1 -1 -1 0 0 0 0 0 0 0 0 0 0 11 "..seq)
        assert(r:find("BVR1 "..id.." "..seq.." 5 ") and moves==before)
        -- Leaving VR gives back an ordinary view.
        seq=seq+1 send(packet(id,seq,{0,7,0},.02,.4))
        seq=seq+1
        local f=assert(io.open("BattlefieldVR/pose.txt","w")) f:write("BVR1 "..id.." "..seq.." 0 0 0 0 0 0 0 105 1 0 "..seq.."\n") f:close() tick()
        assert(cam[3]>5 and cam[3]<80 and cam[5]>=5 and math.abs(cam[5]/cam[3]-1/1.2)<.01)
        before=moves for i=1,50 do clock=clock+.1 tick() end assert(moves==before)
        print("PASS  campaign camera, "..(m==1 and "heights from the map" or m==2 and "heights from the ground in view" or "mountains"))
    end
    return
end
-- Host for the frame loop test, like battle.lua.
local clock=0
os.clock=function() return clock end
function ModLog(s) assert(not s:find("stopped"),s) end
local c={300,200,14,0,12}
local tick
local flat=false
-- Rolling hills, and mountains further to the right.
local function hill(x,y) return 1+.8*math.sin(x*.13)+.6*math.cos(y*.11) end
local function there() return c[1]-c[3]*math.sin(c[4]),c[2]-c[3]*math.cos(c[4]) end
cm={is_multiplayer=function() return false end,get_camera_position=function()
        local x,y=there()
        return c[1],c[2],c[3],c[4],math.max(4,c[5]+hill(c[1],c[2])-hill(x,y))
    end,
    set_camera_position=function(self,...) c={...} end,repeat_real_callback=function(self,f) tick=f end,
    is_any_cutscene_running=function() return flat end,get_campaign_ui_manager=function() return {panels_open={}} end}
local function box(id,x,y,w,h,kids)
    return {Id=function() return id end,Visible=function() return true end,Position=function() return x,y end,Width=function() return w end,
        Height=function() return h end,ChildCount=function() return kids and #kids or 0 end,Find=function(self,i) return kids[i+1] end}
end
function UIComponent(q) return q end
local bar=box("resources_bar_holder",140,0,200,20)
function find_uicomponent(from,a,b) if (b or a)=="resources_bar_holder" then return bar end end
local root=box("root",0,0,480,270,{})
core={get_ui_root=function() return root end,get_screen_resolution=function() return 480,270 end}
dofile("../../mod/battlefield_vr_campaign.lua")
battlefield_vr_campaign()
for line in io.lines() do
    if line=="flat" then flat=true elseif line=="map" then flat=false else
        clock=tonumber(line)
        tick()
        local x,y,d,b,h=unpack(c)
        local px,pz=x-d*math.sin(b),y-d*math.cos(b)
        local ground=hill(x,y)
        local up=math.max(h+ground,hill(px,pz)+4)
        io.write(string.format("%.6f %.6f %.6f %.6f %.6f %.6f\n",px,up,pz,x,up-h,y))
        io.flush()
    end
end
