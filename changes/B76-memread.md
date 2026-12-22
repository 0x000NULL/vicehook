- **`memRead` and `memWrite` are fast in a big heap.** A small copy in a 64 MB region took about 0.2 ms on a busy PC and now takes about 0.35 us.
  That is for copies of up to 16 pages of memory already in RAM. Longer copies, memory Windows moved out of RAM and large pages take as long as
  before. They refuse the same bad addresses as before.
