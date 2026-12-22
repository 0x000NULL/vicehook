// Small DLLs for reloadtest's load report cases, none with a start of its own: fixchain.dll calls fixneed.dll,
// which calls fixdep.dll. The test leaves one out, or puts another DLL in its place. The rest each need two DLLs, and
// name the one that is there first: fixnew.dll a ViceHook with a function ours doesn't have, fixtask.dll a function that
// the comctl32.dll of System32 doesn't have, fixsys.dll a System32 DLL, fixtwo.dll fixdep.dll. fixuse.dll
// calls fixnew.dll.
#define OUT_ extern "C" __declspec(dllexport)
#define IN_ extern "C" __declspec(dllimport)
#if defined FIX_DEP
OUT_ int fixDep() { return 1; }
#elif defined FIX_NEED
IN_ int fixDep();
OUT_ int fixNeed() { return fixDep(); }
#elif defined FIX_HOOK
OUT_ int fixHook() { return 1; }
#elif defined FIX_NEW
IN_ int fixHook();
IN_ int fixDep();
OUT_ int fixNew() { return fixHook() + fixDep(); }
#elif defined FIX_USE
IN_ int fixNew();
OUT_ int fixUse() { return fixNew(); }
#elif defined FIX_TASK
extern "C" __declspec(dllimport) long __stdcall TaskDialogIndirect(const void*, int*, int*, int*);
IN_ int fixDep();
OUT_ int fixTask() { return TaskDialogIndirect(nullptr, nullptr, nullptr, nullptr) + fixDep(); }
#elif defined FIX_SYS
extern "C" int __cdecl FCIDestroy(void*);
IN_ int fixDep();
OUT_ int fixSys() { return FCIDestroy(nullptr) + fixDep(); }
#elif defined FIX_TWO
IN_ int fixDep();
IN_ int fixNeed();
OUT_ int fixTwo() { return fixDep() + fixNeed(); }
#else
IN_ int fixNeed();
OUT_ int fixChain() { return fixNeed(); }
#endif
