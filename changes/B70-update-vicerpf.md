- **A mod package now uses the new vicerpf after an update.** `install.bat -Update` left an old vicerpf beside your old
  `install.bat`, and a package you dropped there still used it. The installer now takes the newer of the two. One you
  give with `-Vicerpf` still wins, and so does one on PATH. `-Update` does not replace the `install.bat` you ran, so
  download this release's zip once and use the `install.bat` in it from then on.
