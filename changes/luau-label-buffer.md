- **Luau scripts can read a text label into a buffer.** `VISE::_GET_TEXT_LABEL` takes `"u32,buf,i32->b"` besides
  `"u32->str"`. The text is cut to the buffer's size. From cvrhaz-cyber (#136).
