- **Typing in a mod's text field no longer opens it again.** `vh.ui.text_input` asks for the text on ViceMenu's name page. The mod's
  window took the Enter or A that saved the text as a press on its own row, so the page came straight back. Backspace, Esc and the
  arrows moved its rows too. A mod's window now reads no keys, pad or mouse while the page is open. `vh.asking()` tells a mod that
  reads keys itself. If the menu was closed before, it closes again with the page. The page also gets the keys when the mod has
  them to itself with `vh.input_owner`.
