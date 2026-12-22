-- ViceHookTest's "textinput" part (tests/vhtest.cpp) drives this mod with keys. "vhtext.start" shows a window with a
-- vh.ui.text_input and a checkbox. "vhtext.state" is answered with "vhtext.state.result": the window is open (1 or 0),
-- how often a text was asked for, how often one came back, how often the checkbox changed, and the text, with tabs
-- between them. After "vhtext.control" the next text that comes back is asked for again at once, which is what the part
-- has to be able to see.
local ASK = "Test text"
local n, open, asks, answers, toggles, value, heard, again = 0, false, 0, 0, 0, "", false, false

local askText = vh.ask_text
vh.ask_text = function(title, start, fn)
  asks = asks + 1
  return askText(title, start, function(text)
    answers = answers + 1
    fn(text)
    if again then
      again = false
      vh.ask_text(title, "", fn)
    end
  end)
end

vh.on("vhtext.start", function()
  n = n + 1  -- a new title each time, so the cursor starts on the first row
  open, asks, answers, toggles, value, heard, again = true, 0, 0, 0, "", false, false
end)
vh.on("vhtext.stop", function() open = false end)
vh.on("vhtext.control", function() again = true end)
vh.on("vhtext.state", function()
  vh.emit("vhtext.state.result", table.concat({open and 1 or 0, asks, answers, toggles, value}, "\t"))
end)

vh.on_frame(function()
  if not open then return end
  open = vh.ui.window("Text input test " .. n, 0.6, 0.2, 0.3, function()
    value = vh.ui.text_input(ASK, value)
    local now = vh.ui.checkbox("Heard", heard)
    if now ~= heard then heard, toggles = now, toggles + 1 end
  end)
end)
