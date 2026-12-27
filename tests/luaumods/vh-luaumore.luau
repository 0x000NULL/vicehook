-- ViceHookTest's "luaumore", "luauphone" and "luaupress" parts (tests/vhtest.cpp) drive this script through events.
local ITEM, CATEGORY = 0xF591E1D5, 0x11A918CA
local PAGE_TITLE, PAGE_BODY, PAGE_BUTTONS = "vh-luaumore", "A page from a script.", { "One", "Two", "Three", "Four" }

-- flag: "1" passed, "0" failed, "s" the game could not show it (a setup miss, not a fail)
local function report(what: string, ok: any, detail: any?, flag: string?)
    vise.events.emit("vhmore.check", (flag or (if ok then "1" else "0")) .. "\t" .. what .. "\t" .. tostring(detail or ""))
end
local function playerPed(): any
    return vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
end

local drawing, atlas, page, bone = false, nil :: any, nil :: any, "skel_l_forearm"

vise.ui.on_hud(function()
    if not drawing then return end
    local w, h = vise.ui.viewport_size()
    vise.ui.draw_rect_gradient(w * 0.05, h * 0.40, w * 0.10, h * 0.10, 0, 1, 0, 1, 0, 0, 1, 1, 0) -- green to blue
    vise.ui.draw_text_px(w * 0.20, h * 0.40, "LUAU MORE", 32, 1, 1, 1, 1)
    if atlas then
        local _, i = next(atlas.icons)
        if i then
            vise.ui.draw_game_atlas(w * 0.35, h * 0.40, 64, 64, i[1] / atlas.width, i[2] / atlas.height,
                (i[1] + i[3]) / atlas.width, (i[2] + i[4]) / atlas.height, 1, 1, 1, 1)
        end
    end
end)

-- a compact text of a list: its numbers, commas between
local function numbers(list: any, field: string?): string
    local out = {}
    for i, v in ipairs(list) do out[i] = string.format("%.0f", if field then v[field] else v) end
    return table.concat(out, ",")
end

local function checks()
    -- the game's fonts and icons
    local fonts, icons = 0, 0
    if atlas then
        fonts = #atlas.fonts
        for _ in pairs(atlas.icons) do icons += 1 end
    end
    report("luaumore: vise.gameui.game_atlas has the game's fonts and icons", fonts > 0 and icons > 0,
        fonts .. " fonts, " .. icons .. " icons", if atlas then nil else "s")

    -- weapons
    local c = vise.weapon.catalog()
    local first = c and c.available and c.weapons[1]
    if first then
        local same = vise.weapon.find(first.hash)
        report("luaumore: vise.weapon.catalog lists the game's weapons and find gives one of them again",
            c.count == #c.weapons and c.count > 0 and same and same.hash == first.hash and same.group_hash == first.group_hash,
            c.count .. " weapons, the first " .. string.format("0x%08X", first.hash))
        report("luaumore: vise.weapon.default_ammo gives the ammo the list gives",
            vise.weapon.default_ammo(first.hash) == first.default_ammo, string.format("0x%08X", first.default_ammo or 0))
    else
        report("luaumore: vise.weapon.catalog lists the game's weapons and find gives one of them again", false, "no list yet", "s")
        report("luaumore: vise.weapon.default_ammo gives the ammo the list gives", false, "no list yet", "s")
    end

    -- the player's wardrobe
    local n, why = vise.wardrobe.count()
    if n and n > 0 then
        local a, z = vise.wardrobe.get(0), vise.wardrobe.get(n - 1)
        report("luaumore: vise.wardrobe.has knows the items get gives", vise.wardrobe.has(a) and vise.wardrobe.has(z) and not vise.wardrobe.has(1), n .. " items")
        vise.events.emit("vhmore.wardrobe", string.format("%.0f %.0f %.0f", n, a, z))
    else
        report("luaumore: vise.wardrobe.has knows the items get gives", false, why or "empty", "s")
        vise.events.emit("vhmore.wardrobe", "none")
    end

    -- lists that can be empty on a game with no mod files
    local cars, clips = vise.vehicle_addons.list(), vise.anim.list_custom()
    report("luaumore: vise.vehicle_addons.list and vise.anim.list_custom give a list", type(cars) == "table" and type(clips) == "table",
        type(cars) .. ", " .. type(clips))

    -- the gun counter, a page, a pause row and a tab in Settings: the C++ side looks for each of them in the game
    local added, whyShop = vise.shop.add_item(ITEM, { category = CATEGORY })
    report("luaumore: vise.shop.add_item takes an item", added, whyShop, if whyShop == "the shop's list isn't loaded yet" then "s" else nil)
    local whyPage
    page, whyPage = vise.gameui.page(PAGE_TITLE, PAGE_BODY, PAGE_BUTTONS)
    report("luaumore: vise.gameui.page opens and nothing is pressed yet", page and vise.gameui.page_poll(page) == 0, whyPage)
    local pauseRow, whyPause = vise.gameui.pause.row_add("vh-luaumore row")
    report("luaumore: vise.gameui.pause.row_add gives a row", pauseRow, whyPause)
    local tab, whyTab = vise.gameui.settings.section_add("vh-luaumore tab")
    local row, whyRow = nil, nil
    if tab then
        row, whyRow = vise.gameui.settings.row_add(tab, "vh-luaumore row", "bool", false, function(value)
            vise.events.emit("vhmore.picked", tostring(value))
        end)
    end
    report("luaumore: vise.gameui.settings.section_add and row_add give a tab and its row", tab and row, whyTab or whyRow)
    vise.events.emit("vhmore.ids", string.format("%d\t%d\t%d\t%d", pauseRow or 0, tab or 0, row or 0, tonumber(page or "0", 16) or 0))
    vise.events.emit("vhmore.ready", "")
end

-- The atlas and the weapon list are ready a few seconds after the first ask
local function try(left: number)
    atlas = vise.gameui.game_atlas()
    local c = vise.weapon.catalog()
    if (atlas and c and c.available) or left <= 0 then return checks() end
    vise.timer.after(250, function() try(left - 1) end)
end
vise.events.on("vhmore.start", function() try(120) end)

vise.events.on("vhmore.draw", function() drawing = true end)
vise.events.on("vhmore.nodraw", function() drawing = false end)
vise.events.on("vhmore.shop", function() vise.events.emit("vhmore.shopped", tostring((vise.shop.add_item(ITEM, { category = CATEGORY })))) end)
vise.events.on("vhmore.unshop", function() vise.events.emit("vhmore.unshopped", tostring((vise.shop.remove_item(ITEM)))) end)
-- "80" or "-80": the left forearm that many degrees about its Z axis; "clear": back to its animation
vise.events.on("vhmore.pose", function(how)
    local ped, ok, why = playerPed(), nil, nil
    if tostring(how) == "clear" then
        ok, why = vise.anim.pose.clear(ped, bone)
    else
        local half = math.rad(tonumber(how) or 0) / 2
        ok, why = vise.anim.pose.set(ped, bone, { rot = { x = 0, y = 0, z = math.sin(half), w = math.cos(half) } })
    end
    vise.events.emit("vhmore.posed", tostring(how) .. " " .. tostring(ok) .. " " .. tostring(why or ""))
end)

-- What the phone calls say: open, tiles, messages, threads, focus, focus by screen_state, call state
vise.events.on("vhmore.phone", function()
    local phone = vise.gameui.phone
    local home, messages, threads, seen = phone.home_apps() or {}, phone.messages() or {}, {}, {}
    for _, m in ipairs(messages) do
        if not seen[m.thread_hash] then
            seen[m.thread_hash] = true
            table.insert(threads, m.thread_hash)
        end
    end
    local sel, state, call = phone.selected_app(), phone.screen_state(), phone.call_state()
    vise.events.emit("vhmore.phonesaid", table.concat({ tostring(phone.is_open()), numbers(home, "id"), numbers(messages, "message_hash"),
        numbers(threads), string.format("%.0f", if sel then sel.id else 0), tostring(state and state.home_active),
        string.format("%.0f", if state then state.focused_app_id else 0), tostring(call and call.state) }, "\t"))
end)

-- a page again after vhmore.close: its id, or 0
vise.events.on("vhmore.page", function()
    page = vise.gameui.page(PAGE_TITLE, PAGE_BODY, PAGE_BUTTONS)
    vise.events.emit("vhmore.paged", string.format("%d", tonumber(page or "0", 16) or 0))
end)
vise.events.on("vhmore.poll", function()
    local n, why = vise.gameui.page_poll(page)
    vise.events.emit("vhmore.polled", tostring(n or why))
end)
vise.events.on("vhmore.show", function() vise.gameui.page_update(page, nil, "Press the next one.") end)
vise.events.on("vhmore.close", function() vise.gameui.page_close(page) end)

vise.events.emit("vhmore.loaded", "")
