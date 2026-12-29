-- Loaded by WH3 only in battle. The link carries numeric camera data only.
ModLog("WH3VR - Gaze of the Gods 0.47.1 battle script loaded")
if not bm then ModLog("WH3VR - Gaze of the Gods missing battle manager") return end
if bm:is_multiplayer() then ModLog("WH3VR - Gaze of the Gods disabled in multiplayer") return end
local folder = "BattlefieldVR/"
local session, last, seen, base, previous
local second_eye,prior_eye,older_eye,oldest_eye
local queued_pose,extra_eyes=nil,0
local last_eye=1
local function clear_eyes()
    second_eye,prior_eye,older_eye,oldest_eye,queued_pose=nil,nil,nil,nil,nil
end
local focus,action_id=nil,0
local follow,follow_reply=nil,""
local unit_was,kind_was=false,0
local tap_id,tap_serial
local desk={serial=0}
local pending, retries = nil, 0
local started = false
local hud, floor_state = {}, nil
local tactical=false
local processed,ticks,misses,last_pose=0,0,0,nil
local revision,click_result=0,""
local ground_range,next_sample="",0
-- What the game's interface shows, sampled a few times a second.
local screen={menu="",menu_at=0,ui="",choice=nil,groups="",groups_at=0,read=0,seen=nil}
local function report(message)
    ModLog("WH3VR - Gaze of the Gods "..message)
    local f = io.open(folder.."session.log","a")
    if f then
        f:write("Lua 0.47.1  "..message.."\n")
        f:close()
    end
end
local function flush()
    if not pending then return end
    local f = io.open(folder.."reply.txt","w")
    if f then
        local written=f:write(pending)
        local closed=f:close()
        if written and closed then
            pending,retries=nil,0
            return
        end
    end
    retries=retries+1
    if retries==20 then report("Reply file busy, retrying") end
end
local function reply(id, seq, status, error_m, dot, motion)
    pending=string.format("BVR1 %d %d %d %.6f %.6f %d%s\n",
            id, seq, status, error_m or -1, dot or -1, seq,
            status==2 and ((hud.spells or "")..(hud.radar or "")..(hud.abilities or "")..(hud.info or "")..(hud.tip or "")..click_result..screen.menu..screen.ui..screen.groups..follow_reply..ground_range..(hud.cards or "")..(hud.tools or "")..(motion or "")) or "")
    flush()
end

local function vec(a)
    return {a:get_x(), a:get_y(), a:get_z()}
end
local function delta(a,b)
    local x,y,z = a[1]-b[1],a[2]-b[2],a[3]-b[3]
    local d = math.sqrt(x*x+y*y+z*z)
    if d < 0.00001 then return {0,0,0},0 end
    return {x/d,y/d,z/d},d
end
-- Only suppress normal camera movement, leaving unit clicks and drag orders alone.
local controls={"KEYS_CONTEXT_CAMERA","MOUSE_ZOOM_CAMERA","MOUSE_HEIGHT_UP_DOWN","EDGE_ALL_FUNCTIONS",
                "KEYS_HEIGHT_UP_DOWN","KEYS_FORWARD_BACKWARDS","KEYS_STRAFE_LEFT_RIGHT","KEYS_PAN_LEFT_RIGHT"}
local function set_controls(enabled)
    local cam=bm:camera()
    for _,name in ipairs(controls) do
        local ok=pcall(function() cam:enable_functionality(name,enabled,true) end)
        if not ok then ModLog("WH3VR - Gaze of the Gods camera control unavailable "..name) end
    end
end
local function component(name)
    return find_uicomponent(core:get_ui_root(),"hud_battle",name)
end
-- Only resize on a change. Always use the original logical dimensions so
-- repeated edits and the periodic docking refresh cannot compound scaling.
local function resize_panel(panel,width,height,children)
    local function apply() panel:Resize(width,height,children==true) end
    local ok=pcall(apply)
    if ok and panel:Width()==width and panel:Height()==height then return true end
    -- Some fixed components need a temporary override to honour Resize.
    local x=panel:Width()~=width and pcall(function() panel:SetCanResizeWidth(true) end)
    local y=panel:Height()~=height and pcall(function() panel:SetCanResizeHeight(true) end)
    ok=pcall(apply)
    if x then pcall(function() panel:SetCanResizeWidth(false) end) end
    if y then pcall(function() panel:SetCanResizeHeight(false) end) end
    return ok and math.abs(panel:Width()-width)<=1 and math.abs(panel:Height()-height)<=1
end
-- Snapshot each branch before changing its parent. Several WH3 panels use
-- fixed frames, independently docked buttons and an empty anchor for a list.
-- Retain only numbers/strings across ticks. Units can disappear at any time.
local function scaled(v,r) return math.floor(v*r+.5) end
-- The game rewrites some sizes itself, such as health and stat bars. Accept a
-- new full-size value and scale it. Return nil for one already in scale.
local function full_size(base,key,current,r)
    local set=base["set_"..key]
    local was=base[key]
    -- Resizing a parent can stretch its children. That is not a new value.
    if base.strict or not set or base.ratio~=r or current==set or math.abs(current-was)<=1 then return was end
    if (r<1 and current>set) or (r>1 and current<set) then
        base[key]=current
        return current
    end
end
local function fit_size(node,base,r,children)
    local cw,ch=node:Width(),node:Height()
    local w,h=full_size(base,"w",cw,r),full_size(base,"h",ch,r)
    w=w and math.max(1,scaled(w,r)) or cw
    h=h and math.max(1,scaled(h,r)) or ch
    if base.w>0 and base.h>0 and (cw~=w or ch~=h) then resize_panel(node,w,h,children==true) end
    base.set_w,base.set_h,base.ratio=node:Width(),node:Height(),r
end
local function images(node,base)
    local state=node:CurrentState()
    if not base.states[state] then
        local list={}
        for i=0,math.min(31,node:NumCurrentStateImages()-1) do
            local w,h=node:GetCurrentStateImageDimensions(i)
            if w>0 and h>0 then
                local x,y=node:GetCurrentStateImageDockOffset(i)
                list[i]={w=w,h=h,x=x,y=y}
            end
        end
        base.states[state]=list
    end
    return base.states[state]
end
local function fit_image(node,i,img,r)
    local w,h=node:GetCurrentStateImageDimensions(i)
    local nw,nh=math.max(1,scaled(img.w,r)),math.max(1,scaled(img.h,r))
    if w~=nw or h~=nh then
        local fixedW=not node:CanResizeCurrentStateImageWidth(i)
        local fixedH=not node:CanResizeCurrentStateImageHeight(i)
        if fixedW then node:SetCanResizeCurrentStateImageWidth(i,true) end
        if fixedH then node:SetCanResizeCurrentStateImageHeight(i,true) end
        pcall(function() node:ResizeCurrentStateImage(i,nw,nh) end)
        if fixedW then node:SetCanResizeCurrentStateImageWidth(i,false) end
        if fixedH then node:SetCanResizeCurrentStateImageHeight(i,false) end
    end
    local x,y=node:GetCurrentStateImageDockOffset(i)
    local tx,ty=scaled(img.x,r),scaled(img.y,r)
    if x~=tx or y~=ty then node:SetCurrentStateImageDockOffset(i,tx,ty) end
end
local function shift(node,dx,dy)
    if dx==0 and dy==0 then return end
    local x,y=node:GetDockOffset()
    local ox,oy=node:Position()
    node:SetDockOffset(x+dx,y+dy)
    local nx,ny=node:Position()
    -- Undocked order buttons ignore dock offsets.
    if (nx~=ox+dx or ny~=oy+dy) and node.MoveTo then
        node:SetDockOffset(x,y)
        local movable=node:IsMoveable()
        if not movable then node:SetMoveable(true) end
        pcall(function() node:MoveTo(ox+dx,oy+dy) end)
        if not movable then node:SetMoveable(false) end
    end
end
local function snapshot(panel,data)
    local list,cache={},{}
    data.art=data.art or {}
    local function visit(node,parent,depth)
        if not node or #list>=320 then return end
        local id=parent and tostring(node:Id()):lower() or ""
        if id=="tooltip" or id=="invalid_target_docker" then return end
        local key=parent and tostring(node:Address()) or "root"
        local base=data.nodes and data.nodes[key]
        if not base or base.id~=id then
            local x,y=node:Position()
            local ax,ay=0,0
            if parent then ax,ay=parent.node:Position() end
            local dx,dy=node:GetDockOffset()
            base={id=id,w=node:Width(),h=node:Height(),x=x-ax,y=y-ay,dx=dx,dy=dy}
        end
        -- Pictures of other states can still be scaled when a node is measured
        -- again. Keep their full sizes for as long as the node exists.
        local art=data.art[key]
        if not art or art.id~=id then art={id=id,states={}};data.art[key]=art end
        base.states,base.strict=art.states,data.strict
        cache[key]=base
        local entry={node=node,parent=parent,base=base}
        list[#list+1]=entry
        if node.NumCurrentStateImages then
            local ok,art=pcall(images,node,base)
            if ok then entry.art=art end
        end
        -- Stats keep their rows in a deep list.
        if depth>=(data.name=="info_panel_parent" and 12 or 7) or not node.ChildCount then return end
        for i=0,math.min(99,node:ChildCount()-1) do
            local child=UIComponent(node:Find(i))
            if child and child.Address and (child:Visible(true) or
                (data.nodes and data.nodes[tostring(child:Address())])) then
                pcall(visit,child,entry,depth+1)
            end
        end
    end
    visit(panel,nil,0)
    data.nodes=cache
    return list
end
local function fit_child(e,r)
    local base,node=e.base,e.node
    if e.parent then
        fit_size(node,base,r)
        local x,y=node:Position()
        local px,py=e.parent.node:Position()
        -- A list places its own rows whenever the selected unit changes.
        if not base.strict and e.parent.base.id:find("list") and base.set_x and
           (x-px~=base.set_x or y-py~=base.set_y) and r~=1 then
            base.x,base.y=x-px,y-py
            base.dx,base.dy=node:GetDockOffset()
        end
        if r==1 then
            node:SetDockOffset(base.dx,base.dy)
            x,y=node:Position()
        end
        shift(node,px+scaled(base.x,r)-x,py+scaled(base.y,r)-y)
        x,y=node:Position()
        base.set_x,base.set_y=x-px,y-py
        base.set_dx,base.set_dy=node:GetDockOffset()
    end
    for i,img in pairs(e.art or {}) do pcall(fit_image,node,i,img,r) end
end
-- The game places spells and army abilities itself, also while the wheel is
-- resized. Measuring those at another size put them beside the ring. Return
-- the panel to the game's own layout first, without undoing what it moved.
local function native_layout(panel,data)
    local list={}
    for _,e in ipairs(snapshot(panel,data)) do
        local base,node=e.base,e.node
        if e.parent and base.set_x then
            local x,y=node:Position()
            local px,py=e.parent.node:Position()
            local dx,dy=node:GetDockOffset()
            e.offset=dx~=base.set_dx or dy~=base.set_dy
            e.moved=e.offset or math.abs(x-px-base.set_x)>1 or math.abs(y-py-base.set_y)>1
            -- MoveTo leaves the dock offset at the game's own value.
            e.free=base.set_dx==base.dx and base.set_dy==base.dy and
                (math.abs(base.set_x-base.x)>1 or math.abs(base.set_y-base.y)>1)
            list[#list+1]=e
        end
    end
    if panel:Width()~=data.w or panel:Height()~=data.h then resize_panel(panel,data.w,data.h,false) end
    for _,e in ipairs(list) do
        pcall(function()
            local base,node=e.base,e.node
            if base.w>0 and base.h>0 and (node:Width()~=base.w or node:Height()~=base.h) then
                resize_panel(node,base.w,base.h,false)
            end
            if not e.offset then node:SetDockOffset(base.dx,base.dy) end
            if e.free and not e.moved then
                local x,y=node:Position()
                local px,py=e.parent.node:Position()
                shift(node,px+base.x-x,py+base.y-y)
            end
        end)
    end
    for _,e in ipairs(list) do
        for i,img in pairs(e.art or {}) do pcall(fit_image,e.node,i,img,1) end
    end
    data.nodes=nil
end
-- True when the game added, moved or rearranged a button since the last fit.
local function rearranged(list)
    for _,e in ipairs(list) do
        local base,node=e.base,e.node
        if e.parent then
            if not base.set_x then return true end
            local x,y=node:Position()
            local px,py=e.parent.node:Position()
            local dx,dy=node:GetDockOffset()
            if dx~=base.set_dx or dy~=base.set_dy or
               math.abs(x-px-base.set_x)>1 or math.abs(y-py-base.set_y)>1 then return true end
        end
    end
end
local function fit_tree(panel,data,r)
    local list
    if data.strict and data.nodes then
        list=snapshot(panel,data)
        if data.ratio~=r or rearranged(list) then native_layout(panel,data);list=nil end
    end
    list=list or snapshot(panel,data)
    local w,h=scaled(data.w,r),scaled(data.h,r)
    if w>0 and h>0 and (panel:Width()~=w or panel:Height()~=h) then
        resize_panel(panel,w,h,#list==1)
    end
    local limited=0
    if not data.strict or r~=1 then
        for _,e in ipairs(list) do
            if not pcall(fit_child,e,r) then limited=limited+1 end
        end
    end
    if data.ratio~=r or data.limited~=limited then
        report("HUD tree "..data.name.." parts "..#list.." scale "..scaled(100,r).." errors "..limited)
        data.limited=limited
    end
    data.ratio=r
    data.resized=r~=1
    if r==1 then data.nodes=nil end
end
local function restore_hud()
    for name,data in pairs(hud.panels or {}) do
        pcall(function()
            local panel=component(name)
            if panel and panel:Address()==data.id then
                if data.resized then pcall(fit_tree,panel,data,1) end
                panel:SetDockOffset(data.x,data.y)
            end
        end)
    end
    if hud.alpha and hud.alpha~=hud.opacity then
        pcall(function()
            local bar=component("battle_orders")
            if bar and hud.panels.battle_orders and bar:Address()==hud.panels.battle_orders.id then
                bar:PropagateOpacity(hud.opacity or 255)
            end
        end)
    end
    hud={}
end
-- The lowest visible picture of a panel. Its box can hold a large empty area.
local function lowest(panel)
    local bottom
    local function visit(node,depth)
        if depth>6 or not node.ChildCount then return end
        for i=0,math.min(47,node:ChildCount()-1) do
            local c=UIComponent(node:Find(i))
            if c and c:Visible(true) and c:Id()~="tooltip" then
                local _,y=c:Position()
                if c.NumCurrentStateImages and c:NumCurrentStateImages()>0 and c:Width()>4 and c:Height()>4 then
                    bottom=math.max(bottom or 0,y+c:Height())
                end
                visit(c,depth+1)
            end
        end
    end
    visit(panel,0)
    return bottom
end
local function place(name,dx,dy,scale,w,h,refresh,wheel)
    local panel=component(name)
    if not panel then return end
    local data=hud.panels[name]
    if not data or data.id~=panel:Address() then
        local x,y=panel:GetDockOffset()
        local left,top=panel:Position()
        data={name=name,id=panel:Address(),x=x,y=y,w=panel:Width(),h=panel:Height(),left=left,top=top,
            strict=name=="winds_of_magic" or name=="army_ability_container" or name=="porthole_parent"}
        hud.panels[name]=data
        if name=="battle_orders" then hud.opacity=panel:Opacity();hud.alpha=nil end
        report("HUD "..name.." shift "..dx..","..dy)
    end
    local army=name=="army_ability_container"
    local ratio=1
    -- Unit cards draw their own layers and cannot be resized cleanly. The bar
    -- only moves. The game's UI scale setting changes its size.
    if scale and name~="battle_orders" and panel:Visible(true) then
        if not data.resized then data.w,data.h=panel:Width(),panel:Height() end
        ratio=math.min(scale*.01,w/math.max(1,data.w),(h-math.ceil(.047*h))/math.max(1,data.h))
        -- A drag changes only the root offset. Don't traverse the whole
        -- hierarchy on every pointer sample while moving any one panel.
        if (ratio~=1 or data.resized) and (refresh or data.ratio~=ratio) then
            data.resized=true
            local ok,err=pcall(fit_tree,panel,data,ratio)
            if not ok and not data.warned then
                report("HUD layout limited "..name.." "..tostring(err))
                data.warned=true
            end
        end
    end
    local x,y=panel:GetDockOffset()
    local tx,ty=data.x+dx,data.y+dy
    if army and wheel and wheel.left then
        -- Keep the slots at their own place beside the wheel, in proportion.
        -- Close the empty space above the wheel by a fixed amount, measured
        -- once. A measurement on each resize made them jump.
        local ring=component("winds_of_magic")
        local shown=ring and ring:Visible(true)
        if scale and not shown and data.key==hud.wheelKey and data.tx then
            -- The wheel hides without a caster. The slots stay where they are.
            tx,ty=data.tx,data.ty
        elseif scale and ring then
            local bx,by=panel:Position()
            local rx,ry=ring:Position()
            if shown and not data.drop and panel:Visible(true) then
                local ok,low=pcall(lowest,panel)
                if ok and low then
                    local gap=wheel.top-data.top-(low-by)/ratio-h*.006
                    data.drop=math.max(0,math.min(gap,h*.2))
                    report("HUD army slots gap "..math.floor(gap+.5))
                end
            end
            tx=x+rx+scaled(data.left-wheel.left,ratio)-bx
            ty=y+ry+scaled(data.top-wheel.top+(data.drop or 0),ratio)-by
            data.key=shown and hud.wheelKey or nil
            data.tx,data.ty=tx,ty
        end
    end
    if scale and not army and panel:Visible(true) then
        -- Predict the new dock location from the current one. Do not first
        -- move out of bounds every frame when a user drags up to an edge.
        local bx,by=panel:Position()
        local left,top=bx+tx-x,by+ty-y
        tx=tx+math.max(0,math.min(left,w-panel:Width()))-left
        ty=ty+math.max(math.ceil(h*.047),math.min(top,h-panel:Height()))-top
    end
    if x~=tx or y~=ty then panel:SetDockOffset(tx,ty) end
    return panel,tx-data.x,ty-data.y
end
-- Resizing battle_orders can leave the card row, wings and stance
-- buttons outside their parent. Preserve B for the editor and measure a
-- separate union for the flat composite without including floating tooltips.
local function bar_surface(bar,w,h,x,y,width,height)
    local l,t,r,b=x,y,x+width,y+height
    local function include(child)
        if not child or not child:Visible(true) or not child.Position then return end
        local cx,cy=child:Position()
        local cw,ch=child:Width(),child:Height()
        if cw<=0 or ch<=0 or ch>h*.4 or cy>y+height+h*.09 or cy+ch<y-h*.10 then return end
        l,t,r,b=math.min(l,cx),math.min(t,cy),math.max(r,cx+cw),math.max(b,cy+ch)
    end
    local pane=find_uicomponent(bar,"battle_orders_pane")
    if pane then
        for _,name in ipairs({"bottom_bar","orders_parent","sa_dial"}) do
            local part=find_uicomponent(pane,name)
            include(part)
            if part and part:Visible(true) and part.ChildCount then
                for i=0,math.min(39,part:ChildCount()-1) do include(UIComponent(part:Find(i))) end
            end
        end
    end
    local row=find_uicomponent(core:get_ui_root(),"battle_orders","cards_panel","review_DY")
    if row then
        include(row)
        for i=0,math.min(79,row:ChildCount()-1) do include(UIComponent(row:Find(i))) end
    end
    for i=0,math.min(31,bar:ChildCount()-1) do include(UIComponent(bar:Find(i))) end
    local top=math.max(0,t)
    local margin=math.floor(h*.012)
    l,t=math.max(0,l-margin),math.max(0,t-margin)
    r,b=math.min(w,r+margin),math.min(h,b+margin)
    if r-l>=32 and b-t>=10 and b-t<=h*.55 then
        return string.format(" BAR %d %d %d %d %d %d",w,h,l,t,r-l,b-t),top
    end
end
-- Measure visible descendants after layout. Some stats templates grow
-- around text even when the dock itself has accepted the requested size.
local function footprint(panel,key,w,h)
    local x,y=panel:Position()
    local l,t,r,b=x,y,x+panel:Width(),y+panel:Height()
    local count=0
    local function visit(parent,depth)
        if depth==0 or not parent.ChildCount then return end
        for i=0,math.min(47,parent:ChildCount()-1) do
            if count>=96 then return end
            local c=UIComponent(parent:Find(i))
            if c and c:Visible(true) and c:Id()~="tooltip" then
                count=count+1
                local cx,cy=c:Position()
                local cw,ch=c:Width(),c:Height()
                if cw>=0 and ch>=0 and cw<w*.45 and ch<h*.9 and
                    math.abs(cx-x)<w*.36 and math.abs(cy-y)<h*.8 then
                    if cw>0 and ch>0 then
                        l,t,r,b=math.min(l,cx),math.min(t,cy),math.max(r,cx+cw),math.max(b,cy+ch)
                    end
                    visit(c,depth-1)
                end
            end
        end
    end
    visit(panel,key=="D" and 4 or 3)
    if key=="A" and count==0 then return "" end
    l,t,r,b=math.max(0,l),math.max(0,t),math.min(w,r),math.min(h,b)
    if r<=l or b<=t then return "" end
    return string.format(" %s %d %d %d %d %d %d",key,w,h,l,t,r-l,b-t)
end
-- Where the spells and abilities sit. The game rearranges them as soon as
-- another unit is selected. Notice that without a full layout pass.
local function slot_key()
    local out={}
    for name,holder in pairs({winds_of_magic="spell_parent",porthole_parent="ability_parent"}) do
        pcall(function()
            local wheel=component(name)
            if not wheel or not wheel:Visible(true) then return end
            local parent=find_uicomponent(wheel,holder)
            if not parent or not parent.ChildCount then return end
            local x,y=wheel:Position()
            for i=0,math.min(11,parent:ChildCount()-1) do
                local slot=UIComponent(parent:Find(i))
                if slot and slot:Visible(true) then
                    local sx,sy=slot:Position()
                    out[#out+1]=table.concat({holder,i,sx-x,sy-y,slot:Width(),slot.ChildCount and slot:ChildCount() or 0},",")
                end
            end
        end)
    end
    table.sort(out)
    return table.concat(out,";")
end
local function update_hud(a,now,dx,dy,layout)
    if a[19]<0 then
        if hud.panels then restore_hud() end
        return
    end
    if not core or hud.failed or a[19]<=0 then return end
    local overview=a[17]==1
    local changed=overview~=hud.overview or hud.dx~=dx or hud.dy~=dy
    if layout then
        for i=1,#layout do
            if not hud.layout or hud.layout[i]~=layout[i] then changed=true break end
        end
    elseif hud.layout then changed=true end
    hud.dx,hud.dy,hud.layout=dx,dy,layout
    if not changed and now<(hud.next or 0) and a[12]==action_id then return end
    hud.next=now+.05
    hud.overview=overview
    local w,h=core:get_screen_resolution()
    local mx,my=a[15]*w,a[16]*h
    local lift=math.floor(math.min(18,math.max(0,a[18]))*h*.01+.5)
    local inset=math.floor(math.min(.34,math.max(0,a[19]*.001))*w+.5)
    local function px(v) return math.floor(w*v*.001+.5) end
    local function py(v) return math.floor(h*v*.001+.5) end
    local refresh=not hud.panels or now>=(hud.refresh or 0) or hud.inset~=inset or
        (layout and hud.slots and slot_key()~=hud.slots)
    if refresh or changed then
        hud.panels=hud.panels or {}
        if refresh then hud.refresh=now+(layout and .25 or 1) end
        hud.inset=inset
        local bar=place("battle_orders",px(dx),py(dy)-lift,layout and layout[1] or 100,w,h,refresh)
        local barWidth=bar and hud.panels.battle_orders.w or w*.4
        local sideLift=lift
        if (w-barWidth)*.5<inset+280 then sideLift=lift+math.floor(math.min(h*.19,265)) end
        local function side(name,offset,n)
            local x,y,scale=0,0,nil
            if layout then x,y,scale=px(layout[n]),py(layout[n+1]),layout[n+2] end
            return place(name,offset+x,y-sideLift,scale,w,h,refresh)
        end
        side("porthole_parent",inset,2)
        local _,wheelX,wheelY=side("winds_of_magic",-inset,5)
        side("info_panel_parent",inset,8)
        -- The timer with the balance of power, and the minimap with its speed
        -- controls. Both keep the game's size and only move.
        place("BOP_frame",layout and px(layout[11] or 0) or 0,layout and py(layout[12] or 0) or 0,nil,w,h,refresh)
        place("radar_holder",layout and px(layout[13] or 0) or 0,layout and py(layout[14] or 0) or 0,nil,w,h,refresh)
        -- Keep the separate army buttons on the same side as the spell wheel.
        hud.wheelKey=layout and table.concat({layout[5],layout[6],layout[7],inset,sideLift},",")
        place("army_ability_container",wheelX or -inset,wheelY or -sideLift,layout and layout[7],w,h,refresh,
            hud.panels.winds_of_magic)
        hud.slots=layout and slot_key() or nil
        hud.nextSpell=0
    end
    -- Reuse measured extents between native layout updates. A changed
    -- position, component, size or visibility invalidates the cached area.
    hud.measure=hud.measure or {}
    local function bounds(name,key)
        local panel=component(name)
        if not panel or not panel:Visible(true) then hud.measure[key]=nil;return "" end
        local x,y=panel:Position()
        local id,pw,ph=panel:Address(),panel:Width(),panel:Height()
        local last=hud.measure[key]
        if not refresh and not changed and last and last.id==id and last.x==x and
            last.y==y and last.w==pw and last.h==ph then return last.rect end
        local ok,result=pcall(footprint,panel,key,w,h)
        if not ok then
            result=(key=="A" or key=="U" or key=="N") and "" or string.format(" %s %d %d %d %d %d %d",key,w,h,x,y,pw,ph)
        end
        hud.measure[key]={id=id,x=x,y=y,w=pw,h=ph,rect=result}
        return result
    end
    hud.detail=layout and bounds("info_panel_parent","D") or nil
    hud.tools=layout and (bounds("porthole_parent","P")..bounds("winds_of_magic","W")..
                        hud.detail..bounds("army_ability_container","A")..
                        bounds("BOP_frame","U")..bounds("radar_holder","N")) or nil
    hud.cards=nil
    local bar=component("battle_orders")
    if not bar or not hud.panels.battle_orders or not bar:Visible(true) then return end
    local x,y=bar:Position()
    local height=bar:Height()
    hud.cards=string.format(" B %d %d %d %d %d %d",w,h,x,y,bar:Width(),height)
    if layout then
        if changed or refresh or now>=(hud.nextBar or 0) or hud.barRect~=hud.cards then
            hud.nextBar,hud.barRect=now+.15,hud.cards
            local ok,rect,top=pcall(bar_surface,bar,w,h,x,y,bar:Width(),height)
            hud.surface=ok and rect or nil
            -- Keep the grab strip above cards that project past the dock.
            hud.cardTop=ok and top or nil
        end
        if hud.cardTop and hud.cardTop<y then
            hud.cards=string.format(" B %d %d %d %d %d %d",w,h,x,hud.cardTop,bar:Width(),height+y-hud.cardTop)
        end
        hud.cards=hud.cards..(hud.surface or "")
    end
    local margin=h*.075
    local near=overview or (mx>=0 and mx>=x-margin and mx<=x+bar:Width()+margin and my>=y-margin and my<=y+height+margin)
    if near then hud.awake=now+.45 end
    local original=hud.opacity or 255
    local idle=math.floor(original*math.min(100,math.max(10,a[20]))*.01+.5)
    local target=(near or now<(hud.awake or 0)) and original or idle
    local alpha=math.max(target,(hud.alpha or original)-26)
    if alpha~=(hud.alpha or original) then
        bar:PropagateOpacity(alpha)
        hud.alpha=alpha
    end
    -- A faded bar is nearly all battlefield. Let the headset show it in 3D.
    hud.cards=hud.cards..string.format(" FADE %d",math.floor(alpha*100/math.max(1,original)+.5))
end
-- Read the selected cards once for both wheels. Re-read before dispatch.
local function selection()
    local cards=find_uicomponent(core:get_ui_root(),"battle_orders","cards_panel","review_DY")
    if not cards or not cards:Visible(true) then return end
    local selected={}
    for i=0,cards:ChildCount()-1 do
        local card=UIComponent(cards:Find(i))
        if card and card:Visible(true) and card:CallbackId()=="UnitCard" and
           string.sub(card:CurrentState(),1,8)=="selected" then selected[#selected+1]=tostring(card:Id()) end
    end
    if #selected>0 then return table.concat(selected,"/") end
end
-- Every unit group has a small frame with its number beside the cards. The
-- game makes the frames as needed, so look for the part that holds a number.
local function read_groups()
    local cards=find_uicomponent(core:get_ui_root(),"battle_orders","cards_panel")
    if not cards or not cards:Visible(true) then return end
    local bits,found={},0
    local function visit(node,depth)
        for i=0,math.min(63,node:ChildCount()-1) do
            local c=UIComponent(node:Find(i))
            if c and c.ChildCount and c:Visible(true) and c:CallbackId()~="UnitCard" then
                local id=tostring(c:Id())
                if id=="top_parent" then
                    for k=0,c:ChildCount()-1 do
                        local part=UIComponent(c:Find(k))
                        if part and part:Id()=="dy_number" and part:Visible(true) then
                            local n=tonumber(tostring(part:GetStateText()):match("%d+"))
                            if n and n>=1 and n<=9 then bits[n]=true;found=found+1 end
                        end
                    end
                elseif depth<3 and c:ChildCount()>0 and id~="card_filters" and id~="smoke_holder" then
                    visit(c,depth+1)
                end
            end
        end
    end
    visit(cards,0)
    local mask=0
    for n=1,9 do if bits[n] then mask=mask+2^(n-1) end end
    return mask,found
end
local function look_at_screen(now)
    -- The game's exit and options menu covers the battle. Tell the add-on to
    -- put its panel handles away and to show the menu as one flat page.
    if now>=screen.menu_at then
        screen.menu_at=now+.08
        local open=false
        for _,name in ipairs({"esc_menu","esc_menu_battle"}) do
            local ok,shown=pcall(function()
                local menu=find_uicomponent(core:get_ui_root(),name)
                -- Under the bare screen of unit control every parent counts as hidden.
                return menu and (menu:Visible(true) or (unit_was and menu:Visible()))
            end)
            open=open or (ok and shown==true)
        end
        screen.menu=open and " GAMEMENU" or ""
        local ok,shown=pcall(function()
            local bar=component("battle_orders")
            return bar and bar:Visible(true)
        end)
        screen.ui=ok and (shown and " UI 1" or " UI 0") or ""
    end
    if follow or now<screen.groups_at then return end
    screen.groups_at=now+.3
    local ok,mask,found=pcall(read_groups)
    if not ok then
        if screen.seen~=-1 then report("Unit groups unavailable "..tostring(mask));screen.seen=-1 end
        mask=nil
    end
    local picked,chosen=pcall(selection)
    chosen=picked and chosen or nil
    if mask then
        if found>0 then screen.read=1 end
        if picked then screen.choice=chosen end
        if mask~=screen.seen then report("Unit groups shown "..mask.." frames "..found);screen.seen=mask end
    end
    screen.groups=(mask or not ok) and string.format(" GROUPS %d %d %d",mask or 0,screen.read,chosen and 1 or 0) or ""
end
-- The army abilities stand above the spell wheel, up to the height of a second
-- wheel. Return their buttons and the top of what the player should see.
local function army_buttons(cx,side)
    local panel=component("army_ability_container")
    if not panel or not panel:Visible(true) or not panel.ChildCount then return {} end
    local list,top={},nil
    local function visit(node,depth)
        local found=false
        for i=0,math.min(31,node:ChildCount()-1) do
            local c=UIComponent(node:Find(i))
            if c and c:Visible(true) then
                -- The timer sits in the button itself. Take the innermost part
                -- that has one, not a holder around it.
                local inner=depth<4 and c.ChildCount and visit(c,depth+1)
                if inner then found=true
                elseif find_uicomponent(c,"dy_time_remaining") then
                    found=true
                    local x,y=c:Position()
                    local r=math.floor(math.min(c:Width(),c:Height())*.48)
                    x,y=math.floor(x+c:Width()*.5),math.floor(y+c:Height()*.5)
                    -- Only what stands above this wheel. The game can keep the
                    -- buttons elsewhere.
                    if r>0 and math.abs(x-cx)<=side*.5 then
                        list[#list+1]={c,x,y,r}
                        top=math.min(top or y,y-math.floor(r*1.5))
                    end
                end
            end
        end
        return found
    end
    visit(panel,0)
    return list,top
end
local function wrist_slots(left,selectionKey)
    if not selectionKey then return end
    local wheel=component(left and "porthole_parent" or "winds_of_magic")
    if not wheel or not wheel:Visible(true) then return end
    local parent=find_uicomponent(wheel,left and "ability_parent" or "spell_parent")
    if not parent or not parent:Visible(true) then
        if not left then return end
        parent=nil -- The portrait still works as a read-only panel.
    end
    local selected={selectionKey}
    local w,h=core:get_screen_resolution()
    local x,y=wheel:Position()
    local width,height=wheel:Width(),wheel:Height()
    local cx,cy=math.floor(x+width*.5),math.floor(y+height*.5)
    local side=math.floor(math.max(width,height)*1.16)
    local slots,buttons,resting={},{},{}
    if cx<0 or cx>=w or cy<0 or cy>=h or side<40 or side>math.min(w,h) then return end
    local observed={}
    local template=left and "button_ability" or "button_spell"
    local nameKey=left and "abilityReported" or "spellReported"
    for i=1,parent and 6 or 0 do
        local slot=find_uicomponent(parent,"button_slot"..i)
        if slot and slot:Visible(true) then
            for j=0,slot:ChildCount()-1 do
                local button=UIComponent(slot:Find(j))
                if button and button:Visible(true) then
                    -- Instances may carry an ability key instead of the template ID.
                    -- Require either the template ID or its specific cooldown frame.
                    local name=tostring(button:Id())
                    if not hud[nameKey] then observed[#observed+1]=name:sub(1,60) end
                    if name:sub(1,#template)==template or find_uicomponent(button,"dy_time_remaining") then
                        local sx,sy=button:Position()
                        local r=math.floor(math.min(button:Width(),button:Height())*.48)
                        sx,sy=math.floor(sx+button:Width()*.5),math.floor(sy+button:Height()*.5)
                        if r>0 and sx>=0 and sx<w and sy>=0 and sy<h and
                           math.abs(sx-cx)<=side*.5 and math.abs(sy-cy)<=side*.5 then
                            if button:IsDisabled() then
                                -- Cooling down or too expensive. Read its tooltip only.
                                resting[#resting+1]=string.format(" %d %d %d",sx,sy,r)
                                break
                            end
                            slots[#slots+1]=string.format(" %d %d %d",sx,sy,r)
                            buttons[#buttons+1]=button
                            selected[#selected+1]=name..tostring(button:Address())
                        end
                        break
                    end
                end
            end
        end
    end
    if #observed>0 then
        report((left and "Ability" or "Spell").." slot components "..table.concat(observed,", "))
        hud[nameKey]=true
    end
    if left or #slots>0 or #resting>0 then
        local rise=0
        if not left then
            local ok,list,top=pcall(army_buttons,cx,side)
            local edge=cy-math.floor(side/2)
            if ok and top and top<edge then rise=math.floor(math.min(edge-math.max(0,top),side*1.2)) end
            for _,b in ipairs(ok and list or {}) do
                local sx,sy=b[2],b[3]
                if sx>=0 and sx<w and sy>=edge-rise and sy<=cy+side*.5 then
                    if b[1]:IsDisabled() then
                        if #resting<12 then resting[#resting+1]=string.format(" %d %d %d",sx,sy,b[4]) end
                    elseif #slots<12 then
                        slots[#slots+1]=string.format(" %d %d %d",sx,sy,b[4])
                        buttons[#buttons+1]=b[1]
                        selected[#selected+1]=tostring(b[1]:Id())..tostring(b[1]:Address())
                    end
                end
            end
            if rise>0 and not hud.riseReported then
                hud.riseReported=true
                report("Army abilities above the wheel "..#list.." | window "..side.." + "..rise)
            end
        end
        -- The wheel's own small buttons: overcast and the lore pages, or the
        -- ability pages. They come last. The add-on keeps the wrist open.
        local extras,holder=0,wheel
        if left then holder=find_uicomponent(wheel,"ability_page_parent") end
        local lore=not left and find_uicomponent(wheel,"lore_parent")
        for _,at in ipairs(left and {{holder,"button_prev_page"},{holder,"button_next_page"}} or
                           {{wheel,"button_toggle_overcharge"},{lore,"button_prev_lore"},{lore,"button_next_lore"}}) do
            local button=at[1] and at[1]:Visible(true) and find_uicomponent(at[1],at[2])
            if button and button:Visible(true) and not button:IsDisabled() then
                local sx,sy=button:Position()
                local r=math.floor(math.min(button:Width(),button:Height())*.5)
                sx,sy=math.floor(sx+button:Width()*.5),math.floor(sy+button:Height()*.5)
                if r>0 and sx>=0 and sx<w and sy>=0 and sy<h and
                   math.abs(sx-cx)<=side*.5 and math.abs(sy-cy)<=side*.5 then
                    extras=extras+1
                    slots[#slots+1]=string.format(" %d %d %d",sx,sy,r)
                    buttons[#buttons+1]=button
                    selected[#selected+1]=at[2]..tostring(button:Address())
                end
            end
        end
        if extras>0 and not hud[nameKey.."Extra"] then
            hud[nameKey.."Extra"]=true
            report("Wheel buttons "..table.concat(selected,", ",#selected-extras+1))
        end
        return string.format((left and " L " or " S ").."%d %d %d %d %d %d",w,h,cx,cy,side,#slots)..table.concat(slots),
               buttons,table.concat(selected,"/"),
               (#resting>0 and string.format(" G %d",#resting)..table.concat(resting) or ""),
               (extras>0 and " X "..extras or "")..(rise>0 and " Y "..rise or "")
    end
end
-- Stats are for reading only. Never click an icon in the passive traits list.
local function info_rect()
    local info=component("info_panel_parent")
    if not info or not info:Visible(true) then return end
    local w,h=core:get_screen_resolution()
    if hud.detail and hud.detail~="" then return (hud.detail:gsub("^ D "," I ")) end
    local x,y=info:Position()
    return string.format(" I %d %d %d %d %d %d",w,h,x,y,info:Width(),info:Height())
end
local function radar_rect()
    local radar=find_uicomponent(core:get_ui_root(),"hud_battle","radar_holder","radar_group","radar")
    if not radar or not radar:Visible(true) then return end
    local w,h=core:get_screen_resolution()
    local x,y=radar:Position()
    return string.format(" M %d %d %d %d %d %d",w,h,x,y,radar:Width(),radar:Height())
end
-- The game shows its own tooltip while the cursor rests on a spell or an
-- ability. Report where it is, so the wrist can show it as well. Tooltips are
-- created on demand near the root. Never keep a component across ticks.
local function tooltip_rect(w,h)
    local best,area
    local seen,budget={},260
    local function box(c)
        local x,y=c:Position()
        return x,y,x+c:Width(),y+c:Height()
    end
    local function consider(c,id)
        local l,t,r,b
        if c.ChildCount then
            -- The outer list can keep a stale size. Its visible pages do not.
            for i=0,math.min(11,c:ChildCount()-1) do
                local page=UIComponent(c:Find(i))
                if page and page:Visible(true) and page:Width()>=90 and page:Height()>=30 then
                    local a,e,f,g=box(page)
                    l,t,r,b=math.min(l or a,a),math.min(t or e,e),math.max(r or f,f),math.max(b or g,g)
                end
            end
        end
        if not l then l,t,r,b=box(c) end
        l,t,r,b=math.max(0,l),math.max(0,t),math.min(w,r),math.min(h,b)
        local dx,dy=r-l,b-t
        if dx<90 or dy<30 or dx>w*.6 or dy>h*.98 then return end
        if not area or dx*dy>area then
            area=dx*dy
            best={string.format(" H %d %d %d %d %d %d",w,h,l,t,dx,dy),id}
        end
    end
    local function visit(node,depth)
        if not node.ChildCount then return end
        for i=0,math.min(127,node:ChildCount()-1) do
            budget=budget-1
            if budget<0 then return end
            local c=UIComponent(node:Find(i))
            if c and c.Address and c:Visible(true) then
                local id=tostring(c:Id())
                if depth==1 then seen[#seen+1]=id end
                if id:lower():find("tooltip") then consider(c,id)
                elseif depth==1 and hud.quiet and not hud.quiet[id] then consider(c,id)
                elseif depth<2 and (id=="hud_battle" or id=="panel_manager") then visit(c,depth+1) end
            end
        end
    end
    visit(core:get_ui_root(),1)
    return best and best[1],best and best[2],seen
end
local function scan_tooltip(now,mx,my)
    local over
    for _,name in ipairs({"magic","portrait"}) do
        local state=hud[name]
        for first,list in pairs({[7]=state and state.map or "",[2]=state and state.resting or ""}) do
            local v={}
            for n in list:gmatch("%-?%d+") do v[#v+1]=tonumber(n) end
            for i=first,#v-2,3 do
                local dx,dy=mx-v[i],my-v[i+1]
                if dx*dx+dy*dy<=v[i+2]*v[i+2] then over=name.." "..v[i].." "..v[i+1] end
            end
        end
    end
    if not over then
        hud.tip,hud.over=nil,nil
        -- Remember what is normally on screen. Anything new is a tooltip.
        if now>=(hud.nextQuiet or 0) then
            hud.nextQuiet=now+1
            local _,_,seen=tooltip_rect(core:get_screen_resolution())
            hud.quiet={}
            for _,id in ipairs(seen) do hud.quiet[id]=true end
        end
        return
    end
    if hud.over~=over then hud.over,hud.overSince=over,now end
    local w,h=core:get_screen_resolution()
    local rect,id,seen=tooltip_rect(w,h)
    hud.tip=rect
    if rect and not hud.tipReported then
        hud.tipReported=true
        report("Tooltip "..id..rect)
    elseif not rect and not hud.tipMissed and now-hud.overSince>2 then
        hud.tipMissed=true
        report("No tooltip over "..over.." | visible "..table.concat(seen,", "):sub(1,600))
    end
end
local function scan_spells(now,mx,my)
    if not core or now<(hud.nextSpell or 0) then return end
    hud.nextSpell=now+.075
    local found,rect=pcall(radar_rect)
    if found and rect and not hud.radar then report("Radar bounds"..rect) end
    hud.radar=found and rect or nil
    local ok,chosen=pcall(selection)
    if not ok then chosen=nil end
    local function scan(left,name)
        local state=hud[name] or {}
        hud[name]=state
        local success,map,_,key,resting,extra=pcall(wrist_slots,left,chosen)
        if not success then
            if not state.failed then report(name.." lookup unavailable "..tostring(map)) end
            state.failed=true
            map=nil
        end
        if map and not state.map then report("Visible "..name..map) end
        if state.map~=map or state.key~=key then
            revision=revision%16000000+1
            state.token=revision
        end
        state.map,state.key,state.resting=map,key,map and resting or ""
        return map and (map.." K "..state.token..state.resting..(extra or "")) or nil
    end
    hud.spells=scan(false,"magic")
    hud.abilities=scan(true,"portrait")
    local available,info=pcall(info_rect)
    hud.info=hud.abilities and available and info or nil
    if not mx or not pcall(scan_tooltip,now,mx,my) then hud.tip=nil end
end
local function click_spell(slot,token)
    -- Slots 1..15 are on the right wheel. 16..30 address the left portrait.
    local left=slot>15
    if left then slot=slot-15 end
    local state=hud[left and "portrait" or "magic"]
    if not state or slot<1 or slot>15 or slot%1~=0 or token~=state.token or not state.map then return -1 end
    local map,buttons,key=wrist_slots(left,selection())
    if not map or map~=state.map or key~=state.key or not buttons[slot] then return -1 end
    local button=buttons[slot]
    if button:IsDisabled() then return -2 end
    button:SimulateLClick()
    return 1
end
-- Estimate only landscape intersections. The game still resolves clicks.
-- Bound the work on the battle callback, even on a ray pointed at the sky.
local function ray_range(p,d,a)
    local sx,sy,scale=a[24],a[25],a[26]
    local n=math.sqrt(d[1]*d[1]+d[3]*d[3])
    if n<.001 or math.abs(sx)>32 or math.abs(sy)>16 or scale<1 or scale>100 then return 20 end
    local dx=d[1]+(a[11]*sx*d[3]-sy*d[1]*d[2])/n
    local dy=d[2]+sy*n
    local dz=d[3]-(a[11]*sx*d[1]+sy*d[3]*d[2])/n
    local function below(t)
        return p[2]+dy*t<=bm:get_terrain_height(p[1]+dx*t,p[3]+dz*t)
    end
    local lo,hi=0,2*scale
    for i=1,14 do
        if below(hi) then
            for j=1,6 do
                local mid=(lo+hi)*.5
                if below(mid) then hi=mid else lo=mid end
            end
            return math.max(2,hi/scale)
        end
        if hi>=80*scale then break end
        lo,hi=hi,math.min(hi*1.4,80*scale)
    end
    return 80
end
local function floor_camera(off,now,clearance,actual,half)
    if clearance<=0 then return end
    local bottom=bm:get_terrain_height(off[1],off[3])+math.min(clearance,15)
    if half then
        -- Smooth one centre per pair. On a slope clear both eye positions
        -- without allowing the second eye to advance the floor filter.
        for side=-1,1,2 do
            local h=bm:get_terrain_height(off[1]+side*half[1],off[3]+side*half[3])
            bottom=math.max(bottom,h+math.min(clearance,15)-side*half[2])
        end
    end
    local dt=floor_state and math.min(.08,math.max(0,now-floor_state.time)) or 0
    local wanted=off[2]
    if not floor_state then floor_state={bias=math.max(0,bottom-wanted),y=math.max(wanted,bottom),last=wanted} end
    local f=floor_state
    -- WH3 can constrain a requested height. A single late camera update
    -- is not a limit. Require repeated errors in the same direction while
    -- the actual height stays still. Never feed X/Z errors into height.
    if previous and f.actual and math.abs(actual-f.actual)<.08 then
        local gap=actual-previous.p[2]
        if math.abs(gap)>.15 then
            f.blocked=(gap*(f.gap or 0)>0) and (f.blocked or 0)+1 or 1
            f.gap=gap
            if f.blocked>=3 then
                f.bias=f.bias+gap
                f.y=actual
                if now>=(f.report or 0) then
                    report(string.format("Height limit at %.2f, corrected %.2f m",actual,gap))
                    f.report=now+3
                end
            end
        else f.blocked=0 end
    else f.blocked=0 end
    f.actual=actual
    -- On a rising slope the old requested height may be deep below
    -- the new ground. Start a deliberate ascent from the current floor.
    if f.pinned and wanted>f.last+.001 then
        f.bias=math.max(f.bias,math.min(bottom,f.bottom)-f.last)
    end
    local y=wanted+f.bias
    f.pinned,f.bottom=y<=bottom,bottom
    if y<bottom then
        -- Climbing terrain does not permanently raise the requested travel height.
        f.bias=f.bias+math.min(bottom-y,math.max(0,f.last-wanted))
        y=bottom
    end
    if y<bottom+4 and dt>0 then
        local speed=y>f.y and 34 or 13
        y=math.max(bottom,f.y+(y-f.y)*(1-math.exp(-dt*speed)))
    end
    f.y,f.time,f.last=y,now,wanted
    off[2]=y
end
-- Some game input paths read the raw wheel even after the desktop message
-- has been consumed. Keep keyboard travel and mouse orders available.
local scroll_walk,flat_screen=false,false
-- The default keypad +/- bindings also pitch the native battle camera.
local function reserve_pitch(active)
    if flat_screen==active then return end
    flat_screen=active
    local ok=pcall(function() bm:camera():enable_functionality("KEYS_PITCH_UP_DOWN",not active,true) end)
    if not ok then report("Unable to reserve keypad pitch bindings") end
end
local function scroll_controls(active)
    if active==scroll_walk then return end
    scroll_walk=active
    for _,name in ipairs({"MOUSE_ZOOM_CAMERA","MOUSE_HEIGHT_UP_DOWN"}) do
        local ok=pcall(function() bm:camera():enable_functionality(name,not active,true) end)
        if not ok then report("Scroll camera control unavailable "..name) end
    end
end
local function end_follow(reason)
    if follow then
        follow=nil
        floor_state=nil
        clear_eyes()
        report("Shoulder view off "..reason)
    end
end
local function release()
    end_follow("release")
    if _G.WH3VR_UNIT and session then _G.WH3VR_UNIT.stop("VR off") end
    follow_reply=""
    scroll_controls(false)
    reserve_pitch(false)
    local b = base
    tactical=false
    last_pose=nil
    base,previous,session,last = nil,nil,nil,nil
    clear_eyes()
    focus,action_id=nil,0
    tap_id,tap_serial=nil,nil
    click_result=""
    ground_range,next_sample="",0
    floor_state=nil
    restore_hud()
    pending,retries=nil,0
    if b then
        if b.skipped then report("Stable camera updates skipped "..b.skipped) end
        set_controls(true)
        bm:camera():move_to(v(unpack(b.pos)),v(unpack(b.target)),0,false,0,false)
    end
end

-- Resolve against WH3's visible cards at click time, including after reordering.
-- Send no UI commands. The game's own selection and unit orders are untouched.
local function card_at(u,v)
    local parent=find_uicomponent(core:get_ui_root(),"battle_orders","cards_panel","review_DY")
    if not parent or not parent:Visible() then return end
    local width,height=core:get_screen_resolution()
    local x,y=u*width,v*height
    for i=parent:ChildCount()-1,0,-1 do
        local card=UIComponent(parent:Find(i))
        if card and card:Visible(true) then
            local cx,cy=card:Position()
            if x>=cx and x<cx+card:Width() and y>=cy and y<cy+card:Height() then
                return tostring(card:Id())
            end
        end
    end
end
local function unit_at(id)
    local armies=bm:get_player_alliance():armies()
    for i=1,armies:count() do
        local units=armies:item(i):units()
        for j=1,units:count() do
            local unit=units:item(j)
            if tostring(unit:unique_ui_id())==id and unit:number_of_men_alive()>0 then
                return vec(unit:position()),unit
            end
        end
    end
end
-- Keep the original rig, card focus and world heading. Turning the head
-- changes the look direction without orbiting the selected formation.
local function toggle_follow(off,dir)
    if follow then end_follow("toggle");return 0 end
    -- With the whole interface hidden no card can tell. Use the last choice.
    local chosen=selection()
    if not chosen and screen.ui==" UI 0" then chosen=screen.choice end
    if not chosen then return -1 end
    local id=chosen:match("^[^/]+")
    local pos,unit=unit_at(id)
    local len=math.sqrt(dir[1]^2+dir[3]^2)
    if not pos or len<.01 then return -1 end
    restore_hud()
    -- The add-on presses the game's own K key to hide the interface. It also
    -- clears banners and everything else that bm:show_ui leaves behind.
    follow={unit=unit,id=id,origin={unpack(off)},x=-dir[1]*3.5/len,z=-dir[3]*3.5/len}
    clear_eyes()
    floor_state=nil
    report("Shoulder view on "..id)
    return 1
end
local function follow_position(off,now)
    local a=follow
    if a.unit:number_of_men_alive()<=0 or tostring(a.unit:unique_ui_id())~=a.id then return end
    local pos=vec(a.unit:position())
    -- Smooth simulation steps only. Head motion is added after this filter.
    if a.last then
        local _,gap=delta(pos,a.last)
        if gap<12 then
            local weight=1-math.exp(-math.min(.2,math.max(.001,now-a.time))*22)
            for i=1,3 do pos[i]=a.last[i]+(pos[i]-a.last[i])*weight end
        end
    end
    a.time,a.last=now,pos
    local x,z=pos[1]+a.x+off[1]-a.origin[1],pos[3]+a.z+off[3]-a.origin[3]
    local floor=bm:get_terrain_height(x,z)
    -- Keep both life-size eyes clear of the terrain camera clamp.
    local minimum=a.paired and 2.5 or 1.6
    return {x,math.max(floor+minimum,math.max(pos[2],floor)+(a.paired and 2.85 or 2.2)+off[2]-a.origin[2]),z}
end
local function centre_card(u,v,off,dir,kind)
    local id=card_at(u,v)
    -- Negative action slots are short Touch pulls. Match consecutive actions
    -- by card identity, even if the bar moved or two neighbours traded places.
    if kind==-1 or kind==-2 then
        if kind~=-2 or not id or id~=tap_id or tap_serial~=action_id-1 then
            tap_id,tap_serial=id,action_id
            return
        end
        tap_id,tap_serial=nil,nil
    elseif kind~=0 then return end
    if not id then report("Double-click outside visible unit cards") return end
    local pos=unit_at(id)
    if not pos then report("No active player unit for card "..id) return end
    local ground=bm:get_terrain_height(pos[1],pos[3])
    local target_y=math.max(ground,pos[2])+2
    -- Translate once. Preserve yaw and head tracking and avoid a forced head tilt.
    local height=math.max(14,math.min(90,off[2]-bm:get_terrain_height(off[1],off[3])))
    local range=math.max(26,math.min(130,height/math.max(.35,-dir[2])))
    local x,z=pos[1]-dir[1]*range,pos[3]-dir[3]*range
    local y=math.max(bm:get_terrain_height(x,z)+10,target_y+math.max(10,-dir[2]*range))
    focus={x-off[1],y-off[2],z-off[3]}
    report("Focused unit card "..id)
end

-- Tag 14 uses the battle's own camera callback as the stereo clock. If
-- two callbacks see one mailbox value, the second may still have work.
-- There is at most one unsampled centre plus one in-flight right eye.
local function remember_eye(rig,eye,off)
    oldest_eye,older_eye,prior_eye=older_eye,prior_eye,
        string.format(" %d %d %.5f %.5f %.5f",rig,eye,off[1],off[2],off[3])
end
local function eye_history()
    return (prior_eye and " PRIOR"..prior_eye or "")..
           (older_eye and " OLDER"..older_eye or "")..
           (oldest_eye and " OLDEST"..oldest_eye or "")
end
local function finish_eye(now)
    local mate=second_eye
    if not mate or not mate.clock or not base or now-mate.time>=.09 then return end
    second_eye=nil
    local off,dir=mate.p,mate.dir
    bm:camera():move_to(v(unpack(off)),v(off[1]+dir[1]*40,off[2]+dir[2]*40,off[3]+dir[3]*40),
                        0,false,mate.fov,false)
    previous={p=off,dir=dir,until_time=now}
    if unit_was and _G.WH3VR_UNIT then _G.WH3VR_UNIT.moved(off,dir,mate.fov) end
    last_eye=mate.eye
    remember_eye(mate.rig,mate.eye,off)
    extra_eyes=extra_eyes+1
    -- The pose acknowledgement already contains both destinations. Do
    -- not advance the watchdog, repeat a click or overwrite a newer reply.
end
-- In Partial VR the game keeps its own camera, and its own double-click on a
-- unit card. Fly to the unit only if the game did not react to it.
local function desk_zoom(now)
    if not desk.id or now<desk.at+.3 then return end
    local id,from=desk.id,desk.from
    desk.id=nil
    if base then return end
    local c=bm:camera()
    local p,t=vec(c:position()),vec(c:target())
    local _,moved=delta(p,from)
    if moved>6 then report("Double-click on card "..id.." | the game moved the camera") return end
    local pos=unit_at(id)
    if not pos then report("Double-click on card "..id.." | no living unit") return end
    local dx,dz=t[1]-p[1],t[3]-p[3]
    local len=math.sqrt(dx*dx+dz*dz)
    if len<.01 then dx,dz,len=0,1,1 end
    local function ground(x,z) return bm.get_terrain_height and bm:get_terrain_height(x,z) or pos[2] end
    local height=math.max(14,math.min(45,p[2]-ground(p[1],p[3])))
    local back=height*1.7
    local x,z=pos[1]-dx/len*back,pos[3]-dz/len*back
    local y=math.max(ground(x,z)+10,math.max(pos[2],ground(pos[1],pos[3]))+height)
    c:move_to(v(x,y,z),v(pos[1],pos[2]+2,pos[3]),.6,false,0,false)
    report("Double-click on card "..id.." | camera sent to the unit")
end
local function tick()
    if not started then
        started=true
        report("Single-player camera callback running")
        -- A new stamp tells the add-on that this battle can start in VR.
        pcall(function()
            local f=io.open(folder.."battle.txt","w")
            if f then f:write(tostring(os.time()).." "..tostring(os.clock()).."\n");f:close() end
        end)
    end
    local now = os.clock()
    -- OpenXR may take several seconds to start after the handshake.
    if (base or scroll_walk or flat_screen) and now-seen > 1 then release() end
    -- A failed write is retried on the next tick without moving the camera twice.
    flush()
    ticks=ticks+1
    if desk.id then
        local ok,msg=pcall(desk_zoom,now)
        if not ok then report("Card zoom unavailable "..tostring(msg)) end
    end
    local f = io.open(folder.."pose.txt","r")
    if not f then misses=misses+1;finish_eye(now);return end
    local line = f:read("*l")
    f:close()
    -- Skip token allocation and numeric validation on an already applied
    -- pose. Keep timeout handling and pending reply retries above this check.
    local reuse=line and line==last_pose
    if reuse then
        if second_eye then finish_eye(now);return end
        if not queued_pose or now-seen>=.06 then return end
        queued_pose=nil
    end
    if not line or #line > 511 or line:sub(1,5) ~= "BVR1 " then return end
    -- Unit control adds its own part: buttons, sticks, hand and swings.
    local drive
    local first,second=line:match("^(.-) U (.*)$")
    if first then
        drive={}
        for token in second:gmatch("%S+") do
            local n=tonumber(token)
            if not n or n~=n or math.abs(n)>16777216 then return end
            drive[#drive+1]=n
        end
        if #drive<2 then return end
    end
    local a = {}
    for token in (first or line):sub(6):gmatch("%S+") do
        local n = tonumber(token)
        if not n or n~=n or math.abs(n)>2147483647 then return end
        a[#a+1]=n
    end
    -- A sample is a complete rig. The mailbox can skip any number of
    -- samples without turning left/right alternation into left/left.
    local stereo
    if (#a==43 or #a==46 or #a==47 or #a==50) and (a[#a-1]>=13 and a[#a-1]<=15) then
        local n=#a
        local u,v,w,epoch=a[n-5],a[n-4],a[n-3],a[n-2]
        local len=u*u+v*v+w*w
        if len<.0004 or len>144 or epoch<1 or epoch>a[2] or epoch%1~=0 then return end
        stereo={u*.5,v*.5,w*.5,epoch=epoch,clock=a[n-1]>=14,free=a[n-1]==15}
        a[n-5],a[n-4]=11,a[n]
        for i=1,4 do a[#a]=nil end
    end
    local dx,dy,map=0,0,false
    local layout
    -- Marker 42 carries four panels. 43 adds the timer and the minimap.
    local marker=a[#a-5]
    if ((#a==39 or #a==42) and marker==42) or ((#a==43 or #a==46) and marker==43) then
        layout={}
        local count=marker==43 and 14 or 10
        local start=#a-6-count
        for i=1,count do
            local val=a[start+i]
            if val%1~=0 then return end
            if i%3==1 and i<=10 then
                if val<50 or val>200 then return end
            elseif math.abs(val)>1000 then return end
            layout[i]=val
        end
        for i=1,5 do a[start+i]=a[start+count+1+i] end
        for i=1,count+1 do a[#a]=nil end
    end
    local blend=0
    local tag=a[#a-1] or 0
    if (#a==28 or #a==31) and (tag==11 or tag==12 or (tag>=101 and tag<=180)) then
        if tag>100 then blend=(tag-100)*.001 end
        if math.abs(a[#a-4])>1000 or math.abs(a[#a-3])>1000 then return end
        dx,dy,map=a[#a-4],a[#a-3],a[#a-2]==1
        local tail=a[#a]
        for i=1,5 do a[#a]=nil end
        a[#a+1]=tail
    end
    if (#a~=12 and #a~=15 and #a~=22 and #a~=24 and #a~=27) or a[2]~=a[#a] then return end
    local id,seq,mode,x,y,z,fx,fy,fz,fov,side = unpack(a)
    if mode==0 and id==session then release() return end
    if mode==1 then
        if id~=session then
            release()
            session,seen,last=id,now,seq
            desk.serial,desk.id=0,nil
            processed,ticks,misses,extra_eyes=0,0,0,0
            reply(id,seq,1)
            report("Camera handshake acknowledged")
        end
        return
    end
    -- The desktop (3), scroll controls (4) and fixed screen (5) all
    -- leave camera placement to the game.
    if (mode==3 or mode==4 or mode==5) and session==id and seq>last and not base then
        if #a>=24 and a[12]>desk.serial then
            desk.serial=a[12]
            if a[22]==-2 and a[13]>=0 and a[14]>=0 then
                local ok,card=pcall(card_at,a[13],a[14])
                if ok and card then desk.id,desk.at,desk.from=card,now,vec(bm:camera():position()) end
            end
        end
        reserve_pitch(mode==5)
        scroll_controls(mode==4)
        last,seen=seq,now
        reply(id,seq,mode)
        return
    end
    if mode~=2 or session~=id or seq<last or (seq==last and not reuse) then return end
    if reuse and (not stereo or not stereo.clock or seq~=last or map) then return end
    queued_pose=nil
    if scroll_walk or flat_screen then return end
    if math.abs(x)>5000 or math.abs(y)>5000 or math.abs(z)>5000
       or fov<30 or fov>165 or math.abs(side)~=1
       or math.abs(fx*fx+fy*fy+fz*fz-1)>.01 then return end
    -- The native Tab map owns the camera until the return chord.
    -- Continue the handshake without feeding map positions into terrain bias.
    if not stereo or map then clear_eyes() end
    if map then
        if not tactical then
            report("Tactical map camera released")
            tactical=true
            tap_id,tap_serial=nil,nil
            previous=nil
            if floor_state then floor_state.actual=nil;floor_state.blocked=0 end
            restore_hud()
        end
        last,seen=seq,now
        reply(id,seq,2)
        return
    elseif tactical then
        tactical=false
        report("Tactical map camera resumed")
    end
    if core then look_at_screen(now) end
    local unit=_G.WH3VR_UNIT
    if unit then
        if drive and not reuse and table.remove(drive)==seq then unit.packet(drive) end
        if unit.on() then unit.adopt(report);unit.menu(screen.menu~="") else unit=nil end
    end
    local c=bm:camera()
    local p,t=vec(c:position()),vec(c:target())
    local observed=delta(t,p)
    local err,dot=-1,-1
    if previous then
        local _,d=delta(p,previous.p)
        local u=observed
        local q=previous.dir
        err,dot=d,u[1]*q[1]+u[2]*q[2]+u[3]*q[3]
    end
    if not base then
        local dx,dz=t[1]-p[1],t[3]-p[3]
        local len=math.sqrt(dx*dx+dz*dz)
        if len<.0001 then reply(id,seq,-1) return end
        base={pos=p,target=t,x=dx/len,z=dz/len}
        set_controls(false)
    end
    -- Convert right, up, forward into the horizontal basis at activation.
    local function orient(right,up,forward)
        return {side*right*base.z+forward*base.x, up,
                -side*right*base.x+forward*base.z}
    end
    local off,dir=orient(x,y,z),orient(fx,fy,fz)
    for i=1,3 do off[i]=off[i]+base.pos[i] end
    if #a>=22 and not follow and not unit and not drive and not reuse then
        local ok,msg=pcall(update_hud,a,now,dx,dy,layout)
        if not ok then
            restore_hud()
            hud.failed=true
            report("HUD adjustment unavailable "..tostring(msg))
        end
        local w,h=0,0
        if core then w,h=core:get_screen_resolution() end
        scan_spells(now,a[15]>=0 and a[15]*w or -1000,a[15]>=0 and a[16]*h or -1000)
    end
    if not reuse and #a>=15 and a[12]>action_id then
        action_id=a[12]
        local u,v=a[13],a[14]
        local kind=#a>=24 and a[22] or 0
        if kind==-3 then
            local ok,result=pcall(toggle_follow,off,dir)
            if not ok then end_follow("unavailable");result=-1 end
            follow_reply=string.format(" FOLLOW %d %d",action_id,result)
        elseif kind==-4 then
            unit=_G.WH3VR_UNIT
            local result=-3
            if unit and unit.on() then
                unit.stop("controller");unit=nil
                kind_was=-4
                clear_eyes();floor_state,focus=nil,nil
                result=0
            elseif unit then
                end_follow("unit control")
                restore_hud()
                clear_eyes();floor_state,focus=nil,nil
                result=unit.start(report)
                if result~=2 then unit=nil elseif drive then unit.packet(drive) end
            end
            follow_reply=string.format(" FOLLOW %d %d",action_id,result)
        elseif kind==-5 then
            -- The headset follows a unit that was taken over with the keyboard.
            follow_reply=string.format(" FOLLOW %d %d",action_id,unit and 2 or 0)
        elseif kind>0 then
            local ok,result=pcall(click_spell,a[22],a[23])
            if not ok then report("Spell click error "..tostring(result));result=-3 end
            click_result=string.format(" C %d %d",action_id,result)
            report("Wrist action slot "..a[22].." result "..result)
        elseif u==-1 and v==-1 then
            end_follow("recenter")
            follow_reply=string.format(" FOLLOW %d 0",action_id)
            focus,floor_state=nil,nil
        elseif u>=0 and u<1 and v>=0 and v<1 then
            local before=focus
            local ok,msg=pcall(centre_card,u,v,off,dir,kind)
            if before~=focus then floor_state=nil end
            if not ok then report("Card lookup unavailable "..tostring(msg)) end
        end
    end
    if follow then
        follow.paired=stereo~=nil
        local ok,tracked=pcall(follow_position,off,now)
        if ok and tracked then off=tracked
        else
            end_follow("unit lost")
            follow_reply=string.format(" FOLLOW %d -2",action_id)
        end
    end
    if unit and unit.on() then
        -- The headset places the camera around the man. Until its first packet
        -- for this mode arrives, stay where the camera is.
        local ok,placed=pcall(unit.place,off,dir,orient,now)
        if not ok then
            report("Unit camera stopped "..tostring(placed))
            unit.stop("camera error")
        end
        off=ok and placed or {unpack(previous and previous.p or p)}
        blend=0
    elseif drive and not follow and previous then
        -- The unit has just been let go. Wait for the player's own camera.
        off={unpack(previous.p)}
    end
    if unit_was and not (unit and unit.on()) then
        -- Third person hands the game's own camera keys back when it ends.
        set_controls(false)
        clear_eyes()
        if kind_was~=-4 then
            report("Unit control ended by the game")
            follow_reply=string.format(" FOLLOW %d -2",action_id)
        end
    end
    kind_was=0
    unit_was=unit~=nil and unit.on()
    if focus and not follow and not unit_was and not drive then
        for i=1,3 do off[i]=off[i]+focus[i] end
    end
    local rig,eye=seq,0
    local mate=second_eye
    second_eye=nil
    -- With a rebuilt partner every new head position goes straight to the
    -- next eye. The old rig's mate is only drawn if no newer pose arrives.
    if stereo and stereo.free then eye,mate=1-last_eye,nil end
    if stereo and mate and mate.epoch==stereo.epoch and mate.action==a[12] and
       mate.fov==fov and now-mate.time<.09 then
        off,dir,rig,eye=mate.p,mate.dir,mate.rig,mate.eye
        -- This packet completed a previous rig. Its own pose can still
        -- start a new left eye if there is no fresher input next tick.
        queued_pose=stereo.clock and rig<seq
    else
        if not follow and not unit_was and not drive and #a>=22 and a[21]>0 and a[19]~=0 and bm.get_terrain_height then
            local ok=pcall(floor_camera,off,now,a[21],p[2],stereo and orient(unpack(stereo)))
            if not ok then floor_state=nil end
        end
        if stereo then
            local half=orient(unpack(stereo))
            local right={}
            local sign=eye==0 and 1 or -1
            for i=1,3 do right[i],off[i]=off[i]+half[i]*sign,off[i]-half[i]*sign end
            second_eye={epoch=stereo.epoch,clock=stereo.clock,rig=seq,action=a[12],eye=1-eye,p=right,dir=dir,time=now,fov=fov}
        end
    end
    if not reuse and #a==27 and a[17]==0 and bm.get_terrain_height then
        if now>=next_sample then
            next_sample=now+.075
            local ok,dist=pcall(ray_range,off,dir,a)
            ground_range=string.format(" T %.3f",ok and dist or 20)
        end
    else
        ground_range,next_sample="",0
    end
    if stereo then last_eye=eye end
    -- Keep the heartbeat, HUD, terrain checks and replies live when the
    -- source pose is stable. Don't reissue a zero-duration cut on every tick.
    -- Reapply on camera drift, a changed target, a lens change or map exit.
    local settled=previous and base.fov==fov and err>=0 and err<.005 and dot>.999999
    if settled then
        for i=1,3 do
            if off[i]~=previous.p[i] or dir[i]~=previous.dir[i] then settled=false break end
        end
    end
    -- Let the engine interpolate between UI timer ticks only during turns.
    -- Never restart a transition to the same endpoint indefinitely.
    if blend>0 then
        local facing=observed[1]*dir[1]+observed[2]*dir[2]+observed[3]*dir[3]
        local _,distance=delta(off,p)
        if not previous or base.fov~=fov or a[17]==1 or distance>3 or facing<.94 or facing>.99999999 then
            blend=0
        elseif previous.p[1]==off[1] and previous.p[2]==off[2] and previous.p[3]==off[3] and
               previous.dir[1]==dir[1] and previous.dir[2]==dir[2] and previous.dir[3]==dir[3] and
               previous.until_time and now<previous.until_time then
            settled=true
        end
    end
    if settled then
        base.skipped=(base.skipped or 0)+1
    else
        c:move_to(v(unpack(off)),v(off[1]+dir[1]*40,off[2]+dir[2]*40,off[3]+dir[3]*40),
                  blend,blend>0,fov,false)
        previous={p=off,dir=dir,until_time=now+blend}
    end
    if unit_was then unit.moved(off,dir,fov) end
    if base.fov~=fov then
        base.fov=fov
        report("Camera move_to FOV "..tostring(fov))
    end
    if reuse then
        remember_eye(rig,eye,off)
        extra_eyes=extra_eyes+1
        return
    end
    last,seen=seq,now
    last_pose=line
    -- Measure the engine direction before this command, independently of its acknowledgement.
    local motion
    if #a>=22 then
        -- The mailbox may replace a reply before the add-on can read it.
        -- Count commands processed here independently of native reads.
        processed=processed+1
        motion=string.format(" V %.7f %.7f %.7f %d Q %d F %.7f %.7f",observed[1],observed[2],observed[3],settled and 0 or 1,processed,base.x,base.z)
        motion=motion..string.format(" TICKS %d %d EXTRA %d",ticks,misses,extra_eyes)
        -- The renderer needs the actual world target including card focus
        -- and ground clearance to identify each eye in the scene matrix.
        if tag==12 or stereo then
            motion=motion..string.format(" EYE %.5f %.5f %.5f",off[1],off[2],off[3])
        end
        if stereo then
            motion=motion..string.format(" RIG %d %d",rig,eye)..eye_history()
            remember_eye(rig,eye,off)
        end
        if unit_was then
            local ok,text=pcall(unit.state,now)
            motion=motion..(ok and text or " UNIT 0 0 0 -1 0 0 1 0 -")
        end
    end
    reply(id,seq,2,err,dot,motion)
end
bm:repeat_real_callback(function()
    local ok,msg=pcall(tick)
    if not ok then
        pcall(release)
        pcall(report,"camera stopped: "..tostring(msg))
    end
end, 1, "battlefield_vr_pose")
ModLog("WH3VR - Gaze of the Gods single-player camera registered")
