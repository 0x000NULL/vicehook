- **Native calls are faster.** ViceHook asked Windows about a piece of memory before every native, and that took longer than
  most natives do. It now reads it directly, and a bad address is still caught. A mod that calls many natives a frame gains
  the most (#99).
