- **Lua exports can pass nil.** An exported function can return `nil, "why"`, and a call can have a nil before a later
  argument. Both were an error that turned the calling mod off.
