-- Loaded by WH3 only on the campaign map. The same numeric link as in battle.
-- The campaign camera is set by a point on the map, its distance, bearing and
-- height, so every headset pose is converted to those five numbers.
ModLog("WH3VR - Gaze of the Gods 0.47.1 campaign script loaded")
local folder="BattlefieldVR/"
local session,last,seen_at,base,last_pose
local pending,retries=nil,0
local second,last_eye=nil,1
local history={}
local sent
local ticks,misses,processed,extra=0,0,0,0
local view,under,levelled
local guest,jumps
local flat={at=0,name=nil,off=0}
local hud={at=0,step=0,part=0,tip_at=0,rects={},text="",spent=0,scans=0,worst=0}
-- A place to fly to after a click on a card or a name, see visit below.
local trip={}
local noted={count=0}
local function report(message)
    ModLog("WH3VR - Gaze of the Gods "..message)
    local f=io.open(folder.."session.log","a")
    if f then f:write("Lua 0.47.1  Campaign | "..message.."\n") f:close() end
end
local function flush()
    if not pending then return end
    local f=io.open(folder.."reply.txt","w")
    if f then
        local written=f:write(pending)
        if f:close() and written then pending,retries=nil,0 return end
    end
    retries=retries+1
    if retries==20 then report("Reply file busy, retrying") end
end
local function reply(id,seq,status,more)
    pending=string.format("BVR1 %d %d %d -1 -1 %d CAMPAIGN%s\n",id,seq,status,seq,more or "")
    flush()
end
local function read_camera()
    local x,y,d,b,h=cm:get_camera_position()
    return {x,y,d,b,h}
end
local function accepted(seen)
    return sent and math.abs(seen[1]-sent.pose[1])+math.abs(seen[2]-sent.pose[2])<.05
end
-- The game counts the camera's height from the ground at the point in view and
-- reports it from the ground below the camera. Neither ground is known to a
-- script, so learn both while looking around: a height at every place that was
-- in view (view), and one at every place the camera stood (under).
local function field() return {cells={},count=0,recent={}} end
local function learn(f,x,y,value)
    if value~=value or math.abs(value)>400 then return end
    if f.count>9000 then f.cells,f.count={},0 end
    local key=math.floor(x)*8192+math.floor(y)
    local c=f.cells[key]
    if c then
        c[1],c[2],c[3]=c[1]+(x-c[1])*.5,c[2]+(y-c[2])*.5,c[3]+(value-c[3])*.5
    else f.cells[key]={x,y,value} f.count=f.count+1 end
    table.insert(f.recent,1,{x,y,value})
    f.recent[7]=nil
end
-- Fit a small tilted plane to what is known nearby. It also reaches a little
-- beyond the known ground, where the view is about to turn.
local function height_at(f,x,y)
    local n,sx,sy,xx,xy,yy,v,vx,vy=0,0,0,0,0,0,0,0,0
    local function use(c,floor)
        local dx,dy=c[1]-x,c[2]-y
        local w=math.exp(-(dx*dx+dy*dy)*.25)+floor
        n,sx,sy=n+w,sx+w*dx,sy+w*dy
        xx,xy,yy=xx+w*dx*dx,xy+w*dx*dy,yy+w*dy*dy
        v,vx,vy=v+w*c[3],vx+w*dx*c[3],vy+w*dy*c[3]
    end
    local cx,cy=math.floor(x),math.floor(y)
    for i=cx-3,cx+3 do
        local row=i*8192
        for j=cy-3,cy+3 do
            local c=f.cells[row+j]
            if c then use(c,0) end
        end
    end
    for _,c in ipairs(f.recent) do use(c,1e-4) end
    if n<=0 then return end
    local mean=v/n
    sx,sy,vx,vy=sx/n,sy/n,vx/n,vy/n
    xx,xy,yy=xx/n-sx*sx+.12,xy/n-sx*sy,yy/n-sy*sy+.12
    vx,vy=vx-sx*mean,vy-sy*mean
    local det=xx*yy-xy*xy
    if det<1e-9 then return mean end
    local a,b=(vx*yy-vy*xy)/det,(vy*xx-vx*xy)/det
    local step=-a*sx-b*sy
    return mean+math.max(-2.5,math.min(2.5,step))
end
local asked_list={}
local function forget()
    view,under,levelled,asked_list=field(),field(),false,{}
end
forget()
-- p: map position with the height in the middle. dir: unit view direction.
local function apply(p,dir,eye,seen,rig)
    if accepted(seen) and not sent.seen then
        sent.seen=seen[5]
        if seen[5]>4.02 then
            learn(view,sent.pose[1],sent.pose[2],seen[5]-sent.pose[5]+(height_at(under,sent.x,sent.z) or 0))
        end
    end
    local down=math.max(.012,-dir[2])
    local across=math.sqrt(dir[1]*dir[1]+dir[3]*dir[3])
    local flat_x,flat_z=dir[1]/math.max(1e-6,across),dir[3]/math.max(1e-6,across)
    local reach=across/down
    -- The camera aims at the ground where the line of sight meets it first.
    -- Walk along it over the known ground, then close in on the place.
    local function miss(r) return r/reach+(height_at(view,p[1]+r*flat_x,p[3]+r*flat_z) or 0)-p[2] end
    local near,far,low,high=0,nil,-1,1
    local limit=math.max(1,(p[2]+8)*reach)
    local stride=math.max(.75,limit/14)
    if view.count>0 then
        local r=stride
        while r<limit+stride do
            local gap=miss(r)
            if gap>=0 then far,high=r,gap break end
            near,low=r,gap
            r=r+stride
        end
    end
    local range=math.max(.5,p[2])*reach
    if far then
        if near==0 then low=miss(0) if low>=0 then low=-.01 end end
        for i=1,5 do
            range=i%2==1 and near+(far-near)*math.min(.95,math.max(.05,-low/math.max(1e-6,high-low))) or (near+far)*.5
            local gap=miss(range)
            if math.abs(gap)<.004 then break end
            if gap<0 then near,low=range,gap else far,high=range,gap end
        end
    end
    range=math.max(.02,range)
    local pose={p[1]+range*flat_x,p[3]+range*flat_z,range,math.atan2(dir[1],dir[3]),range/reach}
    cm:set_camera_position(unpack(pose))
    sent={pose=pose,x=p[1],z=p[3],rig=rig,eye=eye}
    table.insert(asked_list,1,sent)
    asked_list[41]=nil
end
-- The add-on reads the true height of a drawn camera from its image.
local function measured(rig,eye,y)
    if rig<=0 then return end
    for _,c in ipairs(asked_list) do
        if c.rig==rig and c.eye==eye and c.seen then
            if c.measured then return end
            c.measured=true
            local ground=y-c.seen
            if not levelled then
                -- Until now heights counted from the ground below. Carry on
                -- from the same place in the map's own heights.
                levelled=true
                for _,q in pairs(view.cells) do q[3]=q[3]+ground end
                for _,q in ipairs(view.recent) do q[3]=q[3]+ground end
                base.pos[2]=base.pos[2]+ground
                report(string.format("Ground here %.2f, camera at %.2f",ground,y))
            end
            learn(under,c.x,c.z,ground)
            -- The first look at the ground of a new place. Stand above it as
            -- high as above the last one.
            local l=base.landing
            if l and rig>=l.rig then
                base.landing=nil
                if os.clock()<l.till then base.pos[2]=base.pos[2]+ground+l.height-base.now.p[2] end
            end
            return
        end
    end
end
local function remember(rig,eye,p)
    table.insert(history,1,string.format(" %d %d %.5f %.5f %.5f",rig,eye,p[1],p[2],p[3]))
    history[4]=nil
end
local function set_flat(name,now)
    if flat.name~=name then report(name and "Flat screen for "..name or "Map camera resumed") end
    flat.name=name
end
-- The game has a string.find of its own. It knows no patterns, and a third or
-- fourth argument breaks its script engine for good: no error to catch, but no
-- more camera and no more events. Only these two may look into a text.
local function has(text,part) return text:find(part)~=nil end
local function starts(text,with) return text:sub(1,#with)==with end
-- These sit beside the map or need it. Every other panel that the game calls
-- blocking fills the screen, and most of them move the camera themselves.
local beside={units_recruitment=true,mercenary_recruitment=true,agent_options=true,move_options=true,
    character_panel=true,scripted_sequence=true,enemy_vassal_options=true,ally_attacked=true}
local full={popup_pre_battle=true,popup_battle_results=true,settlement_captured=true}
-- Finding a component searches the whole interface, which takes milliseconds.
-- Keep what was found for as long as the game says that it exists.
local known={}
local function lookup(name,now,parent)
    local k=known[name]
    if k then
        if not k.c then
            if now<k.again then return end
        else
            local ok,alive=pcall(function() return k.c:IsValid() end)
            if ok and alive then return k.c end
            if not ok and now<k.again then return k.c end
        end
    end
    local ok,c=pcall(find_uicomponent,parent or core:get_ui_root(),name)
    c=ok and c or nil
    known[name]={c=c,again=now+(c and 2 or 6)}
    return c
end
local function covering(now)
    local running=false
    pcall(function() running=cm:is_any_cutscene_running() end)
    if running then return "cutscene" end
    local open
    pcall(function()
        local ui=cm:get_campaign_ui_manager()
        for name,on in pairs(ui.panels_open or {}) do
            if on and (full[name] or (ui.campaign_ui_panels_blocking_open and
                       ui.campaign_ui_panels_blocking_open[name] and not beside[name])) then
                -- A closing event can go missing. Believe the screen instead.
                if known[name] and not known[name].c then known[name]=nil end
                local panel=lookup(name,now)
                if not panel or panel:Visible(true) then open=name end
            end
        end
    end)
    if open then return open end
    for _,name in ipairs({"esc_menu","popup_pre_battle","campaign_tactical_map"}) do
        local ok,shown=pcall(function()
            local panel=lookup(name,now)
            return panel and panel:Visible(true)
        end)
        if ok and shown then return name end
    end
end
-- Where the interface is, one container per callback. The numbers are the
-- groups that the headset can move. 6 stays where it is.
local parts={{"hud_center_docker",0},{"info_panel_holder",1},{"bl_parent",1},{"faction_buttons_docker",2},{"mission_list",3},
    {"resources_bar_holder",4},{"radar_things",5},{"bar_small_top",5},{"under_menu_bar_list_parent",6}}
local function join(a,b)
    if not a then return {unpack(b)} end
    return {math.min(a[1],b[1]),math.min(a[2],b[2]),math.max(a[3],b[3]),math.max(a[4],b[4])}
end
local function area(b) return (b[3]-b[1])*(b[4]-b[2]) end
-- One box around both would mostly hold the map between them.
local function apart(a,b) return area(join(a,b))>1.35*(area(a)+area(b)) end
-- What a panel covers, and when split is set the same as up to two boxes. The
-- army panel has a thin column of buttons high above it, and one box around
-- all of it would take clicks from half of the map.
local function union_of(panel,w,h,split)
    local all
    local pieces={}
    local budget=split and 80 or 48
    local function visit(c,depth)
        budget=budget-1
        if budget<0 or not c or not c:Visible(true) then return end
        local x,y=c:Position()
        local cw,ch=c:Width(),c:Height()
        -- Containers can span the screen without painting anything.
        local wide=cw>w*.62 and ch>h*.45 or ch>h*.85
        local kids=c.ChildCount and c:ChildCount() or 0
        if not wide and cw>=8 and ch>=8 and x<w and y<h and x+cw>0 and y+ch>0 and (kids==0 or depth>0) then
            local box={x,y,x+cw,y+ch}
            -- What lies inside a box so far cannot make it larger.
            for _,b in ipairs(split and pieces or {all}) do
                if x>=b[1] and y>=b[2] and box[3]<=b[3] and box[4]<=b[4] then return end
            end
            all=join(all,box)
            if split then pieces[#pieces+1]=box end
        end
        if depth<4 then for i=0,math.min(39,kids-1) do visit(UIComponent(c:Find(i)),depth+1) end end
    end
    visit(panel,0)
    if not all then return end
    local function fit(b)
        b={math.max(0,b[1]),math.max(0,b[2]),math.min(w,b[3]),math.min(h,b[4])}
        if b[3]-b[1]>=12 and b[4]-b[2]>=12 then return b end
    end
    local whole=fit(all)
    if not whole then return end
    if not split then return whole end
    -- The one straight cut that leaves the least.
    local least,one,two=area(all)*.7
    for _,edge in ipairs(pieces) do
        for side=1,2 do
            local before,after
            for _,b in ipairs(pieces) do
                if b[side]>=edge[side] then after=join(after,b) else before=join(before,b) end
            end
            if before and after and area(before)+area(after)<least then
                least,one,two=area(before)+area(after),before,after
            end
        end
    end
    one,two=one and fit(one),two and fit(two)
    if not one or not two then return whole,{whole} end
    if area(one)<area(two) then one,two=two,one end
    return whole,{one,two}
end
local function touches(a,b,gap)
    return a[1]<b[3]+gap and a[3]>b[1]-gap and a[2]<b[4]+gap and a[4]>b[2]-gap
end
local function gather(w,h)
    local groups,extra,other={},{},{}
    for _,part in ipairs(parts) do
        local box=hud.rects[part[1]]
        if box then
            if part[2]<6 then groups[part[2]]=join(groups[part[2]],box) else other[#other+1]={unpack(box)} end
        end
    end
    -- The army and settlement panels rise from the bottom centre.
    for _,panel in ipairs(hud.panels or {}) do
        local box=panel.whole
        local middle=(box[1]+box[3])*.5
        local home
        if box[4]>h*.8 and middle>w*.27 and middle<w*.73 then home=0
        else
            for g=1,5 do
                if groups[g] and box[3]-box[1]<w*.4 and touches(box,groups[g],0) then home=g break end
            end
        end
        for _,piece in ipairs(panel.boxes) do
            if not home then other[#other+1]={unpack(piece)}
            elseif groups[home] and apart(groups[home],piece) then extra[#extra+1]={home,piece}
            else groups[home]=join(groups[home],piece) end
        end
    end
    local list={}
    -- The headset has room for eight, and one of them may be a tooltip.
    local used=1+#other
    for g=0,5 do if groups[g] then used=used+1 end end
    while #extra>0 and used+#extra>8 do
        local last=table.remove(extra)
        groups[last[1]]=join(groups[last[1]],last[2])
    end
    for g=0,5 do if groups[g] then list[#list+1]={g,unpack(groups[g])} end end
    for _,e in ipairs(extra) do list[#list+1]={e[1],unpack(e[2])} end
    -- A tooltip belongs to the interface only while it touches it, and then
    -- moves with that panel. One for an army on the map stays with the army.
    for _,tip in ipairs(hud.tips or {}) do
        for g=0,5 do
            if groups[g] and touches(tip,groups[g],24) and #list<8 then list[#list+1]={g,unpack(tip)} break end
        end
    end
    while #other>0 and #other>8-#list do
        if #other==1 then other={} else other[#other-1]=join(other[#other-1],other[#other]) other[#other]=nil end
    end
    for _,box in ipairs(other) do list[#list+1]={6,unpack(box)} end
    return list
end
-- The army panel covers the middle of the game's own screen. The headset shows
-- it elsewhere, but the mouse cannot reach the map behind it. While the laser
-- points there, slide the panel below the screen and bring it back later.
local aside={}
local stuck={}
local function put_back()
    local s=aside
    if not s.name then return end
    aside={}
    hud.at,hud.open=0,nil
    pcall(function()
        if not s.c:IsValid() then return end
        local x,y=s.c:Position()
        -- The game may have laid the panel out again by itself.
        if math.abs(y-s.y-s.down)<3 then s.c:MoveTo(x,s.y) end
    end)
end
local function step_aside(now,u,v)
    if u<1.5 then
        put_back()
        return u,v
    end
    u,v=u-2,v-2
    local w,h=core:get_screen_resolution()
    local ok,msg=pcall(function()
        if not aside.name then
            local mx,my=u*w,v*h
            for i,panel in ipairs(hud.panels or {}) do
                local inside=false
                for _,b in ipairs(panel.boxes) do
                    if mx>=b[1]-8 and mx<b[3]+8 and my>=b[2]-8 and my<b[4]+8 then inside=true end
                end
                local c=inside and not stuck[panel.name] and lookup(panel.name,now)
                if c then
                    local x,y=c:Position()
                    local down=math.floor(h+8-panel.whole[2])
                    aside={name=panel.name,c=c,y=y,down=down,times=1}
                    c:MoveTo(x,y+down)
                    table.remove(hud.panels,i)
                    hud.at=0
                    hud.asides=(hud.asides or 0)+1
                    if hud.asides<=10 then report("Moved aside "..panel.name) end
                    break
                end
            end
        elseif not aside.c:IsValid() then
            aside={}
            hud.at,hud.open=0,nil
        else
            local x,y=aside.c:Position()
            if math.abs(y-aside.y-aside.down)<3 then
                if now-(aside.seen or now)>1 then aside.times=1 aside.seen=now end
                aside.seen=aside.seen or now
            else
                -- Put back by the game. Try again, but do not wrestle with it.
                aside.times=aside.times+1
                if aside.times>12 then
                    stuck[aside.name]=true
                    report("Panel stays in place "..aside.name)
                    put_back()
                else aside.y=y aside.c:MoveTo(x,y+aside.down) end
            end
        end
    end)
    if not ok then
        report("Panel not moved: "..tostring(msg))
        for _,panel in ipairs(hud.panels or {}) do stuck[panel.name]=true end
        put_back()
    end
    return u,v
end
local function scan_hud(now,u,v)
    if not core then return end
    -- A panel that opens or closes is looked at first.
    local open={}
    pcall(function()
        for name,on in pairs(cm:get_campaign_ui_manager().panels_open or {}) do if on then open[#open+1]=name end end
    end)
    table.sort(open)
    local key=table.concat(open,",")
    local fresh=key~=hud.open
    if now<hud.at and not fresh then return end
    hud.at=now+.06
    local w,h=core:get_screen_resolution()
    if fresh or hud.step%4==3 then
        -- Panels beside the map, such as a settlement or an event message.
        hud.open=key
        local found={}
        for _,name in ipairs(open) do
            if #found<4 and name~=aside.name then
                if fresh and known[name] and not known[name].c then known[name]=nil end
                local ok,whole,boxes=pcall(function()
                    local c=lookup(name,now)
                    if c then return union_of(c,w,h,true) end
                end)
                if ok and whole then found[#found+1]={name=name,whole=whole,boxes=boxes} end
            end
        end
        hud.panels=found
        if not fresh then hud.step=hud.step+1 end
    else
        hud.step=hud.step+1
        hud.part=hud.part%#parts+1
        local name=parts[hud.part][1]
        local ok,box=pcall(function()
            local c=lookup(name,now,lookup("hud_campaign",now))
            return c and union_of(c,w,h)
        end)
        hud.rects[name]=ok and box or nil
    end
    -- Only a pointer on the interface can open one of its tooltips.
    local over=false
    local mx,my=u*w,v*h
    for _,b in ipairs(hud.list or {}) do
        if b[1]<6 and mx>=b[2]-8 and mx<b[4]+8 and my>=b[3]-8 and my<b[5]+8 then over=true break end
    end
    if not over then hud.tips=nil
    elseif now>=hud.tip_at then
        hud.tip_at=now+.3
        hud.tips={}
        pcall(function()
            local root=core:get_ui_root()
            for i=0,math.min(127,root:ChildCount()-1) do
                local c=UIComponent(root:Find(i))
                if c and c:Visible(true) and #hud.tips<2 and has(tostring(c:Id()):lower(),"tooltip") then
                    local box=union_of(c,w,h)
                    if box then hud.tips[#hud.tips+1]=box end
                end
            end
        end)
    end
    hud.list=gather(w,h)
    local out={string.format(" HUD %d %d %d",w,h,#hud.list)}
    for _,b in ipairs(hud.list) do out[#out+1]=string.format("%d %d %d %d %d",b[1],b[2],b[3],b[4]-b[2],b[5]-b[3]) end
    hud.text=table.concat(out," ")
    if hud.step>=14 and hud.told~=hud.open and (hud.tells or 0)<40 and not hud.tips and now>(hud.tell_at or 0) then
        hud.told,hud.tells,hud.tell_at=hud.open,(hud.tells or 0)+1,now+1
        report("Interface"..hud.text.." | open "..hud.open)
    end
    local spent=os.clock()-now
    hud.spent,hud.scans,hud.worst=hud.spent+spent,hud.scans+1,math.max(hud.worst,spent)
end
local function release()
    put_back()
    local b=base
    base,session,last,last_pose,second,sent=nil,nil,nil,nil,nil,nil
    history={}
    guest,jumps=nil,nil
    trip={}
    local p=b and b.now and b.now.p
    local below=p and height_at(under,p[1],p[3]) or 0
    forget()
    flat.name=nil
    pending,retries=nil,0
    if not b or not b.now or b.flat then return end
    -- Leave an ordinary view of the same place, at an ordinary angle.
    local yaw=math.atan2(b.now.dir[1],b.now.dir[3])
    local height=math.max(5,math.min(60,p[2]-below))
    local range=height*1.2
    local pose={p[1]+range*math.sin(yaw),p[3]+range*math.cos(yaw),range,yaw,height}
    cm:set_camera_position(unpack(pose))
    report(string.format("Camera returned at %.1f %.1f height %.1f",pose[1],pose[2],height))
end
-- Cards and names. The game moves its own camera to them on a click or a
-- double click, but in VR the headset holds the camera. Find out what was
-- clicked and take the headset there instead.
local lists={radar_things=true,bar_small_top=true,under_menu_bar_list_parent=true,dropdown_units=true,
    dropdown_regions=true,dropdown_factions=true,units_dropdown=true,regions_dropdown=true}
local function id_of(c,kind)
    local ok,value=pcall(function() return c:GetContextObjectId(kind) end)
    if ok and value and value~="" then return tostring(value) end
end
local function go(kind,x,y,name)
    if type(x)~="number" or type(y)~="number" or x~=x or y~=y or x<=0 or y<=0 or x>5000 or y>5000 then return false end
    trip.go={x=x,y=y,name=kind.." "..tostring(name)}
    trip.wait,trip.loose,trip.held=nil,nil,nil
    return true
end
local function go_character(cqi)
    local ok,done=pcall(function()
        local who=cm:get_character_by_cqi(tonumber(cqi))
        return who and not who:is_null_interface() and go("character",who:display_position_x(),who:display_position_y(),cqi)
    end)
    return ok and done==true
end
local function go_region(key)
    local ok,done=pcall(function()
        local region=cm:get_region(key)
        if not region or region:is_null_interface() then return false end
        local town=region:settlement()
        return go("settlement",town:display_position_x(),town:display_position_y(),key)
    end)
    return ok and done==true
end
local function go_context(c)
    local cqi=id_of(c,"CcoCampaignCharacter")
    if cqi and tonumber(cqi) and go_character(cqi) then return true end
    local town=id_of(c,"CcoCampaignSettlement")
    if town and not tonumber(town) and go_region(town) then return true end
end
local function is_zoom(id) return has(id,"zoom") or id=="button_focus" end
-- What lies under a place on the screen, the innermost part first. Later
-- children are painted over earlier ones. A small or empty box can still hold
-- something larger.
local function under_point(c,px,py,name)
    local budget=900
    local function look(q,depth)
        budget=budget-1
        if budget<0 or not q or not q:Visible() then return end
        local x,y=q:Position()
        local w,h=q:Width(),q:Height()
        local inside=px>=x and py>=y and px<x+w and py<y+h
        if not inside and w>=12 and h>=12 then return end
        if depth<14 then
            for i=math.min(400,q:ChildCount())-1,0,-1 do
                local kid=q:Find(i)
                local path=kid and look(UIComponent(kid),depth+1)
                if path then path[#path+1]={c=q,id=tostring(q:Id())} return path end
            end
        end
        if inside then return {{c=q,id=tostring(q:Id())}} end
    end
    local path=look(c,0)
    if path and path[#path].id~=name then path[#path+1]={c=c,id=name} end
    return path
end
-- The parts of the interface with names or cards that stand for a place.
local places={"settlement_panel","units_panel","mission_list","radar_things","bar_small_top","under_menu_bar_list_parent"}
local function resolve(chain,now)
    local inside,path={},{}
    for i,link in ipairs(chain) do
        inside[link.id]=true
        if i<=8 then path[i]=link.id end
    end
    path=table.concat(path," < ")
    if noted.count<60 and path~=noted.path then
        noted.count,noted.path=noted.count+1,path
        report("Clicked "..path)
    end
    local first=chain[1].id
    -- A button on a card or a name does its own work. Leave the view alone.
    local button=(starts(first,"button_") or starts(first,"dev_") or has(first,"skill") or has(first,"lair")) and
        not is_zoom(first) and not starts(first,"button_cycle")
    local zoom=is_zoom(first) or (chain[2] and is_zoom(chain[2].id)) or false
    for i,link in ipairs(chain) do
        local town=link.id:match("^label_settlement:(.+)$")
        if town and not button and go_region(town) then return end
        -- The names in the province panel. Its buildings are only buildings.
        town=zoom and link.id:match("^CcoCampaignSettlement(.+)$")
        if town and go_region(town) then return end
    end
    if button then
        -- The heading of a mission sends the game's own camera.
        if first=="button_header" then trip.loose=now end
        return
    end
    if first=="button_focus" then
        pcall(function()
            local ui=cm:get_campaign_ui_manager()
            local cqi=tonumber(ui.character_selected_cqi or -1)
            if cqi and cqi>=0 then go_character(cqi)
            elseif ui.region_selected and ui.region_selected~="" then go_region(ui.region_selected) end
        end)
        if trip.go then return end
    end
    local list=starts(first,"button_cycle")
    for id in pairs(inside) do if lists[id] then list=true end end
    -- Other zoom buttons know best where they lead.
    if zoom and not list then trip.loose=now return end
    if not list then return end
    -- The frame of the minimap lies over the map in it. The game's own camera
    -- goes to the place.
    if inside.radar_parent then trip.loose=now return end
    for i=1,math.min(8,#chain) do
        if lists[chain[i].id] or chain[i].id=="map" then break end
        if go_context(chain[i].c) then return end
    end
    -- Some cards do not say what they show. The game then selects it.
    local chosen=trip.picked
    if chosen and now-chosen.at<.5 and (chosen.cqi and go_character(chosen.cqi) or chosen.region and go_region(chosen.region)) then return end
    trip.wait=now
    if inside.map or first=="contract_client_flag" then trip.loose=now end
end
-- The headset reports each short click: a number, where, and whether that was
-- on a panel. Listening to the game's own click and selection events instead
-- made it crash as soon as an army on the map was selected, so everything here
-- happens in the camera callback, a moment after the game is done with it.
local function look_up(now)
    local click=trip.click
    if not click or now<click.at then return end
    trip.click=nil
    local w,h=core:get_screen_resolution()
    local px,py=click.x*w,click.y*h
    local function find_now(name,parent)
        if known[name] and not known[name].c then known[name]=nil end
        return lookup(name,now,parent)
    end
    local ok,why=pcall(function()
        if click.panel then
            local hud_root=lookup("hud_campaign",now)
            local open={}
            pcall(function() open=cm:get_campaign_ui_manager().panels_open or {} end)
            for _,name in ipairs(places) do
                local own=name=="settlement_panel" or name=="units_panel"
                if not own or open[name] then
                    local c=find_now(name,not own and hud_root or nil)
                    local path=c and under_point(c,px,py,name)
                    -- An empty part of a container is not a click on it.
                    if path and #path>1 then resolve(path,now) return end
                end
            end
        else
            -- The names of settlements stand on the map.
            local parent=find_now("3d_ui_parent")
            if not parent then return end
            for i=math.min(700,parent:ChildCount())-1,0,-1 do
                local kid=parent:Find(i)
                local c=kid and UIComponent(kid)
                if c and starts(tostring(c:Id()),"label_settlement:") and c:Visible() then
                    local x,y=c:Position()
                    if math.abs(x-px)<500 and math.abs(y-py)<300 then
                        local path=under_point(c,px,py,tostring(c:Id()))
                        if path then resolve(path,now) return end
                    end
                end
            end
        end
    end)
    if not ok and not trip.failed then trip.failed=true report("Click not understood: "..tostring(why)) end
end
-- What is selected, from the notes that the game's own scripts keep.
local function watch_selection(now)
    local ok,cqi,region=pcall(function()
        local ui=cm:get_campaign_ui_manager()
        return ui.character_selected_cqi,ui.region_selected
    end)
    if not ok then return end
    cqi=tonumber(cqi or -1) or -1
    region=region or ""
    local old=trip.selected
    trip.selected={cqi=cqi,region=region}
    if not old or old.cqi==cqi and old.region==region then return end
    if cqi<0 and region=="" then return end
    trip.picked={cqi=cqi>=0 and cqi or nil,region=cqi<0 and region or nil,at=now}
    if trip.wait and now-trip.wait<.7 then
        if cqi>=0 then go_character(cqi) else go_region(region) end
    end
end
-- Stand back from the place at the height above ground that is in use now, so
-- that it lies in the middle of an easy downward look.
local function visit(seq)
    local place,n=trip.go,base.now
    trip.go=nil
    local yaw=math.atan2(n.dir[1],n.dir[3])
    local ground=height_at(under,n.p[1],n.p[3]) or 0
    local height=math.max(8,math.min(28,n.p[2]-ground))
    local reach=height*1.15
    local x,z=place.x-math.sin(yaw)*reach,place.y-math.cos(yaw)*reach
    if math.abs(x-n.p[1])+math.abs(z-n.p[3])<2.5 then return end
    base.pos[1]=base.pos[1]+x-n.p[1]
    base.pos[3]=base.pos[3]+z-n.p[3]
    base.pos[2]=base.pos[2]+height+ground-n.p[2]
    base.landing={rig=seq,height=height,till=os.clock()+2}
    -- The game may be on its way to the same place. Do not follow it as well.
    base.accepted,base.calm=0,os.clock()+1.5
    sent,second,guest,jumps=nil,nil,nil,nil
    report(string.format("Went to %s at %.1f %.1f, height %.1f",place.name,place.x,place.y,height))
end
-- A click which only the game can follow. Let go of the camera for a moment
-- and see whether it starts to move.
local function let_go(seen,now)
    if not trip.loose then return false end
    -- Our own last command still has to arrive.
    trip.held=(trip.held or 0)+1
    if trip.held<3 then trip.from=seen end
    local f=trip.from
    if math.abs(seen[1]-f[1])+math.abs(seen[2]-f[2])>.05 then
        trip.loose,trip.held,trip.wait=nil,nil,nil
        guest={since=now,pose=seen,still=0}
        return true
    end
    if now-trip.loose>.3 then trip.loose,trip.held=nil,nil return false end
    return true
end
-- The game moved its own camera, for example to a place clicked on the map or
-- in a message. Let it finish, then stand above the place it went to.
local function follow_game(seen,now)
    if guest then
        local g=guest
        local moved=math.abs(seen[1]-g.pose[1])+math.abs(seen[2]-g.pose[2])
        g.pose,g.still=seen,moved<.02 and g.still+1 or 0
        if g.still<4 and now-g.since<3 then return true end
        guest=nil
        local n=base.now
        local yaw=math.atan2(n.dir[1],n.dir[3])
        local height=math.max(5,n.p[2]-(height_at(under,n.p[1],n.p[3]) or 0))
        local reach=height*1.15
        base.pos[1]=base.pos[1]+seen[1]-math.sin(yaw)*reach-n.p[1]
        base.pos[3]=base.pos[3]+seen[2]-math.cos(yaw)*reach-n.p[3]
        sent,second=nil,nil
        report(string.format("Followed the game to %.1f %.1f",seen[1],seen[2]))
        return false
    end
    -- Only judge once the game has accepted a few of our own positions.
    if accepted(seen) then base.accepted=(base.accepted or 0)+1 end
    if (base.accepted or 0)<6 or not sent or now<(base.deaf or 0) or now<(base.calm or 0) then return false end
    local p=sent.pose
    local away=math.abs(seen[1]-p[1])+math.abs(seen[2]-p[2])
    if away<8 then return false end
    -- At the edge of the map the game only shortens the view.
    local dx,dz=seen[1]-sent.x,seen[2]-sent.z
    local mx,mz=p[1]-sent.x,p[2]-sent.z
    local along=(dx*mx+dz*mz)/math.max(.0001,mx*mx+mz*mz)
    local side=math.abs(dx*mz-dz*mx)/math.sqrt(math.max(.0001,mx*mx+mz*mz))
    if along>0 and along<1 and side<3 then
        if not base.edge then
            base.edge=true
            report(string.format("View shortened by the game | asked %.1f %.1f | seen %.1f %.1f",p[1],p[2],seen[1],seen[2]))
        end
        return false
    end
    jumps=jumps or {}
    if #jumps>=3 and now-jumps[#jumps-2]<4 then
        -- Another faction's turn, for example. Ask again a little later.
        base.deaf=now+20
        jumps=nil
        report("Game camera moves ignored for a while")
        return false
    end
    jumps[#jumps+1]=now
    guest={since=now,pose=seen,still=0}
    return true
end
local function draw(p,dir,rig,eye,seen)
    apply(p,dir,eye,seen,rig)
    base.now={p=p,dir=dir}
    if rig then last_eye=eye remember(rig,eye,p) end
end
local function parse(line)
    if not line or #line>511 or line:sub(1,5)~="BVR1 " then return end
    local a={}
    for token in line:sub(6):gmatch("%S+") do
        local n=tonumber(token)
        if not n or n~=n or math.abs(n)>2147483647 then return end
        a[#a+1]=n
    end
    if #a<12 or a[2]~=a[#a] then return end
    return a
end
local function tick()
    local now=os.clock()
    if base and now-seen_at>1 then release() report("Headset link closed") end
    flush()
    ticks=ticks+1
    local f=io.open(folder.."pose.txt","r")
    if not f then misses=misses+1 return end
    local line=f:read("*l")
    f:close()
    if line and line==last_pose then
        -- No newer head position yet. Draw the other eye of the last one.
        local mate=second
        if mate and base and not guest and now-mate.time<.09 then
            second=nil
            draw(mate.p,mate.dir,mate.rig,mate.eye,read_camera())
            extra=extra+1
        end
        return
    end
    local a=parse(line)
    if not a then return end
    local id,seq,mode=a[1],a[2],a[3]
    if mode==0 then
        if id==session then release() report("Camera released") end
        return
    end
    if mode==1 then
        if id~=session then
            release()
            session,last,seen_at=id,seq,now
            ticks,misses,processed,extra=0,0,0,0
            stuck={}
            last_pose=line
            reply(id,seq,1)
            report("Camera handshake acknowledged")
        end
        return
    end
    if session~=id or seq<=last then return end
    if mode==3 or mode==4 or mode==5 then
        last,seen_at,last_pose=seq,now,line
        reply(id,seq,mode)
        return
    end
    if mode~=2 then return end
    local n=#a
    local tag=a[n-1]
    local stereo,map
    if tag>=13 and tag<=15 and n>=21 then
        local u,v,w,epoch=a[n-5],a[n-4],a[n-3],a[n-2]
        local len=u*u+v*v+w*w
        if len<.0004 or len>144 or epoch<1 or epoch>seq then return end
        stereo={u*.5,v*.5,w*.5,epoch=epoch,clock=tag>=14,free=tag==15}
        map=a[n-6]==1
    else map=n>=15 and a[n-2]==1 end
    local x,y,z,fx,fy,fz=a[4],a[5],a[6],a[7],a[8],a[9]
    if math.abs(x)>5000 or math.abs(y)>5000 or math.abs(z)>5000 or
       math.abs(fx*fx+fy*fy+fz*fz-1)>.01 then return end
    last,seen_at,last_pose=seq,now,line
    if now>=flat.at then
        flat.at=now+.1
        local name=covering(now)
        if name then flat.off=now+.25 set_flat(name,now)
        elseif now>=flat.off then set_flat(nil,now) end
    end
    if flat.name or map then
        -- The game has its own use for the camera now. Do not touch it.
        put_back()
        if base then base.flat=true end
        second,sent,guest=nil,nil,nil
        history,trip={},{serial=a[12]}
        reply(id,seq,2,flat.name and " FLAT" or "")
        return
    end
    -- Rig, eye and height of an image that has been drawn since.
    if base and n==50 and a[24]%1==0 and a[24]<=seq and (a[25]==0 or a[25]==1) and math.abs(a[26])<2000 then
        measured(a[24],a[25],a[26])
    end
    local seen=read_camera()
    if not base then
        local height=math.max(5,math.min(45,seen[5]))
        base={pos={seen[1]-seen[3]*math.sin(seen[4]),height,seen[2]-seen[3]*math.cos(seen[4])},
              x=math.sin(seen[4]),z=math.cos(seen[4])}
        report(string.format("Camera taken at %.2f %.2f height %.2f bearing %.3f",base.pos[1],base.pos[3],seen[5],seen[4]))
    end
    if base.flat then base.flat,base.accepted=nil,0 end
    if n>=23 and a[12]~=trip.serial then
        -- The first number only shows where the headset is counting.
        if trip.serial and a[13]>=0 and a[13]<1 and a[14]>=0 and a[14]<1 then
            trip.click={x=a[13],y=a[14],panel=a[22]==1,at=now+(a[22]==1 and 0 or .1)}
        end
        trip.serial=a[12]
    end
    watch_selection(now)
    look_up(now)
    local u,v=-1,-1
    if n>=16 then u,v=step_aside(now,a[15],a[16]) end
    scan_hud(os.clock(),u,v)
    local function orient(right,up,forward)
        return {right*base.z+forward*base.x,up,-right*base.x+forward*base.z}
    end
    if trip.go and base.now then visit(seq) end
    if base.now and trip.loose and not guest and let_go(seen,now) and not guest then
        second,sent=nil,nil
        reply(id,seq,2)
        return
    end
    if base.now and follow_game(seen,now) then
        reply(id,seq,2," FLAT")
        return
    end
    local p,dir=orient(x,y,z),orient(fx,fy,fz)
    for i=1,3 do p[i]=p[i]+base.pos[i] end
    -- Hold both eyes above the floor that the game would enforce for each.
    local floor=(height_at(under,p[1],p[3]) or 0)+4.2
    p[2]=math.max(p[2],floor)
    local rig,eye=seq,0
    if stereo then
        local mate=second
        second=nil
        eye=1-last_eye
        if stereo.clock and not stereo.free and mate and mate.epoch==stereo.epoch and now-mate.time<.09 then
            p,dir,rig,eye=mate.p,mate.dir,mate.rig,mate.eye
        else
            local half=orient(unpack(stereo))
            local sign=eye==0 and 1 or -1
            local other={}
            for i=1,3 do other[i],p[i]=p[i]+half[i]*sign,p[i]-half[i]*sign end
            second={p=other,dir=dir,rig=seq,eye=1-eye,time=now,epoch=stereo.epoch}
        end
    else second=nil end
    local more=""
    if stereo then
        more=string.format(" RIG %d %d",rig,eye)
        for i,name in ipairs({" PRIOR"," OLDER"," OLDEST"}) do if history[i] then more=more..name..history[i] end end
    end
    -- The camera as the game reports it, from before this command.
    local look=sent and math.sqrt(sent.pose[3]^2+sent.pose[5]^2) or 0
    local ox,oy,oz=0,0,1
    if sent and look>0 then ox,oy,oz=math.sin(seen[4])*sent.pose[3]/look,-sent.pose[5]/look,math.cos(seen[4])*sent.pose[3]/look end
    draw(p,dir,stereo and rig,eye,seen)
    processed=processed+1
    local motion=string.format(" V %.7f %.7f %.7f 1 Q %d F %.7f %.7f TICKS %d %d EXTRA %d EYE %.5f %.5f %.5f",
        ox,oy,oz,processed,base.x,base.z,ticks,misses,extra,p[1],p[2],p[3])
    motion=motion..string.format(" CAMP %.4f %.4f",base.pos[2],floor)
    reply(id,seq,2,motion..more..hud.text)
    -- A little evidence for tuning, not a line per frame.
    if processed==30 or processed%2000==0 then
        report(string.format("Pose %d | map %.3f %.3f height %.3f | asked %.3f %.3f %.3f %.4f %.3f | before %.3f %.3f %.3f %.4f %.3f | ground in view %.3f, below %.3f | learned %d %d | interface scan %.2f ms, longest %.0f | %.0f calls",
            processed,p[1],p[3],p[2],sent.pose[1],sent.pose[2],sent.pose[3],sent.pose[4],sent.pose[5],
            seen[1],seen[2],seen[3],seen[4],seen[5],
            height_at(view,sent.pose[1],sent.pose[2]) or 0,height_at(under,p[1],p[3]) or 0,view.count,under.count,
            hud.spent*1000/math.max(1,hud.scans),hud.worst*1000,ticks))
        hud.spent,hud.scans,hud.worst=0,0,0
    end
end
function battlefield_vr_campaign()
    if cm:is_multiplayer() then report("Disabled in multiplayer") return end
    cm:repeat_real_callback(function()
        local ok,msg=pcall(tick)
        if not ok then
            pcall(release)
            pcall(report,"Camera stopped: "..tostring(msg))
        end
    end,1,"battlefield_vr_campaign_pose")
    report("Single-player camera ready")
end
