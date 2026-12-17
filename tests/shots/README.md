# Self-test picture specs

One `<name>.json` for each picture the self-test asks for (`shot(name, kind)` in `menu/menu.cpp`). `tools/shotcheck.py`
compares the run's pictures against them: the format is at the top of that script. A picture with no spec here fails.
