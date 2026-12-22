- **Two Lua mods can't take each other's name page any more.** When a mod called `vh.ask_text` while another mod's name page was open, the
  second took the page over and the first never got an answer. Now the first keeps its page, and the second gets `false` and
  "another mod's name page is open", so it can ask again later. A page
  the player closed the menu over gives way. `vh.ui.text_input` and a settings page show the reason. Without ViceMenu the reason is
  "there is no menu to ask with". `vh.ask_text` returns `true` when the page is on its way.
- **The player's wardrobe as a list in Lua: `vh.wardrobe`.** `vh.wardrobe(ped)` gives the keys of the items in the player's wardrobe,
  as `vh.item_count` takes them, in the game's order. Items a mod granted are in it too. It gives nil and the reason for any other ped
  and for a wardrobe the game hasn't filled yet.
- **Editors know more of the Lua API.** `vh.pad` lists `kind` (`"xbox"`, `"playstation"` or `"other"`), and the lists from `vh.ped_worn`,
  `vh.ped_worn_keys` and `vh.ped_body` show their fields.
- **The Lua docs say what `vh.thumb` and `vh.award_add` answer.** `vh.thumb` also takes `"ped"` for animals and gives nil and the reason for
  a person. A refused `vh.award_add` gives `false`, and ViceHook.log has the reason.
