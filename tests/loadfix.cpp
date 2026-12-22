// Three small DLLs for reloadtest's load report cases, none with a start of its own: fixchain.dll calls fixneed.dll,
// which calls fixdep.dll. The test leaves one out, or puts another DLL in its place.
#define OUT_ extern "C" __declspec(dllexport)
#define IN_ extern "C" __declspec(dllimport)
#if defined FIX_DEP
OUT_ int fixDep() { return 1; }
#elif defined FIX_NEED
IN_ int fixDep();
OUT_ int fixNeed() { return fixDep(); }
#else
IN_ int fixNeed();
OUT_ int fixChain() { return fixNeed(); }
#endif
