- **ViceMenu no longer crashes when plugins add a lot of menu pages.** The list of plugins could be written to memory that was
  already given back. In the simulator it took between 400 and 700 pages.
- **A plugin's page you have open stays that plugin's page.** When a plugin replaced several pages at once, the open one could
  turn into another one, and Enter used that one's item. Now it says the page is gone.
- **vhsim keeps the menu pages a plugin adds, and a menu loaded beside it can show them.** Items are numbered from 0 there now, as
  in ViceHook. They were numbered from 1.
