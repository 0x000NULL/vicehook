- **`memRead` and `memWrite` are fast in a big heap.** A small copy in a 64 MB region took about 44 us and now takes under 1 us. They refuse the
  same bad addresses as before.
