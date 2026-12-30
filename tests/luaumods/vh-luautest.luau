-- ViceHookTest's "luau" part (tests/vhtest.cpp) drives this script through events and logs what it reports. It runs
-- under ViceLuau.asi (L3) and checks, in the game, the vise functions that reach the game through ViceHook. Each
-- check goes out as a "vhluau.check" event: "1" or "0", a tab, what, a tab, detail.
local function report(what: string, ok: any, detail: any?)
    vise.events.emit("vhluau.check", (if ok then "1" else "0") .. "\t" .. what .. "\t" .. tostring(detail or ""))
end

local ticks, waited, drawing = 0, 0, false
vise.on_tick(function()
    ticks += 1
    vise.wait(100)
    waited += 1
end)

vise.ui.on_hud(function()
    if not drawing then return end
    local w, h = vise.ui.viewport_size()
    vise.ui.draw_rect(w * 0.05, h * 0.40, w * 0.10, h * 0.10, 0, 1, 0, 1)  -- green
    vise.ui.draw_text(w * 0.20, h * 0.40, "LUAU", 1, 1, 1, 1)
end)

local LABEL = 0x2226FB22 -- "Settings", the label W2's own check uses

vise.events.on("vhluau.start", function()
    report("luau: on_tick runs, and vise.wait parks it", ticks > 0 and waited > 0 and waited <= ticks,
        ticks .. " ticks, " .. waited .. " waits")
    report("luau: vise.platform", vise.platform() == "windows" or vise.platform() == "linux", vise.platform())

    local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
    report("luau: native.call gives the player as a valid handle", vise.native.handle_valid(me), #me)
    local x, y, z = vise.native.call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
    report("luau: h,b->v3 gives the player's place", x ~= 0 or y ~= 0, string.format("%.1f %.1f %.1f", x, y, z))
    local id = vise.native.resolve("PLAYER::PLAYER_PED_ID")
    report("luau: a native by its 0x hash, from native.resolve", id ~= nil and vise.native.call(id, "->h") == me, id)

    -- names other scripts use: an outfit collection made, filled from the player, loaded and given back
    local coll = vise.native.call("MISC::_REQUEST_OUTFIT_COLLECTION", "->i32")
    local copied = vise.native.call("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,i32->b", me, coll)
    report("luau: natives by the other names scripts use", coll ~= 0 and copied, coll)
    -- The outfit's look, asked for again each time: it's empty until something asks the game to load the outfit. The game
    -- writes 12 of its 16 bytes, so the last four are cut (as outfitApply does). Is it loaded, and its bytes ("empty")
    local function lookNow(): (boolean, string)
        local look = vise.native.call("MISC::_GET_APPEARANCE_OF_OUTFIT_COLLECTION", "i32->h", coll)
        look = string.sub(look, 1, 12) .. string.rep("\0", 4)
        local loaded = vise.native.call("MISC::_HAS_OUTFIT_REQUEST_LOADED", "h->b", look)
        if look == string.rep("\0", 16) then return loaded, "empty" end
        local hex = string.gsub(string.sub(look, 1, 12), ".", function(c) return string.format("%02x", string.byte(c)) end)
        return loaded, hex
    end

    local stock = vise.native.call("VISE::_GET_TEXT_LABEL", "u32->str", LABEL)
    local set = vise.gameui.text_set(LABEL, "vh-luautest label")
    local now = vise.native.call("VISE::_GET_TEXT_LABEL", "u32->str", LABEL)
    vise.gameui.text_clear(LABEL)
    local back = vise.native.call("VISE::_GET_TEXT_LABEL", "u32->str", LABEL)
    report("luau: gameui.text_set sets a label the game reads back, and text_clear gives it back",
        set and now == "vh-luautest label" and back == stock, tostring(stock) .. " / " .. tostring(now))

    local gid = vise.gameui.group("vh-luautest", { "Yes", "No", "Later", "Never" })
    local polled = gid and vise.gameui.group_poll(gid)
    if gid then vise.gameui.group_close(gid) end
    report("luau: gameui.group gets a game prompt on each of A, B, X and Y (no picture of the HUD; presses can't reach the game)",
        gid ~= nil and polled == 0, tostring(gid))

    vise.storage.set("k", { a = 1 })
    local kept = vise.storage.get("k")
    report("luau: storage keeps a table", kept ~= nil and kept.a == 1, kept and kept.a)

    vise.timer.after(50, function()
        report("luau: timer.after runs", true, "")
    end)
    -- ten looks before the call: a look that is loaded by itself would prove nothing
    local tries, early, before, taken, poll = 0, false, "empty", nil, nil
    poll = vise.timer.every(100, function()
        tries += 1
        local loaded, look = lookNow()
        if tries <= 10 then
            early = early or loaded
            if look ~= "empty" then before = look end
            if tries == 10 then taken = vise.native.call("VISE::_LOAD_OUTFIT_COLLECTION", "i32->b", coll) end
            return
        end
        if not loaded and tries < 110 then return end
        vise.timer.cancel(poll)
        vise.native.call("MISC::_RELEASE_OUTFIT_COLLECTION", "i32->", coll)
        report("luau: VISE::_LOAD_OUTFIT_COLLECTION loads an outfit", taken and loaded and look ~= "empty",
            "loaded without the call " .. tostring(early) .. ", the look before it " .. before .. ", taken " .. tostring(taken)
                .. ", the look after it " .. look .. ", loaded " .. tostring(loaded) .. " after " .. tries .. " looks")
        vise.events.emit("vhluau.ready", "")
    end)
end)

vise.events.on("vhluau.draw", function() drawing = true end)
vise.events.on("vhluau.nodraw", function() drawing = false end)
